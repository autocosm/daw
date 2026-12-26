'use strict';
/* Compressor: turns the sound down when it, or another channel, gets loud. It comes in five flavors, after the kinds
   of hardware that made each way of compressing famous. They differ in what the knobs alone cannot do:

   - vca: exact and clean. It does what the knobs say and adds nothing.
   - opto: a lamp and a light cell. Half of it lets go quickly and the rest slowly, with a little tube warmth.
   - fet: catches peaks almost at once, with a grainy edge.
   - mu: tubes that lean in harder the louder it gets, let go in two stages, and add warmth.
   - bus: follows how loud the sound is on the whole instead of its peaks, lets go in two stages, and adds the
     weight of a transformer in the bass.

   `start` is where the knobs go when a flavor is chosen; threshold, make-up and mix stay as they were. */
{
  const TOP = 8; // the curves of `color` cover eight times full level
  const FLAVORS = {
    opto: {label: 'Opto', start: {ratio: 3, attack: .01, release: .07, knee: 12, lowCut: 20}, slow: 12, tone: 'tube'},
    fet: {label: 'FET', start: {ratio: 4, attack: .0002, release: .06, knee: 1, lowCut: 20}, tone: 'edge'},
    vca: {label: 'Clean VCA', start: {ratio: 3, attack: .01, release: .15, knee: 6, lowCut: 20}},
    mu: {label: 'Vari-Mu', start: {ratio: 6, attack: .02, release: .2, knee: 20, lowCut: 20}, slow: 4, tone: 'tube'},
    bus: {label: 'Smooth Bus', start: {ratio: 2, attack: .03, release: .12, knee: 10, lowCut: 80}, slow: 6, average: true, tone: 'iron'}
  };
  /* `much` runs from 0 to 1. Each leaves quiet sound alone and adds more the louder it is. */
  const TONES = {
    tube: (x, much) => { const k = .12 * much, y = x / Math.sqrt(1 + (.35 * much * x) ** 2); return y + k * y * y; }, // mostly an octave up
    edge: (x, much) => x / Math.sqrt(1 + (1.4 * much * x) ** 2),
    iron: (x, much) => x / Math.sqrt(1 + (.5 * much * x) ** 2)
  };
  DAW.registerEffect(class Compressor extends DAW.ParamEffect {
    static type = 'compressor';
    static label = 'Compressor';
    static short = 'Comp'; // where there is little room
    static reacts = true; // offers a choice of channel to react to
    static flavors = FLAVORS;
    static schema = [
      {id: 'flavor', label: 'Flavor', def: 'vca', options: Object.entries(FLAVORS).map(([id, f]) => [id, f.label])},
      {id: 'threshold', label: 'Threshold', def: -20, min: -60, max: 0, unit: 'dB'},
      {id: 'ratio', label: 'Ratio', def: 3, min: 1, max: 20, curve: 'log', unit: ':1'},
      {id: 'attack', label: 'Attack', def: .01, min: .0001, max: .2, curve: 'log', unit: 's'},
      {id: 'release', label: 'Release', def: .15, min: .01, max: 1, curve: 'log', unit: 's'},
      {id: 'knee', label: 'Knee', def: 6, min: 0, max: 30, unit: 'dB'},
      {id: 'lowCut', label: 'Ignore below', def: 20, min: 20, max: 500, curve: 'log', unit: 'Hz'},
      {id: 'color', label: 'Color', def: .5, min: 0, max: 1, unit: '%', when: p => !!FLAVORS[p.flavor].tone},
      {id: 'makeup', label: 'Make-up', def: 0, min: -12, max: 24, unit: 'dB', bipolar: true},
      {id: 'mix', label: 'Mix', def: 1, min: 0, max: 1, unit: '%'}
    ];
    static presets = [
      ['Gentle', {}],
      ['Vocal', {threshold: -24, ratio: 4, attack: .005, release: .12, makeup: 4, lowCut: 90}],
      ['Drum punch', {threshold: -18, ratio: 4, attack: .03, release: .08, makeup: 3, knee: 3}],
      ['Parallel crush', {threshold: -40, ratio: 12, attack: .002, release: .1, makeup: 14, mix: .35}],
      ['Bass level', {threshold: -22, ratio: 5, attack: .02, release: .2, makeup: 4}],
      ['Pump', {threshold: -36, ratio: 8, attack: .002, release: .25, knee: 6}],
      ['Glue for the master', {threshold: -14, ratio: 2, attack: .03, release: .3, makeup: 1.5, knee: 12, lowCut: 80}],
      ['Peak catcher', {threshold: -6, ratio: 20, attack: .001, release: .06, knee: 0}],
      ['Opto vocal', {flavor: 'opto', ...FLAVORS.opto.start, threshold: -24, makeup: 4}],
      ['FET drums', {flavor: 'fet', ...FLAVORS.fet.start, ratio: 8, threshold: -20, makeup: 5, color: .7}],
      ['Vari-Mu master', {flavor: 'mu', ...FLAVORS.mu.start, threshold: -26, makeup: 2}],
      ['Smooth bus glue', {flavor: 'bus', ...FLAVORS.bus.start, threshold: -18, makeup: 2}]
    ];
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
      this.cut = ctx.createBiquadFilter(); this.cut.type = 'highpass'; this.cut.Q.value = -3;
      this.makeup = gain(1); this.through = gain(0);
      this.makeup.connect(this.wet);
      this.body.connect(this.through).connect(this.wet);
      this.own = true;
      this.body.connect(this.cut);
      this.look = this.glass({fftSize: 1024}, () => [this.core.follows[0]?.level], true);
      this.apply();
    }
    /* The part that depends on the flavor: what listens, what turns down, and the color after it. Fades over to it. */
    build() {
      const {ctx} = this, t = DAW.now(ctx), old = this.core, F = FLAVORS[this.params.flavor];
      const now = this.core = {flavor: this.params.flavor, fade: ctx.createGain(), start: ctx.createGain(), follows: [], tone: null, much: null};
      let last = now.start;
      for (let n = 0; n < (F.slow ? 2 : 1); n++) { // two stages each do half of the work, in decibels
        const vca = ctx.createGain(), f = new DAW.Follower(ctx, F.average);
        vca.gain.value = 0; // its gain is the detector's output
        f.output.connect(vca.gain);
        this.cut.connect(f.input);
        now.follows.push(f);
        last = last.connect(vca);
      }
      if (F.tone) {
        const shelf = db => { const s = ctx.createBiquadFilter(); s.type = 'lowshelf'; s.frequency.value = 140; s.gain.value = db; return s; };
        const down = ctx.createGain(), block = ctx.createBiquadFilter();
        now.tone = ctx.createWaveShaper();
        down.gain.value = 1 / TOP;
        block.type = 'highpass'; block.frequency.value = 6; // uneven shapes push the wave off center
        if (F.tone === 'iron') last = last.connect(shelf(8)); // iron gives way in the bass first
        last = last.connect(down).connect(now.tone);
        if (F.tone === 'iron') last = last.connect(shelf(-8));
        if (F.tone === 'tube') last = last.connect(block);
      }
      last.connect(now.fade).connect(this.makeup);
      this.body.connect(now.start);
      this.look.move();
      if (!old) return;
      now.fade.gain.setValueAtTime(0, t); now.fade.gain.linearRampToValueAtTime(1, t + .03);
      old.fade.gain.cancelScheduledValues(t); old.fade.gain.setValueAtTime(1, t); old.fade.gain.linearRampToValueAtTime(0, t + .03);
      DAW.after(ctx, .09, () => { this.body.disconnect(old.start); old.fade.disconnect(); this.drop(old); });
    }
    drop(core) { for (const f of core.follows) { this.cut.disconnect(f.input); f.dispose(); } core.follows = []; }
    /* Listen to the key channel if there is one, or else to this channel. */
    keyed() {
      if (this.keyNode && this.own) { this.body.disconnect(this.cut); this.keyIn.connect(this.cut); this.own = false; }
      else if (!this.keyNode && !this.own) { this.keyIn.disconnect(this.cut); this.body.connect(this.cut); this.own = true; }
    }
    set(id, v) {
      const was = {...this.params};
      if (id === 'flavor') { Object.assign(this.params, FLAVORS[v].start); this.turned({...was, flavor: v}); }
      super.set(id, v);
    }
    /* What each stage is set to. */
    stages() {
      const p = this.params, {slow} = FLAVORS[p.flavor];
      if (!slow) return [p];
      const half = {...p, ratio: 2 * p.ratio / (p.ratio + 1)};
      return [half, {...half, release: Math.min(1, p.release * slow)}];
    }
    /* Level out for a steady level in, in decibels, before make-up. */
    curve() { const all = this.stages().map(DAW.compression); return d => all.reduce((out, f) => out + f(d) - d, d); }
    get meter() { return this.look.node; }
    get tail() { return .1 + 3 * this.params.release; } // the sound ends at once, but then it lets go
    get warmth() { return Math.min(.3, .05 + 3 * this.params.attack); }
    get reduction() { return !this.plugged ? 0 : this.core.follows.reduce((sum, f) => sum + f.reduction, 0); }
    apply() {
      const p = this.params;
      if (this.core?.flavor !== p.flavor) this.build();
      this.stages().forEach((s, i) => this.core.follows[i].set(s));
      const {tone} = FLAVORS[p.flavor];
      if (tone && this.core.much !== p.color) {
        const {core} = this, much = core.much = p.color;
        DAW.at(this.ctx, () => { core.tone.curve = Float32Array.from({length: 32769}, (_, i) => TONES[tone]((i / 16384 - 1) * TOP, much)); });
      }
      this.aim(this.cut.frequency, p.lowCut);
      this.aim(this.makeup.gain, 10 ** (p.makeup / 20) * p.mix);
      this.aim(this.through.gain, 1 - p.mix);
    }
    get active() { return this.on && this.params.mix > 0; }
    dispose() { super.dispose(); this.drop(this.core); }
  });
}
