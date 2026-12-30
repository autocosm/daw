'use strict';
/* The project: tempo, time signatures (see meter.js), channels and the clips on them, with undo and autosave.
   Times are in seconds. A clip shows `length` seconds of its content, beginning `offset` in:
     audio  {id, kind: 'audio', name, fileId, start, offset, length}
     notes  {id, kind: 'notes', name, start, offset, length, notes: [{t, d, note, vel, v, bend, vol}], ctl}
   A block can also be muted and have a gain and fades, see blocks.js.
   In a note, `v` is the id of its instrument on a MIDI track that has several (see midi.js). `bend` in
   semitones and `vol` as a gain are curves of [seconds into the note, value]. All three are optional. `ctl` holds what the
   pedal and the wheels of the keyboard did, see DAW.Ctl in automation.js. Channels, buses and the master have `lanes`, see there too. */
{
  const {clamp} = DAW;
  const uid = DAW.uid = () => Math.random().toString(36).slice(2, 10);
  const BLOCK = DAW.PEAK_BLOCK = 256;

  /* One stereo sound from a left and a right file. Each is usually mono; of a stereo file, both channels are used, or the one with sound. */
  const joinSides = DAW.joinSides = (l, r) => {
    const out = new AudioBuffer({numberOfChannels: 2, length: Math.max(l.length, r.length), sampleRate: l.sampleRate});
    [l, r].forEach((b, side) => {
      const all = Array.from({length: Math.min(2, b.numberOfChannels)}, (_, c) => b.getChannelData(c)), loud = all.filter(d => d.some(x => Math.abs(x) > 1e-4)), use = loud.length ? loud : all.slice(0, 1);
      const to = out.getChannelData(side);
      for (const d of use) for (let i = 0; i < d.length; i++) to[i] += d[i] / use.length;
    });
    return out;
  };
  const backward = DAW.backward = b => {
    const out = new AudioBuffer({numberOfChannels: b.numberOfChannels, length: b.length, sampleRate: b.sampleRate});
    for (let c = 0; c < b.numberOfChannels; c++) out.copyToChannel(b.getChannelData(c).slice().reverse(), c);
    return out;
  };
  /* Finds files that are the left and right of one recording by their names, such as "Piano L.wav" and "Piano R.wav".
     Returns [{left, right, name}], where left and right are places in `names`. */
  DAW.findSides = names => {
    const parts = names.map(n => {
      const [, stem, type] = n.match(/^(.*?)(\.\w+)?$/s), all = [...stem.matchAll(/(?<![a-z0-9])(left|right|l|r)(?![a-z0-9])/gi)], m = all.at(-1) ?? stem.match(/(?<=[a-z0-9])(L|R|Left|Right)$/);
      if (!m) return null;
      const rest = (stem.slice(0, m.index) + ' ' + stem.slice(m.index + m[0].length)).replace(/\(\s*\)|\[\s*\]/g, ' ').replace(/[\s._-]+$/, '').replace(/^[\s._-]+/, '').replace(/[\s._-]*\s[\s._-]*/g, ' ');
      return {side: m[0][0].toLowerCase(), key: (rest + (type ?? '')).toLowerCase(), name: (rest || 'Stereo') + (type ?? '')};
    });
    return parts.flatMap((p, left) => {
      if (p?.side !== 'l') return [];
      const right = parts.findIndex(q => q?.side === 'r' && q.key === p.key);
      if (right < 0) return [];
      parts[right] = null;
      return [{left, right, name: p.name}];
    });
  };

  /* Lets two things run at a time and has the others wait: decoding takes a lot of memory. */
  const line = [];
  let running = 0;
  const inTurn = async fn => {
    if (running >= 2) await new Promise(r => line.push(r)); else running++;
    try { return await fn(); }
    finally { if (line.length) line.shift()(); else running--; }
  };

  /* Every audio file in the project, decoded once and shared by its clips. An item is `kept` when storage has it too.
     Its `buffer` is an AudioBuffer, or a reel when it is long (see reel.js). */
  class Pool {
    constructor(ctx) { this.ctx = ctx; this.items = new Map(); this.onload = null; }
    get(id) { return this.items.get(id); }
    /* The decoded copy of a long sound is stored for one sample rate. It can always be made again. */
    reel(id) { return `reel-${id}@${this.ctx.sampleRate}`; }
    /* Moves a long sound from memory to storage, if there is room. */
    async shelve(item) {
      const {id, name, buffer, peaks} = item;
      if (buffer instanceof AudioBuffer && buffer.duration >= DAW.Reel.LONG && buffer.sampleRate === this.ctx.sampleRate) item.buffer = await DAW.Reel.store(this.reel(id), buffer, {name, peaks}) ?? buffer;
      return this.watch(item);
    }
    /* If a stored copy goes missing while it is in use, it is made again. */
    watch(item) {
      const {id, buffer} = item;
      if (buffer instanceof DAW.Reel) buffer.onlost = async () => { await DAW.files.remove(this.reel(id)); if (this.items.get(id) === item) { this.items.delete(id); this.load(id); } };
      return item;
    }
    /* Deletes the decoded copies of sounds that the text of a project does not mention, or that are at another sample rate. */
    async sweepReels(text) {
      for (const key of await DAW.files.keys() ?? []) { const [, id, rate] = key.match(/^reel-(.*)@(\d+)$/) ?? []; if (id && (!text.includes(`"${id}"`) || +rate !== this.ctx.sampleRate)) await DAW.files.remove(key); }
    }
    async decode(id, bytes, name) {
      let buffer;
      try { buffer = await this.ctx.decodeAudioData(bytes); }
      catch { throw new Error(`${name} could not be read as audio. Try an MP3 or WAV file.`); }
      return this.shelve(this.hold(id, name, buffer));
    }
    hold(id, name, buffer) {
      const item = {id, name, buffer, peaks: peaks(buffer)};
      this.items.set(id, item);
      return item;
    }
    /* Resolves {item, stored}: stored is false when this device refused to keep a copy. */
    async add(bytes, name) {
      const id = uid(), copy = bytes.slice(0), item = await this.decode(id, bytes, name); // decoding empties the original
      item.kept = await DAW.files.put('audio-' + id, {buffer: copy, fileName: name}) !== undefined;
      return {item, stored: item.kept};
    }
    /* Adds sound made here. `wav` makes the bytes to store, and is only called once the sound can already be used. */
    async make(id, name, buffer, wav) {
      const item = this.hold(id, name, buffer);
      item.kept = await DAW.files.put('audio-' + id, {buffer: wav(), fileName: name}) !== undefined;
      return this.shelve(item);
    }
    /* Makes one stereo item of two others. Storage keeps only which two. */
    async pair(left, right, name) {
      const both = await Promise.all([left, right].map(x => this.load(x)));
      if (both.some(x => !x.buffer)) throw new Error('One of the two files is missing.');
      const id = `${uid()}(${left}+${right})`, item = this.hold(id, name, joinSides(...await Promise.all(both.map(x => DAW.inMemory(x.buffer))))); // the id names its two files, so that neither is taken for unused
      item.kept = both.every(x => x.kept) && await DAW.files.put('audio-' + id, {pair: [left, right], fileName: name}) !== undefined;
      return this.shelve(item);
    }
    /* A sound played backward. Storage keeps only of which it is, and backward twice is the first one again. */
    async reverse(id, name) {
      const [, first] = id.match(/^\w+\(-(.*)\)$/s) ?? [], had = first ?? [...this.items.keys()].find(x => x.endsWith(`(-${id})`)) ?? await DAW.files.keys().then(all => all?.find(x => x.endsWith(`(-${id})`))?.slice(6));
      if (had) { const item = await this.load(had); if (item.buffer) return item; }
      const from = await this.load(id);
      if (!from.buffer) throw new Error(`${name} is missing.`);
      const back = `${uid()}(-${id})`, item = this.hold(back, name, backward(await DAW.inMemory(from.buffer)));
      item.kept = !!from.kept && await DAW.files.put('audio-' + back, {back: id, fileName: name}) !== undefined;
      return this.shelve(item);
    }
    /* A stored file as {buffer, name}, or null. */
    async read(id) {
      const saved = await DAW.files.get(id.startsWith('clip-') ? id : 'audio-' + id); // clip-N: files saved by the first version
      if (!saved) return null;
      try {
        if (saved.back) { const b = await DAW.inMemory(this.items.get(saved.back)?.buffer) ?? (await this.read(saved.back))?.buffer; return {name: saved.fileName, buffer: b ? backward(b) : null}; }
        if (!saved.pair) return {name: saved.fileName, buffer: await this.ctx.decodeAudioData(saved.buffer)};
        const both = await Promise.all(saved.pair.map(async x => await DAW.inMemory(this.items.get(x)?.buffer) ?? (await this.read(x))?.buffer));
        return {name: saved.fileName, buffer: both.every(Boolean) ? joinSides(...both) : null};
      } catch { return {name: saved.fileName, buffer: null}; } // unreadable copy
    }
    /* Lets go of sounds outside `used` that can be read again if an undo needs them. */
    trim(used) { for (const [id, x] of this.items) if (x.kept && !used.has(id)) this.items.delete(id); }
    load(id) {
      const had = this.items.get(id);
      if (had) return had.wait ?? Promise.resolve(had);
      const item = {id, name: '', buffer: null};
      item.wait = (async () => {
        const reel = await DAW.Reel.open(this.reel(id)), saved = reel ? null : await inTurn(async () => {
          const x = await this.read(id);
          return x?.buffer ? this.shelve({id, name: x.name, buffer: x.buffer, peaks: peaks(x.buffer), kept: true}) : x;
        });
        const found = reel ? this.watch({id, name: reel.name, buffer: reel, peaks: reel.peaks, kept: true}) : saved;
        if (found?.buffer) { this.items.set(id, found); return found; }
        const lost = {id, name: saved?.name ?? '', buffer: null, missing: true};
        this.items.set(id, lost);
        return lost;
      })().then(x => { this.onload?.(x); return x; });
      this.items.set(id, item);
      return item.wait;
    }
  }
  function peaks(buffer) {
    return Array.from({length: Math.min(2, buffer.numberOfChannels)}, (_, c) => {
      const d = buffer.getChannelData(c), n = Math.ceil(d.length / BLOCK), lo = new Float32Array(n), hi = new Float32Array(n);
      for (let b = 0, i = 0; b < n; b++) {
        let l = 1, h = -1;
        for (const e = Math.min(d.length, i + BLOCK); i < e; i++) { const v = d[i]; if (v < l) l = v; if (v > h) h = v; }
        lo[b] = l; hi[b] = h;
      }
      return {lo, hi};
    });
  }

  DAW.peaks = peaks;

  class Project {
    static VERSION = 24;
    static UNNAMED = 'Untitled';
    constructor(engine) {
      this.engine = engine;
      this.pool = new Pool(engine.ctx);
      this.id = uid(); // new for every project that is started or opened: which file it is saved in goes by this
      this.name = Project.UNNAMED;
      this.volume = null; // the master fader, as a gain. The app keeps it here so that it is saved along
      this.bpm = 120;
      this.meter = new DAW.Meter(this);
      this.cues = new DAW.Cues(this); // messages to the stage, see cues.js
      this.stunts = new DAW.Stunts(this); // tricks played over the song, see stunts.js
      this.onstunts = null; // the stunts are not what they were
      this.loop = {start: 0, end: 0, on: false}; // end 0: no range chosen yet
      this.dyed = 0; // how many channels have taken a color, see colors.js
      this.dyedBuses = 0; // and how many buses
      this.mastering = null; // the bounce and the mastering chain, see mastering.js. Undo in the mix leaves it alone
      this.past = []; this.future = [];
      this.marked = -Infinity; // when the last undo step was made, by performance.now()
      this.revision = 0; // goes up with every change to tracks, clips and notes
      this.onchange = null; // (structural) => void
      this.onlevel = null; // undo moved the master fader
      this.onswap = null; // another project took this one's place
    }
    get channels() { return this.engine.channels; }
    get buses() { return this.engine.buses; }
    channel(id) { return this.channels.find(c => c.id === id); }
    /* A channel, a bus or a single drum. */
    strip(id) { return this.engine.strip(id); }
    get clips() { return this.channels.flatMap(c => c.clips); }
    find(clipId) {
      for (const channel of this.channels) { const clip = channel.clips.find(k => k.id === clipId); if (clip) return {channel, clip}; }
      return null;
    }
    get end() { return Math.max(0, ...this.clips.map(k => k.start + k.length)); }
    get bpm() { return this.tempo; } // quarter notes a minute
    set bpm(v) { this.tempo = v; this.engine.setClock({beat: 60 / v}); }
    get beat() { return 60 / this.bpm; } // a quarter note, in seconds

    /* It takes the next color, unless it stands in for a channel and gets that one's. */
    addChannel(type, name, at, color = DAW.nthColor(this.dyed++)) {
      let n = this.channels.length + 1;
      while (!name && this.channels.some(c => c.name === `Channel ${n}`)) n++;
      const c = this.engine.addChannel(uid(), name || `Channel ${n}`, at);
      c.color = color;
      c.setSource(type);
      c.addEffect('eq');
      return c;
    }

    // ---------- buses
    /* Adds a bus, and routes `strips` to it. It goes between them and where they all played before. */
    addBus(strips = [], name) {
      let n = 1;
      while (!name && this.buses.some(b => b.name === `Bus ${n}`)) n++;
      const b = this.engine.addBus(uid(), name || `Bus ${n}`), {to} = strips[0] ?? b;
      b.color = DAW.busColor(this.dyedBuses++);
      b.addEffect('eq');
      if (strips.every(s => s.to === to)) this.engine.send([b], to);
      this.engine.send(strips, b.id);
      return b;
    }
    /* Adds an effects bus with one effect, which it is named after, and gives `strips` a send to it. It plays into the master. */
    addEffectsBus(type, strips = []) {
      const {label} = DAW.effects[type], taken = name => this.buses.some(b => b.name === name);
      let name = label;
      for (let n = 2; taken(name); n++) name = `${label} ${n}`;
      const b = this.engine.addBus(uid(), name, true);
      b.addEffect(type);
      for (const s of strips) this.addSend(s, b.id);
      return b;
    }
    /* Makes a strip send to an effects bus as well. Older projects can have sends to other buses, which stay. */
    addSend(s, id) { if (!s.sendTo(id) && this.engine.bus(id)?.fx && this.engine.canSend(s, id)) s.setSends([...s.sends, {to: id, level: DAW.SEND.def, pre: false}]); }
    clear() { this.dyed = this.dyedBuses = 0; for (const s of this.engine.strips) this.engine.remove(s); this.engine.main.setLanes([]); this.engine.main.setEffects([]); }

    /* Starts an empty project. Call it inside `edit`, so that undo brings the one before it back. */
    fresh(name) {
      this.id = uid(); this.name = name || Project.UNNAMED;
      this.clear();
      this.meter.load();
      this.cues.load();
      this.stunts.load();
      this.loop = {start: 0, end: 0, on: false};
      this.mastering = null;
    }
    /* Puts a saved project in this one's place, as one undo step. If it cannot be read, everything stays as it was. */
    swap(d) {
      this.mark();
      try { this.clear(); this.fromJSON(d); }
      catch (e) { const back = this.past.pop(); this.clear(); this.fromJSON(back); this.onswap?.(); this.changed(); throw e; }
      this.onswap?.();
      this.changed();
    }

    // ---------- undo: `mark` before a change, `changed` after it
    /* `placed` lists channels whose pan is part of the change, so that undo puts it back too. `levels` does so for all that is on
       a strip: volume, pan, mute and solo. There, 'main' stands for the master fader. `flag` is 'mute' or 'solo' if that is what changes, on any strip. */
    mark(placed, levels, flag) {
      this.marked = performance.now();
      this.past.push({...this.toJSON(), placed, levels, flag});
      if (this.past.length > 100) this.past.shift();
      this.future = [];
    }
    changed() { this.revision++; this.onstunts?.(); this.onchange?.(); }
    edit(fn) { this.mark(); const r = fn(); this.changed(); return r; }
    step(from, to) {
      if (!from.length) return false;
      const back = from.pop();
      to.push({...this.toJSON(), placed: back.placed, levels: back.levels, flag: back.flag});
      if (back.id === this.id) this.fromJSON(back, true);
      else { this.clear(); this.fromJSON(back); this.onswap?.(); } // a step to another project brings back all of it
      this.changed();
      return true;
    }
    undo() { return this.step(this.past, this.future); }
    redo() { return this.step(this.future, this.past); }

    setBpm(bpm) {
      const k = this.bpm / bpm; // positions keep their bar and beat; audio keeps its speed
      this.bpm = bpm;
      this.loop.start *= k; this.loop.end *= k;
      this.cues.scale(k);
      this.stunts.scale(k);
      for (const c of [...this.engine.strips, this.engine.main]) if (c.lanes.length) c.setLanes(DAW.Lanes.scale(c.lanes, k));
      for (const c of this.channels) c.frozen = null; // recorded at the old tempo
      const pairs = this.channels.flatMap(c => this.crossed(c));
      for (const c of this.clips) {
        c.start *= k;
        if (c.kind === 'notes') { c.offset *= k; c.length *= k; for (const n of c.notes) { n.t *= k; n.d *= k; for (const x of [...n.bend ?? [], ...n.vol ?? []]) x[0] *= k; } if (c.ctl) DAW.Ctl.scale(c.ctl, k); }
      }
      this.recross(pairs);
      this.engine.auto?.renew();
    }
    split(clipId, time) {
      const {channel, clip} = this.find(clipId), sound = clip.kind === 'audio';
      const at = sound ? DAW.whole(time - clip.start, this.engine.ctx.sampleRate) : time - clip.start; // on a whole sample, so that nothing is heard of the cut
      if (at < .01 || at > clip.length - .01) return null;
      const right = {...structuredClone(clip), id: uid(), start: clip.start + at, offset: clip.offset + at, length: clip.length - at};
      clip.length = at;
      if (sound) { DAW.Blocks.set(clip, 'fadeOut', 0); DAW.Blocks.set(right, 'fadeIn', 0); DAW.Blocks.fit(clip); DAW.Blocks.fit(right); }
      channel.clips.push(right);
      return right;
    }
    duplicate(clipId) {
      const {channel, clip} = this.find(clipId), copy = {...structuredClone(clip), id: uid(), start: clip.start + clip.length};
      channel.clips.push(copy);
      return copy;
    }
    removeClip(clipId) {
      const {channel} = this.find(clipId);
      channel.clips = channel.clips.filter(k => k.id !== clipId);
    }

    /* Lays what the pedal and the wheels did over the blocks of notes that were playing meanwhile. `mark` makes an undo step first.
       False if there was no block for any of it. */
    steer(c, steering, mark) {
      const all = steering.over(), times = Object.values(all).flat().map(p => p[0]), from = Math.min(...times), to = Math.max(...times);
      const under = c.clips.filter(k => k.kind === 'notes' && k.start < to && k.start + k.length > from);
      if (!under.length) return false;
      mark();
      c.clips = c.clips.map(k => {
        if (!under.includes(k)) return k;
        const shift = k.offset - k.start, ctl = {...k.ctl}, a = k.offset, b = k.offset + k.length;
        for (const {played} of steering.rounds) for (const kind in played) {
          const mine = played[kind].map(([t, v]) => [t + shift, v]), first = mine.filter(p => p[0] <= a).at(-1), list = [...first ? [[a, first[1]]] : [], ...mine.filter(p => p[0] > a && p[0] <= b)];
          if (list.length) ctl[kind] = DAW.Ctl.lay(kind, ctl[kind] ?? [], list);
        }
        return {...k, ctl};
      });
      this.revision++;
      this.onsteer?.(c);
      return true;
    }

    // ---------- several instruments on one MIDI track
    /* Puts instruments and their notes on MIDI channel `c`. voices: [{name, preset, params, notes}], where a note
       also has `k`, the index in `clips` ([{name, start, length}]) of the clip it goes to and is timed from.
       `fresh` replaces the instruments that are there. Voices that sound the same share an instrument only
       when 16 would not be enough. Returns the voices there was still no room for. */
    pour(c, voices, clips, fresh) {
      const {MOST} = DAW.types.midi, s = c.setSource('midi'), have = fresh ? [] : [...s.parts], notes = [];
      const same = p => JSON.stringify(p.params), full = have.length + voices.length > MOST, left = [];
      for (const {notes: mine, ...voice} of voices) {
        let part = full && have.find(p => same(p) === same(voice));
        if (!part) {
          if (have.length >= MOST) { left.push({...voice, notes: mine}); continue; }
          have.push(part = {...voice, params: {...voice.params}, id: uid()});
        }
        for (const n of mine) notes.push({...n, v: part.id});
      }
      s.setParts(have);
      if (fresh) s.now = have[0].id;
      clips.forEach((clip, i) => {
        const own = notes.filter(n => n.k === i).sort((a, b) => a.t - b.t).map(({k, v, ...n}) => have.length > 1 ? {...n, v} : n);
        if (own.length) c.clips.push({id: uid(), kind: 'notes', offset: 0, ...structuredClone(clip), notes: own});
      });
      return left;
    }
    /* Replaces several MIDI channels with one that has all their instruments and notes. It starts with its own flat
       effects chain. The volumes stay balanced: the loudest goes on the new fader and the difference into
       each instrument's level. Returns the new channels: more than one only past 16 different instruments. */
    consolidate(channels) {
      const at = this.channels.indexOf(channels[0]), {to} = channels[0], strips = channels.map(c => c.strip), all = (key, v) => strips.every(s => s[key] === v);
      const top = Math.max(...strips.map(s => s.volume)), sounds = k => k.kind === 'notes' && !k.mute, clips = channels.flatMap(c => c.clips.filter(sounds)); // muted blocks would be heard again
      const start = Math.min(...clips.map(k => k.start)), end = Math.max(...clips.map(k => k.start + k.length));
      /* A note's own bend and what the wheel does meanwhile, as one curve. That kind goes in steps. */
      const baked = (wheel, own) => Array.from({length: Math.ceil(wheel.at(-1)[0] / .02) + 1}, (_, i) => [i * .02, DAW.along(wheel, i * .02) + (own?.findLast(p => p[0] <= i * .02 + 1e-6)?.[1] ?? 0)]).filter(([, v], i, all) => !i || v !== all[i - 1][1]);
      let voices = channels.flatMap(c => {
        const s = c.sources.midi, gain = c.strip.volume <= -60 ? 0 : 10 ** ((c.strip.volume - top) / 20);
        return s.parts.map(p => ({name: s.parts.length > 1 && p.name ? p.name : c.name, preset: p.preset, params: {...p.params, level: p.params.level * gain},
          notes: c.clips.filter(sounds).flatMap(k => k.notes.filter(n => s.part(n) === p && n.t >= k.offset - 1e-6 && n.t < k.offset + k.length)
            .map(n => { const [t, to] = DAW.Ctl.span(k, n), bend = k.ctl?.bend && DAW.Ctl.wheels({bend: k.ctl.bend}, n.t, to - t)?.bend; return {...structuredClone(n), k: 0, t: t - start, d: to - t, ...bend && {bend: baked(bend, n.bend)}}; }))}));
      });
      const made = [], KEEP = ['stereo', 'split', 'trimL', 'trimR', 'base', 'pan', 'left', 'right'], placed = KEEP.every(key => all(key, strips[0][key])), sending = channels.map(c => JSON.stringify(c.sends));
      while (voices.length) {
        const taken = n => this.channels.some(c => c.name === n && !channels.includes(c));
        let name = 'Consolidated MIDI';
        for (let i = 2; taken(name); i++) name = `Consolidated MIDI ${i}`;
        const c = this.addChannel('midi', name, at + made.length, channels[made.length]?.color);
        voices = this.pour(c, voices, clips.length ? [{name, start, length: end - start}] : [], true);
        c.setStrip({volume: top, mute: all('mute', true), solo: all('solo', true), ...(placed ? Object.fromEntries(KEEP.map(key => [key, strips[0][key]])) : {})});
        if (channels.every(x => x.to === to)) this.engine.send([c], to);
        if (sending.every(x => x === sending[0])) c.setSends(JSON.parse(sending[0]));
        made.push(c);
      }
      for (const c of channels) {
        made[0].clips.push(...c.clips.filter(k => k.kind !== 'notes')); // audio left from when the track had another source
        this.engine.removeChannel(c);
      }
      this.replace(channels, made[0]);
      return made;
    }
    /* After a clip moved from `from` to channel `to`: brings along the instruments its notes name, if there is
       room. A clip without any plays whatever a track with one instrument plays, and keeps its own on a track with several. */
    adopt(clip, from, to) {
      const a = from.sources.midi, b = to.type === 'midi' ? to.source : null;
      if (!a || !b || clip.kind !== 'notes' || (b.parts.length < 2 && !clip.notes.some(n => n.v))) return true;
      if (from.type !== 'midi' && !clip.notes.some(n => n.v)) return true;
      const went = new Map();
      for (const n of clip.notes) {
        const p = a.part(n);
        if (!went.has(p)) {
          const twin = b.parts.find(q => q.id === p.id) ?? b.parts.find(q => JSON.stringify(q.params) === JSON.stringify(p.params));
          went.set(p, twin ?? (b.parts.length < DAW.types.midi.MOST ? b.addPart({...structuredClone(p), id: uid(), name: p.name || from.name}) : null));
        }
        n.v = went.get(p)?.id;
      }
      return ![...went.values()].includes(null);
    }

    // ---------- two audio tracks as one stereo track
    /* Why two audio channels cannot be joined, or '' when they can. */
    unlike(a, b) {
      const clips = c => c.clips.toSorted((x, y) => x.start - y.start), [x, y] = [a, b].map(clips);
      if (a.type !== 'audio' || b.type !== 'audio' || [...x, ...y].some(k => k.kind !== 'audio')) return 'Only audio tracks can be joined as left and right.';
      if (!x.length || !y.length) return `${(x.length ? b : a).name} has no audio yet.`;
      if (x.length !== y.length || x.some((k, i) => Math.abs(k.start - y[i].start) > .005 || Math.abs(k.offset - y[i].offset) > .005)) return 'The blocks on these two tracks do not start together. Line them up first.';
      if (x.some((k, i) => ['mute', 'gain', 'fadeIn', 'fadeOut', 'bendIn', 'bendOut'].some(key => (k[key] ?? 0) !== (y[i][key] ?? 0)) || JSON.stringify(k.curve) !== JSON.stringify(y[i].curve))) return 'The blocks on these two tracks have different gains or fades. Make them the same first.';
      return '';
    }
    /* Makes the stereo sounds for `join`: a map from "left id+right id" to an item. */
    async joined(a, b) {
      const [x, y] = [a, b].map(c => c.clips.toSorted((p, q) => p.start - q.start)), made = new Map();
      for (const [i, k] of x.entries()) {
        const key = `${k.fileId}+${y[i].fileId}`, name = DAW.findSides([k.name, y[i].name])[0]?.name ?? k.name;
        if (!made.has(key)) made.set(key, await this.pool.pair(k.fileId, y[i].fileId, name));
      }
      return made;
    }
    /* Replaces two audio channels with one stereo channel. It keeps the left one's effects, bus and sends. If the two were not
       equally loud it starts split, so that each side keeps its level. */
    join(a, b, made) {
      const [x, y] = [a, b].map(c => c.clips.toSorted((p, q) => p.start - q.start)), at = Math.min(this.channels.indexOf(a), this.channels.indexOf(b));
      const name = DAW.findSides([a.name, b.name])[0]?.name ?? a.name, [l, r] = [a, b].map(c => c.strip.volume <= -60 ? -200 : c.strip.volume + 20 * Math.log10(Math.max(1e-6, c.source.get('level')))), top = clamp(Math.max(l, r), -60, 6);
      const c = this.addChannel('audio', name, at, a.color);
      c.setEffects([]);
      for (const e of a.effects) c.addEffect(e.constructor.type, e.toJSON());
      c.setLanes(a.lanes.filter(l => l.id.startsWith('fx.')));
      c.clips = x.map((k, i) => { const item = made.get(`${k.fileId}+${y[i].fileId}`); return {...k, id: uid(), name: item.name, fileId: item.id, length: Math.min(Math.max(k.length, y[i].length), item.buffer.duration - k.offset)}; });
      const first = [...made.values()][0];
      c.source.setBuffer(first.buffer, first.name, first.id);
      c.setStrip({volume: top, stereo: true, left: -1, right: 1, split: Math.abs(l - r) > .05, trimL: Math.max(-200, l - top), trimR: Math.max(-200, r - top), mute: a.strip.mute && b.strip.mute, solo: a.strip.solo || b.strip.solo});
      this.engine.send([c], a.to);
      c.setSends(a.sends.map(x => x.toJSON()));
      this.engine.removeChannel(a); this.engine.removeChannel(b);
      this.replace([a, b], c);
      return c;
    }
    /* Effects that listened to channels in `old` listen to `c`. */
    replace(old, c) {
      for (const chain of this.engine.chains) for (const e of chain.effects) for (const k of ['key', 'show']) if (old.some(x => x.id === e[k])) e[k] = c.id;
      this.engine.route();
    }
    /* Lets go of sounds that nothing in the project uses now. */
    trim() { this.pool.trim(new Set(this.channels.flatMap(c => [...c.tape.map(k => k.fileId), c.sources.audio?.fileId, ...c.sources.drums?.fileIds ?? []]))); }

    /* All there is to one channel. It shares its lists with the channel, so clone it to keep it. */
    channelJSON(c) {
      return this.steadied(c, {id: c.id, name: c.name, color: c.color, to: c.to, type: c.type, strip: c.strip, clips: c.clips, frozen: c.frozen, ...c.unfolded && {unfolded: true}, effects: c.effects.map(e => e.toJSON()), ...c.sends.length && {sends: c.sends.map(x => x.toJSON())},
        sources: Object.fromEntries(Object.entries(c.sources).map(([t, s]) => [t, s.toJSON()]))});
    }
    /* A chain's data with its lanes, and with everything that follows one at its first value. */
    steadied(chain, data) { return chain.lanes.length ? DAW.Lanes.steady(structuredClone({...data, lanes: chain.lanes})) : data; }
    toJSON() {
      const {main} = this.engine, master = this.steadied(main, {strip: main.strip, effects: main.effects.map(e => e.toJSON())}), level = main.lanes.some(l => l.id === 'volume') ? master.strip.volume : null;
      return structuredClone({version: Project.VERSION, id: this.id, name: this.name, volume: level === null ? this.volume : DAW.gainOf(level), bpm: this.bpm, meter: this.meter.list, loop: this.loop, dyed: this.dyed, ...this.dyedBuses && {dyedBuses: this.dyedBuses}, channels: this.channels.map(c => this.channelJSON(c)), buses: this.buses.map(b => this.steadied(b, {id: b.id, name: b.name, ...!b.fx && {color: b.color}, to: b.to, strip: b.strip, effects: b.effects.map(e => e.toJSON()), ...b.sends.length && {sends: b.sends.map(x => x.toJSON())}, ...b.fx && {fx: true}})), ...(this.cues.used ? {cues: this.cues.toJSON()} : {}), ...this.stunts.used && {stunts: this.stunts.toJSON()}, master: {effects: master.effects, ...master.lanes && {lanes: master.lanes}}, ...this.mastering && {mastering: this.mastering}});
    }
    /* `undoing` leaves the sounds, volume, pan and send levels of surviving channels as they are now:
       turning those is not an undo step. Effects are, so they go back too. */
    fromJSON(d, undoing = false) {
      const {auto} = this.engine;
      if (auto) auto.deaf = true; // nobody turns anything now
      try { this.read(d, undoing); } finally { if (auto) auto.deaf = false; }
      auto?.renew();
    }
    read(d, undoing) {
      const bpm = +d.bpm || 120, k = this.bpm / bpm;
      if (!undoing) { // no name before version 11. Naming is not an undo step
        this.id = String(d.id ?? uid()); this.name = String(d.name || Project.UNNAMED);
        if (Number.isFinite(d.volume)) this.volume = clamp(d.volume, 0, 4);
        this.mastering = DAW.Mastering?.clean(d.mastering) ?? null; // none before version 21
      }
      else if (d.levels?.includes('main') && Number.isFinite(d.volume)) { this.volume = d.volume; this.onlevel?.(); }
      this.bpm = bpm;
      this.meter.load(d.meter); // 4/4 before version 7
      this.cues.load(d.cues);
      this.stunts.load(d.stunts, undoing);
      if (undoing) { this.loop.start *= k; this.loop.end *= k; } // the loop is not part of undo, but it follows the tempo
      else if (d.loop) this.loop = {start: +d.loop.start || 0, end: +d.loop.end || 0, on: !!d.loop.on};
      this.dyed = Number.isInteger(d.dyed) ? d.dyed : 0;
      this.dyedBuses = Number.isInteger(d.dyedBuses) ? d.dyedBuses : 0;
      const buses = d.buses ?? [], want = new Set([...d.channels, ...buses].map(c => c.id)); // no buses before version 8
      for (const c of this.engine.strips) if (!want.has(c.id)) this.engine.remove(c);
      // surviving effects are set, not rebuilt, so sound goes on
      /* Sets the lanes. Where an undo takes one away, the setting goes back to where the lane began. */
      const guide = (chain, saved) => {
        const list = DAW.Lanes.clean(chain, saved);
        if (undoing) for (const l of chain.lanes) if (!list.some(x => x.id === l.id)) { DAW.Lanes.write(chain, l.id, l.points[0][1]); DAW.Lanes.apply(chain, l.id); if (chain === this.engine.main && l.id === 'volume') { this.volume = DAW.gainOf(l.points[0][1]); this.onlevel?.(); } }
        if (list.length || chain.lanes.length) chain.setLanes(list);
      };
      const strips = new Map(), added = new Set(); // strip -> what of its volume and pan to set, and those that were not there
      const settle = (c, x, fresh) => {
        c.name = String(x.name);
        c.restore(x.effects ?? [{type: 'eq'}]); // projects from before effects get a flat EQ
        if (fresh) added.add(c);
        const strip = {...DAW.STRIP, ...x.strip};
        if ('spread' in strip) { strip.right = Math.min(1, strip.spread); strip.left = -strip.right; delete strip.spread; } // version 2
        const {stereo, split, base, pan, left, right} = strip, turned = stereo !== c.strip.stereo || split !== c.strip.split;
        strips.set(c, fresh || !undoing || d.levels?.includes(c.id) ? strip : turned || d.placed?.includes(c.id) ? {stereo, split, base, pan, left, right} : {});
        if (d.flag && !fresh && undoing) strips.set(c, {...strips.get(c), [d.flag]: strip[d.flag]});
        return c;
      };
      this.engine.buses = buses.map(x => {
        const had = this.engine.bus(x.id), b = had ?? new DAW.Bus(this.engine, x.id, x.name);
        b.fx = !!x.fx;
        b.color = !b.fx && DAW.isColor(x.color) ? x.color : undefined;
        return settle(b, x, !had);
      }).sort((a, b) => a.fx - b.fx); // effects buses last, which older projects have in any order
      for (const b of this.engine.buses.toReversed()) if (!b.fx) b.color ??= DAW.busColor(this.dyedBuses++); // they were all gray once. The oldest is the last
      this.engine.channels = d.channels.map(x => {
        let c = this.channel(x.id);
        const fresh = !c;
        if (fresh) { c = this.engine.addChannel(x.id, x.name); this.engine.channels.pop(); }
        c.color = DAW.isColor(x.color) ? x.color : DAW.nthColor(this.dyed++); // no colors before version 10
        c.clips = (x.clips ?? []).map(k => { const {ctl, ...rest} = structuredClone(k), ok = DAW.Ctl.clean(ctl); return DAW.Blocks.clean(ok ? {...rest, ctl: ok} : rest); });
        if (fresh || !undoing) c.unfolded = !!x.unfolded; // whether its drums have rows of their own in Tracks. No undo step
        c.frozen = x.frozen?.length ? structuredClone(x.frozen) : null;
        if (fresh || !undoing) {
          for (const [type, data] of Object.entries(x.sources ?? {})) if (DAW.types[type]) c.setSource(type).fromJSON(data);
          c.setSource(DAW.types[x.type] ? x.type : 'synth');
        }
        else { // choosing a source is an undo step, its settings are not
          if (DAW.types[x.type]) c.setSource(x.type);
          for (const [type, data] of Object.entries(x.sources ?? {})) c.sources[type]?.rewind?.(data, d.flag);
        }
        return settle(c, x, fresh);
      });
      const all = [...buses, ...d.channels].map(x => [this.strip(x.id), x]), had = new Map();
      for (const s of strips.keys()) { had.set(s, s.sends); s.to = ''; s.sends = []; } // so that no way leads round in a circle meanwhile
      for (const [s, x] of all) { const to = String(x.to ?? ''); if (this.engine.canSend(s, to)) s.to = to; }
      for (const [s, x] of all) { // no sends before version 14
        const list = [];
        for (const {to, level, pre} of x.sends ?? []) if (to && this.engine.canSend(s, to) && !list.some(y => y.to === to)) list.push({to, level: Number.isFinite(level) ? clamp(level, -60, 6) : DAW.SEND.def, pre: !!pre});
        s.sends = had.get(s);
        if (list.length || s.sends.length) s.setSends(list, undoing && !added.has(s) && !d.levels?.includes(s.id));
      }
      for (const [s, x] of all) guide(s, x.lanes); // no lanes before version 13
      this.engine.main.restore(d.master?.effects ?? []); // also joins everything up
      guide(this.engine.main, d.master?.lanes);
      for (const [c, strip] of strips) c.setStrip(strip);
      for (const c of this.channels) this.loadFiles(c);
    }
    loadFiles(c) {
      for (const k of c.tape) if (k.kind === 'audio') this.pool.load(k.fileId).then(f => { // without its recording, a frozen channel plays its notes again
        if (f.missing && c.frozen?.includes(k)) { c.frozen = null; this.onthaw?.(c); }
      });
      c.sources.drums?.fetch(id => this.pool.load(id));
      const s = c.sources.audio;
      if (s?.fileId && !s.buffer) this.pool.load(s.fileId).then(f => { if (f.buffer && s.fileId === f.id && !s.buffer) s.setBuffer(f.buffer, f.name, f.id, {start: s.params.start, end: s.params.end}); });
    }
    save() {
      clearTimeout(this.timer);
      this.timer = setTimeout(async () => {
        if (await DAW.files.put('project', this.toJSON()) === undefined) this.onsavefail?.();
      }, 300);
    }
  }
  DAW.Project = Project;
}
