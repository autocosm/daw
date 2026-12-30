'use strict';
/* Advanced Reverb: a room whose every frequency can ring for as long as you like. Its editor is in space-view.js.

   Like the simple Reverb it is a convolution, but the room it plays is made here from its settings (DAW.spaceImpulse): the first echoes off the
   walls of a box, how thick and how fast the rest builds up, and a decay time for each frequency. All of that is in the recording of the room and
   costs nothing while it plays, so however it is set, it takes about as much work as a simple reverb of the same length.
   Changing one of those settings makes a new room, and the old one rings out.

   Around the room are parts that act at once: pre-delay, thickness (a little overdrive on the way in), movement, an equalizer for what
   comes out, width, Duck and Freeze. Each is only there while it does something. */
{
  const {clamp} = DAW, FLAT = 20 * Math.log10(Math.SQRT1_2), LONGEST = 16; // seconds
  const NOTES = [['0', 0], ['1/128', 1 / 32], ['1/64', 1 / 16], ['1/32 trip', 1 / 12], ['1/32', .125], ['1/16 trip', 1 / 6], ['1/16', .25], ['1/8 trip', 1 / 3], ['1/16 dot', .375], ['1/8', .5], ['1/8 dot', .75], ['1/4', 1], ['1/2', 2]], names = NOTES.map(n => n[0]);
  const free = p => p.sync === 'free', tempo = p => p.sync === 'tempo', cut = p => p.shape !== 'open';
  // the bands that set how long each frequency rings, and those of the equalizer: [kind, frequency]
  const RINGS = [['lowshelf', 120], ['bell', 300], ['bell', 800], ['bell', 2000], ['bell', 5000], ['highshelf', 9000]];
  const POST = [['lowcut', 20], ['lowshelf', 150], ['bell', 400], ['bell', 1200], ['bell', 3500], ['highshelf', 8000], ['highcut', 20000]];
  const freq = (id, label, def, when) => ({id, label, def, min: 20, max: 20000, curve: 'log', unit: 'Hz', hidden: true, when});
  const q = (id, label, when) => ({id, label, def: 1, min: .2, max: 12, curve: 'log', unit: 'q', hidden: true, when});

  // ---------- making the room
  const {fft} = DAW;
  const STYLE = { // where the highs begin to die sooner, the longest highs (Hz), how strong the first echoes are, how fast it builds up
    natural: {soft: 5200, top: 15000, early: 1, rise: 1},
    vintage: {soft: 4200, top: 8500, early: .55, rise: .6},
    plate: {soft: 8500, top: 17000, early: 0, rise: .04},
    spring: {soft: 3600, top: 5200, early: 0, rise: .04}
  };
  /* How many times longer than Decay a frequency rings because of the bands. */
  const bandsAt = (p, f) => {
    let x = 0;
    RINGS.forEach(([kind], i) => {
      const v = p['band' + (i + 1)];
      if (v === 1) return;
      const r = f / p['bandFreq' + (i + 1)];
      x += Math.log2(v) / (1 + (kind === 'lowshelf' ? r ** 4 : kind === 'highshelf' ? r ** -4 : (p['bandQ' + (i + 1)] * (r - 1 / r)) ** 2));
    });
    return 2 ** x;
  };
  /* Seconds in which a frequency falls by 60 decibels. */
  const decayAt = (p, f) => {
    const s = STYLE[p.kind], soft = s.soft * 4 ** p.bright;
    return clamp(p.decay * bandsAt(p, f) * (p.kind === 'plate' ? 1 - .25 / (1 + (f / 160) ** 2) : 1 + .12 / (1 + (f / 250) ** 2)) / (1 + (f / soft) ** 1.6 * .6), .03, LONGEST);
  };
  /* How loud a frequency is at the start. */
  const colorAt = (p, f) => { const top = Math.min(20000, STYLE[p.kind].top * 1.8 ** p.bright); return 1 / Math.sqrt(1 + (f / top) ** 6) / Math.sqrt(1 + (35 / Math.max(f, 1)) ** 4) * (1 + (f / 900) ** 2) ** (.09 * p.bright); };

  let seed = 1;
  const chance = () => { seed ^= seed << 13; seed ^= seed >>> 17; seed ^= seed << 5; return (seed >>> 0) / 4294967296; };
  /* Noise in which every frequency dies away in its own time. The real and the imaginary part of one transform are the two sides. */
  const wash = DAW.wash = (n, sr, out, color, decay, from) => {
    if (from) seed = from; // the same noise each time
    const N = sr > 60000 ? 2048 : 1024, hop = N / 2, re = new Float32Array(N), im = new Float32Array(N), level = new Float32Array(hop + 1), fall = new Float32Array(hop + 1), shape = Float32Array.from({length: N}, (_, i) => Math.sin(Math.PI * (i + .5) / N));
    for (let k = 1; k < hop; k++) { const f = k * sr / N; level[k] = color(f); fall[k] = 10 ** (-3 * hop / sr / decay(f)); }
    const [a, b] = out;
    let top = hop - 1;
    for (let at = -hop; at < n; at += hop) {
      re.fill(0); im.fill(0);
      while (top > 1 && level[top] < 2e-6) top--;
      for (let k = 1; k <= top; k++) {
        const v = level[k] * 2;
        re[k] = (chance() - .5) * v; im[k] = (chance() - .5) * v; re[N - k] = (chance() - .5) * v; im[N - k] = (chance() - .5) * v;
        if (at >= 0) level[k] *= fall[k];
      }
      fft(re, im);
      for (let i = Math.max(0, -at), end = Math.min(N, n - at); i < end; i++) { a[at + i] += re[i] * shape[i]; b[at + i] += im[i] * shape[i]; }
    }
  };
  /* Springs: a wave runs up and down each of them, and its highs arrive later every time. Worked out for all frequencies at once. */
  const springs = (p, n, sr, out) => {
    const N = 2 ** Math.ceil(Math.log2(n)), re = new Float32Array(N), im = new Float32Array(N), T = .022 + .05 * p.size, edge = STYLE.spring.top * 1.35 ** p.bright;
    const lines = [[T, T * 1.173], [T * 1.071, T * 1.262]];
    for (let k = 1, half = N / 2; k < half; k++) {
      const f = k * sr / N, r = f / edge, v = colorAt(p, f) / Math.sqrt(1 + r ** 14);
      if (v < 1e-5) break;
      const D = decayAt(p, f), h = [0, 0, 0, 0];
      lines.forEach((pair, c) => { for (const t of pair) {
        const late = t * (1 + 1.5 * r * r), g = 10 ** (-3 * late / D), a = -2 * Math.PI * t * (f + .5 * f * r * r), x = Math.cos(a), y = Math.sin(a), hx = Math.cos(a / 2) * v, hy = Math.sin(a / 2) * v, dr = 1 + g * x, di = g * y, d = dr * dr + di * di; // half a way, then there and back again and again, turned over each time
        h[2 * c] += (hx * dr + hy * di) / d; h[2 * c + 1] += (hy * dr - hx * di) / d;
      } });
      const [lr, li, rr, ri] = h, m = N - k;
      re[k] = lr - ri; im[k] = li + rr; re[m] = lr + ri; im[m] = rr - li;
    }
    fft(re, im);
    for (let i = 0; i < n; i++) { out[0][i] += re[i]; out[1][i] += im[i]; }
  };
  /* The first echoes in a box-shaped room: the sound source mirrored in every wall, and mirrored again. */
  const walls = (p, n, sr, out) => {
    const L = 3.2 * 18 ** p.size, W = L * .72, H = Math.max(2.5, L * .43), far = (.12 + .62 * p.distance) * L, ear = [W * .47, L * .5 - far / 2, Math.min(1.7, H / 2)], from = [W * .56, L * .5 + far / 2, Math.min(1.9, H * .6)], list = [], direct = Math.hypot(...ear.map((v, i) => v - from[i]));
    for (let x = -2; x <= 2; x++) for (let y = -2; y <= 2; y++) for (let z = -1; z <= 1; z++) {
      const times = Math.abs(x) + Math.abs(y) + Math.abs(z);
      if (!times || times > 3) continue;
      const at = [[x, W], [y, L], [z, H]].map(([k, size], i) => k * size + (k % 2 ? size - from[i] : from[i]) - ear[i]), r = Math.hypot(...at);
      list.push({t: (r - direct) / 343, level: .78 ** times / r * (z && times === 1 ? .7 : 1), side: at[0] / r, times});
    }
    list.sort((a, b) => a.t - b.t);
    if (p.kind === 'vintage') list.splice(14);
    const cutoff = 9000 * 2.2 ** p.bright;
    for (const e of list) for (const c of [0, 1]) {
      const at = Math.round((.0008 + e.t + (c ? -1 : 1) * e.side * .0003) * sr), level = e.level * Math.sqrt((1 + (c ? 1 : -1) * e.side * .85) / 2), keep = Math.exp(-2 * Math.PI * cutoff / e.times ** .7 / sr);
      let v = level * (1 - keep) * (e.times % 2 ? 1 : -1);
      for (let i = 0; i < 40; i++, v *= keep) if (at + i >= 0 && at + i < n) out[c][at + i] += v;
    }
  };
  const energy = out => { let sum = 0; for (const d of out) for (let i = 0; i < d.length; i++) sum += d[i] * d[i]; return sum / 2 || 1; };
  /* How long the recording of the room is. */
  const lengthOf = (p, hold) => {
    if (cut(p)) return hold + .015;
    let most = 0;
    for (let f = 30; f < 18000; f *= 1.25) most = Math.max(most, decayAt(p, f) * (1 + Math.log10(colorAt(p, f)) / 3));
    return Math.min(LONGEST, most * .94 + .06);
  };
  /* The room as a stereo recording, as loud on the whole as what goes in. `hold` is the time that a gated or reversed room lasts. */
  const kept = new Map();
  DAW.spaceImpulse = (ctx, p, hold) => {
    const sr = ctx.sampleRate, key = [sr, p.kind, p.shape, p.size, p.decay, p.distance, p.density, p.bright, cut(p) && hold, ...RINGS.flatMap((_, i) => { const n = i + 1; return p['band' + n] === 1 ? [''] : [p['band' + n], p['bandFreq' + n], p['bandQ' + n]]; })].join();
    if (kept.has(key)) { const had = kept.get(key); kept.delete(key); kept.set(key, had); return had; }
    const n = Math.ceil(lengthOf(p, hold) * sr), late = [new Float32Array(n), new Float32Array(n)], s = STYLE[p.kind];
    seed = 20251;
    if (p.kind === 'spring') {
      springs(p, n, sr, late);
      const soft = [new Float32Array(n), new Float32Array(n)], much = p.density ** 1.5 * .7;
      if (much > .01) { wash(n, sr, soft, f => colorAt(p, f), f => decayAt(p, f)); const k = much * Math.sqrt(energy(late) / energy(soft)); late.forEach((d, c) => { for (let i = 0; i < n; i++) d[i] += soft[c][i] * k; }); }
    } else wash(n, sr, late, f => colorAt(p, f), f => decayAt(p, f));
    // thin rooms start as single echoes, which get closer together until they run into one another
    const thin = 1 - p.density, mixed = (p.kind === 'plate' ? .03 : .02 + .13 * p.size) * thin * (p.kind === 'vintage' ? 1.6 : 1), grain = .0011;
    if (p.kind !== 'spring' && thin > .1) for (const d of late) {
      const end = Math.min(n, Math.round(mixed * sr)), gate = new Float32Array(end), w = Math.round(grain * sr), wide = grain * (1 + 9 * thin);
      for (let t = 0; t < mixed; ) {
        const gap = wide + (grain - wide) * t / mixed, at = Math.round(t * sr), level = Math.sqrt(gap / grain);
        for (let i = 0; i < w && at + i < end; i++) gate[at + i] = Math.max(gate[at + i], level * Math.sin(Math.PI * i / w));
        t += gap * (.55 + .9 * chance());
      }
      for (let i = 0, soft = .3 * end; i < end; i++) { const blend = Math.min(1, (end - i) / soft); d[i] *= gate[i] * blend + 1 - blend; }
    }
    // the build-up
    const rise = (.002 + .085 * p.size * (.12 + .88 * p.distance ** 1.3)) * s.rise;
    for (const d of late) for (let i = 0, end = Math.min(n, Math.ceil(rise * 4 * sr)); i < end; i++) d[i] *= 1 - Math.exp(-((i / sr / rise) ** 1.4));
    // the first echoes: strong when you stand close
    if (s.early) {
      const early = [new Float32Array(n), new Float32Array(n)];
      walls(p, n, sr, early);
      const part = s.early * (.62 - .54 * p.distance) * (.65 + .35 * p.size), a = Math.sqrt(part / energy(early)), b = Math.sqrt((1 - part) / energy(late));
      late.forEach((d, c) => { for (let i = 0; i < n; i++) d[i] = d[i] * b + early[c][i] * a; });
    }
    const ends = Math.min(n, Math.round((cut(p) ? .015 : .04 + n / sr * .1) * sr));
    for (const d of late) for (let i = 0; i < ends; i++) d[n - ends + i] *= .5 + .5 * Math.cos(Math.PI * i / ends);
    if (p.shape === 'reverse') for (const d of late) { d.reverse(); for (let i = 0, m = Math.min(n, Math.round(.004 * sr)); i < m; i++) d[n - 1 - i] *= i / m; }
    const buffer = ctx.createBuffer(2, n, sr), g = 1 / Math.sqrt(energy(late));
    late.forEach((d, c) => { for (let i = 0; i < n; i++) d[i] *= g; buffer.copyToChannel(d, c); });
    kept.set(key, buffer);
    let size = 0;
    for (const [k, b] of [...kept].reverse()) { size += b.length; if (size > 30 * sr) kept.delete(k); } // the last few, because a print or an export asks for the same again
    kept.set(key, buffer);
    return buffer;
  };

  // ---------- the effect
  const TANK = [.1273, .1627, .2111, .2689], HELD = TANK.reduce((a, b) => a + b);
  DAW.registerEffect(class Space extends DAW.ParamEffect {
    static type = 'space';
    static label = 'Advanced Reverb';
    static short = 'Adv. Reverb';
    static RINGS = RINGS;
    static POST = POST;
    static schema = [
      {id: 'kind', label: 'Style', def: 'natural', options: [['natural', 'Natural'], ['vintage', 'Vintage'], ['plate', 'Plate'], ['spring', 'Spring']]},
      {id: 'shape', label: 'Tail', def: 'open', options: [['open', 'Open'], ['gated', 'Gated'], ['reverse', 'Reverse']]},
      {id: 'sync', label: 'Timing', def: 'free', options: [['free', 'Free'], ['tempo', 'Tempo']]},
      {id: 'freeze', label: 'Hold', def: 'off', options: [['off', 'Off'], ['on', 'Freeze']]},
      {id: 'size', label: 'Size', def: .55, min: 0, max: 1, unit: '%'},
      {id: 'decay', label: 'Decay', def: 2.4, min: .2, max: 12, curve: 'log', unit: 's'},
      {id: 'predelay', label: 'Pre-delay', def: .02, min: 0, max: .5, unit: 's', when: free},
      {id: 'preNote', label: 'Pre-delay', def: 2, min: 0, max: NOTES.length - 2, step: 1, names, when: tempo},
      {id: 'hold', label: 'Length', def: .35, min: .06, max: 2, curve: 'log', unit: 's', when: p => cut(p) && free(p)},
      {id: 'holdNote', label: 'Length', def: 9, min: 1, max: NOTES.length - 1, step: 1, names, when: p => cut(p) && tempo(p)},
      {id: 'distance', label: 'Distance', def: .4, min: 0, max: 1, unit: '%'},
      {id: 'density', label: 'Thickness', def: .6, min: 0, max: 1, unit: '%'},
      {id: 'bright', label: 'Brightness', short: 'Bright', def: 0, min: -1, max: 1, unit: '%', bipolar: true},
      {id: 'motion', label: 'Movement', short: 'Motion', def: .15, min: 0, max: 1, unit: '%'},
      {id: 'width', label: 'Width', def: 1, min: 0, max: 1.5, unit: '%'},
      {id: 'duck', label: 'Duck', def: 0, min: 0, max: 1, unit: '%'}, // the reverb steps back while the sound itself plays
      {id: 'mix', label: 'Mix', def: .25, min: 0, max: 1, unit: '%'},
      ...RINGS.flatMap(([kind, f], i) => { const n = i + 1, on = p => p['band' + n] !== 1; return [
        {id: 'band' + n, label: `Decay ${n}`, def: 1, min: .25, max: 4, curve: 'log', unit: '%', hidden: true},
        freq('bandFreq' + n, `Decay ${n} frequency`, f, on), ...kind === 'bell' ? [q('bandQ' + n, `Decay ${n} Q`, on)] : []]; }),
      ...POST.flatMap(([kind, f], i) => { const n = i + 1, ends = kind.endsWith('cut'), on = p => p['eqGain' + n] !== 0; return [
        ...ends ? [] : [{id: 'eqGain' + n, label: `EQ ${n} gain`, def: 0, min: -18, max: 18, unit: 'dB', bipolar: true, hidden: true}],
        freq('eqFreq' + n, `EQ ${n} ${kind === 'lowcut' ? 'low cut' : kind === 'highcut' ? 'high cut' : 'frequency'}`, f, ends ? undefined : on), ...kind === 'bell' ? [q('eqQ' + n, `EQ ${n} Q`, on)] : [],
        ends ? {id: 'eqSlope' + n, label: `EQ ${n} slope`, def: 12, options: [[12, '12 dB'], [24, '24 dB']], hidden: true, when: p => p['eqFreq' + n] !== f}
          : {id: 'eqPlace' + n, label: `EQ ${n} on`, def: 'both', options: [['both', 'Both'], ['mid', 'Mid'], ['side', 'Side']], hidden: true, when: on}]; })
    ];
    static presets = [
      ['Concert hall', {}],
      ['Vocal chamber', {size: .3, decay: 1.5, predelay: .035, distance: .3, density: .7, mix: .2, band1: .6, bandFreq1: 200, eqFreq1: 180, eqGain5: 2, eqFreq5: 4500}],
      ['Vocal plate', {kind: 'plate', size: .4, decay: 1.9, predelay: .03, density: .8, bright: .25, mix: .2, band1: .55, bandFreq1: 250, eqFreq1: 200, duck: .25}],
      ['Drum room', {size: .25, decay: .7, predelay: 0, distance: .15, density: .75, mix: .22, band1: .7, eqFreq1: 90}],
      ['Gated snare', {kind: 'plate', shape: 'gated', decay: 4, hold: .28, predelay: .004, density: 1, bright: .35, mix: .35, motion: 0, eqFreq1: 150}],
      ['Eighties hall', {kind: 'vintage', size: .7, decay: 3.6, motion: .55, density: .4, mix: .3, band6: .6, bandFreq6: 5000}],
      ['Guitar spring', {kind: 'spring', size: .4, decay: 2.2, density: .25, motion: 0, mix: .3, predelay: 0, eqFreq1: 120}],
      ['Dark cathedral', {size: 1, decay: 7.5, predelay: .05, distance: .75, bright: -.45, mix: .35, band1: .75, eqGain4: -2.5, eqFreq4: 900, eqFreq1: 80}],
      ['Shimmering tail', {size: .8, decay: 5, bright: .5, motion: .5, distance: .6, mix: .3, band6: 2.2, bandFreq6: 6000, band1: .4, bandFreq1: 300, eqFreq1: 300}],
      ['Low bloom', {size: .75, decay: 2.6, distance: .6, mix: .3, band1: 2.4, bandFreq1: 160, band5: .5, bandFreq5: 4000, eqFreq7: 9000}],
      ['In time, out of the way', {sync: 'tempo', preNote: 4, size: .6, decay: 2.8, duck: .8, mix: .4, eqFreq1: 220}],
      ['Backwards', {shape: 'reverse', sync: 'tempo', holdNote: 11, preNote: 0, size: .7, decay: 3, density: .9, mix: .45, eqFreq1: 180}],
      ['Wide sides, clear middle', {size: .65, decay: 2.4, width: 1.35, mix: .28, eqGain4: -6, eqFreq4: 1100, eqQ4: .6, eqPlace4: 'mid', eqGain6: 3, eqPlace6: 'side'}],
      ['Glue for the mix', {size: .35, decay: .9, distance: .5, predelay: .008, density: .9, motion: 0, mix: .08, eqFreq1: 250, eqFreq7: 11000}],
      ['Endless pad', {size: 1, decay: 9, predelay: .08, distance: 1, density: .9, motion: .7, bright: -.2, mix: .55, eqFreq1: 160}]
    ];
    constructor(ctx) {
      super(ctx);
      const gain = v => this.gain(v), two = n => { n.channelCount = 2; n.channelCountMode = 'explicit'; return n; };
      this.clock = {beat: .5, t0: 0, pos: 0};
      two(this.body);
      this.through = gain(1); this.send = gain(0); this.back = two(gain(1));
      this.body.connect(this.through).connect(this.wet);
      this.door = gain(1); // closed while frozen
      this.wait = DAW.stereo(ctx.createDelay(1)); this.wait.delayTime.value = .02;
      const mono = gain(.25), sum = two(gain(1)), straight = gain(.75); // a sound on one side is heard from the whole room
      mono.channelCount = 1; mono.channelCountMode = 'explicit';
      this.hot = gain(1); // from here to `sum` by way of the overdrive, while there is any
      this.body.connect(this.door).connect(this.wait).connect(this.hot);
      this.hot.connect(straight).connect(sum); this.hot.connect(mono).connect(sum);
      this.warm = {straight, mono};
      this.rooms = new DAW.Rooms(ctx, false);
      sum.connect(this.rooms.input);
      this.room = two(gain(1)); this.rooms.output.connect(this.room);
      this.plain = two(gain(1)); this.air = two(gain(1)); // without and with the moving voices
      this.heard = two(gain(1)); // the room, and what Freeze holds of it
      this.room.connect(this.heard).connect(this.plain).connect(this.air);
      // the equalizer: the low and high cut for both, the rest apart for what both sides share and what they do not
      this.pre = gain(1); this.air.connect(this.pre);
      this.rows = {cut: {from: this.pre, to: gain(1)}, mid: {from: gain(1), to: gain(1)}, side: {from: gain(1), to: gain(1)}};
      const split = ctx.createChannelSplitter(2), l = gain(1), r = gain(1), join = ctx.createChannelMerger(2);
      this.rows.cut.to.connect(split);
      split.connect(l, 0); split.connect(r, 1);
      for (const [row, sign] of [[this.rows.mid, 1], [this.rows.side, -1]]) { const half = gain(.5), other = gain(.5 * sign); l.connect(half).connect(row.from); r.connect(other).connect(row.from); }
      this.wide = gain(1); this.rows.side.to.connect(this.wide);
      const minus = gain(-1), left = gain(1), right = gain(1);
      this.rows.mid.to.connect(left); this.rows.mid.to.connect(right); this.wide.connect(left); this.wide.connect(minus).connect(right);
      left.connect(join, 0, 0); right.connect(join, 0, 1);
      join.connect(this.back).connect(this.send).connect(this.wet);
      for (const row of Object.values(this.rows)) { row.list = []; row.from.connect(row.to); }
      this.look = this.glass({fftSize: 4096, smoothingTimeConstant: .8}, () => [this.back]);
      this.apply();
    }
    gain(v) { const g = this.ctx.createGain(); g.gain.value = v; return g; }
    get active() { return this.on && this.params.mix > 0; }
    get widens() { return this.engaged && this.either(this.params.width > 0, 'width'); }
    get frozen() { return this.params.freeze === 'on'; }
    get tail() {
      const p = this.params;
      if (this.on && !this.hushed && (this.frozen || this.moved?.has('freeze'))) return 3600; // it holds until somebody lets go
      return this.times.wait + lengthOf(p, this.times.hold) + (this.tank ? p.decay * 1.5 : 0) + .15 + 2 / p.eqFreq1;
    }
    /* The engine calls this when the tempo changes, when playback starts, and for a new effect. */
    follow(clock) {
      const moved = !this.placed || clock.t0 !== this.clock.t0 || clock.pos !== this.clock.pos, faster = clock.beat !== this.clock.beat;
      this.clock = clock; this.placed = true;
      if (faster && tempo(this.params)) this.apply();
      if (moved) this.voices?.sweep.align(clock);
    }
    woke() { this.voices?.sweep.restart(this.clock); }

    // ---------- what the settings come to
    /* Seconds before the room answers, and how long a gated or reversed room lasts. */
    get times() {
      const p = this.params, of = (n, t) => tempo(p) ? NOTES[Math.round(p[n])][1] * this.clock.beat : p[t];
      return {wait: Math.min(.99, of('preNote', 'predelay')), hold: clamp(of('holdNote', 'hold'), .06, 4)};
    }
    /* Seconds in which a frequency falls by 60 decibels. */
    decayAt(f) { return decayAt(this.params, f); }
    bandsAt(f) { return bandsAt(this.params, f); }
    /* Whether a setting that has no knob belongs to a band that does something, now or somewhere in the song. */
    uses(id) {
      const p = this.params, n = id.at(-1), main = id.startsWith('band') ? 'band' + n : 'eqGain' + n in p ? 'eqGain' + n : 'eqFreq' + n;
      return p[main] !== this.constructor.schema.find(s => s.id === main).def || !!this.moved?.has(main);
    }
    /* What the equalizer does to a frequency in `row`, mid or side, in decibels. */
    eqDb(f, row = 'mid') {
      const p = this.params, sr = this.ctx.sampleRate;
      let db = 0;
      POST.forEach(([kind, at], i) => {
        const n = i + 1, f0 = p['eqFreq' + n];
        if (kind.endsWith('cut')) { if (f0 !== at) db += DAW.biquadDb(kind === 'lowcut' ? 'highpass' : 'lowpass', f0, 0, Math.SQRT1_2, sr, f) * p['eqSlope' + n] / 12; }
        else if (p['eqGain' + n] && [row, 'both'].includes(p['eqPlace' + n])) db += DAW.biquadDb(kind === 'bell' ? 'peaking' : kind, f0, p['eqGain' + n], p['eqQ' + n] ?? 1, sr, f);
      });
      return db;
    }
    /* Whether the equalizer treats middle and sides differently. */
    get apart() { return POST.some((_, i) => this.params['eqGain' + (i + 1)] && this.params['eqPlace' + (i + 1)] !== 'both'); }

    // ---------- sound
    apply() {
      if (!this.rows) return;
      const p = this.params, m = p.mix, {ctx} = this, {wait, hold} = this.times;
      this.aim(this.through.gain, Math.min(1, 2 - 2 * m)); // dry stays full up to half way
      this.aim(this.send.gain, Math.min(1, 2 * m));
      this.aim(this.wait.delayTime, wait);
      this.aim(this.wide.gain, p.width);
      this.aim(this.door.gain, this.frozen ? 0 : 1);
      this.heat(Math.max(0, p.density - .6) / .4);
      this.move(p.motion);
      this.equalize();
      this.duck();
      this.hold();
      const shape = [p.kind, p.shape, p.size, p.decay, p.distance, p.density, p.bright, cut(p) && hold, ...RINGS.flatMap((_, i) => [p['band' + (i + 1)], p['band' + (i + 1)] !== 1 && [p['bandFreq' + (i + 1)], p['bandQ' + (i + 1)]]])].join();
      if (shape === this.shape) return;
      this.shape = shape;
      clearTimeout(this.timer_);
      if (ctx.ahead !== undefined || !this.impulse || (ctx instanceof OfflineAudioContext && !ctx.currentTime)) this.build();
      else this.timer_ = setTimeout(() => this.build(), 90); // wait until a knob rests
    }
    build() {
      const next = DAW.spaceImpulse(this.ctx, this.params, this.times.hold);
      if (next === this.impulse) return;
      this.impulse = next;
      this.rooms.change(next);
    }
    dispose() { super.dispose(); clearTimeout(this.timer_); for (const job of [this.deaf, this.calm, this.melted]) DAW.forget(job); this.drop(); this.still(); this.melt(); }
    /* Whether something may be taken out: nobody plays automation, which could need it again. */
    spare(id) { return this.ctx.ahead === undefined && !this.moved?.has(id); }
    /* Overdrive on the way into the room, for the upper part of Thickness. */
    heat(much) {
      if (much > 0 && !this.drive) {
        const {ctx} = this, into = this.gain(.05), bend = ctx.createWaveShaper(), back = this.gain(20), {straight, mono} = this.warm;
        bend.curve = Float32Array.from({length: 4097}, (_, i) => Math.tanh(4 * (i / 2048 - 1)));
        this.hot.disconnect(); this.hot.connect(into).connect(bend).connect(back); back.connect(straight); back.connect(mono);
        this.drive = {into, back};
      }
      const k = .2 * 9 ** much;
      if (!this.drive || this.k === k) return;
      this.k = k; // these two undo each other
      DAW.put(this.ctx, this.drive.into.gain, k / 4); DAW.put(this.ctx, this.drive.back.gain, 1.12 ** much / k);
    }
    /* Voices that drift a little early and late, so that the tail is never still. */
    move(much) {
      const {ctx} = this;
      if (much > 0 && !this.voices) {
        const sweep = new DAW.Sweep(ctx, .43, this.output);
        this.voices = {sweep, list: [[0, .0113], [.31, .0171]].map(([ahead, base]) => {
          const tap = sweep.tap(ahead), late = DAW.stereo(ctx.createDelay(.05)), by = this.gain(0), level = this.gain(0);
          late.delayTime.value = base; tap.output.connect(by).connect(late.delayTime);
          this.heard.connect(late).connect(level).connect(this.air);
          return {late, by, level};
        })};
        if (this.placed) sweep.align(this.clock);
      }
      const a = much * Math.PI / 4;
      this.aim(this.plain.gain, Math.cos(a));
      if (!this.voices) return;
      for (const v of this.voices.list) { this.aim(v.level.gain, Math.sin(a) / Math.SQRT2); this.aim(v.by.gain, .0002 + .0042 * much ** 1.3); }
      DAW.forget(this.calm);
      if (!much && this.spare('motion')) this.calm = DAW.after(ctx, .2, () => this.still());
    }
    still() { if (!this.voices) return; for (const v of this.voices.list) { this.heard.disconnect(v.late); v.level.disconnect(); } this.voices.sweep.dispose(); this.voices.sweep.idle.disconnect(); this.voices = null; }
    /* A filter that is at 0 dB lets everything through as it is, so it can come and go without a click. */
    equalize() {
      const p = this.params, {ctx} = this;
      for (const [name, row] of Object.entries(this.rows)) {
        const want = [];
        POST.forEach(([kind, off], i) => {
          const n = i + 1, ends = kind.endsWith('cut');
          if (ends !== (name === 'cut')) return;
          const f = p['eqFreq' + n], gain = ends || ![name, 'both'].includes(p['eqPlace' + n]) ? 0 : p['eqGain' + n], used = ends ? f !== off || this.moved?.has('eqFreq' + n) : gain || this.moved?.has('eqGain' + n) || this.moved?.has('eqPlace' + n);
          for (let k = 0; k < (ends && p['eqSlope' + n] === 24 ? 2 : 1); k++) {
            const id = n * 10 + k, had = row.list.find(x => x.id === id);
            if (!used && !(had && !this.spare('eqGain' + n))) { if (!had || !had.node.gain.value || ends) continue; } // it goes once it does nothing
            const x = had ?? {id, node: ctx.createBiquadFilter(), fresh: true}, {node} = x, to = (param, v) => { if (x.fresh) param.value = param.aimed = v; else this.aim(param, v); };
            if (x.fresh) { node.type = kind === 'lowcut' ? 'highpass' : kind === 'highcut' ? 'lowpass' : kind === 'bell' ? 'peaking' : kind; node.gain.value = node.gain.aimed = 0; }
            to(node.frequency, f); to(node.Q, ends ? FLAT : p['eqQ' + n] ?? 1);
            if (!ends) this.aim(node.gain, gain);
            x.fresh = false;
            want.push(x);
          }
        });
        if (want.length === row.list.length && want.every((x, i) => x.id === row.list[i].id)) continue;
        row.from.disconnect(); for (const x of row.list) x.node.disconnect();
        let from = row.from;
        for (const x of want) { from.connect(x.node); from = x.node; }
        from.connect(row.to);
        row.list = want;
      }
    }
    /* Turns the reverb down by how loud the sound going in is. */
    duck() {
      const {duck} = this.params, {ctx} = this;
      if (duck > 0 && !this.ear) {
        this.ear = new DAW.Follower(ctx);
        this.ear.set({threshold: -36, ratio: 6, knee: 12, attack: .01, release: .3});
        this.body.connect(this.ear.input);
        this.ear.output.connect(this.ducked = this.gain(0)).connect(this.back.gain);
      }
      if (!this.ear) return;
      this.aim(this.back.gain, 1 - duck); this.aim(this.ducked.gain, duck);
      DAW.forget(this.deaf);
      if (!duck && this.spare('duck')) this.deaf = DAW.after(ctx, .2, () => this.drop()); // listening costs work
    }
    drop() { if (!this.ear) return; this.body.disconnect(this.ear.input); this.ear.dispose(); this.ducked.disconnect(); this.ear = null; }
    /* The song has started or stopped. What is frozen is not heard while it stands still, or Stop would not bring silence. */
    played(playing) { if (this.hushed === !playing || (playing && !this.hushed)) return; this.hushed = !playing; this.hold(); }
    /* Freeze: what is ringing goes round in four long loops that feed one another and lose nothing. Let go, it fades as the room does. */
    hold() {
      const {ctx, frozen} = this, p = this.params;
      if (frozen && !this.tank) {
        const into = this.gain(0), out = this.gain(0), all = this.gain(0), lag = DAW.loopLag() / ctx.sampleRate;
        this.room.connect(into);
        const lines = TANK.map(t => {
          const late = DAW.stereo(ctx.createDelay(.5)), again = this.gain(0), sum = this.gain(1);
          sum.channelCount = 2; sum.channelCountMode = 'explicit';
          late.delayTime.value = DAW.whole(t, ctx.sampleRate) - lag;
          into.connect(sum); sum.connect(late).connect(again).connect(sum); again.connect(all); all.connect(sum); late.connect(out);
          return {again, t};
        });
        out.connect(this.heard);
        for (const x of [into, out, all, ...lines.map(l => l.again)]) x.gain.aimed = x.gain.value;
        all.gain.value = all.gain.aimed = -.5; // together with the straight way round this mixes the four without loss
        this.tank = {into, out, lines};
      }
      if (frozen !== this.was) { this.was = frozen; this.hushed = false; }
      if (!this.tank) return;
      const {into, out, lines} = this.tank;
      this.aim(into.gain, frozen ? .5 : 0);
      if (this.hushed) DAW.aim(ctx, out.gain, 0, .15); else this.aim(out.gain, Math.min(2, Math.sqrt(13.8 * HELD / 4 / p.decay)));
      for (const l of lines) this.aim(l.again.gain, frozen ? 1 : 10 ** (-3 * l.t / p.decay));
      DAW.forget(this.melted);
      if (!frozen && this.spare('freeze')) this.melted = DAW.after(ctx, p.decay * 1.4, () => this.melt());
    }
    melt() { if (!this.tank) return; this.room.disconnect(this.tank.into); this.tank.out.disconnect(); for (const l of this.tank.lines) l.again.disconnect(); this.tank = null; }
  });
}
