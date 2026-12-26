'use strict';
/* Reverb: convolution with a room made from noise. */
DAW.registerEffect(class Reverb extends DAW.ParamEffect {
  static type = 'reverb';
  static label = 'Reverb';
  static schema = [
    {id: 'kind', label: 'Space', def: 'hall', options: [['room', 'Room'], ['hall', 'Hall'], ['plate', 'Plate']]},
    {id: 'decay', label: 'Decay', def: 2.2, min: .2, max: 10, curve: 'log', unit: 's'},
    {id: 'predelay', label: 'Pre-delay', def: .015, min: 0, max: .2, unit: 's'},
    {id: 'bright', label: 'Brightness', def: 6000, min: 800, max: 18000, curve: 'log', unit: 'Hz'},
    {id: 'lowCut', label: 'Low cut', def: 120, min: 20, max: 800, curve: 'log', unit: 'Hz'},
    {id: 'width', label: 'Width', def: 1, min: 0, max: 1, unit: '%'},
    {id: 'mix', label: 'Mix', def: .25, min: 0, max: 1, unit: '%'}
  ];
  static presets = [
    ['Hall', {}],
    ['Small room', {kind: 'room', decay: .5, predelay: 0, bright: 7000, lowCut: 150, mix: .2}],
    ['Drum room', {kind: 'room', decay: .9, predelay: .004, bright: 9000, lowCut: 200, mix: .18}],
    ['Vocal plate', {kind: 'plate', decay: 1.6, predelay: .03, bright: 9500, lowCut: 220, mix: .22}],
    ['Bright plate', {kind: 'plate', decay: 2.8, predelay: .01, bright: 15000, lowCut: 300, mix: .25}],
    ['Cathedral', {kind: 'hall', decay: 6.5, predelay: .04, bright: 4200, lowCut: 160, mix: .35}],
    ['Endless wash', {kind: 'hall', decay: 10, predelay: .06, bright: 3000, lowCut: 250, mix: .6}],
    ['Air for the master', {kind: 'room', decay: .7, predelay: .008, bright: 12000, lowCut: 400, mix: .07}]
  ];
  constructor(ctx) {
    super(ctx);
    const gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
    this.through = gain(1); this.send = gain(0);
    this.wait = DAW.stereo(ctx.createDelay(.25));
    this.cut = ctx.createBiquadFilter(); this.cut.type = 'highpass'; this.cut.Q.value = -3;
    this.body.connect(this.through).connect(this.wet);
    this.body.connect(this.wait).connect(this.cut); // -> room -> send
    // width: how much each side of the room is mixed into the other
    const split = ctx.createChannelSplitter(2), join = ctx.createChannelMerger(2);
    this.rooms = new DAW.Rooms(ctx, false);
    this.rooms.output.channelCount = 2; this.rooms.output.channelCountMode = 'explicit';
    this.cut.connect(this.rooms.input);
    this.rooms.output.connect(split);
    this.same = [gain(1), gain(1)]; this.cross = [gain(0), gain(0)];
    for (const i of [0, 1]) {
      split.connect(this.same[i], i); this.same[i].connect(join, 0, i);
      split.connect(this.cross[i], i); this.cross[i].connect(join, 0, 1 - i);
    }
    join.connect(this.send).connect(this.wet);
    this.apply();
  }
  apply() {
    const p = this.params, m = p.mix, x = (1 - p.width) / 2;
    this.aim(this.through.gain, Math.min(1, 2 - 2 * m)); // dry stays full up to half way
    this.aim(this.send.gain, Math.min(1, 2 * m));
    this.aim(this.wait.delayTime, p.predelay);
    this.aim(this.cut.frequency, p.lowCut);
    for (const i of [0, 1]) { this.aim(this.same[i].gain, 1 - x); this.aim(this.cross[i].gain, x); }
    const shape = [p.kind, p.decay, p.bright].join();
    if (shape === this.shape) return;
    this.shape = shape;
    if (this.ctx.ahead !== undefined) { this.build(); return; }
    clearTimeout(this.timer);
    if (this.impulse) this.timer = setTimeout(() => this.build(), 90); else this.build(); // wait until a knob rests
  }
  build() {
    this.impulse = DAW.roomImpulse(this.ctx, this.params);
    this.rooms.change(this.impulse);
  }
  get active() { return this.on && this.params.mix > 0; }
  get widens() { return this.engaged; }
  get tail() { const {predelay, decay} = this.params; return predelay + decay * 1.1 + .1; }
  dispose() { super.dispose(); clearTimeout(this.timer); }
});
/* A stereo impulse that falls 60 dB in `decay` seconds and loses its highs as it goes. */
DAW.roomImpulse = (ctx, {kind, decay, bright}) => {
  const sr = ctx.sampleRate, n = Math.ceil(sr * (decay * 1.1 + .05)), buf = ctx.createBuffer(2, n, sr);
  let seed = 7;
  const noise = () => { seed = seed * 16807 % 2147483647; return seed / 1073741823.5 - 1; };
  const rise = {room: .004, hall: .035, plate: .001}[kind], fall = Math.log(1000) / decay / sr;
  let power = 0;
  for (let c = 0; c < 2; c++) {
    const d = buf.getChannelData(c);
    let a = 0, b = 0, k = 0;
    for (let i = 0; i < n; i++) {
      if (i % 64 === 0) k = 1 - Math.exp(-2 * Math.PI * Math.max(400, bright * (1 - .7 * i / n)) / sr);
      a += k * (noise() - a); b += k * (a - b);
      d[i] = b * Math.exp(-fall * i) * Math.min(1, i / (rise * sr));
    }
    // the first echoes off the walls, at different times on each side
    if (kind !== 'plate') {
      const far = kind === 'room' ? 1 : 2.6, loud = Math.sqrt(k) * (kind === 'room' ? 1.6 : .9);
      [3.1, 5.3, 7.9, 11.7, 14.9, 19.3, 24.1].forEach((ms, j) => { const at = Math.round((ms + c * (1.3 + j * .37)) * far / 1000 * sr); if (at < n) d[at] += loud * .8 ** j * (j % 2 ? -1 : 1); });
    }
    for (let i = Math.floor(n * .9), e = n - i, j = i; j < n; j++) d[j] *= (n - j) / e;
    for (const x of d) power += x * x / 2;
  }
  const g = 1 / Math.sqrt(power); // as loud as what goes in, whatever the size
  for (let c = 0; c < 2; c++) { const d = buf.getChannelData(c); for (let i = 0; i < n; i++) d[i] *= g; }
  return buf;
};
