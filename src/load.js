'use strict';
/* Load: how hard the project is on this computer. What each effect and instrument costs is measured here, by rendering a little sound
   through it, and remembered. Dropouts are found by the audio clock falling behind the computer's.
   Costs are parts of one processor core: at 1 there is no time left, since the browser plays everything on a single one. */
{
  const COSTS = 'daw-costs', MOST = 300; // how many costs are remembered
  const GUESS = {eq: .01, compressor: .02, saturation: .04, reverb: .055, delay: .03, phaser: .03, flanger: .02, chorus: .03, ring: .02, rotary: .03, space: .07, room: .08, phase: .02, graphic: .004, gain: .001, width: .02, maximizer: .03, distortion: .03, gate: .015, debleed: .04, envelope: .03, multiband: .04}; // until it is measured
  const STRIP = .003, PLAYED = .004, VOICE = .02;
  const wait = ms => new Promise(r => setTimeout(r, ms));

  class Load {
    constructor(engine, project, transport) {
      Object.assign(this, {engine, project, transport, ctx: engine.ctx});
      try { this.costs = new Map(JSON.parse(localStorage.getItem(COSTS))); } catch { this.costs = new Map(); }
      this.ask = new Map();  // what is still to be measured: kind -> how to make it
      this.crowds = new WeakMap(); // see `crowd`
      this.dropouts = [];    // when they happened, in seconds
      this.lost = 0;         // seconds of silence they made
      setInterval(() => this.watch(), 50);
      setInterval(() => this.measure(), 1500);
    }

    // ---------- dropouts
    /* The audio clock moves in steps, but how far it is behind only grows when sound was not ready in time. */
    watch() {
      const {ctx, transport} = this, now = performance.now() / 1000;
      if (ctx.state !== 'running' || !transport.playing || document.hidden || (this.seen && now - this.seen > .5)) { this.seen = transport.playing ? now : 0; this.behind = null; this.least = Infinity; this.round = now; return; }
      this.seen = now;
      this.least = Math.min(this.least, now - ctx.currentTime);
      if (now - this.round < 1) return;
      const more = this.behind === null ? 0 : this.least - this.behind;
      if (more > .012) { this.lost += more; this.dropouts.push(now); this.ondropout?.(); }
      this.behind = this.least; this.least = Infinity; this.round = now;
    }
    /* How many seconds with dropouts there were lately. */
    recent(seconds) { const from = performance.now() / 1000 - seconds; return this.dropouts.filter(t => t > from).length; }
    forget() { this.dropouts = []; this.lost = 0; this.transport.gaps = 0; }

    // ---------- costs
    /* Effects and instruments of one kind cost the same. Choices matter, and so does how long a reverb is, but not where most knobs are. */
    kind(x, json) {
      const {type, schema = []} = x.constructor, picks = schema.filter(p => p.options && !(p.hidden && 'heft' in x)).map(p => x.params?.[p.id]);
      return [type, ...picks, json.bands ? json.bands.filter(b => b.on).map(b => b.side ?? '').join() : x.heft ?? '', Math.round(Math.log2(x.tail + .1) * 2)].join('/');
    }
    known(kind, guess, make) {
      const had = this.costs.get(kind);
      if (had !== undefined) return had;
      this.ask.set(kind, make);
      return guess;
    }
    effect(e) {
      if (!e.active) return 0;
      const json = e.toJSON(), {type} = json;
      return this.known(this.kind(e, json), GUESS[type] ?? .03, ctx => { const x = new DAW.effects[type](ctx); x.fromJSON(json); x.trial?.(); return x; });
    }
    /* What a channel's instruments cost where the most notes sound together. */
    source(c) {
      if (c.type === 'audio' || c.frozen || !c.source) return .001;
      const many = this.crowd(c);
      if (!many) return 0;
      const json = structuredClone(c.source.toJSON()), {type} = c;
      const kind = [type, json.preset, json.params ? Object.values(json.params).map(v => typeof v === 'number' ? Math.round(v * 10) / 10 : v).join() : JSON.stringify(json).length].join('/');
      return many * this.known(kind, VOICE, ctx => {
        const s = new DAW.types[type](ctx), notes = json.pads ? json.pads.slice(0, 4).map(p => p.note) : [48, 55, 60, 64];
        s.fromJSON(json);
        notes.forEach(n => s.noteOn(n, 100, .01));
        return {output: s.output, each: notes.length};
      });
    }
    /* The most notes that sound at once on a channel, over two seconds. */
    crowd(c) {
      const {revision} = this.project;
      const had = this.crowds.get(c);
      if (had?.revision === revision) return had.many;
      const sums = new Map();
      for (const k of c.clips) if (!k.mute) for (const n of k.notes ?? []) {
        const a = k.start + n.t - k.offset, b = a + Math.min(n.d + .3, 8);
        for (let i = Math.floor(a / 2); i * 2 < b; i++) sums.set(i, (sums.get(i) ?? 0) + Math.min(b, i * 2 + 2) - Math.max(a, i * 2));
      }
      let many = 0;
      for (const s of sums.values()) many = Math.max(many, s / 2);
      many = Math.min(many, 24);
      this.crowds.set(c, {revision, many});
      return many;
    }
    /* What a strip costs when it plays itself, not a recording. */
    own(s) { return STRIP + (s.source ? this.source(s) : 0) + [...s.effects, ...s.frozen ? [] : (s.kit ?? []).flatMap(d => d.effects)].reduce((sum, e) => sum + this.effect(e), 0); }
    /* What everything costs now: [{strip, cost, own, state}], the dearest first. `state` is 'live', 'print' or 'rest'. */
    list() {
      const {engine} = this, wanted = engine.wanted;
      return [...engine.strips, engine.main].map(strip => {
        const own = this.own(strip), state = !wanted.has(strip) || (strip.clips && !strip.clips.length) ? 'rest' : strip.print ? 'print' : 'live';
        return {strip, own, state, cost: {live: own, print: PLAYED, rest: 0}[state]};
      }).sort((a, b) => b.cost - a.cost || b.own - a.own);
    }
    get total() { return this.list().reduce((sum, x) => sum + x.cost, 0); }

    /* Measures one kind at a time, while nothing plays. */
    async measure() {
      if (this.busy || this.resting || this.transport.playing || document.hidden || !this.ask.size) return;
      this.busy = true;
      try {
        const [kind, make] = this.ask.entries().next().value, rate = this.ctx.sampleRate, SEC = 2;
        const run = async make => {
          const ctx = new OfflineAudioContext(2, rate * SEC, rate), src = ctx.createBufferSource(), x = (kind.startsWith('maximizer') && await DAW.limiter.load(ctx), kind.startsWith('debleed') && await DAW.ducker.load(ctx), kind.startsWith('strings/') && await DAW.strings.load(ctx), kind.startsWith('sampler/') && await DAW.sampler.load(DAW.sampler.all.filter(x => x.state === 'loading').map(x => x.id)), make?.(ctx));
          src.buffer = this.noise ??= DAW.testNoise(rate); src.loop = true; src.start();
          if (x?.input) { src.connect(x.input); x.output.connect(ctx.destination); } else { src.connect(ctx.destination); x?.output.connect(ctx.destination); }
          if (x) await wait(200); // reverbs are built a moment after they are set up
          const t = performance.now();
          await ctx.startRendering();
          return [(performance.now() - t) / 1000 / SEC, x?.each ?? 1];
        };
        let least = Infinity, plain = Infinity, each = 1;
        for (let i = 0; i < 2; i++) { plain = Math.min(plain, (await run())[0]); const [t, n] = await run(make); least = Math.min(least, t); each = n; }
        if (this.transport.playing) return; // that would have made it slower
        this.costs.set(kind, +(Math.max(.0005, least - plain) / each).toFixed(5));
        this.ask.delete(kind);
        while (this.costs.size > MOST) this.costs.delete(this.costs.keys().next().value);
        try { localStorage.setItem(COSTS, JSON.stringify([...this.costs])); } catch { /* storage blocked */ }
      } finally { this.busy = false; }
    }
  }
  DAW.testNoise = rate => { const b = new AudioBuffer({numberOfChannels: 2, length: rate, sampleRate: rate}); for (const c of [0, 1]) { const d = b.getChannelData(c); for (let i = 0; i < rate; i++) d[i] = Math.random() * .4 - .2; } return b; };
  DAW.Load = Load;
}
