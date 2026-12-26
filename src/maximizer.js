'use strict';
/* Maximizer: turns a whole song up and keeps its peaks under a ceiling. It belongs last in a chain, and goes there when it is added. The limiting itself is in
   limiter.js, and the editor in maximizer-view.js.

   What comes in is turned up so far that the ceiling is at 1, where the limiter works, and is turned back down to the ceiling after it. The settings go along with the sound,
   as four more channels, so they can be automated like any other. Whatever Look-ahead says, the sound comes out about 10 ms late, so that turning it moves nothing. */
{
  const lin = db => 10 ** (db / 20), KINDS = ['clean', 'balanced', 'punchy'];

  DAW.registerEffect(class Maximizer extends DAW.ParamEffect {
    static type = 'maximizer';
    static label = 'Maximizer';
    static last = true; // where it goes in a chain when it is added, and what is added later goes before it
    static schema = [
      {id: 'kind', label: 'Character', def: 'balanced', options: [['clean', 'Clean'], ['balanced', 'Balanced'], ['punchy', 'Punchy']]},
      {id: 'gain', label: 'Loudness', def: 0, min: -12, max: 24, unit: 'dB', bipolar: true},
      {id: 'ceiling', label: 'Ceiling', def: -1, min: -12, max: 0, unit: 'dB'},
      {id: 'ahead', label: 'Look-ahead', def: .004, min: 0, max: .008, unit: 's', none: 'None'},
      {id: 'release', label: 'Release', def: .09, min: .01, max: 1, curve: 'log', unit: 's'},
      {id: 'link', label: 'Link L/R', def: 1, min: 0, max: 1, unit: '%'}
    ];
    static presets = [
      ['Only catch peaks', {}],
      ['Gentle master', {kind: 'clean', gain: 3, ahead: .006, release: .2}],
      ['Balanced master', {gain: 5}],
      ['Loud and dense', {gain: 9, release: .05}],
      ['Punchy master', {kind: 'punchy', gain: 6, release: .07}],
      ['Acoustic and open', {kind: 'clean', gain: 2, ahead: .008, release: .35}],
      ['Electronic, hard and loud', {kind: 'punchy', gain: 10, ahead: .0015, release: .03}],
      ['Wide stereo', {gain: 5, link: .5}],
      ['Safe for MP3 and AAC', {gain: 5, ceiling: -2}],
      ['Drums hit harder', {kind: 'punchy', gain: 5, ahead: .0005, release: .04, link: .7}],
      ['Rough edge, no look-ahead', {kind: 'punchy', gain: 6, ahead: 0, release: .02}]
    ];
    goal = 'stream'; // the loudness `Set to goal` is after, see DAW.GOALS
    same = false;    // turned back down by as much as Loudness turns up, to hear what the limiting does. Only for listening, so it is not saved
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; };
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit';
      this.past = new DAW.Wire(ctx, this.dry); // what goes past it has to come as late
      this.input.disconnect(this.dry);
      this.drive = gain(1); this.level = gain(1); this.level.connect(this.wet);
      this.set_ = [.09, .004, 1, 1].map(v => { const c = ctx.createConstantSource(); c.offset.value = c.offset.aimed = v; c.start(); return c; });
      this.off = this.glass({fftSize: 4096}, () => [this.meters?.[0]], true); this.high = this.glass({fftSize: 4096}, () => [this.meters?.[1]], true);
      if (DAW.limiter.state(ctx) === null) { // for a moment, the sound goes straight on
        this.body.connect(this.wet);
        DAW.limiter.load(ctx).then(() => { if (!this.gone) { this.body.disconnect(this.wet); this.build(); this.apply(); this.settle(); } });
      } else this.build();
      this.usePreset(this.constructor.presets[0]);
    }
    build() {
      const {ctx} = this, split = ctx.createChannelSplitter(2), join = ctx.createChannelMerger(6), apart = ctx.createChannelSplitter(4), both = ctx.createChannelMerger(2), {node, stop} = DAW.limiter.node(ctx);
      this.body.connect(this.drive).connect(split);
      for (const c of [0, 1]) { split.connect(join, c, c); apart.connect(both, c, c); }
      this.set_.forEach((s, i) => s.connect(join, 0, i + 2));
      join.connect(node); node.connect(apart); both.connect(this.level);
      this.meters = [2, 3].map(c => { const g = ctx.createGain(); apart.connect(g, c); return g; });
      this.stop = stop;
      for (const g of [this.off, this.high]) g.move();
    }
    get latency() { return DAW.limiter.latency(this.ctx); }
    get tail() { return .2 + this.latency * 2; }
    get warmth() { return .05 + this.latency * 2; }
    get heft() { return ''; }
    apply() {
      if (!this.set_) return; // still being made
      const {ctx, params: p} = this;
      this.past.set(this.input, this.latency);
      this.aim(this.drive.gain, lin(p.gain - p.ceiling));
      this.aim(this.level.gain, lin(p.ceiling - (this.same ? p.gain : 0)));
      [p.release, p.ahead, p.link].forEach((v, i) => this.aim(this.set_[i].offset, v));
      DAW.put(ctx, this.set_[3].offset, KINDS.indexOf(p.kind));
    }
    hearSame(on) { this.same = on; this.apply(); }
    /* What it takes off and how high the peaks come in, over the last `seconds`, in decibels: [taken, peak]. */
    now(seconds = .05) {
      if (!this.meters) return [0, -120];
      const n = Math.min(4096, Math.ceil(seconds * this.ctx.sampleRate)), wave = this.wave ??= new Float32Array(4096);
      return [this.off, this.high].map((glass, k) => {
        glass.node.getFloatTimeDomainData(wave);
        let top = 0; for (let i = 4096 - n; i < 4096; i++) if (wave[i] > top) top = wave[i];
        return k ? 20 * Math.log10(top + 1e-6) + this.params.ceiling : -20 * Math.log10(Math.max(1e-4, 1 - top));
      });
    }
    get reduction() { return this.used && this.plugged ? -this.now()[0] : 0; }
    toJSON() { return {...super.toJSON(), goal: this.goal}; }
    fromJSON(d) { if (['open', 'stream', 'loud'].includes(d.goal)) this.goal = d.goal; super.fromJSON(d); }
    dispose() { super.dispose(); this.gone = true; this.stop?.(); for (const s of this.set_) s.stop(); }
  });
}
