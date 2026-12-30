'use strict';
/* Envelope Filter: a filter that opens and closes with the playing. Its editor is in envelope-view.js.

   Where the filter stands is a number from 0, at rest, to 1, all the way. Four ways to get it:
   - follow: the louder the sound, the further, between the levels Start and Full
   - hits: every new hit opens it once, even while the last note still rings
   - trigger: it opens for whatever is louder than Start
   - pedal: a knob, which automation can play like the pedal of a wah

   How it is made of the browser's own parts:
   - The level of what it reacts to goes through a table (`table`), which turns it into a level from which the detector always gives the same range, whatever Start, Full
     and Bend are. So Attack and Release take equally long at any setting, and a new table never clicks: the detector stands between it and the filter.
   - For hits and trigger a switch in front of the detector lets that level through or not: 1 for as long as Hold after the last sample that was loud enough, as in the Noise Gate.
     For hits, "loud enough" means twice as loud as the sound has been on the whole just before: the level is first evened out by a slow detector (`slow`).
   - The detector's gain, turned back into decibels by another table (`decode`), is the place, and moves the filters by as many cents as there are between Rest and Peak.
   Drive bends the wave at four times the sample rate, which takes 192 samples. Everything else waits for it, so the filter moves that much before a hit arrives. */
{
  const {clamp} = DAW, LOW = 20, HIGH = 20000, LAG = 192, FLAT = 20 * Math.log10(Math.SQRT1_2), BASE = -60, DEEP = 40; // samples; the detector's threshold, and how far it turns down for the whole way, in decibels
  const lin = db => 10 ** (db / 20), db = x => 20 * Math.log10(x), TOP = BASE + DEEP / .95, SIZE = 16384, REACH = 8;
  const step = Float32Array.from({length: 8193}, (_, i) => Math.abs(i / 4096 - 1) >= .5 ? 1 : 0), some = Float32Array.from({length: 8193}, (_, i) => i / 4096 - 1 >= .4 ? 1 : 0);
  /* From the detector's gain to the place. The very ends are cut off, so that rest is rest. */
  const decode = Float32Array.from({length: SIZE + 1}, (_, i) => { const g = i / SIZE * 2 - 1; return g <= 0 ? 1 : clamp((db(g) / -DEEP - .012) / .97, 0, 1); });
  /* The bend of Drive: straight for quiet sounds, soft at the top, a little fuller on one side. */
  const bent = x => { const y = x < 0 ? x / .9 : x; return y / (1 + Math.abs(y) ** 2.5) ** .4 * (x < 0 ? .9 : 1); }, bend = Float32Array.from({length: SIZE + 1}, (_, i) => bent((i / SIZE * 2 - 1) * REACH));
  /* Keeps a sound of ordinary loudness about as loud as it was. */
  const eased = drive => { const g = lin(drive); let a = 0, b = 0; for (let i = 0; i < 32; i++) { const x = .12 * Math.sin((i + .5) / 16 * Math.PI); a += x * x; b += bent(g * x) ** 2; } return Math.sqrt(a / b); };

  /* The two lowest resonances of a mouth saying each, in hertz. The third follows from the second. */
  const VOWELS = [['ee', 280, 2250], ['eh', 530, 1840], ['ah', 740, 1150], ['aw', 570, 850], ['oo', 300, 750], ['er', 470, 1300]];
  const third = f2 => 2440 + .47 * (f2 - 1090);
  /* Each type is one filter or some side by side: {type, rest, open, q, gain, times}, with `q` for each stage and `gain` for its level. `q` is as the browser wants it: decibels
     for low-pass and high-pass. */
  const TYPES = {
    low: (p, n) => [{type: 'lowpass', rest: p.rest, open: p.open, q: n === 2 ? [-5.33 + p.res * .5, 2.32 + p.res * .5] : [FLAT + p.res], gain: lin(-.5 * p.res)}],
    high: (p, n) => [{type: 'highpass', rest: p.rest, open: p.open, q: n === 2 ? [-5.33 + p.res * .5, 2.32 + p.res * .5] : [FLAT + p.res], gain: lin(-.5 * p.res)}],
    band: (p, n) => [{type: 'bandpass', rest: p.rest, open: p.open, q: Array(n).fill(n === 2 ? .5 * lin(p.res * .75) : .7 * lin(p.res)), gain: lin(2 + p.res * .42)}],
    notch: (p, n) => [{type: 'notch', rest: p.rest, open: p.open, q: Array(n).fill(.5 * lin(p.res * .5)), times: [1, 2.6], gain: 1}],
    peak: (p, n) => [{type: 'peaking', rest: p.rest, open: p.open, q: Array(n).fill(n === 2 ? 2.2 : 1.1), boost: p.res / n, gain: lin(-.52 * p.res)}],
    talk: (p, n) => [[p.f1a, p.f1b, 1], [p.f2a, p.f2b, .8], [third(p.f2a), third(p.f2b), .35]].map(([rest, open, level]) => ({type: 'bandpass', rest, open, q: Array(n).fill(n === 2 ? 2 * lin(p.res * .5) : 3 * lin(p.res * .6)), gain: level * lin(6 + p.res * .3)}))
  };

  class Envelope extends DAW.ParamEffect {
    static type = 'envelope';
    static label = 'Envelope Filter';
    static short = 'Env Filter';
    static reacts = ['Other track', 'None'];
    static pace = ['rate', 'note', 'sync']; // what decides how fast Wobble goes, see Chain.setLanes
    static VOWELS = VOWELS;
    static PEDAL = 'Wah pedal'; // the presets for playing it by hand
    static OTHER = 'With another track'; // the presets that need one
    static schema = [
      {id: 'mode', label: 'Moves with', def: 'follow', options: [['follow', 'Follow'], ['hits', 'Hits'], ['trigger', 'Trigger'], ['pedal', 'Pedal']], hidden: true},
      {id: 'type', label: 'Filter', def: 'low', options: [['low', 'Low-pass'], ['band', 'Band-pass'], ['high', 'High-pass'], ['notch', 'Notch'], ['peak', 'Peak'], ['talk', 'Talk']], hidden: true},
      {id: 'slope', label: 'Slope', def: 24, options: [[12, '12'], [24, '24']], hidden: true},
      {id: 'start', label: 'Start', def: -40, min: -70, max: -3, unit: 'dB'},
      {id: 'full', label: 'Full', def: -12, min: -60, max: 6, unit: 'dB'},
      {id: 'dyn', label: 'Dynamics', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'pedal', label: 'Pedal', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'attack', label: 'Attack', def: .01, min: .002, max: .5, curve: 'log', unit: 's'},
      {id: 'hold', label: 'Hold', def: .03, min: .005, max: 1, curve: 'log', unit: 's'},
      {id: 'release', label: 'Release', def: .25, min: .02, max: 1, curve: 'log', unit: 's'},
      {id: 'bend', label: 'Bend', def: 0, min: -1, max: 1, unit: '%', bipolar: true, hidden: true},
      {id: 'rest', label: 'Rest', def: 200, min: 30, max: 16000, curve: 'log', unit: 'Hz'},
      {id: 'open', label: 'Peak', def: 3000, min: 30, max: 16000, curve: 'log', unit: 'Hz'},
      {id: 'res', label: 'Resonance', short: 'Reso', def: 9, min: 0, max: 30, unit: 'dB'},
      {id: 'drive', label: 'Drive', def: 0, min: 0, max: 36, unit: 'dB'},
      {id: 'wobble', label: 'Wobble', def: 0, min: 0, max: 1, unit: '%'}, // a slow wave on top of it, half of it to either side
      {id: 'rate', label: 'Speed', def: 2, min: .05, max: 20, curve: 'log', unit: 'Hz', digits: 2, when: p => p.sync === 'free'},
      {id: 'note', label: 'One wobble', short: 'Speed', def: 7, min: 0, max: DAW.SWEEP_NOTES.length - 1, step: 1, names: DAW.SWEEP_NOTES.map(n => n[0]), when: p => p.sync === 'tempo'},
      {id: 'spread', label: 'Spread', def: 0, min: 0, max: 2, unit: 'oct', digits: 2}, // octaves between the two sides
      {id: 'lowCut', label: 'Low cut', def: LOW, min: LOW, max: 1000, curve: 'log', unit: 'Hz'},
      {id: 'low', label: 'Reacts from', short: 'From', def: LOW, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'}, // the frequencies it reacts to; 20 and 20000 leave an end open
      {id: 'high', label: 'Reacts up to', short: 'Up to', def: HIGH, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'},
      {id: 'mix', label: 'Mix', def: 1, min: 0, max: 1, unit: '%'},
      {id: 'output', label: 'Output', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true},
      {id: 'sync', label: 'Wobble speed', def: 'free', options: [['free', 'Free'], ['tempo', 'Tempo']], hidden: true},
      {id: 'shape', label: 'Wobble shape', def: 'sine', options: [['sine', 'Sine'], ['triangle', 'Triangle']], hidden: true},
      {id: 'place', label: 'Drive goes', def: 'before', options: [['before', 'Before the filter'], ['after', 'After the filter']], hidden: true},
      {id: 'link', label: 'Left and right', def: 'both', options: [['both', 'L and R together'], ['apart', 'L and R apart']], hidden: true},
      ...[['f1a', 'Rest, lower tone', 740, 220, 900], ['f2a', 'Rest, upper tone', 1150, 600, 2600], ['f1b', 'Peak, lower tone', 280, 220, 900], ['f2b', 'Peak, upper tone', 2250, 600, 2600]].map(([id, label, def, min, max]) => ({id, label, def, min, max, curve: 'log', unit: 'Hz', hidden: true}))
    ];
    static presets = [];
    constructor(ctx) {
      super(ctx);
      const gain = v => this.gain(v), wide = n => DAW.stereo(n), cut = type => [.5412, 1.3066].map(q => { const f = wide(ctx.createBiquadFilter()); f.type = type; f.Q.value = db(q); return f; });
      this.clock = {beat: .5, t0: 0, pos: 0};
      this.sweep = new DAW.Sweep(ctx, this.hz, this.output);
      wide(this.body);
      this.input.disconnect(this.dry); this.wait(this.input).connect(this.dry); // what goes past it comes as late
      // out = the sound - what is above Low cut * mix + the same, filtered, * mix
      this.above = wide(ctx.createBiquadFilter()); this.above.type = 'highpass'; this.above.Q.value = FLAT;
      this.less = gain(-1); this.plain = wide(gain(1)); this.trim = gain(1); this.fx = gain(1);
      this.body.connect(this.above).connect(this.less).connect(this.plain);
      this.body.connect(this.plain); this.wait(this.plain).connect(this.trim).connect(this.wet);
      this.fx.connect(this.trim);
      // what it reacts to
      this.lows = cut('highpass'); this.highs = cut('lowpass'); this.hear = wide(gain(1));
      this.lows[0].connect(this.lows[1]).connect(this.highs[0]).connect(this.highs[1]).connect(this.hear);
      this.body.connect(this.lows[0]); this.other = false;
      // where the filter is, for each side
      this.foot = ctx.createConstantSource(); this.foot.offset.value = this.foot.offset.aimed = 0; this.foot.start();
      this.where = [gain(1), gain(1)]; for (const w of this.where) { this.foot.connect(w); w.connect(this.sweep.idle); }
      this.lane = null; this.olds = new Set(); this.part = null; this.wave = null;
      this.probe = gain(0); this.probeWire = new DAW.Wire(ctx, this.probe); this.listening = false;
      this.look = this.glass({fftSize: 8192, smoothingTimeConstant: .75}, () => [this.trim], true); this.ear = this.glass({fftSize: 8192, smoothingTimeConstant: .8}, () => [this.hear]);
      this.level = this.glass({fftSize: 2048}, () => [this.hear], true); this.places = this.where.map(w => this.glass({fftSize: 32}, () => [w], true));
      this.usePreset(this.constructor.presets[0]);
    }
    gain(v) { const g = this.ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; }
    wait(from, as = DAW.stereo) { const d = as(this.ctx.createDelay(.05)); d.delayTime.value = this.latency; return from.connect(d); }
    static ends(p) { return p.low <= p.high ? [p.low, p.high] : [p.high, p.low]; }
    /* How far a level in decibels opens it, from 0 to 1. */
    static reach(p, L) {
      const x = clamp((L - p.start) / Math.max(3, p.full - p.start), 0, 1) ** (4 ** -p.bend);
      return p.mode === 'follow' ? x : 1 - p.dyn * (1 - x);
    }
    static filters(p) { return TYPES[p.type](p, p.slope / 12); }

    get latency() { return LAG / this.ctx.sampleRate; }
    get tail() { return .3 + 2 / this.params.lowCut; }
    get warmth() { return .06; }
    get active() { return this.on && (this.params.mix > 0 || Math.abs(this.params.output) > .01) || !!this.listening; }
    get levels() { return this.listening ? [0, 0] : super.levels; }
    get using() { return !!this.listening || super.using; }
    get widens() { return this.engaged && this.sides === 2; }
    get sides() { return this.params.link === 'apart' || this.either(this.params.spread > 0, 'spread') ? 2 : 1; }
    get foreign() { return !!this.keyNode; }
    uses(id) {
      const {mode, type, dyn, sync} = this.params, own = mode !== 'pedal', switched = own && mode !== 'follow';
      return {start: own, full: mode === 'follow' || switched && this.either(dyn > 0, 'dyn'), dyn: switched, pedal: !own, attack: own, hold: switched, release: own, low: own, high: own, rest: type !== 'talk', open: type !== 'talk', rate: sync === 'free', note: sync === 'tempo'}[id] ?? true;
    }
    keyed() { if (this.lane) this.apply(); }

    // ---------- the wave of Wobble, as in the phaser
    get hz() { return this.speed(this.params); }
    speed(p) { return p.sync === 'tempo' ? 1 / (DAW.SWEEP_NOTES[Math.round(p.note)][1] * (this.clock?.beat ?? .5)) : p.rate; }
    travel(walk) { let sum = 0; walk((p, dt) => { sum += this.speed(p) * dt; }); return sum; }
    woke() {
      const t0 = DAW.now(this.ctx), pos = this.turns && DAW.engines.get(this.ctx)?.songTime(t0);
      if (pos > 0) this.sweep.restart({t0, pos}, this.turns(pos)); else this.sweep.restart(this.clock, this.turns?.(this.clock.pos));
    }
    follow(clock) {
      const moved = !this.placed || clock.t0 !== this.clock.t0 || clock.pos !== this.clock.pos;
      this.clock = clock;
      this.sweep.setSpeed(this.hz);
      if (moved) this.sweep.align(clock, this.turns?.(clock.pos));
      this.placed = true;
    }
    get phase() { return this.sweep.phase(this.ctx.currentTime - (this.ctx.outputLatency || 0)); }

    // ---------- how far it is open
    /* What works out the place, for both sides together or for each. The one before plays on until this one has found its level. */
    build(plan) {
      const {ctx, params: p} = this, gain = v => this.gain(v), shaper = curve => { const s = ctx.createWaveShaper(); s.curve = curve; return s; };
      const t = DAW.now(ctx), old = this.lane, apart = p.link === 'apart', switched = p.mode !== 'follow', now = this.lane = {plan, parts: [], start: DAW.stereo(gain(1)), rule: ''};
      const ears = ctx.createChannelSplitter(2);
      now.start.connect(ears);
      if (p.mode !== 'pedal') for (let i = 0; i < (apart ? 2 : 1); i++) {
        const x = {scale: gain(1), map: ctx.createWaveShaper(), gate: gain(switched ? 0 : 1), fade: gain(1), next: null};
        x.scale.connect(x.map).connect(x.gate);
        x.det = new DAW.Follower(ctx, false, [x.scale, x.gate]);
        const feed = to => { if (apart) ears.connect(to, i); else now.start.connect(to); };
        feed(x.det.input);
        if (switched) {
          x.loud = gain(0); x.over = shaper(step); x.count = gain(1); x.open = shaper(some); x.held = gain(1); x.ones = null;
          x.count.channelCount = 1; x.count.channelCountMode = 'explicit';
          if (p.mode === 'hits') {
            x.slow = new DAW.Follower(ctx); feed(x.slow.input);
            x.even = gain(0); x.slow.output.connect(x.even.gain); x.det.level.connect(x.even).connect(x.loud);
          } else x.det.level.connect(x.loud);
          x.loud.connect(x.over).connect(x.count); x.held.connect(x.open).connect(x.gate.gain);
        }
        x.det.output.connect(shaper(decode)).connect(x.fade);
        for (const k of apart ? [i] : [0, 1]) x.fade.connect(this.where[k]);
        now.parts.push(x);
      }
      if (now.parts.length) this.hear.connect(now.start);
      this.turn(true);
      if (!old || t - this.born < .05) { // nothing has come through yet, but the detector takes a few milliseconds to begin
        for (const {fade: {gain: g}} of now.parts) { g.setValueAtTime(0, t); g.setValueAtTime(0, t + .01); g.linearRampToValueAtTime(1, t + .012); }
        if (old) this.drop(old);
        return;
      }
      const at = t + (now.parts.length ? .1 : 0);
      for (const [l, from, to] of [[now, 0, 1], [old, 1, 0]]) for (const {fade: {gain: g}} of l.parts) { g.cancelScheduledValues(t); g.setValueAtTime(from, t); g.setValueAtTime(from, at); g.linearRampToValueAtTime(to, at + .04); }
      this.olds.add(old);
      DAW.after(ctx, .25, () => { if (this.olds.has(old)) this.drop(old); });
    }
    drop(l) { this.olds.delete(l); if (l.parts.length) this.hear.disconnect(l.start); for (const x of l.parts) { if (x.next) DAW.forget(x.next); x.fade.disconnect(); x.det.dispose(); x.slow?.dispose(); } l.parts = []; }
    /* How long the switch stays on. The filter before goes on until the new one has heard as much, and only then comes the next. */
    hold(x, first = false) {
      if (x.next) return;
      const {ctx} = this, seconds = x.built = this.params.hold, n = Math.max(1, Math.round(seconds * ctx.sampleRate)), node = ctx.createConvolver(), buffer = ctx.createBuffer(1, n, ctx.sampleRate), old = x.ones;
      buffer.getChannelData(0).fill(1);
      node.normalize = false; node.buffer = buffer; node.channelCount = 1; node.channelCountMode = 'explicit';
      x.count.connect(node).connect(x.held); x.ones = node;
      if (first || !old) return;
      x.next = DAW.after(ctx, seconds + .01, () => { x.next = null; x.count.disconnect(old); old.disconnect(); if (x.built !== this.params.hold) this.hold(x); });
    }
    /* The times to ask of the detector, measured: it takes about this much longer or shorter than it is told. */
    static times({attack, release}) { return {attack: clamp(attack * .6, .001, 1), release: Math.min(release, 1)}; }
    turn(first = false) {
      const {ctx, params: p, lane} = this, C = this.constructor, to = (param, v) => { if (first) param.value = param.aimed = v; else if (param.aimed !== v) DAW.aim(ctx, param, v); };
      const top = Math.max(p.full, p.start + 3), rule = [p.start, top, p.bend, p.mode === 'follow' ? -1 : p.dyn].join(), fresh = rule !== lane.rule;
      lane.rule = rule;
      if (!lane.parts.length) return;
      const table = fresh && Float32Array.from({length: SIZE + 1}, (_, i) => { const x = i / SIZE * 2 - 1; return x <= 0 ? (p.mode === 'follow' ? 0 : lin(BASE + (TOP - BASE) * (1 - p.dyn))) : lin(BASE + (TOP - BASE) * C.reach(p, top + db(x))) * (p.mode === 'follow' ? Math.min(1, x / lin(p.start - top)) : 1); });
      for (const x of lane.parts) {
        if (fresh) DAW.at(ctx, () => { x.map.curve = table; x.scale.gain.value = lin(-top); });
        x.det.set({threshold: BASE, ratio: 20, knee: 0, ...C.times(p)});
        if (!x.loud) continue;
        to(x.loud.gain, .5 / lin(p.start) / (x.slow ? 2 : 1));
        x.slow?.set({threshold: p.start, ratio: 20, knee: 0, attack: .03, release: .12});
        if (first) this.hold(x, true); else if (x.built !== p.hold) DAW.at(ctx, () => { if (x.built !== this.params.hold && x.count) this.hold(x); });
      }
    }

    // ---------- the filter
    make(plan) {
      const {ctx, params: p, sides} = this, gain = v => this.gain(v), both = n => sides === 1 ? DAW.stereo(n) : n, input = DAW.stereo(gain(1)), output = DAW.stereo(gain(1)), fade = gain(1), units = [], split = sides === 2 && ctx.createChannelSplitter(2), join = sides === 2 && ctx.createChannelMerger(2);
      if (split) input.connect(split);
      for (let s = 0; s < sides; s++) {
        const from = gain(1), into = gain(1), u = {into, voices: [], clean: gain(1), hot: gain(0), cool: gain(0)}, late = this.wait(u.clean, both), shaper = ctx.createWaveShaper(), mid = gain(1), last = gain(1);
        if (split) split.connect(from, s); else input.connect(from);
        shaper.curve = bend; shaper.oversample = '4x';
        // Drive, before or after: the straight way beside the bent one, which is as late
        const [a, b] = p.place === 'before' ? [from, into] : [mid, last];
        a.connect(u.clean); late.connect(b); a.connect(u.hot).connect(both(shaper)).connect(u.cool).connect(b);
        if (p.place === 'before') mid.connect(last); else from.connect(into);
        for (const f of this.constructor.filters(p)) {
          const v = {far: gain(0), level: gain(0), stages: f.q.map(() => { const n = both(ctx.createBiquadFilter()); n.type = f.type; return n; })};
          this.where[s].connect(v.far);
          let at = into; for (const n of v.stages) { v.far.connect(n.detune); at = at.connect(n); }
          at.connect(v.level).connect(mid);
          u.voices.push(v);
        }
        if (join) last.connect(join, 0, s); else last.connect(output);
        units.push(u);
      }
      join?.connect?.(output);
      output.connect(fade).connect(this.fx);
      return {plan, input, fade, units, sides};
    }
    scrap(part) { this.above.disconnect(part.input); part.fade.disconnect(); part.units.forEach((u, s) => { for (const v of u.voices) this.where[s].disconnect(v.far); }); }
    shapeFilter() {
      const {ctx, params: p} = this, plan = [p.type, p.slope, p.place, this.sides].join(), old = this.part, first = plan !== old?.plan;
      if (first) {
        const t = DAW.now(ctx);
        this.part = this.make(plan);
        this.above.connect(this.part.input);
        if (old) {
          const g = this.part.fade.gain, o = old.fade.gain;
          g.value = 0; g.setTargetAtTime(1, t + .006, .012); o.cancelScheduledValues(t); o.setTargetAtTime(0, t + .006, .012);
          DAW.after(ctx, .15, () => this.scrap(old));
        }
      }
      const to = (param, v) => { if (first) param.value = param.aimed = v; else if (param.aimed !== v) this.aim(param, v); }, most = ctx.sampleRate * .49;
      const hot = clamp(p.drive / 2, 0, 1), list = this.constructor.filters(p);
      this.part.units.forEach((u, s) => {
        const side = this.part.sides === 2 ? 2 ** ((s - .5) * p.spread) : 1;
        to(u.clean.gain, 1 - hot); to(u.hot.gain, lin(p.drive) / REACH); to(u.cool.gain, hot * eased(p.drive));
        u.voices.forEach((v, i) => {
          const f = list[i];
          to(v.far.gain, 1200 * Math.log2(f.open / f.rest)); to(v.level.gain, f.gain);
          v.stages.forEach((n, k) => { to(n.frequency, Math.min(most, f.rest * side * (f.times?.[k] ?? 1))); to(n.Q, f.q[k]); if (f.boost !== undefined) to(n.gain, f.boost); });
        });
      });
    }
    apply() {
      if (!this.probeWire) return; // still being made
      const p = this.params, {ctx} = this, top = ctx.sampleRate * .49, [low, high] = this.constructor.ends(p), other = this.foreign;
      if (other !== this.other) { // it reacts to another track, or to itself
        this.other = other;
        if (other) { this.body.disconnect(this.lows[0]); this.keyIn.connect(this.lows[0]); } else { this.keyIn.disconnect(this.lows[0]); this.body.connect(this.lows[0]); }
      }
      for (const f of this.lows) this.aim(f.frequency, low <= LOW ? 0 : low); // at the very ends a filter of the browser lets everything through as it is
      for (const f of this.highs) this.aim(f.frequency, high >= HIGH ? ctx.sampleRate / 2 : Math.min(high, top));
      const plan = [p.mode, p.link].join();
      if (this.lane?.plan !== plan) this.build(plan); else this.turn();
      this.aim(this.foot.offset, p.mode === 'pedal' ? p.pedal : 0);
      // Wobble
      const straight = p.shape === 'triangle', waves = this.either(p.wobble > 0, 'wobble');
      this.sweep.setSpeed(this.hz);
      if (waves && !this.wave) { this.wave = {tap: this.sweep.tap(), depth: this.gain(0)}; this.wave.tap.output.connect(this.wave.depth); for (const w of this.where) this.wave.depth.connect(w); }
      if (straight !== !!this.sweep.straight) { this.sweep.straight = straight; for (const tap of this.sweep.taps) tap.set(); }
      if (this.wave) this.aim(this.wave.depth.gain, p.wobble / 2);
      this.shapeFilter();
      this.aim(this.above.frequency, p.lowCut <= LOW ? 0 : p.lowCut);
      this.aim(this.less.gain, -p.mix); this.aim(this.fx.gain, p.mix); this.aim(this.trim.gain, lin(p.output));
      super.settle();
    }
    /* Several settings as one. */
    change(changes) {
      const was = {...this.params};
      Object.assign(this.params, changes); this.preset = '';
      this.apply(); this.turned(was);
    }
    /* Plays only what it reacts to. */
    listen(on) {
      const was = !!this.sensed;
      this.listening = on;
      clearTimeout(this.quiet);
      if (on && !was) { this.probeWire.set(this.hear); this.probe.connect(this.output); this.sensed = true; }
      else if (!on && was) this.quiet = setTimeout(() => { this.probeWire.set(null); this.probe.disconnect(); this.sensed = false; }, 300);
      this.probe.gain.setTargetAtTime(on ? 1 : 0, this.ctx.currentTime, .01);
      this.settle(); this.blend();
    }

    // ---------- what it does right now, for the picture
    /* Where the filter is on a side: 0 at rest, 1 all the way. Wobble can take it a little past either. */
    place(side = 0) {
      if (!this.plugged) return this.params.mode === 'pedal' ? this.params.pedal : 0;
      const a = this.now_ ??= new Float32Array(32);
      this.places[side].node.getFloatTimeDomainData(a);
      return a[31];
    }
    /* How loud it lets a frequency through with the filter at `place`, in decibels, without Drive. */
    response(f, place, side = 0) {
      const sr = this.ctx.sampleRate, off = this.sides === 2 ? 2 ** ((side - .5) * this.params.spread) : 1;
      let re = 0, im = 0;
      for (const v of this.now(place)) {
        let a = v.gain, b = 0;
        v.q.forEach((q, k) => { const [x, y] = answer(v.type, Math.min(sr * .4999, v.at * off * (v.times?.[k] ?? 1)), v.boost ?? 0, q, sr, f); [a, b] = [a * x - b * y, a * y + b * x]; });
        re += a; im += b;
      }
      const {lowCut, mix, output} = this.params, x = f / lowCut, d = (1 - x * x) ** 2 + 2 * x * x, hr = lowCut <= LOW ? 1 : -x * x * (1 - x * x) / d, hi = lowCut <= LOW ? 0 : x * x * Math.SQRT2 * x / d; // what is above Low cut
      re = (re - 1) * mix; im *= mix;
      return 10 * Math.log10((1 + re * hr - im * hi) ** 2 + (re * hi + im * hr) ** 2 + 1e-9) + output;
    }
    now(place) { return this.constructor.filters(this.params).map(v => ({...v, at: v.rest * (v.open / v.rest) ** place})); }
    dispose() { super.dispose(); clearTimeout(this.quiet); for (const l of [this.lane, ...this.olds]) this.drop(l); this.scrap(this.part); this.foot.stop(); this.foot.disconnect(); this.wave?.tap.drop(); this.sweep.dispose(); this.probeWire.set(null); }
  }
  /* What one filter of the browser does to a frequency, as [real, imaginary]. */
  const answer = (type, f0, gain, q, sr, f) => {
    const w0 = 2 * Math.PI * f0 / sr, c = Math.cos(w0), k = Math.sin(w0) / 2 / (type === 'lowpass' || type === 'highpass' ? lin(q) : q), A = 10 ** (gain / 40), low = type === 'lowpass', high = type === 'highpass', h = high ? 1 + c : 1 - c;
    const [b0, b1, b2] = low || high ? [h / 2, high ? -h : h, h / 2] : type === 'bandpass' ? [k, 0, -k] : type === 'notch' ? [1, -2 * c, 1] : [1 + k * A, -2 * c, 1 - k * A], e = type === 'peaking' ? k / A : k;
    const w = 2 * Math.PI * f / sr, z = Math.cos(w), y = -Math.sin(w), zz = Math.cos(2 * w), yy = -Math.sin(2 * w), nr = b0 + b1 * z + b2 * zz, ni = b1 * y + b2 * yy, dr = 1 + e - 2 * c * z + (1 - e) * zz, di = -2 * c * y + (1 - e) * yy, d = dr * dr + di * di;
    return [(nr * dr + ni * di) / d, (ni * dr - nr * di) / d];
  };
  const group = (name, list) => list.map(p => [...p, name]);
  Envelope.presets = [
    ['Funky auto-wah', {type: 'band', slope: 12, rest: 320, open: 2200, res: 14, start: -36, full: -10, attack: .012, release: .22}],
    ...group('Auto-wah', [
      ['Clavinet quack', {type: 'band', slope: 24, rest: 420, open: 3200, res: 17, start: -34, full: -12, attack: .004, release: .14}],
      ['Rubber envelope', {slope: 12, rest: 180, open: 2600, res: 18, start: -38, full: -10, attack: .02, release: .4, bend: -.2, output: 2}],
      ['Slow and round', {type: 'band', slope: 12, rest: 300, open: 1500, res: 10, start: -42, full: -14, attack: .09, release: .7, mix: .85, output: 1.5}],
      ['Backwards wah', {type: 'band', slope: 12, rest: 2400, open: 380, res: 14, start: -36, full: -12, attack: .015, release: .3, output: 4}],
      ['Gritty wah', {type: 'band', slope: 12, rest: 380, open: 2400, res: 13, drive: 16, place: 'before', start: -38, full: -12, attack: .01, release: .25}]
    ]),
    ...group(Envelope.PEDAL, [
      ['Classic wah pedal', {mode: 'pedal', type: 'band', slope: 12, rest: 380, open: 2200, res: 16, pedal: .4, output: 3}],
      ['Wide lead wah', {mode: 'pedal', type: 'peak', slope: 12, rest: 300, open: 3400, res: 16, pedal: .5, drive: 8}],
      ['Bass wah pedal', {mode: 'pedal', type: 'band', slope: 12, rest: 200, open: 1400, res: 12, pedal: .4, lowCut: 140, output: 3.5}],
      ['Parked wah', {mode: 'pedal', type: 'band', slope: 12, rest: 380, open: 2200, res: 17, pedal: .55, drive: 10, output: 3}],
      ['Foot on the beat', {mode: 'pedal', type: 'band', slope: 12, rest: 380, open: 2200, res: 15, pedal: .5, wobble: .9, sync: 'tempo', note: 7, output: 1.5}]
    ]),
    ...group('Bass', [
      ['Funk bass', {rest: 120, open: 1600, res: 15, start: -34, full: -10, attack: .008, release: .2, lowCut: 90, output: 1.5}],
      ['Bubbles', {mode: 'hits', slope: 12, rest: 160, open: 1200, res: 20, start: -34, full: -10, dyn: .4, attack: .006, hold: .01, release: .12, lowCut: 80, output: 3}],
      ['Growl', {rest: 140, open: 900, res: 12, drive: 20, place: 'after', start: -36, full: -12, attack: .03, release: .3, lowCut: 90, output: 4}]
    ]),
    ...group('Keys and synths', [
      ['Synth pluck', {mode: 'hits', rest: 160, open: 5000, res: 10, start: -36, full: -10, dyn: .3, attack: .003, hold: .01, release: .3, output: 1}],
      ['Swell open', {mode: 'trigger', rest: 220, open: 6000, res: 6, start: -44, attack: .5, hold: .1, release: .6, output: 1}],
      ['Wide shimmer', {type: 'peak', slope: 12, rest: 700, open: 5000, res: 12, start: -44, full: -16, attack: .05, release: .5, spread: 1, wobble: .2, rate: .6}],
      ['Moving notch', {type: 'notch', slope: 24, rest: 300, open: 3500, res: 0, start: -44, full: -12, attack: .04, release: .6, spread: .5, wobble: .25, rate: .4, output: 3.5}]
    ]),
    ...group('Drums', [
      ['Snap', {rest: 900, open: 12000, res: 6, start: -30, full: -8, attack: .002, release: .08, mix: .8, output: 2}],
      ['Squelch loop', {mode: 'hits', rest: 200, open: 3800, res: 20, start: -26, full: -8, dyn: .5, attack: .003, hold: .02, release: .16, lowCut: 100}],
      ['Thin between hits', {type: 'high', slope: 12, rest: 700, open: 40, res: 3, start: -30, full: -12, attack: .003, release: .18, output: 1}]
    ]),
    ...group('Talk', [
      ['Say wow', {type: 'talk', res: 8, f1a: 300, f2a: 870, f1b: 730, f2b: 1090, start: -36, full: -12, attack: .04, release: .3, output: 2}],
      ['Say yeah', {type: 'talk', res: 9, f1a: 270, f2a: 2290, f1b: 660, f2b: 1720, start: -36, full: -12, attack: .06, release: .25, output: 1}],
      ['Talking pedal', {mode: 'pedal', type: 'talk', res: 9, f1a: 740, f2a: 1150, f1b: 280, f2b: 2250, drive: 12, pedal: .3, output: 2}]
    ]),
    ...group(Envelope.OTHER, [
      ['Opened by the drums', {mode: 'hits', rest: 250, open: 4000, res: 10, start: -30, full: -10, attack: .004, hold: .03, release: .25, output: 2}],
      ['Dipped by the kick', {slope: 12, rest: 14000, open: 300, res: 4, start: -30, full: -12, attack: .004, release: .25, high: 200, output: 1}]
    ])
  ];
  DAW.registerEffect(Envelope);
}
