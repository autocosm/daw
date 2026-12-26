'use strict';
/* Gain Stage: what a console does to a sound before anything else: level, polarity, one or two sides, and no rumble. It goes first in a
   chain when it is added, and can be moved anywhere. On the master, Mono is a quick way to hear a mix as a single speaker plays it. Its editor is in gain-view.js.

   All of it but the low cut is one row of four gains, for what goes from each side to each side, so no choice costs more than another and
   every one of them fades over in a moment. The low cut is only in the way of the sound when it is on. */
{
  /* From left to left, from left to right, from right to left, from right to right. */
  const SIDES = {both: [1, 0, 0, 1], swap: [0, 1, 1, 0], left: [1, 1, 0, 0], right: [0, 0, 1, 1]}, FLIPS = {off: [1, 1], both: [-1, -1], left: [-1, 1], right: [1, -1]};

  DAW.registerEffect(class Gain extends DAW.ParamEffect {
    static type = 'gain';
    static label = 'Gain Stage';
    static short = 'Gain';
    static first = true; // where it goes in a chain when it is added
    static AIM = -18; // decibels: how loud `Set gain` makes a sound on the whole,
    static MOST = -6; // and how high its peaks may be then
    static schema = [
      {id: 'sound', label: 'Sound', def: 'stereo', options: [['stereo', 'Stereo'], ['mono', 'Mono']]},
      {id: 'flip', label: 'Polarity', def: 'off', options: [['off', 'Normal'], ['both', 'Flip both'], ['left', 'Flip L'], ['right', 'Flip R']]},
      {id: 'sides', label: 'Sides', def: 'both', options: [['both', 'As they are'], ['swap', 'Swapped'], ['left', 'L on both'], ['right', 'R on both']]},
      {id: 'gain', label: 'Gain', def: 0, min: -36, max: 36, unit: 'dB', bipolar: true},
      {id: 'lowCut', label: 'Low cut', def: 10, min: 10, max: 400, curve: 'log', unit: 'Hz', none: 'Off'}
    ];
    static presets = [
      ['Neutral', {}],
      ['Mono check', {sound: 'mono'}],
      ['Flip polarity', {flip: 'both'}],
      ['Quiet recording', {gain: 12}],
      ['Room before the master', {gain: -6}],
      ['No rumble', {lowCut: 30}],
      ['Voice, no rumble', {lowCut: 80}],
      ['Swap sides', {sides: 'swap'}],
      ['Repair hollow stereo', {flip: 'right'}],
      ['Left side only', {sides: 'left'}],
      ['Right side only', {sides: 'right'}]
    ];
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; }, split = from => { const s = ctx.createChannelSplitter(2); from.connect(s); return s; };
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit'; // a mono sound fills both sides
      const from = split(this.body), to = this.join = ctx.createChannelMerger(2);
      this.cells = [0, 1, 2, 3].map(i => { const g = gain(SIDES.both[i]); from.connect(g, i >> 1); g.connect(to, 0, i & 1); return g; });
      this.straight = gain(1); this.cut = gain(0);
      to.connect(this.straight).connect(this.wet);
      this.filter = ctx.createBiquadFilter(); this.filter.type = 'highpass'; this.filter.Q.value = 20 * Math.log10(Math.SQRT1_2);
      this.filter.connect(this.cut).connect(this.wet);
      this.cuts = false; // whether the low cut gets sound
      const pair = node => { const all = ctx.createGain(); all.channelCount = 2; all.channelCountMode = 'explicit'; node.connect(all); const s = split(all); return [0, 1].map(k => { const g = gain(1); s.connect(g, k); return this.glass({fftSize: 2048}, () => [g]); }); };
      this.ins = pair(this.input); this.outs = pair(this.output);
      this.apply();
    }
    /* What goes from each side to each side. */
    get matrix() {
      const {sound, flip, sides, gain} = this.params, k = 10 ** (gain / 20), m = SIDES[sides].map((x, i) => x * FLIPS[flip][i & 1] * k);
      return sound === 'mono' ? [0, 1, 2, 3].map(i => (m[i & 2] + m[i & 2 | 1]) / 2) : m;
    }
    get active() { const p = this.params; return this.on && (p.gain !== 0 || p.lowCut > 10 || p.sound !== 'stereo' || p.flip !== 'off' || p.sides !== 'both'); }
    get widens() { return this.engaged && this.either(['left', 'right'].includes(this.params.flip) && this.params.sound !== 'mono', 'flip', 'sound'); }
    get tail() { return .1; }
    settle() { if (this.cells) this.apply(); super.settle(); }
    apply() {
      if (!this.cells) return; // still being made
      const {ctx, params: p} = this, on = p.lowCut > 10, wants = on || !!this.moved?.has('lowCut');
      this.matrix.forEach((v, i) => { const {gain} = this.cells[i]; if (gain.aimed !== v) this.aim(gain, v); });
      if (wants && !this.cuts) { this.cuts = true; this.join.connect(this.filter); }
      if (!wants && this.cuts) { DAW.forget(this.later); this.later = DAW.after(ctx, .3, () => { this.later = null; if (this.cuts && this.params.lowCut <= 10 && !this.moved?.has('lowCut')) { this.cuts = false; this.join.disconnect(this.filter); } }); }
      if (this.filter.frequency.aimed !== p.lowCut) this.aim(this.filter.frequency, p.lowCut);
      this.aim(this.straight.gain, on ? 0 : 1); this.aim(this.cut.gain, on ? 1 : 0);
    }
    dispose() { super.dispose(); DAW.forget(this.later); }
  });
}
