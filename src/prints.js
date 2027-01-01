'use strict';
/* Prints: when a project is too heavy to play, tracks nobody is working on play from recordings of themselves, effects included
   ("printing" is what studios call it). They are made in the background, and a track goes back to playing itself as soon as
   anything about its sound changes. Volume, pan, mute, solo, buses and the master stay live, and exports never use a print.

   A print is made in parts of PART seconds, always at the same places in the song. Each is stored under a fingerprint of all that
   its sound depends on, so an edit costs only the parts it touches, and an undo costs nothing. Automation is part of that: which
   settings move goes into the recipe of the whole track, and how they do into the parts where they do it (see `moves`). */
{
  const PART = 16, RUN = 4; // seconds in a part, and how many are recorded in one go, or more when echoes are long
  const ECHO = 60;          // seconds: a track whose echoes last longer is not printed
  const SEAM = 512;         // samples in which one part fades into the next
  const PATIENCE = 8;       // seconds of dropouts before recording goes on in spite of them
  const DRONE = 90;         // seconds a recording goes back at most, to begin before a held note does
  const CALM = 3;           // seconds a track must be left alone first
  const HEAVY = .5, AIM = .3; // parts of a core: from where on prints are used, and how little should be left to play live
  const ROOM = 1.5e9;       // bytes of storage for all prints
  const SILENT = 1e-5;
  const SOUND = 1;          // raise this when a change to the code outside effects and instruments changes how something sounds
  const INDEX = 'prints';
  /* 106 bits of a text, enough to tell any two apart. */
  const mark = text => {
    let out = '';
    for (const seed of [0, 7]) {
      let a = 0xdeadbeef ^ seed, b = 0x41c6ce57 ^ seed;
      for (let i = 0; i < text.length; i++) { const c = text.charCodeAt(i); a = Math.imul(a ^ c, 2654435761); b = Math.imul(b ^ c, 1597334677); }
      a = Math.imul(a ^ a >>> 16, 2246822507) ^ Math.imul(b ^ b >>> 13, 3266489909); b = Math.imul(b ^ b >>> 16, 2246822507) ^ Math.imul(a ^ a >>> 13, 3266489909);
      out += (4294967296 * (2097151 & b) + (a >>> 0)).toString(36);
    }
    return out;
  };
  const near = t => Math.round(t * 1e6) / 1e6;

  class Prints {
    constructor(engine, project, transport, load) {
      Object.assign(this, {engine, project, transport, load});
      this.on = true;
      this.resting = false; // while the mix sleeps, see mastering.js
      this.seam = SEAM / engine.ctx.sampleRate;
      this.working = () => []; // ids of the strips somebody is working on. The app replaces it
      this.onchange = null;    // a track has begun or stopped playing from its print, or being recorded
      this.code = mark([...Object.values(DAW.effects), ...Object.values(DAW.types), ...Object.entries(DAW).filter(([k, v]) => typeof v === 'function' && !/view/i.test(k)).map(x => x[1]), JSON.stringify(DAW.samplerLibrary)].join()); // an update that changes one of them makes old prints useless
      this.known = new Map();  // channel -> what was last seen of it
      this.reels = new Map();  // key -> reel
      this.jobs = new Map();   // channel -> {part}, how far its recording has come
      this.begun = new Set();  // channels whose recording has begun and is not in use yet, also between two stretches of it
      this.ready = DAW.files.get(INDEX).then(async saved => { // key -> {bytes, at}, with 0 bytes for silence
        this.have = new Map(saved);
        for (const key of await DAW.files.keys() ?? []) if (key.startsWith('print-') && !this.have.has(key)) DAW.files.remove(key);
        const {quota = 0, usage = 0} = await navigator.storage?.estimate?.().catch(() => ({})) ?? {};
        this.room = quota ? Math.min(ROOM, (quota - usage + this.bytes) * .3) : ROOM;
        setInterval(() => this.check(), 250);
      });
      transport.onplay = () => this.verify();
    }

    // ---------- what the sound of a track depends on
    /* The effects whose work is in a channel's print: its own, and those on its drums. */
    effects(c) { return [...c.effects, ...c.frozen ? [] : (c.kit ?? []).flatMap(d => d.effects)].filter(e => e.engaged); }
    /* The channel that an effect listens to when it listens to `id`: for one of its drums as well. */
    heard(id) { const s = this.engine.strip(id), c = s?.host ?? s; return c && this.engine.channels.includes(c) ? c : undefined; }
    /* Everything but its notes and clips. Channels its effects listen to are part of it. */
    recipe(c, seen = [c]) {
      const {ctx} = this.engine, hears = [...new Set(this.effects(c).flatMap(e => e.hears).map(id => this.heard(id)))].filter(x => x && !seen.includes(x));
      const lines = this.lines(c), {sources, effects} = this.project.steadied(c, {sources: {[c.type]: c.source?.heard ?? c.source?.toJSON()}, effects: c.effects.map(e => e.toJSON()), strip: {}}), own = sources[c.type];
      return JSON.stringify([SOUND, this.code, ctx.sampleRate, this.project.bpm, c.type, c.frozen ? 0 : own, c.type === 'audio' ? own.params.level : 1, !!c.wide, DAW.midiBank.current?.fileName ?? '',
        c.effects.map((e, i) => e.engaged ? effects[i] : e.latency), hears.map(x => [x.id, this.recipe(x, [...seen, x])]), ...lines.length ? [lines.map(l => l.id)] : []]);
    }
    /* The lanes of a channel that change what is recorded. */
    lines(c) {
      if (!c.lanes.length) return [];
      return this.engine.auto.lines(c).filter(({id}) => { const [kind, who] = id.split('.'); return kind === 'snd' ? !c.frozen && who === c.type : kind === 'fx' && c.effects.some(e => e.id === who && e.engaged); });
    }
    /* What moves between two times, as text. The wave of a phaser stands where all that came before has brought it. */
    moves(c, from, to) {
      return this.lines(c).map(({id, key, points}) => {
        const e = c.movable?.find(([, begin]) => id.startsWith(begin))?.[0], all = e?.constructor.pace?.includes(key);
        const a = all ? 0 : Math.max(0, points.findLastIndex(p => p[0] <= from)), z = points.findIndex(p => p[0] >= to);
        return id + JSON.stringify(points.slice(a, z < 0 ? undefined : z + 1).map(([t, v]) => [near(t), v]));
      }).join(' ');
    }
    /* The largest answer that `fn` gives while the settings of a channel stand as they do somewhere in the song. */
    most(c, fn) {
      const lines = this.lines(c), {Lanes} = DAW;
      if (!lines.length) return fn();
      const was = lines.map(l => Lanes.read(c, l.id)), height = l => p => Lanes.posOf(l.spec, p[1]), times = new Set();
      for (const l of lines) for (const best of [1, -1]) times.add(l.points.reduce((a, p) => best * height(l)(p) > best * height(l)(a) ? p : a)[0]);
      const all = lines.flatMap(l => l.points.map(p => p[0]));
      for (let i = 0; i < all.length; i += Math.ceil(all.length / 200)) times.add(all[i]);
      let most = 0;
      for (const t of times) { for (const l of lines) Lanes.write(c, l.id, Lanes.at(l.spec, l.points, t)); most = Math.max(most, fn()); }
      lines.forEach((l, i) => Lanes.write(c, l.id, was[i]));
      return most;
    }
    /* The channels whose sound goes into its print. */
    cast(c) { const all = new Set([c]); for (const x of all) for (const e of this.effects(x)) for (const id of e.hears) { const y = this.heard(id); if (y) all.add(y); } return [...all]; }
    /* Whether one of its effects listens to a bus. It cannot be printed then: a bus plays all sorts of tracks. */
    onBus(cast) { return cast.some(x => this.effects(x).some(e => e.hears.some(id => this.engine.bus(id)))); }
    /* How long before a part a render must start for the echoes to be right. */
    lead(c) { return 1 + this.most(c, () => this.ring(c) + c.effects.reduce((sum, e) => sum + (e.engaged ? e.tail : 0), c.source?.tail ?? 0) + Math.max(0, ...c.frozen ? [] : (c.kit ?? []).map(d => d.effects.reduce((sum, e) => sum + (e.engaged ? e.tail : 0), 0)))); }
    /* Seconds a note may sound on after its end, before any echoes. Rather too long than too short. */
    ring(c) {
      const {type, source: s} = c, {params: p} = s ?? {}, long = id => this.project.pool.get(id)?.buffer?.duration ?? 0;
      if (!s || c.frozen || !c.clips.some(k => k.kind === 'notes')) return 0;
      if (type === 'midi') return Math.max(...s.parts.map(x => x.params.program === 128 ? 5 : Math.min(12, 3 * x.params.release)));
      if (type === 'drums') return Math.max(5, ...s.fileIds.map(long));
      if (type === 'audio') return p.mode === 'once' ? long(s.fileId) * (p.end - p.start) * 2 : p.fadeOut;
      return 1.6 * Math.max(p.release ?? 3, type === 'sampler' ? DAW.SAMPLER_UNDAMPED : 0);
    }
    /* All that a channel plays: [{start, end, text}], and for notes `from`, where a recording must begin for the note to be right. */
    events(c) {
      const tape = c.tape.filter(k => !k.mute), {joined, plain} = DAW.Blocks, say = k => (plain(k) ? '' : JSON.stringify([k.gain, k.fadeIn, k.fadeOut, k.bendIn, k.bendOut, ...k.curve ? [k.curve.map(p => [near(p[0]), p[1]])] : []])) + (tape.some(x => joined(x, k)) ? '<' : '') + (tape.some(x => joined(k, x)) ? '>' : '');
      const out = tape.map(k => ({start: k.start, end: k.start + k.length, text: [k.fileId, near(k.start), near(k.offset), near(k.length)].join() + say(k)}));
      if (!c.frozen) for (const k of c.clips) if (k.kind === 'notes' && !k.mute) for (const n of k.notes) {
        if (n.t < k.offset - 1e-6 || n.t >= k.offset + k.length) continue;
        const [start, end] = DAW.Ctl.span(k, n), wheels = k.ctl && DAW.Ctl.wheels(k.ctl, n.t, end - start);
        out.push({start, end, from: start, note: n.note, text: JSON.stringify([near(start), near(end), n.note, n.vel, n.v, n.bend, n.vol, ...wheels ? [wheels] : []])});
      }
      const {glide = 0, mono} = c.source?.params ?? {}, moves = key => c.lanes.some(l => l.id === `snd.${c.type}.${key}`);
      if (!c.frozen && (mono || glide > .001 || moves('mono') || moves('glide'))) { // a note slides on from the one before it
        const notes = out.filter(x => x.from !== undefined).sort((a, b) => a.start - b.start);
        for (const [i, x] of notes.entries()) if (i) { const was = notes[i - 1]; x.from = (mono || moves('mono')) && was.end >= x.start ? was.from : was.start; x.text += was.note; }
      }
      return out;
    }
    /* The keys of a track's parts, with null where it is silent. */
    plan(c) {
      const recipe = this.recipe(c), {revision} = this.project, had = this.known.get(c);
      if (had?.recipe === recipe && had.revision === revision) return had;
      const cast = this.cast(c), lead = this.lead(c), end = Math.max(0, ...[...c.clips, ...c.frozen ?? []].map(k => k.start + k.length)), keys = [];
      const {fileIds = []} = c.source ?? {}, whole = !c.routes.length && lead < ECHO && !this.onBus(cast) && [...cast.flatMap(x => [...x.clips.filter(k => k.kind === 'audio'), ...x.frozen ?? []].map(k => k.fileId)), ...fileIds].every(id => this.project.pool.get(id)?.buffer);
      const all = whole ? cast.map(x => this.events(x)) : [];
      for (let i = 0; whole && i * PART < end + lead - 1; i++) {
        const from = i * PART - lead, to = (i + 1) * PART + this.seam, heard = all.map(list => list.filter(x => x.start < to && x.end > from)), texts = heard.map(list => list.map(x => x.text).join(' '));
        const moving = cast.map((x, n) => this.moves(x, Math.min(from, ...heard[n].map(e => e.from ?? from)), to)).filter(Boolean); // a note keeps some settings from where it began
        keys.push(texts[0] ? 'print-' + mark([recipe, i, ...texts, ...moving].join('|')) : null);
      }
      const same = had && had.keys.length === keys.length && had.keys.every((k, i) => k === keys[i]), now = performance.now() / 1000;
      const plan = {recipe, revision, keys, whole, since: same ? had.since : now};
      this.known.set(c, plan);
      return plan;
    }

    // ---------- which tracks play from prints
    /* No track may play from a print that is out of date. */
    verify() {
      for (const c of this.engine.channels) if (c.print && this.plan(c).keys.join() !== c.print.keys) this.lift(c);
    }
    /* Whether a channel is being recorded. */
    making(c) { return this.begun.has(c); }
    lift(c) { this.transport.cover(c, null); this.onchange?.(c); }
    /* The tracks that should be printed, the dearest first. */
    choose(free) {
      const list = this.load.list(), now = list.reduce((sum, x) => sum + (x.state === 'rest' ? 0 : x.own), 0), strained = this.load.recent(120) > 1;
      if (now < HEAVY && !strained) return free.filter(c => c.print);
      let left = now;
      const aim = strained ? AIM / 2 : AIM, out = [];
      for (const x of list.toSorted((a, b) => b.own - a.own)) if (left > aim && x.state !== 'rest' && free.includes(x.strip) && x.own > .008) { out.push(x.strip); left -= x.own; }
      return out;
    }
    check() {
      if (!this.have || this.resting) return; // still reading what there is
      const {engine, transport} = this, busy = new Set(this.on ? this.working() : engine.channels.map(c => c.id)), now = performance.now() / 1000;
      this.strained = this.strain(now);
      for (const c of this.known.keys()) if (!engine.channels.includes(c)) this.known.delete(c);
      if (transport.recording) busy.add(transport.recording.channel.id);
      for (const x of engine.chains) for (const e of x.effects) for (const id of e.engaged ? e.hears : []) { const d = engine.strip(id); if (d?.host && d.host !== (x.host ?? x)) busy.add(d.host.id); } // in a print, no drum can be heard by itself
      for (const c of engine.channels) if (c.print && busy.has(c.id)) this.lift(c);
      this.verify();
      if (now - (this.chosen ?? 0) < .9) return; // the rest is not in such a hurry
      this.chosen = now;
      this.wanted = this.on ? this.choose(engine.channels.filter(c => !busy.has(c.id) && !c.routes.length)) : []; // drums that go to other buses would be missing there
      this.queue = [];
      const going = new Set(this.jobs.keys()); // recordings that go on
      for (const c of this.wanted) {
        const {keys, since, whole} = this.plan(c);
        if (now - since < CALM || !whole) continue;
        going.add(c);
        const todo = keys.flatMap((k, i) => k && !this.have.has(k) ? [i] : []);
        if (!todo.length) { if (!c.print) this.cover(c, keys); }
        else this.queue.push({c, todo, keys});
      }
      for (const c of this.begun) if (!going.has(c)) { this.begun.delete(c); this.onchange?.(c); }
      const cores = navigator.hardwareConcurrency || 2, most = transport.playing ? 1 : DAW.clamp(cores >> 1, 1, 3);
      if (!this.strained) for (const x of this.queue) if (this.jobs.size < most && !this.jobs.has(x.c)) this.make(x);
    }
    /* Whether recording has to wait, so that it does not take time from what is playing. */
    strain(now) {
      const poor = this.load.recent(6) > 0;
      if (!this.transport.playing || !poor) this.poor = null; else this.poor ??= now;
      if (!this.transport.playing || (poor && this.load.total >= .9)) return false; // it cannot play as it is, so waiting would not help
      if (poor && now - this.poor > PATIENCE) return false;                         // nor did it help
      return poor || (navigator.hardwareConcurrency || 2) < 4;
    }
    /* Has a finished print play. Its first seconds are read before it takes over. */
    async cover(c, keys) {
      if (this.covering) return;
      this.covering = true;
      try {
        const parts = await Promise.all(keys.map(k => k && this.have.get(k).bytes ? this.reel(k) : null));
        if (keys.some((k, i) => k && this.have.get(k)?.bytes && !parts[i])) { for (const [i, k] of keys.entries()) if (k && !parts[i]) this.have.delete(k); return; } // it is gone from storage
        const at = this.transport.position;
        await Promise.all(parts.map((reel, i) => reel && at < (i + 1) * PART && at + 4 > i * PART ? reel.load(Math.max(0, Math.floor((at - i * PART) * reel.rate / DAW.Reel.SIZE))) : null));
        if (c.print || !this.engine.channels.includes(c) || this.plan(c).keys.join() !== keys.join() || !this.on || this.working().includes(c.id)) return;
        const print = parts.flatMap((reel, i) => reel ? [{id: keys[i], kind: 'audio', reel, seam: this.seam, start: i && i * PART - this.seam / 2, offset: 0, length: reel.duration}] : []);
        print.keys = keys.join();
        for (const k of keys) if (k) this.have.get(k).at = Date.now();
        this.transport.cover(c, print);
        this.begun.delete(c);
        this.onchange?.(c);
      } finally { this.covering = false; }
    }
    async reel(key) {
      if (!this.reels.has(key)) { const reel = await DAW.Reel.open(key); if (reel) this.reels.set(key, reel); }
      return this.reels.get(key);
    }

    // ---------- making them
    /* Records the next few parts of a track that belong together. */
    async make({c, todo, keys}) {
      const run = todo.filter((x, i) => x === todo[0] + i).slice(0, Math.max(RUN, Math.ceil(this.lead(c) / PART) * 2)), {project} = this, rate = this.engine.ctx.sampleRate, first = run[0], last = run.at(-1);
      // Chrome works in blocks of 128 samples, and an oscillator that bends another one sounds a little different by where in a block its
      // note begins. Every recording therefore starts on a block, counted from the start of the song, and so they join in the middle of a note.
      const cast = this.cast(c), was = keys.join(), heard = first * PART - this.lead(c);
      // a note that is still heard has to begin where it does in the song, or its waves would stand elsewhere than in the part before
      const start = Math.max(first * PART - DRONE, Math.min(heard, ...cast.flatMap(x => this.events(x)).filter(x => x.from < heard && x.end > heard && x.start < (last + 1) * PART).map(x => x.from - .01)));
      const from = Math.max(0, Math.floor(start * rate / 128)) * 128 / rate;
      const only = structuredClone({version: DAW.Project.VERSION, bpm: project.bpm, meter: project.meter.list, buses: [], master: {effects: []}, channels: cast.map(x => ({...DAW.DrumWays.without(project.channelJSON(x)), to: '', strip: {...x.strip, mute: x !== c, solo: false}, lanes: x.lanes.filter(l => /^(snd|fx)\./.test(l.id))}))});
      const job = {part: 0};
      this.jobs.set(c, job);
      if (!this.begun.has(c)) { this.begun.add(c); this.onchange?.(c); }
      const stopped = () => !this.on || this.resting || !this.engine.channels.includes(c) || (this.known.get(c)?.keys.join() ?? was) !== was;
      const busy = async () => { while (this.strained && !stopped()) await new Promise(r => setTimeout(r, 300)); };
      try {
        const {left, right} = await DAW.renderMix({end: this.project.end, pool: project.pool, toJSON: () => only}, {from, to: (last + 1) * PART + .05, rate, volume: 1, tap: c.id, stopped, busy, progress: x => { job.part = x; }});
        for (const i of run) {
          const a = Math.round((i * PART - from) * rate) - (i && SEAM / 2), n = PART * rate + (i ? SEAM : SEAM / 2), sides = [left, right].map(d => d.subarray(a, a + n));
          await this.store(keys[i], sides, rate);
        }
        this.tidy();
      } catch (e) { if (!stopped()) { console.error(e); this.known.get(c).since = Infinity; } } // leave this track alone until it changes
      finally { this.jobs.delete(c); }
    }
    async store(key, [left, right], rate) {
      let peak = 0, wide = false;
      for (let i = 0; i < left.length; i++) { const l = left[i], r = right[i], v = Math.max(Math.abs(l), Math.abs(r)); if (v > peak) peak = v; if (Math.abs(l - r) > SILENT) wide = true; }
      if (peak < SILENT) { this.have.set(key, {bytes: 0, at: Date.now()}); return; }
      const sides = wide ? [left, right] : [left], buffer = new AudioBuffer({numberOfChannels: sides.length, length: left.length, sampleRate: rate});
      sides.forEach((d, c) => buffer.copyToChannel(d, c));
      const reel = await DAW.Reel.store(key, buffer, {small: true});
      if (!reel) { this.on = false; this.full = true; return; } // no room: everything plays live, as it would without prints
      this.reels.set(key, reel);
      this.have.set(key, {bytes: left.length * sides.length * 2, at: Date.now()});
    }
    /* Keeps the list of prints, and lets go of the ones unused for longest when they take too much room. */
    tidy() {
      const used = new Set([...this.known.values()].flatMap(p => p.keys)), old = [...this.have].filter(([k]) => !used.has(k)).sort((a, b) => a[1].at - b[1].at);
      let bytes = this.bytes;
      while (bytes > this.room && old.length) { const [k, x] = old.shift(); bytes -= x.bytes; this.have.delete(k); this.reels.delete(k); DAW.files.remove(k); }
      return DAW.files.put(INDEX, [...this.have]);
    }
    get bytes() { let n = 0; for (const x of this.have.values()) n += x.bytes; return n; }
  }
  DAW.Prints = Prints;
}
