'use strict';
/* Mastering: the whole mix as one file, or as up to six stems, with a chain of effects of its own. The page around it is in mastering-view.js.

   - The bounce is what plays into the master, before the master's effects and volume: 32-bit floating point at the mix's sample rate. Long
     sounds are kept the same way (see reel.js), so it is played from storage a piece at a time. It is not saved along with the project,
     because it can be made again.
   - A stem is what some of the strips that play straight into the master send there, so every sound is in one stem and only once. All stems together are the bounce.
   - The desk is a second engine, with an audio context, a project and a transport of its own. That project has one track, the bounce, or one for each stem, and
     its master is the mastering chain. So effects, their editors, undo and automation work as they do in the mix.
   - Only one of the two is awake. A suspended audio context costs nothing, and the long sounds of the mix leave memory.
   - What there is to keep is in project.mastering: {bounce: {id, rate, length, at, printed, stems, marks}, volume, loop, goal, effects, lanes, stems}. In the bounce, `stems` is a list of
     {id, name, strips, color}; the other `stems` holds {volume, mute, solo, effects, lanes} for each by its id. `goal` is one of DAW.GOALS. `printed` says that
     the master's effects of the mix are in the bounce. Without it they moved to the chain. The mix keeps its own either way.
   - `marks` say what the bounce was made from (see marks.js). When the mix has changed since, `news` tells which stems that is about, and `update` makes only those
     again. A stem that stays then plays from the file it had: `of` is the bounce that one belongs to. One left as it was in spite of a change keeps `marks` of its own.
   - `earlier` is the bounce before that, if it was kept to compare. `back` says that the two have changed places, so that the earlier one plays.

   - There are three versions of the settings, A, B and C. The one in use is `version`, and what is described above is about that one. The others that
     have been used are in `others`, each {volume, goal, effects, lanes, stems}. They share the bounce, the loop and the reference (see reference.js).

   Before is the bounce past all chains and trims, held back by what they take and turned up or down until it is as loud as After.

   The numbers for the whole song come from a render in the background. The Maximizer at the end of the chain is left out of that and goes over the result afterwards, which takes a moment. So turning
   it, or having it set to a goal, does not need another render, and the export is made from the same sound. */
{
  const {clamp} = DAW, KEY = 'bounce-', TRACK = 'mix'; // the id of the one track when there are no stems
  const PARTS = 3, LONG = 8, AHEAD = 1.5; // the loudness of a song is measured in so many parts of so many seconds, each begun a little sooner
  const CALM = 900;  // milliseconds without a change before it is measured
  const HARDEST = 12; // decibels: the most `reach` lets the limiter take off
  const TRIM = DAW.TRIM_MOST = 6; // decibels a stem can be moved
  const wait = ms => new Promise(r => setTimeout(r, ms)), lin = db => 10 ** (db / 20);

  const VERSIONS = ['A', 'B', 'C'], OWN = ['volume', 'goal', 'effects', 'lanes', 'stems']; // what a version has for itself

  /* The second engine. */
  class Desk {
    constructor(rate) {
      const ctx = this.ctx = new AudioContext({sampleRate: rate, latencyHint: .04}); // nobody plays keys here, so there is time for a larger buffer
      const engine = this.engine = new DAW.Engine(ctx), project = this.project = new DAW.Project(engine), {main, master} = engine;
      this.auto = new DAW.Automation(engine, project);
      this.transport = new DAW.Transport(engine, project);
      this.rest = new DAW.Rest(engine, project, this.transport);
      this.load = new DAW.Load(engine, project, this.transport);
      // the two ways to the master volume: through the chain, and past it
      const after = this.after = ctx.createGain(), before = this.before = ctx.createGain(), hold = this.hold = DAW.stereo(ctx.createDelay(2));
      before.gain.value = 0;
      main.tap.disconnect(master); main.tap.connect(after); after.connect(master);
      hold.connect(before); before.connect(master);
      const muted = engine.onmutes;
      engine.onmutes = () => { muted?.(); this.wire(); };
      Object.defineProperty(main, 'ways', {get: () => [[main.tap, after], [hold, before]]});
      const route = engine.route.bind(engine);
      engine.route = () => { route(); hold.delayTime.value = engine.latency; };
    }
    get chain() { return this.engine.main; }
    /* Before gets every track as it comes in, unless it is muted. */
    wire() {
      for (const c of this.engine.channels) {
        if (!c.raw) { c.raw = this.ctx.createGain(); c.input.connect(c.raw); c.raw.connect(this.hold); }
        c.raw.gain.setTargetAtTime(c.open ? 1 : 0, this.ctx.currentTime, .008);
      }
    }
  }

  /* host: {project, engine, transport, load, prints} of the mix. What the page hears from it: `onbounce(job)` as a bounce goes on and ends,
     `onchange()` when the chain has changed, `onmatch()` when the loudness has been compared, and `onkeep()` when there is something to save. */
  class Mastering {
    constructor(host) {
      Object.assign(this, {host, project: host.project, on: false, desk: null, job: null, match: {key: '', db: 0}, stats: null, cache: null, part: 0, hears: 'after'});
      this.reference = new DAW.Reference(this);
      this.shelf = new Map(); // version -> its undo steps
      this.known = new Map(); // key -> the numbers for the whole song, so that going back to a version shows them at once
      this.loose = new Map(); // id -> a bounce that there was no room to store
      this.onbounce = this.onchange = this.onmatch = this.onkeep = () => {};
    }
    /* What was saved, or null when there is nothing to go on. */
    static MOST = 6; // stems
    static clean(d) {
      const {volume, loop, goal, effects, lanes, stems} = d ?? {}, {Marks} = DAW;
      const record = b => {
        if (!b?.id || !(b.rate > 0) || !(b.length > 0)) return null;
        const few = Array.isArray(b.stems) ? b.stems.filter(s => s?.id).map(s => ({id: String(s.id), name: String(s.name ?? 'Stem'), strips: (s.strips ?? []).map(String), color: DAW.isColor(s.color) ? s.color : null, ...s.of && {of: String(s.of)}, ...Marks.clean(s.marks) && {marks: s.marks}})) : [];
        return {id: String(b.id), rate: +b.rate, length: +b.length, at: +b.at || 0, printed: !!b.printed, ...few.length && {stems: few}, ...Marks.clean(b.marks) && {marks: b.marks}};
      };
      const own = ({volume, goal, effects, lanes, stems}) => {
        const each = Object.entries(stems ?? {}).filter(([, x]) => x && Array.isArray(x.effects)).map(([id, x]) => [id, {volume: clamp(+x.volume || 0, -TRIM, TRIM), mute: !!x.mute, solo: !!x.solo, effects: x.effects, ...x.lanes?.length && {lanes: x.lanes}}]);
        return {volume: Number.isFinite(volume) ? clamp(volume, 0, 4) : 1, goal: ['open', 'loud'].includes(goal) ? goal : 'stream', effects, ...lanes?.length && {lanes}, ...each.length && {stems: Object.fromEntries(each)}};
      };
      const bounce = record(d?.bounce), earlier = record(d?.earlier);
      if (!bounce || !Array.isArray(effects)) return null;
      const version = VERSIONS.includes(d.version) ? d.version : 'A', others = VERSIONS.filter(v => v !== version && Array.isArray(d.others?.[v]?.effects)).map(v => [v, own(d.others[v])]), reference = DAW.Reference.clean(d.reference);
      return structuredClone({bounce, ...earlier && {earlier, back: !!d.back}, loop: {start: +loop?.start || 0, end: +loop?.end || 0, on: !!loop?.on}, ...own({volume, goal, effects, lanes, stems}),
        ...(others.length > 0 || version !== 'A') && {version}, ...others.length && {others: Object.fromEntries(others)}, ...reference && {reference}});
    }

    // ---------- the bounce
    /* The effects on the mix's master that do something. */
    get moving() { return this.host.engine.main.effects.filter(e => e.engaged); }
    /* What can be a stem of its own: every strip with sound that plays straight into the master. */
    get tops() { const {engine} = this.host; return engine.strips.filter(s => !engine.bus(s.to) && (s.type === 'bus' ? s.comers.length : s.clips.length || s.tape.length)); }
    /* Where the parts of a bounce are kept: [{id, key, name}], one for the whole mix or one for each stem. */
    static files(b) { return b.stems ? b.stems.map(s => ({id: s.id, key: `${KEY}${s.of ?? b.id}-${s.id}`, name: s.name, color: s.color})) : [{id: TRACK, key: KEY + b.id, name: 'Full mix'}]; }
    /* The same, with the picture of all stems together. */
    static keys(b) { return b ? [KEY + b.id, ...Mastering.files(b).map(f => f.key)] : []; }
    get keys() { const {bounce, earlier} = this.project.mastering ?? {}; return new Set([...Mastering.keys(bounce), ...Mastering.keys(earlier)]); }
    /* Deletes what belonged to a bounce and to nothing that is still there. */
    forget(b) { const {keys} = this; for (const key of Mastering.keys(b)) if (!keys.has(key)) { this.loose.delete(key); DAW.files.remove(key); } }
    /* The marks of the mix as it is. */
    get marks() { return DAW.Marks.take(this.project, c => this.host.prints.events(c)); }
    /* The bounce made last, whichever of the two is playing. */
    get latest() { const {bounce, earlier, back} = this.project.mastering; return back ? earlier : bounce; }
    /* What has changed in the mix since, see DAW.Marks.compare, or null when the bounce is from before there were marks. */
    news() { return DAW.Marks.compare(this.latest, this.marks, this.project); }
    /* Records the mix. With `printed` the effects of its master are in it. `stems` is a list of {id, name, strips, color} for a file each, where `strips` holds ids out of `tops`.
       Resolves {missing, stored, silent}, or null when it was stopped. */
    bounce(printed, stems = null) { return this.record(printed && !stems, stems); }
    /* Records only what has changed. `rows` are out of `news()`, the ones to bring up to date. With `keep` the bounce there was stays, to compare. */
    update(rows, keep) {
      const old = this.latest;
      if (!old.stems) return this.record(old.printed, null, {old, keep});
      const list = old.stems.flatMap(s => { const row = rows.find(r => r.id === s.id); return row?.how === 'gone' ? [] : [{...s, again: !!row}]; });
      for (const {id, name, strips} of rows.filter(r => r.how === 'new')) {
        const other = list.find(s => s.id === 'other');
        if (list.length < Mastering.MOST) list.push({id, name, strips, color: this.host.engine.strips.find(s => s.id === id)?.color ?? null, again: true});
        else if (other) Object.assign(other, {strips: [...other.strips, ...strips], again: true});
      }
      return this.record(false, list, {old, keep});
    }
    /* `past` is {old, keep} for an update. Its stems stay as they are, except for the ones with `again`. */
    async record(printed, stems, past = null) {
      const {project, host} = this, job = this.job = {part: 0, begun: performance.now(), stop: false, update: !!past}, stopped = () => job.stop, rate = past?.old.rate ?? host.engine.ctx.sampleRate;
      const d = project.toJSON(), {marks} = this, {effects, lanes = []} = d.master, first = !project.mastering, had = [project.mastering?.bounce, project.mastering?.earlier].filter(Boolean);
      const calm = async () => { const live = () => this.on ? this.desk : host; while (live().transport.playing && live().load.recent(4) && !stopped()) await wait(300); }; // if what is playing drops out, that comes first
      delete d.mastering;
      d.master = printed ? {effects, lanes: lanes.filter(l => l.id !== 'volume')} : {effects: []};
      const todo = past && stems ? stems.filter(s => s.again) : stems;
      if (past && stems) { const need = DAW.Marks.needs(marks, todo.flatMap(s => s.strips)); if (need) { d.channels = d.channels.filter(c => need.has(c.id)); d.buses = d.buses.filter(b => need.has(b.id)); } }
      const from = {end: project.end, engine: host.engine, pool: project.pool, toJSON: () => structuredClone(d)}, options = {rate, volume: 1, stopped, busy: calm, progress: x => { job.part = x * .97; this.onbounce(job); }}, id = DAW.uid(), kept = [];
      let done = false;
      try {
        let missing = 0, length, stored = true, silent = [], sum = null;
        const blank = n => new AudioBuffer({numberOfChannels: 2, length: n, sampleRate: rate});
        const put = async (key, name, mix, more) => {
          const buffer = blank(mix.left.length);
          buffer.copyToChannel(mix.left, 0); buffer.copyToChannel(mix.right, 1);
          const extra = {name, peaks: DAW.peaks(buffer), ...more};
          kept.push(key);
          if (await DAW.Reel.store(key, buffer, extra)) return;
          stored = false; this.loose.set(key, Object.assign(buffer, extra));
        };
        if (stems) {
          const more = (parts, n) => { // adds a sound to the sum, which grows if it has to
            if (!sum || sum.length < n) { const was = sum; sum = blank(n); if (was) for (const c of [0, 1]) sum.copyToChannel(was.getChannelData(c), c); }
            return (at, n) => parts.forEach((d, c) => { const all = sum.getChannelData(c); for (let i = 0; i < n; i++) all[at + i] += d[i]; });
          };
          if (todo.length) ({missing} = await DAW.renderBuses(from, todo, async mix => {
            if (stopped()) return;
            const stem = todo.find(s => s.id === mix.id), {left, right} = mix;
            if (!mix.peak) { silent.push(stem.name); return; }
            more([left, right], left.length)(0, left.length);
            await put(`${KEY}${id}-${stem.id}`, stem.name, mix);
          }, options));
          stems = stems.filter(s => past && !s.again || kept.includes(`${KEY}${id}-${s.id}`)).map(({again, ...s}) => again || !past ? {id: s.id, name: s.name, strips: s.strips, color: s.color} : {...s, of: s.of ?? past.old.id});
          for (const s of stems) if (s.of && !stopped()) { // what stays is only added to the picture
            const key = `${KEY}${s.of}-${s.id}`, sound = this.loose.get(key) ?? await DAW.Reel.open(key), SPAN = 65536 * 8;
            if (!sound) throw new Error(`The stem ${s.name} is not stored in this browser any more. Choose Bounce the mix again in the project menu.`);
            for (let i = 0; i < sound.length && !stopped(); i += SPAN) { const n = Math.min(SPAN, sound.length - i), parts = await cut(sound, i, n); more(parts, sound.length)(i, n); await breathe(); }
          }
          let last = 0;
          if (sum) for (const c of [0, 1]) { const all = sum.getChannelData(c); for (let i = all.length - 1; i > last; i--) if (Math.abs(all[i]) > 1e-4) last = i; }
          length = Math.min(sum?.length ?? 0, last + Math.round(.05 * rate));
          if (sum && !stopped()) { this.whole = {id, peaks: DAW.peaks(sum)}; if (!await DAW.files.put(KEY + id, {peaks: this.whole.peaks})) stored = false; kept.push(KEY + id); }
        } else {
          const mix = await DAW.renderMix(from, options);
          missing = mix.missing;
          if (mix.peak) { length = mix.left.length; await put(KEY + id, 'Full mix', mix); }
        }
        if (job.stop) return null;
        if (!length) throw new Error('The mix is silent, so there is nothing to master. Check for muted tracks.');
        if (past?.old.stems) { // a stem left as it was goes by the marks it had
          const rows = DAW.Marks.compare({...past.old, id, stems}, marks, project) ?? [];
          for (const s of stems) if (s.of && (rows.find(r => r.id === s.id)?.how ?? 'same') !== 'same') s.marks ??= past.old.marks; else delete s.marks;
        }
        const {earlier, back, ...rest} = project.mastering ?? {};
        project.mastering = {...first ? {volume: project.volume ?? 1, loop: {...d.loop}, effects: printed ? [] : Mastering.lastly(effects)} : rest, bounce: {id, rate, length, at: Date.now(), printed, stems, marks}, ...past?.keep && {earlier: past.old}};
        const handed = first && lanes.filter(l => !printed || l.id === 'volume');
        if (handed.length) project.mastering.lanes = handed;
        project.mastering = Mastering.clean(project.mastering); // always in the same order, so that a project does not count as edited
        done = true;
        for (const b of had) this.forget(b);
        if (this.on) await this.take();
        this.onkeep();
        return {missing, stored, silent};
      } catch (e) { if (job.stop) return null; throw e; }
      finally { if (!done) for (const key of kept) { this.loose.delete(key); DAW.files.remove(key); } if (this.job === job) this.job = null; this.onbounce(null); }
    }
    /* Has the other one of the two bounces play. The chains stay. Resolves false when it is not in this browser. */
    async swap() {
      const m = this.project.mastering, {bounce, earlier, back} = m;
      Object.assign(m, {bounce: earlier, earlier: bounce, back: !back});
      const sound = await this.sound();
      if (!sound) { Object.assign(m, {bounce, earlier, back}); return false; }
      if (this.on) await this.take(sound);
      this.onkeep();
      return true;
    }
    /* Deletes the one of the two that was made first. */
    async settle() {
      const m = this.project.mastering;
      if (m.back && !await this.swap()) return false;
      const {earlier} = m;
      delete m.earlier; delete m.back;
      if (earlier) this.forget(earlier);
      this.onkeep();
      return true;
    }
    /* The Maximizer goes last, or what comes after it could go over its ceiling. */
    static lastly(effects) { return [...effects.filter(e => e.type !== 'maximizer'), ...effects.filter(e => e.type === 'maximizer')]; }
    stop() { if (!this.job) return; this.job.stop = true; this.job = null; this.onbounce(null); }
    /* The sounds of the bounce, [{id, name, color, sound}], or null when one is not in this browser. */
    async sound() {
      const b = this.project.mastering?.bounce;
      if (!b) return null;
      const all = await Promise.all(Mastering.files(b).map(async f => ({...f, sound: this.loose.get(f.key) ?? await DAW.Reel.open(f.key)})));
      if (all.some(x => !x.sound)) return null;
      if (b.stems && this.whole?.id !== b.id) this.whole = {id: b.id, peaks: (await DAW.files.get(KEY + b.id))?.peaks ?? null};
      return all;
    }
    /* Deletes bounces that belong to no open project. */
    async sweep() { for (const key of await DAW.files.keys() ?? []) if (key.startsWith(KEY) && !this.keys.has(key) && !this.job) await DAW.files.remove(key); }
    /* Frees the storage of the bounce. The chains stay, and the mix can be bounced again. */
    discard() { this.leave(); for (const key of this.keys) { this.loose.delete(key); DAW.files.remove(key); } const m = this.project.mastering; if (m.back) m.bounce = m.earlier; delete m.earlier; delete m.back; this.cache = null; this.onkeep(); }

    // ---------- going there and back
    /* Resolves false when there is no bounce to play. */
    async enter() {
      const {project, host} = this, sound = await this.sound();
      if (!sound) return false;
      const at = host.transport.heard, {rate} = project.mastering.bounce;
      host.transport.pause();
      if (this.desk?.ctx.sampleRate !== rate) { this.desk?.ctx.close(); this.desk = new Desk(rate); this.holds = null; this.listen(); }
      this.on = true;
      host.prints.resting = host.load.resting = true;
      host.engine.ctx.suspend();
      DAW.Reel.empty();
      await this.take(sound);
      this.reference.open();
      this.desk.ctx.resume();
      this.desk.load.resting = false;
      this.desk.transport.seek(Math.min(at, project.mastering.bounce.length / rate));
      return true;
    }
    leave() {
      if (!this.on) return;
      const {host, desk} = this;
      desk.transport.pause();
      this.hear('after');
      this.reference.stop();
      this.on = false;
      this.cache = this.run = null; // a whole song of sound
      desk.load.resting = true;
      desk.ctx.suspend();
      DAW.Reel.empty();
      host.prints.resting = host.load.resting = false;
      host.engine.ctx.resume();
      host.transport.seek(desk.transport.pos);
    }
    listen() {
      const {desk} = this, {project} = desk;
      project.onchange = () => { this.fit(); desk.wire(); desk.transport.refresh(); this.changed(); };
      desk.auto.onlanes = () => this.changed();
    }
    /* Puts the bounce on the desk, and the chains too unless they are there already, with their undo steps. */
    async take(sounds) {
      const {project, desk} = this, m = project.mastering, board = desk.project, playing = desk.transport.playing;
      sounds ??= await this.sound();
      desk.transport.pause();
      const many = !!m.bounce.stems, peaks = p => p.sound.peaks ?? DAW.peaks(p.sound);
      board.pool.items.clear();
      for (const p of sounds) board.pool.items.set(p.id, {id: p.id, name: p.name, buffer: p.sound, peaks: peaks(p)});
      this.peaks = many ? this.whole?.peaks ?? added(sounds.map(peaks)) : peaks(sounds[0]);
      this.share = m.bounce.length / Math.max(...sounds.map(p => p.sound.length)); // the part of the peaks that is the song; stems are kept a little longer
      this.top = Math.max(...this.peaks.map(p => p.hi.reduce((a, v, i) => Math.max(a, v, -p.lo[i]), 0)));
      const holds = project.id + sounds.map(p => p.id);
      if (this.holds !== holds) {
        this.holds = holds;
        board.past = []; board.future = [];
        this.shelf.clear();
        board.clear();
        this.seat(sounds);
      } else { board.bpm = project.bpm; board.meter.load(structuredClone(project.meter.list)); }
      this.fit();
      desk.wire();
      this.match = {key: '', db: 0}; this.stats = this.cache = null;
      this.balance();
      this.changed(true);
      if (playing) desk.transport.play();
    }
    /* Gives the desk its tracks and the settings of the version in use. What was there and has the same id only changes its settings, so that the sound goes on. */
    seat(sounds = Mastering.files(this.project.mastering.bounce)) {
      const {project} = this, m = project.mastering, many = !!m.bounce.stems;
      const channels = sounds.map(p => { const own = many ? m.stems?.[p.id] : null, {volume = 0, mute = false, solo = false, effects = [], lanes} = own ?? {}; return structuredClone({id: p.id, name: p.name, type: 'audio', to: '', color: p.color ?? 0, strip: {volume, mute, solo}, effects, lanes, sources: {audio: {params: {}}}, clips: [{id: p.id, kind: 'audio', name: p.name, fileId: p.id, start: 0, offset: 0, length: 1, whole: true}]}); });
      this.desk.project.fromJSON({version: DAW.Project.VERSION, id: project.id, name: project.name, volume: m.volume, bpm: project.bpm, meter: structuredClone(project.meter.list), loop: m.loop, dyed: 0, buses: [], master: structuredClone({effects: m.effects, lanes: m.lanes}), channels});
      this.setVolume(m.volume, true);
    }
    get version() { return this.project.mastering?.version ?? 'A'; }
    /* Whether a version has settings of its own yet. */
    has(id) { return id === this.version || !!this.project.mastering.others?.[id]; }
    /* Goes on with another version. One that was never used starts as a copy of this one. */
    use(id) {
      const {version, project} = this, {project: board} = this.desk;
      if (id === version) return;
      this.keep();
      const {[id]: next = this.own, ...others} = project.mastering.others ?? {};
      this.shelf.set(version, [board.past, board.future]);
      this.put(next, id, {...others, [version]: this.own});
    }
    get own() { const m = this.project.mastering; return Object.fromEntries(OWN.map(k => [k, m[k]])); }
    put(settings, version, others) {
      const {project, desk} = this, m = {...project.mastering};
      for (const k of OWN) delete m[k];
      project.mastering = Mastering.clean({...m, ...settings, version, others});
      this.seat();
      [desk.project.past, desk.project.future] = this.shelf.get(version) ?? [[], []];
      this.fit(); desk.wire(); desk.transport.refresh();
      this.changed();
    }
    /* Puts the settings of one version in another one's place. */
    copy(from, to) {
      this.keep();
      const {project, version} = this, m = project.mastering, settings = from === version ? this.own : m.others[from];
      this.shelf.delete(to);
      if (to === version) { this.put(settings, to, m.others); return; }
      project.mastering = Mastering.clean({...m, others: {...m.others, [to]: settings}});
      this.onkeep(); this.onmatch();
    }
    /* The tracks of the desk when there are stems, or none. */
    get stems() { return this.project.mastering?.bounce.stems ? this.desk.engine.channels : []; }
    /* Undo may bring back the length of an earlier bounce. */
    fit() { const {length, rate} = this.project.mastering.bounce; for (const c of this.desk.engine.channels) for (const k of c.clips) k.length = Math.min(length, this.desk.project.pool.get(c.id)?.buffer?.length ?? length) / rate; }
    /* `quiet` when nobody turned it. */
    setVolume(v, quiet) {
      const {engine, project} = this.desk, {main} = engine, was = main.strip.volume, now = DAW.levelOf(v);
      project.volume = v;
      main.strip.volume = now;
      main.place();
      if (was !== now && !quiet) DAW.turned(main, [['volume', was]]);
      this.balance();
    }
    /* Call after anything here has changed. `quiet` when it only came back as it was. */
    changed(quiet) {
      if (!quiet) this.keep();
      this.onchange();
      clearTimeout(this.timer);
      const key = this.key(), known = key !== this.stats?.key && this.known.get(key);
      if (known) { this.stats = known.stats; this.match = known.match; this.balance(); }
      this.timer = setTimeout(() => this.measure(), CALM);
      if (known || key !== this.match.key) this.onmatch();
    }
    keep() {
      const {project, desk} = this, d = desk.project.toJSON(), m = project.mastering;
      const stems = m.bounce.stems ? {...m.stems, ...Object.fromEntries(d.channels.map(c => [c.id, {volume: c.strip.volume, mute: c.strip.mute, solo: c.strip.solo, effects: c.effects, lanes: c.lanes}]))} : m.stems; // one that is not in this bounce may come back in another
      project.mastering = Mastering.clean({...m, volume: d.volume, loop: d.loop, effects: d.master.effects, lanes: d.master.lanes, stems});
      this.onkeep();
    }
    /* The loudness to aim for: the id of one of DAW.GOALS. */
    get goal() { return this.project.mastering?.goal ?? 'stream'; }
    set goal(id) { this.project.mastering.goal = id; this.onkeep(); this.onmatch(); }

    // ---------- Before and After
    /* What is heard: 'after', 'before' or 'reference'. */
    hear(what) {
      if (this.hears === what || what === 'reference' && !this.reference.reel) return;
      this.hears = what;
      this.balance();
      this.reference.listen(what === 'reference');
      if (what !== 'after') this.measure();
      this.onmatch();
    }
    get comparing() { return this.hears === 'before'; }
    /* How loud the finished song is to the ears, or what it should be as long as that is not known. */
    get loud() {
      const {stats} = this, {effects} = this.desk.chain, last = effects.at(-1);
      if (!stats || !Number.isFinite(stats.lufs)) return DAW.GOALS.find(([id]) => id === this.goal)[2];
      return stats.lufs + (stats.fixed ? 20 * Math.log10(this.desk.project.volume || 1e-6) : 0) - (last?.same && last.on ? last.params.gain : 0);
    }
    /* Whether the chain has changed since the loudness was compared. */
    get pending() { return this.key() !== this.match.key; }
    /* Whether the numbers for the whole song are still those from before a change. */
    get stale() { return this.stats?.key !== this.key(); }
    /* All that changes the sound of the master, but for its volume and Solo, which is only for listening. With `part`, what the Maximizer at the end does is left out. */
    key(part = false) {
      const {channels, master: {effects, lanes = []}} = this.desk.project.toJSON(), last = part && this.tail, plain = list => list.map(e => ({...e, preset: 0, goal: 0}));
      return JSON.stringify([this.project.mastering.bounce.id, plain(effects).filter(e => e.id !== last?.id), lanes.filter(l => l.id !== 'volume'), channels.map(c => [c.id, c.strip.volume, c.strip.mute, plain(c.effects), c.lanes])]);
    }
    /* The Maximizer at the end of the chain, when it can go over a finished sound: nothing about it is automated. */
    get tail() { const {effects, lanes} = this.desk.chain, e = effects.at(-1); return e?.constructor.type === 'maximizer' && !lanes.some(l => l.id.includes(e.id)) ? e : null; }
    /* How far Before is turned up or down, in decibels. It stays under the limit, where it would distort. */
    get lift() {
      const peak = this.top * (this.desk.project.volume ?? 1), room = Math.max(0, -20 * Math.log10(peak * 1.005 + 1e-9));
      return Math.min(this.match.db, room);
    }
    balance() {
      const {ctx, before, after} = this.desk, t = ctx.currentTime;
      after.gain.setTargetAtTime(this.hears === 'after' ? 1 : 0, t, .006);
      before.gain.setTargetAtTime(this.comparing ? lin(this.lift) : 0, t, .006);
      if (this.reference.reel) this.reference.level(this.loud);
    }
    /* Where to measure: the loudest stretch of each part of the song, or all of a short one. */
    spots() {
      const {rate, length} = this.project.mastering.bounce, all = length / rate;
      if (all <= PARTS * LONG * 1.3) return [[0, all]];
      const n = this.peaks[0].hi.length, per = n / all, high = i => Math.max(...this.peaks.map(p => Math.max(p.hi[i], -p.lo[i]))) ** 2, wide = Math.floor(LONG * per);
      return Array.from({length: PARTS}, (_, k) => {
        const from = Math.floor(n * k / PARTS), to = Math.min(n, Math.floor(n * (k + 1) / PARTS)) - wide;
        let sum = 0, best = from, most = 0;
        for (let i = from; i < from + wide; i++) sum += high(i);
        most = sum;
        for (let i = from + 1; i <= to; i++) { sum += high(i + wide - 1) - high(i - 1); if (sum > most) { most = sum; best = i; } }
        return [best / per, best / per + LONG];
      });
    }
    /* What there is to render: all of it, or without the Maximizer at the end. Solo does not count, and neither does the master volume. */
    data(part) {
      const d = this.desk.project.toJSON(), last = part && this.tail;
      d.volume = 1;
      d.master.lanes = d.master.lanes?.filter(l => l.id !== 'volume') ?? [];
      if (last) d.master.effects = d.master.effects.filter(e => e.id !== last.id);
      for (const c of d.channels) c.strip.solo = false;
      return {end: this.desk.project.end, engine: this.desk.engine, pool: this.desk.project.pool, toJSON: () => structuredClone(d)};
    }
    /* The master volume as a number, or as a function of seconds when it is automated. */
    get level() { const lane = this.desk.chain.lanes.find(l => l.id === 'volume'); return lane ? t => DAW.gainOf(DAW.Lanes.at(DAW.VOLUME, lane.points, t)) : this.desk.project.volume ?? 1; }
    /* The song as it comes to the Maximizer: {mix, before: the loudness of the bounce, lufs, peak}. Whoever asks while it is being made waits for the same one. `rush` when somebody does: then it does not wait for playback on a small computer. */
    async source({stopped = () => false, rush = false} = {}) {
      const key = this.key(true), {desk, project} = this;
      if (this.cache?.key === key) return this.cache;
      if (this.making?.key !== key) {
        const me = this.making = {key, rush, part: 0}, over = () => this.making !== me || !this.on, rate = project.mastering.bounce.rate;
        this.cache = null;
        const busy = async () => { while (desk.transport.playing && this.hears === 'after' && !me.rush && (navigator.hardwareConcurrency || 2) < 4 && !over()) await wait(250); }; // a small computer plays first
        me.promise = (async () => {
          try {
            await busy();
            const mix = await DAW.renderMix(this.data(true), {rate, volume: 1, stopped: over, busy, progress: x => { me.part = x; this.onmatch(); }});
            const a = new DAW.Survey(rate), n = mix.left.length;
            for (let i = 0; i < n; i += 65536) { a.add(mix.left.subarray(i, i + 65536), mix.right.subarray(i, i + 65536)); await breathe(); if (over()) return null; }
            const {lufs, peak} = a.end();
            return this.cache = {key, mix, before: await this.plain(over), lufs, peak};
          } catch (e) { if (over()) return null; throw e; }
          finally { if (this.making === me) this.making = null; }
        })();
      }
      const me = this.making;
      me.rush ||= rush;
      const got = await me.promise;
      return stopped() ? null : got;
    }
    /* The loudness of the bounce itself, without what is muted. */
    async plain(stopped) {
      const {bounce: b} = this.project.mastering, on = this.desk.engine.channels.filter(c => !c.strip.mute), key = b.id + on.map(c => c.id);
      if (this.had?.key === key) return this.had.lufs;
      const a = new DAW.Survey(b.rate, false), SPAN = 65536 * 4;
      for (let i = 0; i < b.length; i += SPAN) {
        const n = Math.min(SPAN, b.length - i), all = [new Float32Array(n), new Float32Array(n)];
        for (const c of on) (await cut(this.desk.project.pool.get(c.id).buffer, i, n)).forEach((d, k) => { const to = all[k]; for (let j = 0; j < d.length; j++) to[j] += d[j]; });
        a.add(...all);
        await breathe();
        if (stopped()) return 0;
      }
      this.had = {key, lufs: a.end().lufs};
      return this.had.lufs;
    }
    /* Sends a song through the Maximizer, with settings of `other` in place of its own, and the volume. */
    finish(mix, each, options = {}, other = {}) { const e = this.tail; return DAW.limit(mix, {...e?.params, on: !!e?.on, volume: this.level, ...other}, each, options); }
    /* Works out the numbers for the whole song, and how loud it is with the chain and without. */
    async measure() {
      if (!this.on) return;
      const key = this.key();
      if (key === this.stats?.key || key === this.run?.key) return;
      const run = this.run = {key}, {desk, project} = this, stopped = () => this.run !== run || !this.on, rate = project.mastering.bounce.rate;
      const matched = db => { this.match = {key, db: Number.isFinite(db) ? db : 0}; this.balance(); this.onmatch(); };
      try {
        if (![desk.chain, ...desk.engine.channels].some(c => c.effects.some(e => e.engaged) || c !== desk.chain && c.strip.volume)) matched(0);
        else if (this.cache?.key !== this.key(true) && project.mastering.bounce.length / rate > 60) matched(await this.glimpse(stopped)); // so that Before and After agree long before the whole song is done
        const from = await this.source({stopped});
        if (!from || stopped()) return;
        const a = new DAW.Survey(rate), b = this.level.call ? new DAW.Survey(rate, false) : null, taken = [];
        const volume = this.level.call ? this.level : 1;
        if (!await this.finish(from.mix, (l, r, at, off) => { a.add(l, r); taken.push(...off); }, {stopped}, {volume})) return;
        if (b && !await this.finish(from.mix, (l, r) => b.add(l, r), {stopped}, {volume: 1})) return;
        const all = a.end();
        this.stats = {key, ...all, taken, most: -20 * Math.log10(1 - Math.min(.9999, taken.reduce((m, v) => Math.max(m, v), 0))), fixed: !this.level.call, limited: !!this.tail?.on};
        matched((b ? b.end().lufs : all.lufs) - from.before);
        this.known.set(key, {stats: this.stats, match: this.match});
        if (this.known.size > 6) this.known.delete(this.known.keys().next().value);
      } catch (e) { if (!stopped()) { console.error(e); matched(this.match.db); } }
      finally { if (this.run === run) { this.run = null; this.onmatch(); } }
    }
    /* The loudest parts of the song, one after the other, as they come in and with the chains: {before, after, spots}. */
    async parts(stopped, progress = () => {}) {
      const {desk, project} = this, rate = project.mastering.bounce.rate, from = this.data(false), all = {before: [], after: []}, on = desk.engine.channels.filter(c => !c.strip.mute), spots = this.spots();
      const busy = async () => { while (desk.transport.playing && this.hears === 'after' && (navigator.hardwareConcurrency || 2) < 4 && !stopped()) await wait(250); };
      for (const [i, [a, b]] of spots.entries()) {
        await busy();
        const start = Math.max(0, Math.floor((a - AHEAD) * rate / 128)) * 128 / rate, skip = Math.round((a - start) * rate);
        const {left, right} = await DAW.renderMix(from, {from: start, to: b, rate, volume: 1, stopped, busy, progress: x => progress((i + x) / spots.length)}), n = left.length - skip, sum = [new Float32Array(n), new Float32Array(n)];
        all.after.push([left.subarray(skip), right.subarray(skip)]);
        for (const c of on) (await cut(desk.project.pool.get(c.id).buffer, Math.round(a * rate), n)).forEach((d, k) => { for (let j = 0; j < d.length; j++) sum[k][j] += d[j]; });
        all.before.push(sum);
      }
      const [before, after] = [all.before, all.after].map(list => ({left: joined(list.map(x => x[0])), right: joined(list.map(x => x[1])), rate}));
      return {before, after, spots};
    }
    /* A first idea of how much louder the chains make the song, from a few parts of it. */
    async glimpse(stopped) { const {before, after} = await this.parts(stopped), [a, b] = await Promise.all([before, after].map(x => DAW.loudness(x))); return b - a; }
    /* How far the Maximizer `effect` has to turn the song up to be as loud as `lufs`: {gain, lufs, most, short}. `short` says that it would take more than a limiter should do. */
    async reach(effect, lufs, {stopped, progress}) {
      const tick = setInterval(() => progress((this.making?.part ?? 0) * .7), 200);
      let from;
      try { from = await this.source({stopped, rush: true}); } finally { clearInterval(tick); }
      if (!from) return null;
      const {mix} = from, {rate} = mix, n = mix.left.length, p = effect.params, roof = Math.min(24, p.ceiling + HARDEST - 20 * Math.log10(from.peak + 1e-9)), volume = this.level.call ? this.level : 1;
      const loud = async (sound, gain, more = {}) => { const a = new DAW.Survey(rate, false); let most = 0; const on = gain !== null; if (!await DAW.limit(sound, {...p, gain: gain ?? 0, on, volume: 1, ...more}, (l, r, at, off) => { a.add(l, r); for (const v of off) if (v > most) most = v; }, {stopped})) return null; return {lufs: a.end().lufs, most: -20 * Math.log10(1 - Math.min(.9999, most))}; };
      // for a long song, a part of it says how much the limiter eats
      const PART = 5 * rate, short = n > 100 * rate, some = d => { const out = new Float32Array(PART * 8); for (let k = 0; k < 8; k++) { const at = Math.floor((n - PART) * (k + .5) / 8); out.set(d.subarray(at, at + PART), k * PART); } return out; }, part = short ? {left: some(mix.left), right: some(mix.right), rate} : mix;
      const plain = await loud(mix, null, {volume}), base = short ? await loud(part, null) : plain;
      if (!plain || !base) return null;
      progress(.75);
      const fit = g => Math.min(roof, clamp(g, -12, 24)), less = plain.lufs - base.lufs;
      let g = fit(lufs - plain.lufs), got = null;
      for (let i = 0; i < (short ? 5 : 0); i++) {
        const now = await loud(part, g);
        if (!now) return null;
        progress(.75 + i * .02);
        const off = lufs - now.lufs - less, next = fit(g + off * (off > 0 ? 1.25 : 1));
        if (Math.abs(next - g) < .05) break;
        g = next;
      }
      for (let i = 0; i < 6; i++) {
        g = Math.round(g * 10) / 10;
        got = await loud(mix, g, {volume});
        if (!got) return null;
        progress(.85 + i * .03);
        const off = lufs - got.lufs, next = Math.round(fit(g + off * (off > 0 ? 1.2 : 1)) * 10) / 10;
        if (Math.abs(off) < .06 || next === g) break;
        g = next;
      }
      return {gain: g, ...got, short: got.lufs < lufs - .3};
    }
  }
  const breathe = () => new Promise(r => { const m = new MessageChannel(); m.port1.onmessage = () => { m.port1.close(); r(); }; m.port2.postMessage(0); });
  /* Peaks of several sounds as if of their sum, for a picture. */
  const added = list => { const long = list.reduce((a, p) => p[0].hi.length > a[0].hi.length ? p : a); return long.map((_, c) => { const half = k => long[c][k].map((_, i) => list.reduce((s, p) => s + ((p[c] ?? p[0])[k][i] ?? 0), 0) * .8); return {hi: half('hi'), lo: half('lo')}; }); };
  /* `n` samples of a sound from sample `a` on, as [left, right]. */
  const cut = async (sound, a, n) => {
    const {SIZE} = DAW.Reel, reel = sound instanceof DAW.Reel, first = reel ? Math.floor(a / SIZE) : 0, b = reel ? await sound.read(first, Math.min(sound.count, Math.ceil((a + n) / SIZE))) : sound;
    return [0, 1].map(c => b.getChannelData(c).slice(a - first * SIZE, a - first * SIZE + n));
  };
  const joined = list => { const out = new Float32Array(list.reduce((n, d) => n + d.length, 0)); let p = 0; for (const d of list) { out.set(d, p); p += d.length; } return out; };
  DAW.Mastering = Mastering;
}
