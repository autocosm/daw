'use strict';
/* The reference: a finished song by somebody else, to hold the master against. It plays as loud as the master, since the louder of two always
   seems the better one, and past the whole chain. Its own time has nothing to do with that of the song: it starts at a mark, and every switch to it starts there again.

   What belongs to a project is project.mastering.reference: {id, name, rate, length, lufs, peak, side, bands, mark}, with the length and the mark in seconds. The sound is stored as
   16-bit pieces (see reel.js) and stays out of saved project files. The last few are kept for other songs, with a list of them. */
{
  const {clamp} = DAW, KEY = 'reference-', LIST = 'references', KEEP = 5, SPAN = 10; // songs, and the seconds of the loudest part
  const FADE = .012, db = x => 20 * Math.log10(Math.max(x, 1e-9));
  const breathe = () => new Promise(r => setTimeout(r));
  const clean = r => r?.id && r.length > 0 && Number.isFinite(r.lufs) ? {id: String(r.id), name: String(r.name ?? 'Reference').slice(0, 120), rate: +r.rate || 48000, length: +r.length, lufs: +r.lufs, peak: +r.peak || 1, side: Number.isFinite(r.side) ? +r.side : null, bands: Array.isArray(r.bands) ? r.bands.map(Number) : null, mark: clamp(+r.mark || 0, 0, r.length)} : null;

  DAW.Reference = class {
    static clean = clean;
    constructor(mastering) {
      Object.assign(this, {mastering, reel: null, run: null, on: false, busy: ''});
      this.onchange = () => {};
    }
    get now() { return this.mastering.project.mastering?.reference ?? null; }
    set now(r) { const m = this.mastering.project.mastering; if (r) m.reference = clean(r); else delete m.reference; this.mastering.onkeep(); this.onchange(); }
    /* The songs used last, the newest first. */
    async list() { return ((await DAW.files.get(LIST)) ?? []).map(clean).filter(Boolean); }
    /* Reads the stored sound of the reference that belongs to the project. Resolves false when there is one, but not in this browser. */
    async open() {
      const {now} = this;
      this.stop();
      this.reel = null;
      if (now) { const reel = await DAW.Reel.open(KEY + now.id); if (this.now === now || this.now?.id === now.id) this.reel = reel; }
      this.onchange();
      return !now || !!this.reel;
    }
    async use(r) { this.now = r; return this.open(); }
    /* Measures and stores a file, and makes it the reference. */
    async add(file) {
      const step = text => { this.busy = text; this.onchange(); };
      try {
        step('Reading the file');
        let sound;
        try { sound = await this.mastering.desk.ctx.decodeAudioData(await file.arrayBuffer()); }
        catch { throw new Error(`${file.name} could not be read. Use a WAV, MP3, FLAC or M4A file.`); }
        const rate = sound.sampleRate, n = sound.length, left = sound.getChannelData(0), right = sound.getChannelData(Math.min(1, sound.numberOfChannels - 1)), a = new DAW.Survey(rate);
        for (let i = 0, k = 0; i < n; i += 65536, k++) { a.add(left.subarray(i, i + 65536), right.subarray(i, i + 65536)); if (k % 8 === 7) { step(`Measuring, ${Math.round(i / n * 100)}%`); await breathe(); } }
        const {lufs, peak, short} = a.end();
        if (!Number.isFinite(lufs) || lufs < -60) throw new Error(`${file.name} is silent.`);
        step('Storing it');
        // it starts where it is loudest for a while
        const wide = Math.min(short.length, SPAN * 10), power = short.map(v => 10 ** (v / 10));
        let sum = 0, most = -1, at = 0;
        power.forEach((v, i) => { sum += v - (i >= wide ? power[i - wide] : 0); if (i >= wide - 1 && sum > most * 1.0001) { most = sum; at = (i - wide + 1) / 10; } });
        const from = Math.floor(at * rate), {side = null, bands = null} = await DAW.mixWriter.measure({left: left.subarray(from, from + SPAN * rate), right: right.subarray(from, from + SPAN * rate), rate}) ?? {};
        const id = DAW.uid(), name = file.name.replace(/\.[^.]+$/, ''), reel = await DAW.Reel.store(KEY + id, sound, {small: true, name, peaks: DAW.peaks(sound)});
        if (!reel) throw new Error('There is no room in this browser’s storage for the reference.');
        const r = clean({id, name, rate, length: n / rate, lufs, peak, side, bands, mark: Math.max(0, at - 1.5)}), list = [r, ...await this.list()];
        for (const x of list.slice(KEEP)) if (x.id !== this.now?.id) await DAW.files.remove(KEY + x.id);
        await DAW.files.put(LIST, list.slice(0, KEEP));
        return await this.use(r);
      } finally { step(''); }
    }
    remove() { this.stop(); this.now = null; this.reel = null; this.onchange(); }
    setMark(t) { const {now} = this; if (!now) return; now.mark = clamp(t, 0, Math.max(0, now.length - 1)); this.mastering.onkeep(); if (this.run) this.start(); this.onchange(); }

    // ---------- playing
    /* How far it is turned, in decibels, to be as loud as `lufs`. It stays under the limit, where it would distort. */
    lift(lufs) { const {now} = this; return now ? Math.min(lufs - now.lufs, Math.max(0, -db(now.peak))) : 0; }
    /* Whether it is what is heard. It plays while the song does. */
    listen(on) {
      if (this.on === on) return;
      this.on = on;
      clearInterval(this.timer);
      if (on) this.timer = setInterval(() => this.tick(), 40);
      this.tick();
    }
    get out() {
      const {ctx, engine} = this.mastering.desk;
      if (this.gain?.context !== ctx) { this.gain = ctx.createGain(); this.gain.gain.value = 0; this.gain.connect(ctx.destination); }
      return this.gain;
    }
    level(lufs) { const {gain} = this.out, v = 10 ** (this.lift(lufs) / 20); if (gain.aimed === v) return; gain.aimed = v; gain.setTargetAtTime(v, this.mastering.desk.ctx.currentTime, .02); }
    tick() {
      const {transport} = this.mastering.desk ?? {}, want = this.on && !!this.reel && !!transport?.playing;
      if (want && !this.run) this.start(); else if (!want && this.run) this.stop(); else if (want) { this.level(this.mastering.loud); this.feed(); }
    }
    start() {
      this.stop();
      const {ctx} = this.mastering.desk, {reel, now} = this;
      if (!reel) return;
      const fade = ctx.createGain(), t = ctx.currentTime;
      fade.gain.setValueAtTime(0, t); fade.gain.setTargetAtTime(1, t + .03, FADE);
      fade.connect(this.out);
      this.run = {fade, at: Math.floor(now.mark * reel.rate), zero: null, next: Math.floor(now.mark * reel.rate), srcs: new Set()}; // samples; `zero`: when sample `at` is heard
      this.feed();
    }
    /* Hands over the pieces that begin within the next second. At the end it goes on from the mark. */
    feed() {
      const {run, reel, now} = this, {ctx} = this.mastering.desk, {SIZE} = DAW.Reel;
      while (run) {
        const i = Math.floor(run.next / SIZE), piece = reel.at(i);
        if (!piece) { reel.load(i); return; }
        run.zero ??= ctx.currentTime + .03;
        let when = run.zero + (run.next - run.at) / reel.rate;
        if (when < ctx.currentTime) { run.at = run.next; run.zero = when = ctx.currentTime + .02; } // it had to wait for the storage
        if (when > ctx.currentTime + 1) return;
        const src = ctx.createBufferSource(), into = run.next - i * SIZE;
        src.buffer = piece; src.connect(run.fade); src.start(when, into / reel.rate);
        src.onended = () => { src.disconnect(); run.srcs.delete(src); };
        run.srcs.add(src);
        run.next = (i + 1) * SIZE;
        if (run.next >= reel.length) { const end = run.zero + (reel.length - run.at) / reel.rate; run.at = run.next = Math.floor(now.mark * reel.rate); run.zero = end; }
        reel.load(Math.floor(run.next / SIZE));
      }
    }
    stop() {
      const {run} = this;
      this.run = null;
      if (!run) return;
      const {ctx} = this.mastering.desk, t = ctx.currentTime;
      run.fade.gain.cancelScheduledValues(t); run.fade.gain.setTargetAtTime(0, t, FADE);
      for (const s of run.srcs) s.stop(t + FADE * 8);
      setTimeout(() => run.fade.disconnect(), FADE * 8000 + 100);
    }
    /* Where it is, in seconds, while it plays. */
    get heard() { const {run, reel} = this; return run?.zero ? clamp(run.at / reel.rate + this.mastering.desk.ctx.currentTime - (this.mastering.desk.ctx.outputLatency || 0) - run.zero, 0, reel.duration) : null; }
  };
}
