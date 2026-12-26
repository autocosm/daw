'use strict';
/* Saturation: bends the wave, from a little warmth to fuzz. */
{
  const knee = (x, p) => x / (1 + Math.abs(x) ** p) ** (1 / p); // straight, then flat at 1; a higher p turns the corner faster
  /* The curves. Input 1 is full level at no drive. */
  const SHAPES = {
    glass: x => x + .15 * x * x, // a square turns one tone into its octave and nothing else, at any level
    tape: x => Math.tanh(x),
    iron: x => knee(x, 3),
    tube: x => (Math.tanh(x + .35) - Math.tanh(.35)) / (1 - Math.tanh(.35) ** 2), // uneven: adds even harmonics
    pentode: x => (x < 0 ? .85 * knee(x / .85, 8) : knee(x, 5)) - .02 * Math.tanh(x / .1), // a fast corner, and a small step where the two output tubes hand over
    clip: x => Math.abs(x) < .6 ? x : Math.sign(x) * (.6 + .4 * Math.tanh((Math.abs(x) - .6) / .4)),
    diode: x => Math.asinh(3 * x) / 3, // diodes give way slowly: it never goes quite flat
    fuzz: x => Math.sign(x) * (1 - Math.exp(-3 * Math.abs(x))) * (x < 0 ? .8 : 1),
    hard: x => DAW.clamp(x, -1, 1),
    fold: x => Math.sin(x * Math.PI / 2), // past full level the wave turns back on itself
    kernel: x => PARTS.reduce((sum, p) => sum + p.amount * Math.tanh(x) ** p.power, 0)
  };
  /* Kernel bends the sound into separate powers, and each goes through a filter of its own, so the overtones a note gets
     depend on how high it is. (A cut-down Volterra model, which describes a circuit by one kernel for each power.) */
  const PARTS = [
    {power: 1, amount: 1},
    {power: 2, amount: .6, filter: ['lowpass', 900, 0]}, // the octave stays in the low end
    {power: 3, amount: .8, filter: ['highpass', 1800, 3]} // the third overtone only in the top
  ];
  /* What else sets a type apart.
     reach: how far the curve is drawn, in full levels (beyond it, flat). pull: how much of the Drive knob it takes.
     lean: [Hz, dB] lifts or cuts the lows on the way in and undoes it on the way out, so they bend more, or less, than the rest. */
  const MORE = {
    glass: {reach: 16, pull: .5},
    iron: {lean: [160, 7]}, // low notes fill a transformer's core first
    pentode: {lean: [140, -8]},
    diode: {reach: 128, lean: [500, -6]}, // a drive pedal leaves the lows cleaner
    fold: {reach: 16, pull: .6}
  };
  const more = kind => ({reach: 8, pull: 1, lean: [160, 0], ...MORE[kind]});
  const gained = (kind, drive) => 10 ** (drive * more(kind).pull / 20);
  DAW.registerEffect(class Saturation extends DAW.ParamEffect {
    static type = 'saturation';
    static label = 'Saturation';
    static short = 'Satur'; // where there is little room
    /* What a type does to a level at a drive, apart from filters. */
    static curve(kind, drive) { const d = gained(kind, drive); return x => SHAPES[kind](d * x); }
    static schema = [
      {id: 'kind', label: 'Type', def: 'tape', options: [['glass', 'Glass'], ['tape', 'Tape'], ['iron', 'Iron'], ['tube', 'Valve'], ['pentode', 'Pentode'], ['clip', 'Clip'], ['diode', 'Diode'], ['fuzz', 'Fuzz'], ['hard', 'Hard'], ['fold', 'Fold'], ['kernel', 'Kernel']]},
      {id: 'drive', label: 'Drive', def: 6, min: 0, max: 40, unit: 'dB'},
      {id: 'tone', label: 'Tone', def: 18000, min: 500, max: 18000, curve: 'log', unit: 'Hz'},
      {id: 'level', label: 'Level', def: 0, min: -24, max: 12, unit: 'dB', bipolar: true},
      {id: 'mix', label: 'Mix', def: 1, min: 0, max: 1, unit: '%'}
    ];
    static presets = [
      ['Warm tape', {}],
      ['Tube glow', {kind: 'tube', drive: 9, tone: 14000}],
      ['Vocal edge', {kind: 'tube', drive: 15, tone: 9000, mix: .35}],
      ['Bass grit', {kind: 'clip', drive: 16, tone: 4500, mix: .5}],
      ['Drum smash', {kind: 'tape', drive: 20, tone: 12000, mix: .45}],
      ['Overdrive', {kind: 'clip', drive: 26, tone: 5500}],
      ['Fuzz box', {kind: 'fuzz', drive: 34, tone: 4200, level: -3}],
      ['Master warmth', {kind: 'tape', drive: 3, mix: .6}],
      ['Glass sheen', {kind: 'glass', drive: 18, mix: .7}],
      ['Iron preamp', {kind: 'iron', drive: 8}],
      ['Guitar amp', {kind: 'pentode', drive: 24, tone: 5000}],
      ['Drive pedal', {kind: 'diode', drive: 26, tone: 4500}],
      ['Kernel color', {kind: 'kernel', drive: 9}],
      ['Hard ceiling', {kind: 'hard', drive: 10}],
      ['Wavefolder', {kind: 'fold', drive: 22, tone: 9000}]
    ];
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
      const bend = () => { const w = ctx.createWaveShaper(); w.oversample = '4x'; return w; }; // keeps new overtones from folding back
      this.drive = gain(1); this.shaper = bend(); this.bent = gain(1); this.level = gain(1); this.through = gain(0);
      this.block = ctx.createBiquadFilter(); this.block.type = 'highpass'; this.block.frequency.value = 8; // uneven shapes push the wave off center
      this.tone = ctx.createBiquadFilter(); this.tone.type = 'lowpass'; this.tone.Q.value = -3;
      const shelf = () => { const f = ctx.createBiquadFilter(); f.type = 'lowshelf'; return f; };
      this.lean = shelf(); this.back = shelf(); // opposite shelves cancel exactly, so a quiet sound passes unchanged
      this.body.connect(this.lean).connect(this.drive).connect(this.shaper).connect(this.bent);
      this.parts = PARTS.map(({power, amount, filter}) => {
        const shaper = bend(), out = gain(amount);
        shaper.curve = this.table('kernel', x => Math.tanh(x) ** power);
        if (filter) { const f = ctx.createBiquadFilter(); [f.type, f.frequency.value, f.Q.value] = filter; shaper.connect(f).connect(out); } else shaper.connect(out);
        return {shaper, out};
      });
      this.bent.connect(this.back).connect(this.block).connect(this.tone).connect(this.level).connect(this.wet);
      // the clean part takes the same path through a straight shaper, so both arrive together
      const down = gain(1 / 8), straight = bend();
      straight.curve = new Float32Array([-8, 0, 8]);
      this.body.connect(down).connect(straight).connect(this.through).connect(this.wet);
      // bypassed sound waits as long as the shapers take
      const wait = ctx.createDelay(.05);
      wait.delayTime.value = this.latency;
      this.input.disconnect(this.dry);
      this.input.connect(wait).connect(this.dry);
      this.look = this.glass({fftSize: 1024}, () => [this.body], true);
      this.apply();
    }
    /* Level that keeps a medium-loud sound as loud as it was, whatever the drive. */
    static balance(kind, drive) {
      const f = this.curve(kind === 'kernel' ? 'tape' : kind, drive); // Kernel's filters take away most of what its curve adds
      let mean = 0, sum = 0, was = 0;
      const y = Array.from({length: 64}, (_, i) => { const x = .3 * Math.sin((i + .5) / 32 * Math.PI); was += x * x; return f(x); });
      for (const v of y) mean += v / 64;
      for (const v of y) sum += (v - mean) ** 2;
      return Math.sqrt(was / sum);
    }
    table(kind, f) {
      const {reach} = more(kind);
      return Float32Array.from({length: 16385}, (_, i) => f((i / 8192 - 1) * reach));
    }
    apply() {
      const p = this.params;
      if (this.kind !== p.kind) {
        const kind = this.kind = p.kind;
        DAW.at(this.ctx, () => {
          this.drive.disconnect(); this.shaper.disconnect();
          for (const {out} of this.parts) out.disconnect();
          if (kind === 'kernel') for (const {shaper, out} of this.parts) { this.drive.connect(shaper); out.connect(this.bent); }
          else { this.shaper.curve = this.table(kind, SHAPES[kind]); this.drive.connect(this.shaper).connect(this.bent); }
          const [hz, db] = more(kind).lean;
          this.lean.frequency.value = this.back.frequency.value = hz;
          this.lean.gain.value = db; this.back.gain.value = -db;
        });
      }
      this.aim(this.drive.gain, gained(p.kind, p.drive) / more(p.kind).reach);
      this.aim(this.tone.frequency, p.tone);
      this.aim(this.level.gain, this.constructor.balance(p.kind, p.drive) * 10 ** (p.level / 20) * p.mix);
      this.aim(this.through.gain, 1 - p.mix);
    }
    get latency() { return 192 / this.ctx.sampleRate; } // of the browser's 4x oversampling, measured
    get active() { return this.on && this.params.mix > 0; }
    get meter() { return this.look.node; }
    get tail() { return .3; }
  });
}
