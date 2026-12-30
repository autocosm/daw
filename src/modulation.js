'use strict';
/* Phaser, flanger and chorus: effects moved by a slow wave. Their editors are in modulation-view.js.

   The wave's place is worked out from the song's (see Engine.setClock), never from when Play was pressed, so a bar sounds
   the same every time, an export matches what was heard, and the files for each bus still add up to the mix.

   A feedback loop made of audio nodes can be no shorter than 128 samples, which is too slow for a phaser or a short
   flanger. Both are therefore built from the sum that the loop comes to; `sections` and Flanger.build say how. */
{
  const {clamp} = DAW, TURN = 2 * Math.PI;
  const NOTES = [['8/1', 32], ['4/1', 16], ['2/1', 8], ['1/1', 4], ['1/2 dot', 3], ['1/2', 2], ['1/4 dot', 1.5], ['1/4', 1], ['1/8 dot', .75], ['1/4 trip', 2 / 3], ['1/8', .5], ['1/8 trip', 1 / 3], ['1/16', .25]]; // name, quarter notes
  const TRIANGLE = Float32Array.from({length: 4097}, (_, i) => Math.asin(clamp(i / 2048 - 1, -1, 1)) * 2 / Math.PI); // makes a triangle wave of a sine

  /* Chromium runs a loop one block of 128 samples late, on top of the delay in it. Other browsers may not, so this is measured. */
  let lag = 128;
  (async () => {
    const ctx = new OfflineAudioContext(1, 1024, 48000), hit = ctx.createBufferSource(), from = ctx.createGain(), round = ctx.createDelay(.1), again = ctx.createGain();
    hit.buffer = ctx.createBuffer(1, 1, 48000); hit.buffer.getChannelData(0)[0] = 1;
    round.delayTime.value = 256 / 48000; again.gain.value = .5;
    hit.connect(from).connect(round).connect(again).connect(from);
    from.connect(ctx.destination); hit.start();
    const back = (await ctx.startRendering()).getChannelData(0).findIndex((x, i) => i > 1 && x > .2);
    if (back > 0) lag = back - 256;
  })().catch(() => {});

  /* The slow wave. A sine and a cosine run side by side, and mixing them gives the wave at any phase without a jump. */
  class Sweep {
    /* `out` is a node that plays on in silence, such as an effect's output. Joined to it, unheard, the waves keep running in a pause.
       The browser skips silent filters and delays, and what only leads to them stands still. */
    constructor(ctx, hz, out) {
      this.ctx = ctx;
      this.idle = ctx.createGain(); this.idle.gain.value = 0;
      this.idle.connect(out);
      this.shift = 0;
      this.taps = new Set();
      this.start(hz);
    }
    start(hz) {
      const {ctx} = this, t = ctx.currentTime + (ctx.state === 'running' ? .01 : 0);
      this.waves = [ctx.createOscillator(), ctx.createOscillator()];
      this.waves[1].setPeriodicWave(ctx.createPeriodicWave(new Float32Array([0, 1]), new Float32Array(2), {disableNormalization: true}));
      for (const w of this.waves) { w.frequency.value = hz; w.connect(this.idle); w.start(t); }
      this.mark = {t, phase: 0, hz}; // where the waves were at a time, in turns, and their speed since
    }
    /* An oscillator stands still while nothing it leads to is heard, so it no longer knows its place. New ones take over. */
    restart(clock, turns) {
      this.dispose();
      this.start(this.mark.hz);
      for (const tap of this.taps) tap.join();
      this.align(clock, turns);
    }
    at(t) { const {t: from, phase, hz} = this.mark; return phase + hz * Math.max(0, t - from); }
    /* The phase in the song, 0 to 1. */
    phase(t) { const x = this.at(t) + this.shift; return x - Math.floor(x); }
    setSpeed(hz) {
      if (hz === this.mark.hz) return;
      const {ctx} = this, t = Math.max(DAW.now(ctx), this.mark.t) + (ctx.ahead === undefined && ctx.state === 'running' ? .02 : 0);
      this.mark = {t, phase: this.at(t), hz};
      for (const w of this.waves) w.frequency.setValueAtTime(hz, t);
    }
    /* Moves the wave to where it belongs when the song is at `pos` at audio time `t0`. `turns` is how often it has gone round until then,
       if its speed changes in the song. */
    align({t0, pos}, turns = this.mark.hz * pos) { this.shift = turns - this.at(Math.max(t0, this.mark.t)) - this.mark.hz * Math.min(0, t0 - this.mark.t); for (const tap of this.taps) tap.set(); }
    /* The wave, `offset` turns ahead, from -1 to 1: connect `output` to what it should move. */
    tap(offset = 0) {
      const {ctx} = this, gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
      const mix = [gain(0), gain(0)], shaper = ctx.createWaveShaper(), sine = gain(1), triangle = gain(0), sum = gain(1), output = gain(1);
      shaper.curve = TRIANGLE;
      const join = () => mix.forEach((g, i) => this.waves[i].connect(g));
      join();
      for (const g of mix) g.connect(sum);
      sum.connect(sine).connect(output);
      sum.connect(shaper).connect(triangle).connect(output);
      let first = true;
      const put = (param, v) => { if (first) param.value = param.aimed = v; else DAW.aim(ctx, param, v, .008); };
      const tap = {output, offset, join, set: () => {
        const a = (this.shift + tap.offset) % 1 * TURN;
        put(mix[0].gain, Math.cos(a)); put(mix[1].gain, Math.sin(a));
        put(sine.gain, this.straight ? 0 : 1); put(triangle.gain, this.straight ? 1 : 0);
        first = false;
      }, drop: () => { this.taps.delete(tap); mix.forEach((g, i) => this.waves[i].disconnect(g)); }};
      tap.set();
      this.taps.add(tap);
      return tap;
    }
    value(phase) { const s = Math.sin(phase * TURN); return this.straight ? Math.asin(s) * 2 / Math.PI : s; }
    dispose() { for (const w of this.waves) { w.stop(); w.disconnect(); } }
  }

  const SPEED = (def, max) => [
    {id: 'sync', label: 'Speed', def: 'free', options: [['free', 'Free'], ['tempo', 'Tempo']]},
    {id: 'shape', label: 'Shape', def: 'sine', options: [['sine', 'Sine'], ['triangle', 'Triangle']]},
    {id: 'rate', label: 'Speed', def, min: .02, max, curve: 'log', unit: 'Hz', digits: 2, when: p => p.sync === 'free'},
    {id: 'note', label: 'One sweep', def: 3, min: 0, max: NOTES.length - 1, step: 1, names: NOTES.map(n => n[0]), when: p => p.sync === 'tempo'}
  ];
  const LOW_CUT = {id: 'lowCut', label: 'Low cut', def: 20, min: 20, max: 1000, curve: 'log', unit: 'Hz'};
  const MIX = {id: 'mix', label: 'Mix', def: .5, min: 0, max: 1, unit: '%'};

  /* What the three have in common: the wave, its speed, and leaving everything below Low cut untouched. An effect works
     between `high` and `wet`, in a part made by `build`. Settings that change how it is wired swap that part for a new one. */
  class Modulation extends DAW.ParamEffect {
    static pace = ['rate', 'note', 'sync']; // what decides how fast the wave goes, see Chain.setLanes
    /* How often it has gone round, when that is automated. */
    travel(walk) { let sum = 0; walk((p, dt) => { sum += this.speed(p) * dt; }); return sum; }
    constructor(ctx) {
      super(ctx);
      this.clock = {beat: .5, t0: 0, pos: 0};
      this.sweep = new Sweep(ctx, this.hz, this.output);
      this.high = ctx.createBiquadFilter(); this.high.type = 'highpass'; this.high.Q.value = 20 * Math.log10(Math.SQRT1_2);
      this.high.channelCount = 2; this.high.channelCountMode = 'explicit'; // a mono sound fills both sides
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit';
      const less = this.gain(-1);
      this.body.connect(this.high).connect(less).connect(this.wet);
      this.body.connect(this.wet); // with `less`, the part below the cut
      this.look = this.glass({fftSize: 4096, smoothingTimeConstant: .75}, () => [this.output]);
      this.apply();
    }
    gain(v) { const g = this.ctx.createGain(); g.gain.value = v; return g; }
    delay(most) { return DAW.stereo(this.ctx.createDelay(most)); }
    get hz() { return this.speed(this.params); }
    speed(p) { return p.sync === 'tempo' ? 1 / (NOTES[Math.round(p.note)][1] * (this.clock?.beat ?? .5)) : p.rate; }
    get active() { return this.on && this.params.mix > 0; }
    get meter() { return this.look.node; }
    woke() {
      const t0 = DAW.now(this.ctx), pos = this.turns && DAW.engines.get(this.ctx)?.songTime(t0);
      if (pos > 0) this.sweep.restart({t0, pos}, this.turns(pos)); else this.sweep.restart(this.clock, this.turns?.(this.clock.pos));
    }
    /* Whether a mono sound comes out different on the two sides. */
    get widens() { return this.engaged && this.either(this.params.stereo > .5, 'stereo'); }
    /* The engine calls this when the tempo changes, when playback starts, and for a new effect. */
    follow(clock) {
      const moved = !this.placed || clock.t0 !== this.clock.t0 || clock.pos !== this.clock.pos;
      this.clock = clock;
      this.sweep.setSpeed(this.hz);
      if (moved) this.sweep.align(clock, this.turns?.(clock.pos));
      this.placed = true;
    }
    /* Where the wave is in what is being heard. */
    get phase() { return this.sweep.phase(this.ctx.currentTime - (this.ctx.outputLatency || 0)); }
    /* How much of the plain and of the worked sound: the plain stays full up to half way. */
    get parts() { const m = this.params.mix; return [Math.min(1, 2 - 2 * m), Math.min(1, 2 * m)]; }
    apply() {
      if (!this.sweep) return;
      const p = this.params, plan = String(this.plan(p)), straight = p.shape === 'triangle';
      this.sweep.setSpeed(this.hz);
      if (straight !== !!this.sweep.straight) { this.sweep.straight = straight; for (const tap of this.sweep.taps) tap.set(); }
      this.aim(this.high.frequency, p.lowCut);
      if (plan !== this.planned) {
        const old = this.part, t = DAW.now(this.ctx);
        this.planned = plan;
        this.part = this.build(p);
        this.part.fade = this.gain(old ? 0 : 1);
        this.high.connect(this.part.input);
        this.part.output.connect(this.part.fade).connect(this.wet);
        if (old) {
          this.part.fade.gain.setTargetAtTime(1, t, .015); old.fade.gain.cancelScheduledValues(t); old.fade.gain.setTargetAtTime(0, t, .015);
          DAW.after(this.ctx, .15, () => { if (!this.gone) this.scrap(old); });
        }
      }
      this.part.set(p, (param, v) => { if (this.part.done) this.aim(param, v); else param.value = param.aimed = v; });
      this.part.done = true;
    }
    plan() { return ''; }
    scrap(part) { this.high.disconnect(part.input); part.fade.disconnect(); for (const tap of part.taps) tap.drop(); part.stop?.(); }
    dispose() { super.dispose(); this.gone = true; this.scrap(this.part); this.sweep.dispose(); }
    /* The effect on a frequency as [real, imaginary], given what it does to the part above Low cut. */
    under(f, [re, im]) {
      const x = f / this.params.lowCut, a = 1 - x * x, b = Math.SQRT2 * x, d = a * a + b * b, hr = -x * x * a / d, hi = x * x * b / d;
      re -= 1;
      return [1 + re * hr - im * hi, re * hi + im * hr];
    }
  }

  /* A loop's level: with feedback some frequencies grow and others shrink. This evens it out, half way between keeping the
     whole equally loud and keeping the lows equally loud. `d` and `m` are the plain and the worked part, `g` the feedback. */
  const even = (d, m, g) => 1 / Math.sqrt(Math.sqrt(d * d + (m + d * g) ** 2 / (1 - g * g)) * (d + m) / (1 - g));
  /* (d + m x) / (1 - g x) for x = [real, imaginary]: what both effects do, where x is what their moving part does. */
  const looped = (d, m, g, [a, b]) => {
    const k = even(d, m, g), nr = d + m * a, ni = m * b, dr = 1 - g * a, di = -g * b, s = k / (dr * dr + di * di);
    return [(nr * dr + ni * di) * s, (ni * dr - nr * di) * s];
  };

  /* A phaser is a row of stages, each A = (w - s) / (w + s) for the frequency w being swept, mixed with the plain sound and
     fed back: (d + m A^n) / (1 - g A^n). Above and below the line this factors into pairs of stages, each a quadratic in s/w.
     So every pair is one resonant filter whose frequency is a fixed multiple of w: no loop is needed, and moving all the
     filters together by the same number of semitones sweeps w. Returns, for each pair, that multiple, the filter's Q, and how much of
     the sound to pass straight, through a low-pass and through a band-pass with that frequency and Q. */
  const sections = (n, d, m, g) => {
    d = Math.max(d, 1e-6);
    const pair = (r, angle) => { const c = r * Math.cos(angle); return [1 + 2 * c + r * r, 2 * (1 - r * r), 1 - 2 * c + r * r]; }; // of s², s and 1
    const zr = (m / d) ** (1 / n), pr = Math.abs(g) ** (1 / n), scale = d ** (2 / n);
    return Array.from({length: n / 2}, (_, k) => {
      const top = pair(zr, Math.PI * (2 * k + 1) / n).map(x => x * scale);
      const low = g < 0 ? pair(pr, Math.PI * (2 * k + 1) / n) : k ? pair(pr, TURN * k / n) : [1 - pr * pr, 2 * (1 + pr * pr), 1 - pr * pr];
      const [p2, p1, p0] = low, straight = top[0] / p2;
      return {ratio: Math.sqrt(p0 / p2), q: Math.sqrt(p0 * p2) / p1, straight, band: (top[1] - straight * p1) / p1, low: (top[2] - straight * p0) / p0};
    });
  };

  DAW.registerEffect(class Phaser extends Modulation {
    static type = 'phaser';
    static label = 'Phaser';
    static schema = [
      {id: 'stages', label: 'Stages', def: 4, options: [2, 4, 6, 8, 12].map(n => [n, String(n)])},
      ...SPEED(.3, 10),
      {id: 'low', label: 'From', def: 250, min: 40, max: 12000, curve: 'log', unit: 'Hz'},
      {id: 'high', label: 'To', def: 2500, min: 40, max: 12000, curve: 'log', unit: 'Hz'},
      {id: 'feedback', label: 'Feedback', def: .3, min: -.95, max: .95, unit: '%', bipolar: true},
      {id: 'stereo', label: 'Stereo', def: 60, min: 0, max: 180, unit: '°'},
      LOW_CUT, MIX
    ];
    static presets = [
      ['Slow drift', {}],
      ['Four-stage pedal', {rate: .55, low: 350, high: 3200, feedback: 0, stereo: 0}],
      ['Script guitar', {rate: .8, low: 500, high: 2600, feedback: .15, stereo: 0, shape: 'triangle'}],
      ['Electric piano swirl', {stages: 6, rate: .9, low: 300, high: 3600, feedback: .35, stereo: 150, lowCut: 120}],
      ['Deep twelve-stage', {stages: 12, rate: .12, low: 180, high: 3000, feedback: .45, stereo: 90}],
      ['Resonant sweep', {stages: 8, rate: .15, low: 200, high: 5000, feedback: .8, stereo: 40, lowCut: 100, shape: 'triangle'}],
      ['Narrow notches', {stages: 8, rate: .25, low: 300, high: 4000, feedback: -.7, stereo: 90}],
      ['Two-bar wash', {stages: 6, sync: 'tempo', note: 2, low: 250, high: 6000, feedback: .5, stereo: 120, lowCut: 150}],
      ['Pulse in eighths', {stages: 4, sync: 'tempo', note: 10, low: 400, high: 2800, feedback: .4, stereo: 90}],
      ['Fast wobble', {stages: 4, rate: 5.5, low: 600, high: 1800, feedback: .2, stereo: 180, mix: 1}],
      ['Air on cymbals', {stages: 6, rate: .2, low: 3000, high: 11000, feedback: .3, stereo: 120, lowCut: 900, mix: .35}]
    ];
    plan(p) { return p.stages; }
    build({stages}) {
      const {ctx} = this, input = ctx.createChannelSplitter(2), output = ctx.createChannelMerger(2), middle = ctx.createConstantSource(), taps = [], chains = [], depths = [];
      middle.start();
      for (const side of [0, 1]) {
        const tap = this.sweep.tap(), depth = this.gain(0), move = this.gain(1), chain = [];
        tap.output.connect(depth).connect(move); middle.connect(move); // in hundredths of a semitone from 1 kHz
        let from = this.gain(1);
        input.connect(from, side);
        chain.level = from;
        for (let i = 0; i < stages / 2; i++) {
          const low = ctx.createBiquadFilter(), band = ctx.createBiquadFilter(), s = {low, band, straight: this.gain(1), lowGain: this.gain(0), bandGain: this.gain(0)}, sum = this.gain(1);
          low.type = 'lowpass'; band.type = 'bandpass';
          move.connect(low.detune); move.connect(band.detune);
          from.connect(s.straight).connect(sum);
          from.connect(low).connect(s.lowGain).connect(sum);
          from.connect(band).connect(s.bandGain).connect(sum);
          from = sum;
          chain.push(s);
        }
        from.connect(output, 0, side);
        taps.push(tap); chains.push(chain); depths.push(depth);
      }
      return {input, output, taps, stop: () => { middle.stop(); middle.disconnect(); }, set: (p, to) => {
        const [d, m, g] = this.loop, all = sections(stages, d, m, g), k = even(d, m, g);
        to(middle.offset, 600 * Math.log2(p.low * p.high / 1e6));
        taps[1].offset = p.stereo / 360; taps[1].set();
        for (const x of depths) to(x.gain, 600 * Math.log2(p.high / p.low));
        for (const chain of chains) {
          to(chain.level.gain, k);
          chain.forEach((s, i) => {
            const x = all[i];
            to(s.low.frequency, 1000 * x.ratio); to(s.band.frequency, 1000 * x.ratio);
            to(s.low.Q, 20 * Math.log10(x.q)); to(s.band.Q, x.q);
            to(s.straight.gain, x.straight); to(s.lowGain.gain, x.low); to(s.bandGain.gain, x.band);
          });
        }
      }};
    }
    get tail() {
      const {stages, low, high, lowCut} = this.params;
      return .1 + 2 / lowCut + Math.max(...sections(stages, ...this.loop).map(s => 4 * Math.max(s.q, 1) / (s.ratio * Math.min(low, high))));
    }
    /* Plain, worked, feedback. The feedback fades out as Mix nears nothing, so that nothing is left of the effect there. */
    get loop() { const [d, m] = this.parts; return [d, m, this.params.feedback * m]; }
    /* The frequency being swept when the wave is at `phase`. */
    where(phase) { const {low, high} = this.params; return Math.sqrt(low * high) * (high / low) ** (this.sweep.value(phase) / 2); }
    dense() { return 0; }
    response(f, w) {
      const a = -2 * Math.atan(f / w) * this.params.stages;
      return this.under(f, looped(...this.loop, [Math.cos(a), Math.sin(a)]));
    }
  });

  DAW.registerEffect(class Flanger extends Modulation {
    static type = 'flanger';
    static label = 'Flanger';
    static schema = [
      {id: 'polarity', label: 'Phase', def: 'plus', options: [['plus', 'Normal'], ['minus', 'Inverted']]},
      ...SPEED(.2, 8),
      {id: 'near', label: 'From', def: .0004, min: .0002, max: .015, curve: 'log', unit: 's'},
      {id: 'far', label: 'To', def: .005, min: .0002, max: .015, curve: 'log', unit: 's'},
      {id: 'feedback', label: 'Feedback', def: .4, min: -.95, max: .95, unit: '%', bipolar: true},
      {id: 'stereo', label: 'Stereo', def: 60, min: 0, max: 180, unit: '°'},
      LOW_CUT, MIX
    ];
    static presets = [
      ['Slow sweep', {}],
      ['Jet plane', {rate: .08, near: .0002, far: .008, feedback: .75, stereo: 40, lowCut: 80, shape: 'triangle'}],
      ['Tape against tape', {rate: .1, near: .0002, far: .004, feedback: 0, stereo: 0, shape: 'triangle'}],
      ['Hollow tube', {polarity: 'minus', rate: .12, near: .0006, far: .0045, feedback: .7, stereo: 90}],
      ['Metal ring', {rate: .05, near: .0012, far: .003, feedback: .9, stereo: 60, lowCut: 200, mix: .4}],
      ['Clean guitar', {rate: .35, near: .0008, far: .0045, feedback: .25, stereo: 120, lowCut: 100, mix: .4}],
      ['Bass, lows kept', {rate: .18, near: .0005, far: .006, feedback: .45, stereo: 90, lowCut: 280}],
      ['Cymbal shimmer', {rate: .5, near: .0002, far: .0014, feedback: .5, stereo: 150, lowCut: 800, mix: .4}],
      ['Four-bar rise', {sync: 'tempo', note: 1, near: .0003, far: .009, feedback: .65, stereo: 30, lowCut: 100, shape: 'triangle'}],
      ['Quick warble', {rate: 5, near: .001, far: .002, feedback: 0, stereo: 180, mix: 1}],
      ['Barely there', {rate: .15, near: .0008, far: .003, feedback: 0, stereo: 90, lowCut: 200, mix: .2}]
    ];
    /* The loop 1 / (1 - x), where x is the delay times the feedback, equals (1 + x)(1 + x²)(1 + x⁴)(1 + x⁸) / (1 - x¹⁶). Each power
       is one longer delay, so only the last is a loop, sixteen times as long, and that is never too short. */
    build() {
      const {ctx} = this, input = ctx.createChannelSplitter(2), output = ctx.createChannelMerger(2), base = ctx.createConstantSource(), early = this.gain(-lag / ctx.sampleRate), one = ctx.createConstantSource(), taps = [], sides = [];
      base.start(); one.start(); one.connect(early);
      for (const side of [0, 1]) {
        const tap = this.sweep.tap(), square = ctx.createWaveShaper(), line = this.gain(0), bend = this.gain(0), time = this.gain(1), level = this.gain(1), powers = [];
        square.curve = Float32Array.from({length: 1025}, (_, i) => (i / 512 - 1) ** 2);
        tap.output.connect(line).connect(time); tap.output.connect(square).connect(bend).connect(time); base.connect(time); // seconds
        const delay = n => { const d = this.delay(.017 * n), by = this.gain(n); d.delayTime.value = 0; time.connect(by).connect(d.delayTime); return d; };
        input.connect(level, side);
        let from = this.gain(1);
        level.connect(from);
        const round = delay(16), again = this.gain(0);
        early.connect(round.delayTime);
        from.connect(round).connect(again).connect(from);
        powers.push([again, 16]);
        for (const n of [8, 4, 2, 1]) {
          const d = delay(n), g = this.gain(0), sum = this.gain(1);
          from.connect(sum); from.connect(d).connect(g).connect(sum);
          powers.push([g, n]);
          from = sum;
        }
        const plain = this.gain(1), late = delay(1), worked = this.gain(0);
        from.connect(plain).connect(output, 0, side);
        from.connect(late).connect(worked).connect(output, 0, side);
        taps.push(tap); sides.push({line, bend, level, powers, plain, worked});
      }
      return {input, output, taps, stop: () => { for (const x of [base, one]) { x.stop(); x.disconnect(); } }, set: (p, to) => {
        const [d, m, g] = this.loop, [c0, c1, c2] = this.curve, sign = p.polarity === 'minus' ? -1 : 1;
        to(base.offset, c0);
        taps[1].offset = p.stereo / 360; taps[1].set();
        for (const s of sides) {
          to(s.line.gain, c1); to(s.bend.gain, c2);
          to(s.level.gain, even(d, m, g)); to(s.plain.gain, d); to(s.worked.gain, m * sign);
          for (const [x, n] of s.powers) to(x.gain, (g * sign) ** n);
        }
      }};
    }
    get loop() { const [d, m] = this.parts; return [d, m, this.params.feedback * m]; }
    get tail() { // as long as the feedback takes to fall 100 decibels, and once through the long delays
      const {near, far, lowCut} = this.params, most = Math.max(near, far), g = Math.abs(this.loop[2]);
      return .1 + 2 / lowCut + most * (16 + (g > .001 ? Math.log(1e-5) / Math.log(g) : 0));
    }
    /* The delay as c0 + c1 u + c2 u² for a wave u. Bent as far as it goes, it spends longer on the short delays, where
       equal steps sound larger. */
    get curve() { const {near, far} = this.params, c1 = (far - near) / 2, c2 = c1 / 2; return [(near + far) / 2 - c2, c1, c2]; }
    where(phase) { const u = this.sweep.value(phase), [a, b, c] = this.curve; return a + b * u + c * u * u; }
    /* How often the curve repeats, in times per Hz. */
    dense(time) { return time; }
    response(f, time) {
      const a = -TURN * f * time, sign = this.params.polarity === 'minus' ? -1 : 1;
      return this.under(f, looped(...this.loop, [sign * Math.cos(a), sign * Math.sin(a)]));
    }
  });

  DAW.registerEffect(class Chorus extends Modulation {
    static type = 'chorus';
    static label = 'Chorus';
    static schema = [
      {id: 'voices', label: 'Voices', def: 2, options: [1, 2, 3, 4, 6].map(n => [n, String(n)])},
      ...SPEED(.6, 8),
      {id: 'delay', label: 'Delay', def: .012, min: .002, max: .045, unit: 's'},
      {id: 'depth', label: 'Depth', def: .002, min: 0, max: .01, unit: 's'},
      {id: 'width', label: 'Width', def: 1, min: 0, max: 1, unit: '%'},
      LOW_CUT,
      {id: 'highCut', label: 'High cut', def: 12000, min: 1000, max: 20000, curve: 'log', unit: 'Hz'},
      MIX
    ];
    static presets = [
      ['Two wide voices', {}],
      ['Lush six', {voices: 6, rate: .35, delay: .018, depth: .0035, lowCut: 120}],
      ['Clean guitar', {rate: .9, delay: .008, depth: .0016, highCut: 9000}],
      ['Vocal thickener', {voices: 4, rate: .25, delay: .024, depth: .0016, lowCut: 250, highCut: 9000, mix: .3}],
      ['Bass, lows kept', {rate: .5, delay: .011, depth: .002, lowCut: 300, highCut: 6000, mix: .4}],
      ['String machine', {voices: 3, rate: .7, delay: .009, depth: .0028, highCut: 10000, mix: .6}],
      ['Widen the pad', {voices: 6, rate: .12, delay: .03, depth: .006, lowCut: 200, mix: .5}],
      ['Doubled take', {voices: 1, rate: .2, delay: .03, depth: .002, lowCut: 100, mix: .4}],
      ['Bar-long waves', {voices: 4, sync: 'tempo', note: 3, delay: .015, depth: .004}],
      ['Vibrato', {voices: 1, rate: 5.2, delay: .005, depth: .0006, highCut: 20000, mix: 1}],
      ['Out of tune', {voices: 3, rate: 1.6, delay: .014, depth: .004, shape: 'triangle', mix: .55}]
    ];
    plan(p) { return p.voices; }
    build({voices}) {
      const {ctx} = this, input = this.gain(1), output = this.gain(1), dry = this.gain(1), send = this.gain(1), tone = ctx.createBiquadFilter(), all = [];
      tone.type = 'lowpass'; tone.Q.value = 20 * Math.log10(Math.SQRT1_2);
      input.connect(dry).connect(output);
      input.connect(tone).connect(send);
      for (let i = 0; i < voices; i++) {
        const tap = this.sweep.tap(i / voices), depth = this.gain(0), late = this.delay(.06), pan = ctx.createStereoPanner();
        tap.output.connect(depth).connect(late.delayTime);
        send.connect(late).connect(pan).connect(output);
        all.push({tap, depth, late, pan});
      }
      return {input, output, taps: all.map(v => v.tap), set: (p, to) => {
        const [d, m] = this.parts, k = 1 / Math.hypot(d, m);
        to(dry.gain, d * k); to(send.gain, m * k / Math.sqrt(voices)); to(tone.frequency, p.highCut);
        all.forEach((v, i) => { to(v.late.delayTime, p.delay); to(v.depth.gain, this.depth); to(v.pan.pan, this.pan(i)); });
      }};
    }
    get tail() { return .2 + 2 / this.params.lowCut; }
    /* No voice comes before the plain sound. */
    get depth() { const {delay, depth} = this.params; return Math.min(depth, delay - .0005); }
    get widens() { return this.engaged && this.either(this.params.voices > 1, 'voices') && this.either(this.params.width > 0, 'width'); }
    pan(i) { const {voices, width} = this.params; return voices > 1 ? width * (2 * i / (voices - 1) - 1) : 0; }
    /* How late a voice is when the wave is at `phase`. */
    late(i, phase) { return this.params.delay + this.depth * this.sweep.value(phase + i / this.params.voices); }
    /* How far the voices go out of tune, in hundredths of a semitone. */
    get detune() { return 1200 * Math.log2(1 + this.depth * this.hz * (this.params.shape === 'triangle' ? 4 : TURN)); }
  });
  Object.assign(DAW, {Modulation, Sweep, SWEEP_NOTES: NOTES, loopLag: () => lag});
}
