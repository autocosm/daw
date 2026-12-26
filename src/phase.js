'use strict';
/* Phase Control: turns, flips and shifts the waves of a sound without changing how loud any frequency is, and measures how well two
   sounds go together. Its editor is in phase-view.js.

   `place` says what is worked on: all of it, one side, what the sides share or where they differ. The rest stays as it is.
   - Polarity, time and width need no more than gains and delays, and take no time (`plain`).
   - Turning the phase, everywhere (`rotate`) or around four points (`turn1` to `turn4`), and Mono below are one recorded answer (see DAW.Fir in
     effects.js). That makes the sound late by half its length, and the rest of the song waits for it.
   - Earlier than it was played is only possible by having everything else wait, for EARLY.

   A comparison is always of two sounds, `pair`: left and right, or this track and the one chosen as `key`. */
{
  const {clamp} = DAW, EARLY = .03, RAD = Math.PI / 180;
  const KINDS = ['low', 'bell', 'bell', 'high'], NEEDS = ['rotate', 'turn1', 'turn2', 'turn3', 'turn4', 'mono'];
  const turn = (n, label) => ({id: 'turn' + n, label, def: 0, min: -180, max: 180, unit: '°', bipolar: true, hidden: true});
  const freq = (n, label, def) => ({id: 'freq' + n, label, def, min: 20, max: 20000, curve: 'log', unit: 'Hz', hidden: true});
  const q = (n, label) => ({id: 'q' + n, label, def: 1, min: .3, max: 12, curve: 'log', unit: 'q', hidden: true});
  /* By how many degrees a frequency is turned, all points together. */
  const turned = (p, f) => {
    let x = p.rotate;
    KINDS.forEach((kind, i) => {
      const v = p['turn' + (i + 1)], r = f / p['freq' + (i + 1)];
      if (v) x += v / (1 + (kind === 'low' ? r ** 3 : kind === 'high' ? r ** -3 : (p['q' + (i + 1)] * (r - 1 / r)) ** 2));
    });
    return x;
  };
  const shaped = p => NEEDS.some(id => id === 'mono' ? p.mono > 20 : p[id] !== 0);
  /* What each place takes of the two sides, as [from left to left, from left to right, from right to left, from right to right]. */
  const TAKES = {both: [1, 0, 0, 1], left: [1, 0, 0, 0], right: [0, 0, 0, 1], mid: [.5, .5, .5, .5], side: [.5, -.5, -.5, .5]};
  /* The same after the width, as [part that stays, part that is multiplied by the width]. */
  const spread = m => m.map((x, i) => { const y = m[i ^ 1]; return [(x + y) / 2, (x - y) / 2]; });

  DAW.registerEffect(class Phase extends DAW.ParamEffect {
    static type = 'phase';
    static label = 'Phase Control';
    static short = 'Phase Ctrl';
    static reacts = ['Compare with', 'Left and right'];
    static KINDS = KINDS;
    static turned = turned;
    static schema = [
      {id: 'place', label: 'Works on', def: 'both', options: [['both', 'All'], ['left', 'L'], ['right', 'R'], ['mid', 'M'], ['side', 'S']], fixed: true},
      {id: 'flip', label: 'Polarity', def: 'off', options: [['off', 'Normal'], ['on', 'Flipped']]},
      {id: 'delay', label: 'Time', def: 0, min: -30, max: 30, unit: 'ms', bipolar: true, fixed: true},
      {id: 'rotate', label: 'Rotate', def: 0, min: -180, max: 180, unit: '°', bipolar: true},
      {id: 'mono', label: 'Mono below', def: 20, min: 20, max: 500, curve: 'log', unit: 'Hz', none: 'Off'},
      {id: 'width', label: 'Width', def: 1, min: 0, max: 2, unit: '%'},
      turn(1, 'Low turn'), freq(1, 'Low frequency', 100),
      turn(2, 'Turn 2'), freq(2, 'Frequency 2', 300), q(2, 'Q 2'),
      turn(3, 'Turn 3'), freq(3, 'Frequency 3', 1500), q(3, 'Q 3'),
      turn(4, 'High turn'), freq(4, 'High frequency', 6000),
      {id: 'quality', label: 'Quality', def: 'medium', options: [['low', 'Low'], ['medium', 'Medium'], ['high', 'High']], when: shaped, fixed: true}
    ];
    static presets = [
      ['Neutral', {}],
      ['Flip polarity', {flip: 'on'}],
      ['Bottom snare mic', {flip: 'on', turn1: 40, freq1: 150}],
      ['Repair hollow stereo', {place: 'right', flip: 'on'}],
      ['Quarter turn', {rotate: 90}],
      ['Even out a voice', {rotate: 75, turn1: 25, freq1: 160}],
      ['Kick against bass', {turn1: 90, freq1: 90}],
      ['Overheads, 3 feet closer', {delay: -2.67}],
      ['Room mics, 10 feet closer', {delay: -8.9}],
      ['Box and amp', {delay: -.9, turn4: -45, freq4: 3000}],
      ['Mono lows', {mono: 120}],
      ['Ready for vinyl', {mono: 250, width: .85}],
      ['Wider, lows in the middle', {mono: 150, width: 1.35}],
      ['Narrower', {width: .6}]
    ];
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; }, split = from => { const s = ctx.createChannelSplitter(2); from.connect(s); return s; };
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit'; // a mono sound fills both sides
      // everything meets here on its way out, so that it can be measured, and heard in mono
      this.meet = gain(1);
      this.dry.disconnect(); this.wet.disconnect(); this.dry.connect(this.meet); this.meet.connect(this.output);
      this.meets = this.meet;
      this.wet.connect(this.meet);
      this.raw = gain(1); this.raw.channelCount = 2; this.raw.channelCountMode = 'explicit'; // as it came in, and as late as it goes out
      this.past = new DAW.Wire(ctx, this.raw);
      this.input.disconnect(this.dry); this.past.set(this.input); this.raw.connect(this.dry);
      // plain: two ways, one for what is worked on and one for the rest, each with a gain from side to side
      this.gate = gain(1); this.gate.connect(this.wet);
      const sides = split(this.body);
      this.ways = [0, 1].map(() => {
        const cells = [0, 1, 2, 3].map(() => gain(0)), to = ctx.createChannelMerger(2), late = DAW.stereo(ctx.createDelay(.1));
        cells.forEach((g, i) => { sides.connect(g, i >> 1); g.connect(to, 0, i & 1); });
        to.connect(late).connect(this.gate);
        return {cells, late};
      });
      this.fir = null; // {node: DAW.Fir, gate, quality}
      this.unit = {gate: this.gate}; // what is heard now
      this.early = 0;
      // measuring
      const outs = split(this.meet), raws = split(this.raw), pick = (from, k) => { const g = gain(1); from.connect(g, k); return g; };
      const out = [0, 1].map(k => pick(outs, k)), raw = [0, 1].map(k => pick(raws, k)), part = gain(1);
      this.part = raw.map(from => { const g = gain(.5); from.connect(g).connect(part); return g; });
      const look = {fftSize: 8192}, far = {fftSize: 16384};
      this.looks = {left: this.glass(look, () => [out[0]]), right: this.glass(look, () => [out[1]]), own: this.glass(look, () => [this.meet]), other: this.glass(look, () => [this.keyIn])};
      this.ears = {left: this.glass(far, () => [raw[0]]), right: this.glass(far, () => [raw[1]]), own: this.glass(far, () => [part]), other: this.glass(far, () => [this.keyIn])};
      this.checking = '';
      this.apply();
    }
    get foreign() { return !!this.keyNode; }
    /* The other track is only listened to while somebody looks. */
    get hears() { return this.keyNode && (this.looks.other.joined || this.ears.other.joined) ? [this.key] : []; }
    get needs() { return shaped(this.params) || !!this.moved && NEEDS.some(id => this.moved.has(id)); }
    get latency() { return this.early + (this.needs ? DAW.Fir.taps(this.params.quality, this.ctx.sampleRate) / 2 / this.ctx.sampleRate : 0); }
    get active() { const p = this.params; return this.on && (p.flip === 'on' || p.delay !== 0 || p.width !== 1 || this.needs); }
    get tail() { return .12 + this.latency * 2; }
    get warmth() { return .03 + this.latency * 2; }
    get widens() { return this.engaged && ['left', 'right'].includes(this.params.place); }
    settle() { this.apply(); super.settle(); } // what moves may have changed, and with it which way the sound goes
    dispose() { super.dispose(); this.fir?.node.dispose(); }

    apply() {
      if (!this.ways) return; // still being made
      const {ctx, params: p} = this, sr = ctx.sampleRate, takes = TAKES[p.place], rest = takes.map((x, i) => TAKES.both[i] - x), sign = p.flip === 'on' ? -1 : 1;
      const early = this.early = p.delay < 0 ? EARLY : 0, [moved, still] = this.ways, whole = ms => Math.round((early + ms / 1000) * sr) / sr;
      for (const [way, m, k, t] of [[moved, takes, sign, whole(p.delay)], [still, rest, 1, whole(0)]]) {
        spread(m).forEach(([a, b], i) => this.aim(way.cells[i].gain, k * (a + b * p.width)));
        if (way.t !== undefined && Math.abs(way.t - t) < EARLY / 2) this.aim(way.late.delayTime, t); else DAW.put(ctx, way.late.delayTime, t);
        way.t = t;
      }
      if (this.needs) {
        const {quality} = p;
        if (this.fir?.quality !== quality) {
          const node = new DAW.Fir(ctx, DAW.Fir.taps(quality, sr)), gate = ctx.createGain(), old = this.fir;
          this.fir = {node, gate, quality};
          this.bend();
          this.body.connect(node.input); node.output.connect(gate).connect(this.wet);
          this.hand(this.fir, node.full + .02, old);
        } else this.bend();
      } else if (this.fir) { const old = this.fir; this.fir = null; this.hand({gate: this.gate}, 0, old); }
      this.past.set(this.input, this.latency);
    }
    /* Fades from what is heard now to another way through, `wait` seconds from now, and takes `old` apart after that. */
    hand(next, wait, old) {
      const {ctx, unit} = this, t = DAW.now(ctx), fresh = t - this.born < .05, at = fresh ? t : t + wait, a = unit.gate.gain, b = next.gate.gain;
      this.unit = next;
      const drop = () => { if (old && old !== this.fir) { this.body.disconnect(old.node.input); old.gate.disconnect(); old.node.dispose(); } };
      for (const x of [a, b]) x.cancelScheduledValues(t);
      if (fresh) { a.value = 0; b.value = 1; a.setValueAtTime(0, t); b.setValueAtTime(1, t); drop(); return; }
      a.setValueAtTime(1, t); a.setValueAtTime(1, at); a.linearRampToValueAtTime(0, at + .03);
      b.value = 0; b.setValueAtTime(0, t); b.setValueAtTime(0, at); b.linearRampToValueAtTime(1, at + .03);
      DAW.after(ctx, wait + .1, drop);
    }
    bend() {
      const {node} = this.fir, sought = JSON.stringify([this.early, this.params]);
      if (node.sought === sought) return;
      node.sought = sought;
      node.change(() => this.answers());
    }
    /* All of it as sounds for DAW.Fir. What is worked on and what stays stand at different times, so each is worked out by itself. */
    answers() {
      const {ctx, params: p, early} = this, sr = ctx.sampleRate, N = DAW.Fir.taps(p.quality, sr), late = p.delay / 1000 * sr, shift = Math.round(late), rest = late - shift;
      const base = Math.round(early * sr), out = [], jobs = [], sign = p.flip === 'on' ? -1 : 1, takes = TAKES[p.place], simple = p.width === 1 && p.mono <= 20;
      const c = new Float32Array(N + 1), s = new Float32Array(N + 1), wide = new Float32Array(N + 1);
      for (let k = 0; k <= N; k++) {
        const f = k * sr / 2 / N, a = turned(p, Math.max(f, 1)) * RAD - Math.PI * k / N * rest;
        c[k] = sign * Math.cos(a); s[k] = sign * Math.sin(a);
        wide[k] = p.mono > 20 ? p.width / Math.sqrt(1 + (p.mono / Math.max(f, 1)) ** 8) : p.width;
      }
      const flat = p.mono <= 20, cells = simple && p.place === 'both' ? [[0]] : simple && p.place !== 'mid' && p.place !== 'side' ? [[0], [3]] : [[0], [1], [2], [3]];
      const moved = spread(takes), still = spread(takes.map((x, i) => TAKES.both[i] - x));
      cells.forEach(([i], n) => {
        const d = out[n] = new Float32Array(N + base + Math.max(0, shift)), [a, b] = moved[i], [x, y] = still[i];
        if (a || b) jobs.push([n, base + shift, flat ? [c.map(v => v * (a + b * p.width)), s.map(v => v * (a + b * p.width))] : [c.map((v, k) => v * (a + b * wide[k])), s.map((v, k) => v * (a + b * wide[k]))]]);
        if (flat) d[N / 2 + base] += x + y * p.width; // nothing happens to it
        else if (x || y) jobs.push([n, base, [wide.map(v => x + y * v), null]]);
      });
      DAW.answers(N, jobs.map(j => j[2])).forEach((d, j) => { const [n, at] = jobs[j], to = out[n]; for (let i = 0; i < N; i++) if (i + at >= 0) to[i + at] += d[i]; });
      return out;
    }

    /* Whether a setting without a knob does anything now. */
    uses(id) { const main = 'turn' + id.at(-1); return id === main || this.params[main] !== 0 || !!this.moved?.has(main); }
    /* Sets several settings as one change. */
    take(changes) { const was = {...this.params}; Object.assign(this.params, changes); this.preset = ''; this.settle(); this.turned(was); }
    /* Hears it in mono, or only what differs between the sides. It belongs to the editor and is not saved. */
    check(how) {
      if (how === this.checking) return;
      this.checking = how;
      this.monitor?.disconnect(); this.meet.disconnect(this.monitor ? this.monitor.from : this.output);
      this.monitor = null;
      if (!how) { this.meet.connect(this.output); return; }
      const {ctx} = this, from = ctx.createGain(), split = ctx.createChannelSplitter(2), sum = ctx.createGain();
      from.channelCount = 2; from.channelCountMode = 'explicit';
      from.connect(split);
      for (const k of [0, 1]) { const g = ctx.createGain(); g.gain.value = k && how === 'side' ? -.5 : .5; split.connect(g, k); g.connect(sum); }
      this.monitor = Object.assign(sum, {from});
      this.meet.connect(from); sum.connect(this.output);
    }

    // ---------- measuring
    /* The two sounds that are compared, as they are now: fills `a` and `b` with samples. `raw` takes this one as it came in. False if it did not work out. */
    listen(a, b, raw = false) {
      const set = raw ? this.ears : this.looks, {foreign} = this, one = foreign ? set.own : this.params.place === 'right' || !raw ? set.right : set.left, two = foreign ? set.other : one === set.right ? set.left : set.right;
      if (raw && foreign) { const [l, r] = {left: [1, 0], right: [0, 1], side: [.5, -.5]}[this.params.place] ?? [.5, .5]; this.part[0].gain.value = l; this.part[1].gain.value = r; }
      const x = (raw || foreign ? one : set.left).node, y = (raw || foreign ? two : set.right).node, n = a.length - 1;
      for (let i = 0; i < 4; i++) { // the audio thread may go on between the two
        x.getFloatTimeDomainData(a); y.getFloatTimeDomainData(b);
        const last = a[n], first = a[0];
        x.getFloatTimeDomainData(a);
        if (a[n] === last && a[0] === first) return true;
      }
      return false;
    }
    /* Whether left and right are compared but neither is worked on: then the right side is what moves. */
    get aimed() { return this.foreign || ['left', 'right'].includes(this.params.place); }
  });

  // ---------- comparing two sounds
  /* Adds one look at two sounds to `sums`: how strong each is at every frequency, and how they go together. `sums.c` and `sums.s` are the real and the
     imaginary part of a times the conjugate of b, so their angle is how far a is ahead. */
  const wave = new Map();
  const compare = (a, b, sums, n = a.length) => {
    let w = wave.get(a.length);
    if (!w) wave.set(a.length, w = {hann: Float32Array.from(a, (_, i) => .5 - .5 * Math.cos(2 * Math.PI * (i + .5) / a.length))});
    const re = new Float32Array(n), im = new Float32Array(n), {hann} = w;
    for (let i = 0; i < a.length; i++) { re[i] = a[i] * hann[i]; im[i] = b[i] * hann[i]; }
    DAW.fft(re, im);
    for (let k = 1; k < n / 2; k++) {
      const m = n - k, ar = (re[k] + re[m]) / 2, ai = (im[k] - im[m]) / 2, br = (im[k] + im[m]) / 2, bi = (re[m] - re[k]) / 2;
      sums.a[k] += ar * ar + ai * ai; sums.b[k] += br * br + bi * bi;
      sums.c[k] += ar * br + ai * bi; sums.s[k] += ar * bi - ai * br; // see DAW.fft
    }
  };
  const empty = n => ({a: new Float32Array(n / 2), b: new Float32Array(n / 2), c: new Float32Array(n / 2), s: new Float32Array(n / 2)});
  const STEPS = 6, FIRST = 25, COUNT = 58; // sixths of an octave from 25 Hz to 20 kHz
  const centerOf = i => FIRST * 2 ** (i / STEPS);
  /* `sums` by band: [{f, a, b, c, s}]. */
  const bands = (sums, sr) => {
    const hz = sr / 2 / sums.a.length;
    return Array.from({length: COUNT}, (_, i) => {
      const f = centerOf(i), from = Math.max(1, Math.round(f * 2 ** (-.5 / STEPS) / hz)), to = Math.max(from + 1, Math.round(f * 2 ** (.5 / STEPS) / hz)), out = {f, a: 0, b: 0, c: 0, s: 0};
      for (let k = from; k < Math.min(to, sums.a.length); k++) for (const x of ['a', 'b', 'c', 's']) out[x] += sums[x][k];
      return out;
    });
  };
  /* Finds what brings a in line with b: {delay, flip, match, alike, fit}. `match` is how much of a goes along with b then, and
     `alike` how much could if every frequency were turned to fit, both 0 to 1. `fit()` finds those turns. */
  const solve = (sums, sr) => {
    const half = sums.a.length, n = half * 2, hz = sr / n, lo = Math.round(35 / hz), hi = Math.min(half - 1, Math.round(10000 / hz)), re = new Float32Array(n), im = new Float32Array(n);
    let top = 0;
    for (let k = lo; k < hi; k++) top = Math.max(top, Math.hypot(sums.c[k], sums.s[k]));
    if (!top) return null;
    for (let k = lo; k < hi; k++) { // quiet frequencies count for more than their level, since they tell the time best
      const m = Math.hypot(sums.c[k], sums.s[k]), g = m > top * 1e-7 ? m ** -.6 : 0;
      re[k] = re[n - k] = sums.c[k] * g; im[k] = sums.s[k] * g; im[n - k] = -im[k];
    }
    DAW.fft(re, im);
    const most = Math.floor(EARLY * sr), at = t => re[(t + n) % n], score = t => Math.abs(at(t)) * (1 - .12 * Math.abs(t) / most);
    let best = 0;
    for (let t = -most; t <= most; t++) if (score(t) > score(best)) best = t;
    const [l, m, r] = [at(best - 1), at(best), at(best + 1)].map(Math.abs), d = l - 2 * m + r, late = best + (d < 0 ? clamp((l - r) / 2 / d, -.5, .5) : 0), flip = at(best) < 0;
    // a without that delay
    const c = new Float32Array(half), s = new Float32Array(half), k2 = 2 * Math.PI / n * late, sign = flip ? -1 : 1;
    let sum = 0, aa = 0, bb = 0;
    for (let k = lo; k < hi; k++) {
      const x = Math.cos(k * k2) * sign, y = Math.sin(k * k2) * sign;
      c[k] = sums.c[k] * x - sums.s[k] * y; s[k] = sums.c[k] * y + sums.s[k] * x;
      sum += c[k]; aa += sums.a[k]; bb += sums.b[k];
    }
    const list = bands({...sums, c, s}, sr).filter(x => x.f > 35 && x.f < 10000), ms = -late / sr * 1000;
    const alike = list.reduce((t, x) => t + Math.hypot(x.c, x.s), 0) / list.reduce((t, x) => t + Math.sqrt(x.a * x.b), 1e-30); // however each frequency is turned
    return {delay: Math.abs(ms) < .03 ? 0 : clamp(ms, -30, 30), flip, alike, match: Math.max(0, sum) / Math.sqrt(aa * bb), fit: () => fit(list)};
  };
  /* The turns that bring the phase of every band closest to zero, louder and more alike bands first. */
  const fit = list => {
    const loud = Math.max(...list.map(x => Math.sqrt(x.a * x.b))), use = list.filter(x => x.f < 12000 && x.a * x.b > (loud * 1e-5) ** 2).map(x => ({f: x.f, at: Math.atan2(x.s, x.c), w: Math.hypot(x.c, x.s) / Math.sqrt(x.a * x.b) * (Math.sqrt(x.a * x.b) / loud) ** .35}));
    const ids = ['rotate', 'turn1', 'turn2', 'turn3', 'turn4', 'freq1', 'freq2', 'freq3', 'freq4', 'q2', 'q3'], range = {freq1: [40, 250], freq2: [100, 1200], freq3: [600, 5000], freq4: [2500, 12000], q2: [.4, 3], q3: [.4, 3]};
    const far = p => use.reduce((sum, x) => sum + x.w * (1 - Math.cos(x.at + turned(p, x.f) * RAD)), 0) + .002 * use.length * ['rotate', 'turn1', 'turn2', 'turn3', 'turn4'].reduce((sum, id) => sum + Math.abs(p[id]) / 180, 0);
    let best = null;
    for (const start of [0, 90, -90, 180]) {
      const p = {rotate: start, turn1: 0, turn2: 0, turn3: 0, turn4: 0, freq1: 100, freq2: 300, freq3: 1500, freq4: 6000, q2: 1, q3: 1};
      let now = far(p);
      for (let step = 60; step > .8; step *= .72) for (const id of ids) for (const way of [1, -1]) {
        const was = p[id];
        p[id] = range[id] ? clamp(was * 2 ** (way * step / 60), ...range[id]) : clamp(was + way * step, -180, 180);
        const next = far(p);
        if (next < now) now = next; else p[id] = was;
      }
      if (!best || now < best.now - 1e-6) best = {now, p};
    }
    const {p} = best;
    for (const id of ids.slice(0, 5)) p[id] = Math.abs(p[id]) < 4 ? 0 : Math.round(p[id]);
    return p;
  };
  DAW.Compare = {compare, empty, bands, solve, SIZE: 8192, FAR: 16384};
}
