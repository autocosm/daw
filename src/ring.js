'use strict';
/* Ring modulator: multiplies the sound with a second wave, the carrier. Every frequency in the sound turns into two, one
   higher and one lower by the carrier's. Its editor is in ring-view.js.

   - ring: only those two are heard
   - am: the sound itself stays as well. With a slow carrier that is a tremolo
   - up, down: only the higher or only the lower one, so everything moves by the same number of hertz
   - split: lower on the left, higher on the right

   The carrier can also be another track (see `keyIn` in effects.js).

   The place of both waves is worked out from the song's, like those of the phaser (see modulation.js). They can run at thousands of
   turns a second, so they are not moved but made anew with the right phase in them, and the old ones fade out as the new come in. */
{
  const TURN = 2 * Math.PI, FLAT = 20 * Math.log10(Math.SQRT1_2), FADE = .006;
  const shifts = p => p.kind === 'up' || p.kind === 'down' || p.kind === 'split';
  /* The overtones of each shape, all equally loud, so that the result is about as loud as what goes in. */
  const OVERTONES = {
    sine: () => [Math.SQRT2],
    triangle: () => Array.from({length: 63}, (_, i) => i % 2 ? 0 : (i % 4 ? -1 : 1) * 8 / Math.PI ** 2 * Math.sqrt(3) / (i + 1) ** 2),
    square: () => Array.from({length: 127}, (_, i) => i % 2 ? 0 : 4 / Math.PI / (i + 1)),
    saw: () => Array.from({length: 127}, (_, i) => (i % 2 ? -1 : 1) * 2 / Math.PI * Math.sqrt(3) / (i + 1))
  };
  /* Two rows of filters that let every frequency through at the same level, but a quarter turn apart (after Olli Niemitalo). */
  const QUARTER = [[.6923878, .9360654322959, .9882295226860, .9987488452737], [.4021921162426, .8561710882420, .9722909545651, .9952884791278]];

  DAW.registerEffect(class Ring extends DAW.ParamEffect {
    static type = 'ring';
    static label = 'Ring Modulator';
    static short = 'Ring Mod';
    static reacts = ['Carrier', 'Oscillator'];
    static pace = ['tune', 'freq', 'pitch', 'spread', 'sync', 'rate', 'note', 'depth']; // what moves the waves on, see Chain.setLanes
    static schema = [
      {id: 'kind', label: 'Kind', def: 'ring', options: [['ring', 'Ring'], ['am', 'AM'], ['up', 'Shift up'], ['down', 'Shift down'], ['split', 'Split']]},
      {id: 'shape', label: 'Shape', def: 'sine', options: [['sine', 'Sine'], ['triangle', 'Triangle'], ['square', 'Square'], ['saw', 'Saw']], when: p => !shifts(p)},
      {id: 'tune', label: 'Pitch', def: 'free', options: [['free', 'Free'], ['note', 'Note']]},
      {id: 'sync', label: 'Sweep', def: 'free', options: [['free', 'Free'], ['tempo', 'Tempo']]},
      {id: 'freq', label: 'Frequency', def: 440, min: .5, max: 8000, curve: 'log', unit: 'Hz', when: p => p.tune === 'free'},
      {id: 'pitch', label: 'Note', def: 57, min: 12, max: 108, step: 1, unit: 'note', when: p => p.tune === 'note'},
      {id: 'spread', label: 'Spread', def: 0, min: 0, max: 40, unit: 'Hz'}, // how far the two sides are apart
      {id: 'rate', label: 'Sweep speed', short: 'Speed', def: .5, min: .05, max: 20, curve: 'log', unit: 'Hz', digits: 2, when: p => p.sync === 'free'},
      {id: 'note', label: 'One sweep', def: 3, min: 0, max: DAW.SWEEP_NOTES.length - 1, step: 1, names: DAW.SWEEP_NOTES.map(n => n[0]), when: p => p.sync === 'tempo'},
      {id: 'depth', label: 'Sweep depth', short: 'Depth', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'lowCut', label: 'Low cut', def: 20, min: 20, max: 2000, curve: 'log', unit: 'Hz'},
      {id: 'highCut', label: 'High cut', def: 20000, min: 500, max: 20000, curve: 'log', unit: 'Hz'},
      {id: 'mix', label: 'Mix', def: .5, min: 0, max: 1, unit: '%'}
    ];
    static presets = [
      ['Metal bell', {}],
      ['Robot voice', {freq: 55, shape: 'triangle', lowCut: 120, highCut: 7000, mix: .8}],
      ['Angry robot', {freq: 30, lowCut: 150, highCut: 5000, mix: 1}],
      ['Mistuned radio', {kind: 'up', freq: 140, lowCut: 350, highCut: 3200, mix: 1}],
      ['Tremolo', {kind: 'am', freq: 5, mix: .6}],
      ['Flying saucer', {freq: 620, rate: .35, depth: .8, highCut: 9000, mix: .6}],
      ['Endless rise', {kind: 'up', freq: .5, mix: .5}],
      ['Two sides apart', {kind: 'split', freq: 3, lowCut: 150, mix: .4}],
      ['Gongs', {freq: 1130, spread: 9, highCut: 10000, mix: .4}],
      ['Clanging drums', {shape: 'square', freq: 310, lowCut: 250, highCut: 8000, mix: .3}],
      ['In tune with A', {tune: 'note', pitch: 57, mix: .45}],
      ['Two-bar dive', {freq: 900, sync: 'tempo', note: 2, depth: .95, highCut: 7000, mix: .5}],
      ['Broken machine', {shape: 'saw', freq: 95, rate: 7, depth: .55, highCut: 4500, mix: .7}]
    ];
    constructor(ctx) {
      super(ctx);
      this.clock = {beat: .5, t0: 0, pos: 0};
      this.sweep = {value: phase => Math.sin(phase * TURN)};
      const gain = v => this.gain(v);
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit'; // a mono sound fills both sides
      this.through = gain(1); this.send = gain(0);
      this.low = ctx.createBiquadFilter(); this.high = ctx.createBiquadFilter();
      this.low.type = 'highpass'; this.high.type = 'lowpass'; this.low.Q.value = this.high.Q.value = FLAT;
      this.join = ctx.createChannelMerger(2);
      this.idle = gain(0); this.idle.connect(this.output); // the waves lead here too, or they would stand still in a pause
      this.body.connect(this.through).connect(this.wet);
      this.join.connect(this.low).connect(this.high).connect(this.send).connect(this.wet);
      this.look = this.glass({fftSize: 4096, smoothingTimeConstant: .7}, () => [this.output]);
      this.came = this.glass({fftSize: 4096, smoothingTimeConstant: .7}, () => [this.input]);
      this.apply();
    }
    gain(v) { const g = this.ctx.createGain(); g.gain.value = v; return g; }
    get active() { return this.on && this.params.mix > 0; }
    get widens() { return this.engaged && (this.either(this.params.spread > 0, 'spread') || this.either(this.params.kind === 'split', 'kind')); }
    get tail() { return .15 + 2 / this.params.lowCut; }
    get warmth() { return .06; }
    keyed() { if (this.join) this.apply(); }
    /* Whether another track is the carrier. */
    get foreign() { return !!this.keyNode && !shifts(this.params); }

    // ---------- the waves
    /* The carrier on each side, and the wave that sweeps it. Hertz. */
    paceOf(p) {
      const f = p.tune === 'note' ? DAW.mtof(p.pitch) : p.freq, r = Math.fround, half = Math.min(p.spread, f) / 2;
      return {left: r(f - half), right: r(f + half), rate: r(p.sync === 'tempo' ? 1 / (DAW.SWEEP_NOTES[Math.round(p.note)][1] * (this.clock?.beat ?? .5)) : p.rate), swing: r(f * p.depth)};
    }
    get hz() { return this.paceOf(this.params).rate; }
    speed(p) { return this.paceOf(p).rate; }
    /* How often each has gone round by a time in the song, and `more` seconds later: {left, right, rate, pace}. */
    turned_(pos, more) {
      const s = this.turns?.(pos) ?? this.on_({left: 0, right: 0, rate: 0}, this.paceOf(this.params), pos);
      return {...this.on_(s, s.pace, more), pace: s.pace};
    }
    /* All three, `dt` seconds after they were at `s`. The sweep speeds the carrier up and slows it down, which leaves it a little ahead or behind. */
    on_(s, pace, dt) {
      const {left, right, rate, swing} = pace, turn = s.rate + rate * dt, a = TURN * (s.rate % 1), b = TURN * (turn % 1);
      const bend = swing / (TURN * rate) * (Math.cos(a) - Math.cos(b)) - swing * (Math.sin(b) - Math.sin(a)) / 2 / this.ctx.sampleRate; // the last part because the browser adds it up from sample to sample
      return {left: s.left + left * dt + bend, right: s.right + right * dt + bend, rate: turn, pace};
    }
    /* The same when they are automated: `walk` calls back with the settings after every step, see Lanes.walk. In between they move in a straight line. */
    travel(walk) {
      let s = {left: 0, right: 0, rate: 0}, was = null, last = 0, first = null;
      walk((p, dt) => {
        const now = this.paceOf(p);
        first ??= now;
        if (was) s = this.on_(s, Object.fromEntries(Object.keys(now).map(k => [k, (was[k] + now[k]) / 2])), last);
        was = now; last = dt;
      });
      for (const k of ['left', 'right']) s[k] -= (was[k] - first[k]) / 2 / this.ctx.sampleRate;
      return {...s, pace: was};
    }
    follow(clock) {
      const moved = !this.placed || clock.t0 !== this.clock.t0 || clock.pos !== this.clock.pos;
      this.clock = clock; this.placed = true;
      if (moved) this.restart(); else this.apply();
    }
    woke() { this.restart(); }
    get phase() { const {ctx, unit} = this, t = ctx.currentTime - (ctx.outputLatency || 0), x = unit.turns.rate + this.hz * (t - unit.t); return x - Math.floor(x); }
    restart() {
      if (!this.join) return;
      const {ctx} = this, now = DAW.now(ctx), song = DAW.engines.get(ctx)?.songTime(now), c = this.clock;
      const soon = c.t0 > now; // the song starts there, or jumps back, a moment from now
      const t = DAW.whole(soon && this.unit && ctx.currentTime > 0 ? c.t0 : now + (ctx.state === 'running' && ctx.ahead === undefined ? .01 : 0), ctx.sampleRate);
      const old = this.unit, p = this.params, turns = soon || typeof song !== 'number' ? this.turned_(c.pos, t - c.t0) : this.turned_(song, t - now), {pace} = turns, quarter = shifts(p), first = !old || (!ctx.currentTime && ctx.ahead === undefined);
      const wave = (tones, phase) => {
        const re = new Float32Array(tones.length + 1), im = new Float32Array(tones.length + 1), a = phase % 1 * TURN;
        tones.forEach((v, i) => { re[i + 1] = v * Math.sin((i + 1) * a); im[i + 1] = v * Math.cos((i + 1) * a); });
        const o = ctx.createOscillator();
        o.setPeriodicWave(ctx.createPeriodicWave(re, im, {disableNormalization: true}));
        o.connect(this.idle);
        return o;
      };
      const from = Math.max(0, t - .01 / ctx.sampleRate); // a hair before the sample, or rounding decides whether it starts there or on the next
      const unit = this.unit = {t, turns, look: this.lookOf(p), sweep: wave([1], turns.rate), swing: this.gain(pace.swing), sides: [], fades: []};
      unit.sweep.frequency.value = unit.sweep.frequency.aimed = pace.rate; unit.sweep.start(from);
      unit.swing.gain.aimed = pace.swing;
      unit.sweep.connect(unit.swing);
      for (const [i, side] of ['left', 'right'].entries()) {
        const tones = quarter ? [1] : OVERTONES[p.shape](), list = quarter ? [wave(tones, turns[side] + .25), wave(tones, turns[side])] : [wave(tones, turns[side])]; // a cosine and a sine, to shift with
        list.forEach((o, k) => {
          const fade = this.gain(first ? 1 : 0);
          o.frequency.value = o.frequency.aimed = pace[side];
          unit.swing.connect(o.frequency);
          o.connect(fade).connect(this.carriers[i][k]);
          o.start(from);
          if (!first) { fade.gain.setValueAtTime(0, t); fade.gain.linearRampToValueAtTime(1, t + FADE); }
          unit.fades.push(fade);
          unit.sides.push({o, side});
        });
      }
      if (!old) return;
      if (first) this.scrap(old);
      else { for (const f of old.fades) { f.gain.setValueAtTime(1, t); f.gain.linearRampToValueAtTime(0, t + FADE); } DAW.after(ctx, t - now + .05, () => this.scrap(old)); }
    }
    scrap(unit) { for (const {o} of unit.sides) { o.stop(); o.disconnect(); } unit.sweep.stop(); unit.sweep.disconnect(); unit.swing.disconnect(); for (const f of unit.fades) f.disconnect(); }
    dispose() { super.dispose(); this.scrap(this.unit); this.idle.disconnect(); }

    // ---------- sound
    lookOf(p) { return shifts(p) ? 'shift' : p.shape; }
    apply() {
      if (!this.join) return;
      const p = this.params, {ctx} = this, plan = shifts(p) ? 'shift' : this.foreign ? 'track' : 'own', m = p.mix;
      this.aim(this.through.gain, Math.min(1, 2 - 2 * m)); // dry stays full up to half way
      this.aim(this.send.gain, Math.min(1, 2 * m));
      this.aim(this.low.frequency, p.lowCut); this.aim(this.high.frequency, p.highCut);
      if (plan !== this.planned) {
        const old = this.part, t = DAW.now(ctx);
        this.planned = plan;
        this.part = plan === 'shift' ? this.shifter() : this.product(plan === 'track');
        this.part.output.gain.value = old ? 0 : 1;
        this.carriers = this.part.carriers;
        this.body.connect(this.part.input);
        for (const i of [0, 1]) this.part.split.connect(this.join, i, i);
        if (old) {
          this.part.output.gain.setTargetAtTime(1, t, .01); old.output.gain.cancelScheduledValues(t); old.output.gain.setTargetAtTime(0, t, .01);
          DAW.after(ctx, .12, () => { this.body.disconnect(old.input); old.split.disconnect(); old.stop?.(); });
        }
        this.restart();
      } else if (this.unit.look !== this.lookOf(p) || (ctx.ahead === undefined && DAW.now(ctx) <= this.unit.t)) this.restart(); // another shape, or nothing has been heard yet
      this.part.set(p, (param, v) => { if (this.part.done) this.aim(param, v); else param.value = param.aimed = v; });
      this.part.done = true;
      const pace = this.paceOf(p), {unit} = this, to = (param, v) => { if (param.aimed !== v) this.aim(param, v); };
      for (const {o, side} of unit.sides) to(o.frequency, pace[side]);
      if (unit.sweep.frequency.aimed !== pace.rate) { // `phase` goes on from here
        const t = DAW.now(ctx); if (t > unit.t) { unit.turns = {...unit.turns, rate: unit.turns.rate + unit.sweep.frequency.aimed * (t - unit.t)}; unit.t = t; }
        to(unit.sweep.frequency, pace.rate);
      }
      to(unit.swing.gain, pace.swing);
    }
    out() { const {ctx} = this, output = this.gain(1), split = ctx.createChannelSplitter(2); output.channelCount = 2; output.channelCountMode = 'explicit'; output.connect(split); return {output, split}; }
    /* Sound times carrier, one for each side. */
    product(track) {
      const {ctx} = this, input = ctx.createChannelSplitter(2), merge = ctx.createChannelMerger(2), rings = [this.gain(0), this.gain(0)], levels = [this.gain(1), this.gain(1)], mute = this.gain(0), end = this.out();
      rings.forEach((g, i) => { input.connect(g, i); g.connect(merge, 0, i); levels[i].connect(g.gain); });
      merge.connect(end.output);
      let ear = null;
      if (track) { // evened out a little, since a track is much quieter than a wave
        ear = this.gain(1); ear.channelCount = 2; ear.channelCountMode = 'explicit';
        const bend = ctx.createWaveShaper(), sides = ctx.createChannelSplitter(2);
        bend.curve = Float32Array.from({length: 2049}, (_, i) => 1.4 * Math.tanh(5 * (i / 1024 - 1)));
        this.keyIn.connect(ear).connect(bend).connect(sides);
        levels.forEach((g, i) => sides.connect(g, i));
      }
      return {input, ...end, carriers: track ? [[mute], [mute]] : levels.map(g => [g]), stop: () => { if (ear) this.keyIn.disconnect(ear); }, set: (p, to) => {
        const am = p.kind === 'am', k = am ? 1 / Math.sqrt(1.5) : 1; // half way between nothing and double, and as loud on the whole
        rings.forEach(g => to(g.gain, am ? k : 0));
        levels.forEach(g => to(g.gain, am ? k / Math.SQRT2 : 1));
      }};
    }
    /* Everything higher or lower by the same number of hertz: the sound and itself a quarter turn later, times a cosine and a sine. */
    shifter() {
      const {ctx} = this, input = this.gain(1), merge = ctx.createChannelMerger(2), end = this.out(), carriers = [[], []], late = ctx.createIIRFilter([0, 1], [1, 0]), signs = [];
      QUARTER.forEach((row, k) => {
        let from = input;
        for (const a of row) { const f = ctx.createIIRFilter([a * a, 0, -1], [1, 0, -a * a]); from.connect(f); from = f; }
        if (!k) { from.connect(late); from = late; }
        const split = ctx.createChannelSplitter(2);
        from.connect(split);
        [0, 1].forEach(i => {
          const times = this.gain(0), sign = this.gain(1);
          split.connect(times, i); times.connect(sign).connect(merge, 0, i);
          carriers[i][k] = times.gain;
          if (k) signs.push(sign);
        });
      });
      merge.connect(end.output);
      return {input, ...end, carriers, set: (p, to) => signs.forEach((g, i) => to(g.gain, (p.kind === 'up' || (p.kind === 'split' && i) ? 1 : -1) * DAW.RING_SIGN))};
    }
    /* Where a frequency goes on a side, with the carrier moved by `swept`: lower, higher or both. Hertz. */
    targets(f, side = 'left', swept = 0) {
      const p = this.params, c = this.paceOf(p)[side] + swept, down = Math.abs(f - c), up = f + c;
      return p.kind === 'up' || (p.kind === 'split' && side === 'right') ? [up] : shifts(p) ? [down] : [down, up];
    }
  });
  DAW.RING_SIGN = 1;
}
