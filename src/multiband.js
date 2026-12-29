'use strict';
/* Multiband compressor: up to six bands, each with its own level detector and its own way to react. A band can be anywhere and as wide as you
   like. What no band covers is left alone. Its editor is in multiband-view.js.

   Two choices make four ways to react: whether a band makes the sound more even (compress) or less (expand), and whether it does so by turning
   down (Range below 0) or up (above 0):
   - compress, down: the loud moments are turned down          - compress, up: the quiet moments are lifted, and the loud ones stay as they are
   - expand, down: the quiet moments are turned down (a gate)  - expand, up: the loud moments are turned up
   `Multiband.law` is that rule, for the sound and the picture alike. The gain never goes past Range.

   A band turns its part of the sound up and down in one of two ways:
   - natural: a filter whose gain moves: a bell for narrow bands, two shelves for wide ones, one for a band with an open end. It takes no time, and at rest it
     changes nothing at all, not even the phase. An edge is where about half of the gain, in decibels, is reached. The filters themselves stand still, and
     only how much of each is added moves, since a filter that is turned fast thumps.
   - linear: a filter with linear phase takes the band out, and its louder or softer copy makes up the difference. The edges are as steep as Slope
     says and bands that touch add up exactly, but all of it comes later. */
{
  const {clamp} = DAW, COUNT = 6, LOW = 20, HIGH = 20000, FLOOR = -90, WIDE = 3, SPAN = 60; // decibels where detection ends; octaves from which a band has two shelves instead of a bell; decibels for a full signal, see `raise`
  const lin = db => 10 ** (db / 20), N = Array.from({length: COUNT}, (_, i) => i + 1);
  const band = n => {
    const here = p => p['on' + n] !== 'none', own = (id, label, more) => ({id: id + n, label: `Band ${n} ${label}`, hidden: true, ...more});
    return [
      own('on', 'on', {def: 'none', options: [['none', 'Not there'], ['on', 'On'], ['off', 'Off']]}),
      own('mode', 'mode', {def: 'compress', options: [['compress', 'Compress'], ['expand', 'Expand']]}),
      own('low', 'from', {def: LOW, min: LOW, max: HIGH, curve: 'log', unit: 'Hz', none: 'Open'}),
      own('high', 'to', {def: HIGH, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'}),
      own('threshold', 'threshold', {def: -24, min: -80, max: 0, unit: 'dB'}),
      own('range', 'range', {def: -6, min: -30, max: 30, unit: 'dB', bipolar: true}),
      own('ratio', 'ratio', {def: 2, min: 1, max: 20, curve: 'log', unit: ':1'}),
      own('knee', 'knee', {def: 8, min: 0, max: 30, unit: 'dB'}),
      own('attack', 'attack', {def: .02, min: .0002, max: .3, curve: 'log', unit: 's'}),
      own('release', 'release', {def: .15, min: .01, max: 1, curve: 'log', unit: 's'}),
      own('gain', 'gain', {def: 0, min: -18, max: 18, unit: 'dB', bipolar: true}),
      own('steep', 'slope', {def: 24, options: [[12, '12'], [24, '24'], [48, '48']]}), // decibels an octave
      own('place', 'works on', {def: 'both', options: [['both', 'Stereo'], ['apart', 'L and R apart'], ['mid', 'Mid'], ['side', 'Side']]}),
      own('sense', 'follows', {def: 'peak', options: [['peak', 'Peaks'], ['average', 'Average']]}),
      own('hears', 'reacts to', {def: 'band', options: [['band', 'Its band'], ['range', 'Own range'], ['track', 'Other track']]}), // `range`: other frequencies than it works on; `track`: those of the track in `key`
      own('from', 'reacts from', {def: LOW, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'}),
      own('to', 'reacts up to', {def: HIGH, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'})
    ].map((p, i) => i ? {...p, when: here} : p);
  };
  /* A preset's bands from a short list: [from, to, settings]. */
  const set = (bands, more = {}) => ({...more, ...Object.assign({}, ...bands.map(([low, high, x], i) => Object.fromEntries(Object.entries({on: 'on', low, high, ...x}).map(([k, v]) => [k + (i + 1), v]))))});
  const each = (edges, list, more) => set(list.map((x, i) => [edges[i], edges[i + 1], x]), more);
  /* The filters of a cut of 12, 24 or 48 decibels an octave, as their Q in decibels. */
  const CUTS = {12: [.7071], 24: [.5412, 1.3066], 48: [.5098, .6013, .9, 2.5629]};
  const cuts = steep => CUTS[steep].map(q => 20 * Math.log10(q));
  /* Turns a signal that stands for decibels, in parts of SPAN, into how much has to be added to a sound to make it that much louder. No change is exactly nothing. */
  const raise = Float32Array.from({length: 8193}, (_, i) => lin((i / 4096 - 1) * SPAN) - 1);
  /* What a filter of the browser does to a frequency, as [re, im]: `lowpass`, `highpass` or `bandpass`, or no filter at all. */
  const through = (type, at, q, sr, f) => {
    if (!type) return [1, 0];
    const w0 = 2 * Math.PI * Math.min(at, sr * .49) / sr, c = Math.cos(w0), k = Math.sin(w0) / (2 * q), [b0, b1, b2] = type === 'bandpass' ? [k, 0, -k] : type === 'lowpass' ? [(1 - c) / 2, 1 - c, (1 - c) / 2] : [(1 + c) / 2, -1 - c, (1 + c) / 2];
    const w = 2 * Math.PI * f / sr, x = Math.cos(w), y = -Math.sin(w), u = Math.cos(2 * w), v = -Math.sin(2 * w);
    const a = b0 + b1 * x + b2 * u, b = b1 * y + b2 * v, d = 1 + k - 2 * c * x + (1 - k) * u, e = -2 * c * y + (1 - k) * v, m = d * d + e * e;
    return [(a * d + b * e) / m, (b * d - a * e) / m];
  };
  /* Zero until just before 0, then a bend `k` wide, then straight up. */
  const soft = (x, k) => x <= -k / 2 ? 0 : x >= k / 2 ? x : (x + k / 2) ** 2 / (2 * k), most = (y, m) => m - soft(m - y, m / 2);
  const TAP = {both: null, apart: null, mid: [.5, .5, .5, .5], side: [.5, -.5, -.5, .5]}; // from L to L, L to R, R to L, R to R

  class Multiband extends DAW.ParamEffect {
    static type = 'multiband';
    static label = 'Multiband';
    static short = 'Multiband';
    static reacts = ['Other track', 'None'];
    static COUNT = COUNT;
    static BANDS = N;
    static EACH = band(1).map(p => p.id.slice(0, -1)); // the settings a band has
    static schema = [
      {id: 'phase', label: 'Phase', def: 'natural', options: [['natural', 'Natural'], ['low', 'Linear, low'], ['medium', 'Linear, medium'], ['high', 'Linear, high']], hidden: true, fixed: true},
      {id: 'amount', label: 'Amount', def: 1, min: 0, max: 2, unit: '%'},
      {id: 'ahead', label: 'Look-ahead', short: 'Ahead', def: 0, min: 0, max: .02, unit: 's', fixed: true},
      {id: 'output', label: 'Output', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true},
      ...N.flatMap(band)
    ];
    static presets = [];
    constructor(ctx) {
      super(ctx);
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit';
      this.past = new DAW.Wire(ctx, this.dry); // what goes past it has to come as late
      this.input.disconnect(this.dry); this.past.set(this.input);
      this.trim = ctx.createGain(); this.trim.connect(this.wet);
      this.probe = ctx.createGain(); this.probe.gain.value = 0; this.probeWire = new DAW.Wire(ctx, this.probe); // hearing one band alone; joined to the output while somebody listens
      this.listening = 0; this.toKey = false;
      const cut = type => CUTS[24].map(q => { const f = ctx.createBiquadFilter(); f.type = type; f.Q.value = 20 * Math.log10(q); return f; });
      this.alone = {lows: cut('highpass'), highs: cut('lowpass'), cells: [1, 0, 0, 1].map(v => { const g = ctx.createGain(); g.gain.value = v; return g; }), out: ctx.createChannelMerger(2), fed: false}; // one band of what comes out
      {
        const {lows, highs, cells, out} = this.alone, split = ctx.createChannelSplitter(2);
        lows[0].channelCount = 2; lows[0].channelCountMode = 'explicit';
        lows[0].connect(lows[1]).connect(highs[0]).connect(highs[1]).connect(split);
        cells.forEach((g, i) => { split.connect(g, i >> 1); g.connect(out, 0, i & 1); });
      }
      const fine = {fftSize: 8192, smoothingTimeConstant: .8}, level = {fftSize: 1024};
      this.came = this.glass(fine, () => [this.input]); this.look = this.glass(fine, () => [this.output]);
      this.levels_ = N.map(n => this.glass(level, () => this.core?.bands.find(b => b.n === n)?.lanes.map(l => l.det.level) ?? [], true));
      // both ends as an ear hears them, for Match level
      this.ears = [this.input, this.output].map(node => {
        const shelf = ctx.createBiquadFilter(), cut = ctx.createBiquadFilter();
        shelf.type = 'highshelf'; shelf.frequency.value = 1500; shelf.gain.value = 4; cut.type = 'highpass'; cut.frequency.value = 38; cut.Q.value = -6;
        node.connect(shelf).connect(cut);
        return this.glass({fftSize: 4096}, () => [cut]);
      });
      this.usePreset(this.constructor.presets[0]);
    }

    // ---------- the rule
    /* What band n does to a level, in decibels: {out(level), lo, hi, slope}. Between `lo` and `hi` its gain changes. Null if it never does. */
    static law(p, n) {
      const R = p['range' + n], T = p['threshold' + n], k = p['knee' + n], r = p['ratio' + n], compress = p['mode' + n] === 'compress', s = compress ? 1 - 1 / r : r - 1, size = Math.abs(R);
      if (size < .05 || s < .002 || !p.amount) return null;
      const way = compress === R < 0 ? 1 : -1, far = Math.max(k / 2, 1.25 * size / s), sign = Math.sign(R) * p.amount; // `way`: whether it works above the threshold or below it
      return {way, slope: s, lo: Math.max(FLOOR, Math.min(0, way > 0 ? T - k / 2 : T - far)), hi: Math.min(20, way > 0 ? T + far : T + k / 2), out: L => sign * most(s * soft(way * (L - T), k), size)};
    }
    /* The bands there are, and whether one does anything at all. */
    static has(p) { return N.filter(n => p['on' + n] !== 'none'); }
    static works(p, n) { return p['on' + n] === 'on' && (Math.abs(p['gain' + n]) > .01 || !!this.law(p, n)); }
    static ends(p, n) { const a = p['low' + n], b = p['high' + n]; return a <= b ? [a, b] : [b, a]; }

    // ---------- the filters
    /* A natural band as a row of stages. Each adds some of what its filters let through to the sound: [Hz, share of the gain, [filter, Q, share], ...].
       With `highpass` for all of the gain and `bandpass` for half of it, in decibels, that is a shelf. `usual` is the gain it is laid out for. */
    static stages([low, high], usual, sr) {
      const kind = this.kind([low, high]), lean = lin(usual / 4), shelf = (type, at, share) => [at * (type === 'highpass' ? lean ** Math.sign(share) : lean ** -Math.sign(share)), share, [type, Math.SQRT1_2, 1], ['bandpass', Math.SQRT1_2, .5]];
      if (kind === 'all') return [[1000, 1, [null, 1, 1]]];
      if (kind === 'low') return [shelf('lowpass', high, 1)];
      if (kind === 'high') return [shelf('highpass', low, 1)];
      const mid = Math.sqrt(low * high);
      if (kind === 'bell') return [[mid, 1, ['bandpass', lin(usual / 2) / (2 * Math.sinh(Math.LN2 / 2 * Math.max(.05, Math.log2(high / low)))), 1]]];
      const pair = k => [shelf('highpass', low, k), shelf('highpass', high, -k)], G = Math.abs(usual) < 1 ? 1 : usual;
      return pair(clamp(G / this.stagesDb(pair(1), G, sr, mid), 1, 1.6)); // so that its middle gets all of it
    }
    /* What such a row does to a frequency when the band is turned by `gain`, in decibels. */
    static stagesDb(stages, gain, sr, f) {
      let db = 0;
      for (const [at, share, ...terms] of stages) {
        let re = 1, im = 0;
        for (const [type, q, half] of terms) { const [a, b] = through(type, at, q, sr, f), much = lin(gain * share * half) - 1; re += much * a; im += much * b; }
        db += 10 * Math.log10(Math.max(1e-9, re * re + im * im));
      }
      return db;
    }
    static kind([low, high]) { return low <= LOW ? high >= HIGH ? 'all' : 'low' : high >= HIGH ? 'high' : Math.log2(high / low) < WIDE ? 'bell' : 'wide'; }
    /* How much of a frequency belongs to a band with linear phase, from 0 to 1. */
    static part([low, high], steep, f) { const m = steep / 6, up = low <= LOW ? 1 : 1 / (1 + (low / Math.max(f, 1e-3)) ** m), down = high >= HIGH ? 1 : 1 / (1 + (f / high) ** m); return up * down; }
    get linear() { return this.params.phase === 'natural' ? '' : this.params.phase; }
    /* For drawing: a function of (gains, i) like `answer` for a list of frequencies, with all that does not move worked out before. */
    curve(list) {
      const p = this.params, C = this.constructor, sr = this.ctx.sampleRate, {linear} = this, bands = C.has(p).map(n => [n, linear ? list.map(f => C.part(C.ends(p, n), p['steep' + n], f)) : this.stagesOf(n).map(([at, share, ...terms]) => terms.map(([type, q, half]) => [share * half / 20, list.map(f => through(type, at, q, sr, f))]))]);
      return (gains, i) => {
        let sum = 1;
        for (const [n, x] of bands) {
          const g = gains[n];
          if (!g) continue;
          if (linear) sum += (lin(g) - 1) * x[i];
          else for (const terms of x) { let re = 1, im = 0; for (const [k, at] of terms) { const much = 10 ** (g * k) - 1; re += much * at[i][0]; im += much * at[i][1]; } sum *= re * re + im * im; }
        }
        return linear ? 20 * Math.log10(Math.max(1e-4, sum)) : 10 * Math.log10(Math.max(1e-9, sum));
      };
    }
    /* The level at a frequency while each band n is turned by `gains[n]` decibels. */
    answer(f, gains) {
      const p = this.params, C = this.constructor, sr = this.ctx.sampleRate;
      let db = 0, sum = 1;
      for (const n of N) {
        const g = gains[n];
        if (!g) continue;
        const ends = C.ends(p, n);
        if (this.linear) sum += (lin(g) - 1) * C.part(ends, p['steep' + n], f);
        else db += C.stagesDb(this.stagesOf(n), g, sr, f);
      }
      return this.linear ? 20 * Math.log10(Math.max(1e-4, sum)) : db;
    }
    /* Laid out for a gain a little past the middle of what the band may do. */
    stagesOf(n) {
      const p = this.params, C = this.constructor, ends = C.ends(p, n), usual = clamp(p['gain' + n] + (C.law(p, n) ? .6 * p['range' + n] * p.amount : 0), -36, 36), key = [...ends, usual].join(), had = (this.kept ??= {})[n];
      return had?.key === key ? had.list : (this.kept[n] = {key, list: C.stages(ends, usual, this.ctx.sampleRate)}).list;
    }

    // ---------- what the engine asks
    get latency() { return this.linear ? DAW.Fir.taps(this.linear, this.ctx.sampleRate) / 2 / this.ctx.sampleRate : Math.round(this.params.ahead * this.ctx.sampleRate) / this.ctx.sampleRate; } // whole samples, or the highs would suffer
    get active() { const p = this.params; return this.on && (Math.abs(p.output) > .01 || N.some(n => this.constructor.works(p, n))); }
    get using() { return this.listening > 0 || super.using; }
    get levels() { return this.listening ? [0, 0] : super.levels; }
    get tail() { const p = this.params; return .2 + Math.max(0, ...this.constructor.has(p).map(n => 3 * p['release' + n] + 4 / p['low' + n])) + this.latency * 2; }
    get warmth() { return .14 + this.latency * 2; }
    get widens() { const p = this.params; return this.engaged && this.constructor.has(p).some(n => p['place' + n] === 'apart'); }
    get heeds() { const p = this.params; return this.key && this.constructor.has(p).some(n => p['hears' + n] === 'track') ? [this.key] : []; }
    get heft() { const p = this.params; return p.phase + this.constructor.has(p).filter(n => this.constructor.works(p, n)).map(n => p['place' + n][0]).join(''); } // for Load
    uses(id) { const n = /\d$/.exec(id)?.[0], p = this.params; return !n || p['on' + n] !== 'none' && (!/^(from|to)\d/.test(id) || p['hears' + n] !== 'band') && !(/^steep/.test(id) && !this.linear); }
    keyed() { if (this.core) this.apply(); }

    // ---------- sound
    shape() {
      const p = this.params, C = this.constructor;
      return p.phase + '|' + N.map(n => this.runs(n) ? [this.linear ? '' : C.kind(C.ends(p, n)), p['place' + n], p['sense' + n], p['steep' + n], this.source(n) === this.keyIn ? 'k' : '', C.kind(this.heard(n))].join() : '-').join('|');
    }
    /* Whether band n has to be there: it does something, or automation may make it. */
    runs(n) { const p = this.params; return p['on' + n] !== 'none' && (this.constructor.works(p, n) || !!this.moved && ['on', 'range', 'ratio', 'gain'].some(k => this.moved.has(k + n)) || !!this.moved?.has('amount') || this.listening === n); }
    source(n) { return this.params['hears' + n] === 'track' && this.keyNode ? this.keyIn : null; }
    /* The frequencies band n reacts to. */
    heard(n) { const p = this.params; if (p['hears' + n] === 'band') return this.constructor.ends(p, n); const a = p['from' + n], b = p['to' + n]; return a <= b ? [a, b] : [b, a]; }
    /* Builds all bands and fades over to them. A new detector is closed for a tenth of a second, and the bands before play on that long. */
    build() {
      const {ctx, params: p} = this, C = this.constructor, sr = ctx.sampleRate, t = DAW.now(ctx), old = this.core, gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; };
      const two = n => { n.channelCount = 2; n.channelCountMode = 'explicit'; return n; }, filter = type => { const f = ctx.createBiquadFilter(); f.type = type; return f; }, delay = () => two(ctx.createDelay(1));
      const now = {shape: this.shape(), start: two(gain(1)), fade: gain(1), late: delay(), early: delay(), key: null, bands: [], made: t, at: t, prev: null};
      now.start.connect(now.late); now.start.connect(now.early); // the sound itself, and what the detectors get
      if (old) now.fade.gain.value = 0;
      const split = node => { const s = ctx.createChannelSplitter(2); node.connect(s); return s; };
      /* The middle or the sides of a sound, on both of its sides. */
      const tap = (node, cells) => { if (!cells) return node; const from = split(node), to = ctx.createChannelMerger(2); cells.forEach((v, i) => { const g = gain(v); from.connect(g, i >> 1); g.connect(to, 0, i & 1); }); return to; };
      let last = now.late;
      const sum = this.linear ? two(gain(1)) : null;
      if (sum) now.late.connect(sum);
      for (const n of N) {
        if (!this.runs(n)) continue;
        const place = p['place' + n], b = {n, place, lanes: [], filters: [], cuts: [], fir: null, base: ctx.createConstantSource()}, apart = place === 'apart';
        // what it reacts to
        let from = now.early;
        if (this.source(n)) { if (!now.key) { now.key = delay(); this.keyIn.connect(now.key); } from = now.key; }
        let hear = tap(from, TAP[place]);
        const range = C.kind(this.heard(n));
        for (const [type, end, none] of [['highpass', 0, 'low'], ['lowpass', 1, 'high']]) if (range !== 'all' && range !== none) for (const q of cuts(p['steep' + n])) { const f = filter(type); f.Q.value = q; hear = hear.connect(f); b.cuts.push({f, end}); }
        b.sense = two(gain(1)); hear.connect(b.sense);
        b.base.offset.value = b.base.offset.aimed = 0; b.base.start(); // the band's own gain
        const ears = apart ? split(b.sense) : null;
        for (let i = 0; i < (apart ? 2 : 1); i++) {
          const down = gain(1), up = gain(1), clip = ctx.createWaveShaper(), map = ctx.createWaveShaper(), much = gain(1), all = gain(1);
          clip.curve = new Float32Array([-1, 0, 1]); // no louder than `hi`, or it would take long to come back from there
          down.connect(clip).connect(up);
          const det = new DAW.Follower(ctx, p['sense' + n] === 'average', [down, up]);
          if (ears) ears.connect(det.input, i); else b.sense.connect(det.input);
          det.output.connect(map); map.connect(much).connect(all); b.base.connect(all);
          b.lanes.push({det, down, up, map, much, all});
        }
        // what it does
        /* Lets `node` through as loud as `raise` says for a share of the decibels in `lane`. */
        const vca = (node, lane, share) => { const g = ctx.createGain(), part = gain(share), to = ctx.createWaveShaper(); g.gain.value = 0; to.curve = raise; lane.all.connect(part).connect(to).connect(g.gain); node.connect(g); return {g, part}; };
        if (sum) {
          const fir = b.fir = new DAW.Fir(ctx, DAW.Fir.taps(this.linear, sr));
          tap(now.start, TAP[place]).connect(fir.input);
          if (apart) { const from = split(fir.output), to = ctx.createChannelMerger(2); b.lanes.forEach((l, i) => { const side = gain(1); from.connect(side, i); vca(side, l, 1).g.connect(to, 0, i); }); to.connect(sum); }
          else vca(fir.output, b.lanes[0], 1).g.connect(sum);
        } else {
          const list = this.stagesOf(n), run = (node, lane) => list.reduce((from, [, share, ...terms], k) => {
            const to = gain(1);
            from.connect(to);
            terms.forEach(([type, q, half], j) => {
              const f = type ? filter(type) : null, x = vca(f ? from.connect(f) : from, lane, share * half);
              x.g.connect(to);
              b.filters.push({f, k, j, part: x.part.gain});
            });
            return to;
          }, node);
          if (place === 'both') last = run(last, b.lanes[0]);
          else if (apart) { const from = split(last), to = ctx.createChannelMerger(2); b.lanes.forEach((l, i) => { const side = gain(1); from.connect(side, i); run(side, l).connect(to, 0, i); }); last = to; }
          else { const part = tap(last, TAP[place]), to = two(gain(1)), minus = gain(-1); last.connect(to); run(part, b.lanes[0]).connect(to); part.connect(minus).connect(to); last = to; }
        }
        now.bands.push(b);
      }
      (sum ?? last).connect(now.fade).connect(this.trim);
      this.core = now;
      this.turn(true);
      this.body.connect(now.start);
      for (const g of this.levels_) g.move();
      if (!old) return;
      const drop = c => { this.body.disconnect(c.start); c.fade.disconnect(); this.drop(c); }, early = old.prev && t < old.at, heard = early ? old.prev : old;
      if (t - this.born < .05) { for (const c of [old, old.prev]) if (c) { DAW.forget(c.timer); if (c.start) drop(c); } now.fade.gain.value = 1; return; } // nothing has come through yet
      if (early) { DAW.forget(old.timer); drop(old); } // replaced before it was heard
      const at = now.at = t > heard.made + .05 ? t + Math.max(now.bands.length ? .13 : 0, ...now.bands.map(b => b.fir ? b.fir.full + .02 : 0)) : t, out = heard.fade.gain, into = now.fade.gain;
      now.prev = heard;
      into.setValueAtTime(0, t); into.setValueAtTime(0, at); into.linearRampToValueAtTime(1, at + .02);
      out.cancelScheduledValues(t); out.setValueAtTime(1, t); out.setValueAtTime(1, at); out.linearRampToValueAtTime(0, at + .02);
      now.timer = DAW.after(ctx, at - t + .08, () => { drop(heard); now.prev = null; });
    }
    drop(c) { if (c.key) this.keyIn.disconnect(c.key); for (const b of c.bands) { b.fir?.dispose(); b.base.stop(); b.base.disconnect(); for (const l of b.lanes) l.det.dispose(); } c.bands = []; }
    /* Hands the settings to the bands there are. */
    turn(first = false) {
      const {ctx, params: p, core} = this, C = this.constructor, sr = ctx.sampleRate, top = sr * .49;
      const to = (param, v) => { if (first) param.value = param.aimed = v; else if (param.aimed !== v) DAW.aim(ctx, param, v); };
      const late = this.latency, ahead = Math.min(p.ahead, late);
      to(core.late.delayTime, late); to(core.early.delayTime, late - ahead); if (core.key) to(core.key.delayTime, late - ahead);
      for (const b of core.bands) {
        const {n} = b, ends = C.ends(p, n), heard = this.heard(n), on = p['on' + n] === 'on', law = on ? C.law(p, n) : null, fixed = on ? p['gain' + n] : 0;
        for (const {f, end} of b.cuts) to(f.frequency, clamp(heard[end], 10, top));
        // the detector's gain stands for a level between `lo` and `hi`, and `map` turns that into what the band is to do
        const s = law ? clamp(law.slope, .05, .95) : .5, lo = law?.lo ?? 0, hi = Math.max(lo + .5, law?.hi ?? 0);
        for (const l of b.lanes) {
          to(l.down.gain, lin(-hi)); to(l.up.gain, lin(hi));
          to(l.much.gain, p.amount);
          l.det.set({threshold: lo, ratio: 1 / (1 - s), knee: 0, attack: p['attack' + n], release: p['release' + n]});
        }
        to(b.base.offset, fixed / SPAN);
        b.law = law;
        const T = p['threshold' + n], key = law ? [p['mode' + n], p['range' + n], p['ratio' + n], p['knee' + n], lo - T, hi - T].map(v => v.toFixed?.(3) ?? v).join() : '-';
        if (b.rule !== key) {
          b.rule = key;
          const least = lin(-s * (hi - lo)) * .9, table = Float32Array.from({length: 8193}, (_, i) => {
            const g = (i - 4096) / 4096;
            return !law || g < least ? 0 : law.out(Math.min(hi, lo - 20 * Math.log10(g) / s)) / p.amount / SPAN; // no detector goes under `least` but one that has just been made
          });
          DAW.at(ctx, () => { for (const l of b.lanes) l.map.curve = table; });
        }
        if (b.fir) {
          const sought = [...ends, p['steep' + n]].join();
          if (b.sought !== sought) { b.sought = sought; b.fir.change(() => { const {taps} = b.fir; return DAW.answers(taps, [[Float32Array.from({length: taps + 1}, (_, k) => C.part(ends, p['steep' + n], k * sr / 2 / taps))]]); }); }
        } else {
          const list = this.stagesOf(n);
          for (const {f, k, j, part} of b.filters) { const [at, share, ...terms] = list[k], [, q, half] = terms[j]; to(part, share * half); if (f) { to(f.frequency, clamp(at, 10, top)); to(f.Q, f.type === 'bandpass' ? q : 20 * Math.log10(q)); } }
        }
      }
    }
    /* Whether a rule is about to change so much at once that it would click, unless the bands are built anew and faded over to. */
    leaps() {
      const p = this.params, C = this.constructor;
      return this.core.bands.some(b => { const law = p['on' + b.n] === 'on' ? C.law(p, b.n) : null; for (let L = FLOOR; L <= 0; L += 6) if (Math.abs((law?.out(L) ?? 0) - (b.law?.out(L) ?? 0)) > 3) return true; return false; });
    }
    settle() { if (this.core && this.core.shape !== this.shape()) this.apply(); else super.settle(); }
    apply() {
      if (!this.probeWire) return; // still being made
      if (this.core?.shape !== this.shape() || this.leaps()) this.build(); else this.turn();
      this.aim(this.trim.gain, lin(this.params.output));
      this.past.set(this.input, this.latency);
      if (this.listening) this.listen(this.listening, this.toKey);
      super.settle();
    }
    /* Several settings as one. */
    change(changes) {
      const was = {...this.params};
      Object.assign(this.params, changes); this.preset = '';
      this.apply(); this.turned(was);
    }
    /* Hear only band n as it comes out, or, with `key`, what it reacts to; 0 returns to normal. */
    listen(n, key = false) {
      this.listening = n; this.toKey = key;
      if (n && this.core.shape !== this.shape()) this.build();
      const {alone} = this, from = !n ? null : key ? this.core.bands.find(b => b.n === n)?.sense ?? null : alone.out, was = this.sensed;
      clearTimeout(this.quiet);
      if (n && !key) {
        const [low, high] = this.constructor.ends(this.params, n), top = this.ctx.sampleRate * .49, live = was === alone.out, to = (param, v) => { if (live) param.setTargetAtTime(v, this.ctx.currentTime, .01); else { param.cancelScheduledValues(0); param.value = v; } };
        for (const f of alone.lows) to(f.frequency, low <= LOW ? 0 : low); for (const f of alone.highs) to(f.frequency, high >= HIGH ? this.ctx.sampleRate / 2 : Math.min(high, top));
        alone.cells.forEach((g, i) => to(g.gain, (TAP[this.params['place' + n]] ?? [1, 0, 0, 1])[i]));
        if (!alone.fed) { this.trim.connect(alone.lows[0]); alone.fed = true; }
      }
      if (from) { if (from !== was) { this.probeWire.set(from); this.sensed = from; } if (!was) this.probe.connect(this.output); }
      else if (was) this.quiet = setTimeout(() => { this.probeWire.set(null); this.probe.disconnect(); this.sensed = null; if (alone.fed) { this.trim.disconnect(alone.lows[0]); alone.fed = false; } }, 300);
      this.probe.gain.setTargetAtTime(from ? 1 : 0, this.ctx.currentTime, .01);
      super.settle(); this.blend();
    }

    // ---------- what it does right now, for the picture
    /* How far band n is turned at this moment, apart from its own gain, in decibels. A new detector's meter takes a while to come to rest. */
    moving(n) {
      const b = this.core.bands.find(b => b.n === n), law = b && this.params['on' + n] === 'on' && this.constructor.law(this.params, n);
      if (!law || !this.plugged || this.ctx.currentTime < this.core.made + .7) return 0;
      const s = clamp(law.slope, .05, .95);
      return b.lanes.reduce((sum, l) => sum + law.out(Math.min(law.hi, law.lo - Math.min(0, l.det.reduction) / s)), 0) / b.lanes.length;
    }
    /* How loud what band n reacts to is, in decibels, as the detector sees it. */
    level(n) {
      const b = this.core.bands.find(b => b.n === n);
      if (!b) return -120;
      const a = this.wave ??= new Float32Array(1024), {node} = this.levels_[n - 1];
      node.getFloatTimeDomainData(a);
      let top = 0, all = 0; for (const x of a) { if (x > top) top = x; all += x; }
      return 20 * Math.log10(Math.max(1e-6, this.params['sense' + n] === 'average' ? all / a.length * Math.PI / 2 : top));
    }
    dispose() { super.dispose(); clearTimeout(this.quiet); DAW.forget(this.core.timer); if (this.core.prev) this.drop(this.core.prev); this.drop(this.core); this.probeWire.set(null); }
  }
  /* Every preset starts from here, with [from, to, what is different] for each band. */
  const slow = {attack: .04, release: .2, knee: 12}, fast = {attack: .008, release: .08, knee: 12}, group = (name, list) => list.map(p => [...p, name]);
  Multiband.presets = [
    ['Gentle master', each([20, 120, 1000, 6000, 20000], [
      {threshold: -22, range: -4, ...slow}, {threshold: -24, range: -3, ratio: 1.5, ...slow, attack: .03},
      {threshold: -28, range: -3, ratio: 1.5, ...fast, attack: .015, release: .12}, {threshold: -34, range: -3, ratio: 1.5, ...fast}], {output: 2})],
    ...group('Master', [
      ['Glue in four bands', each([20, 150, 1200, 7000, 20000], [
        {threshold: -26, range: -6, ratio: 2.5, ...slow}, {threshold: -28, range: -5, ...slow, attack: .03}, {threshold: -32, range: -5, ...fast, attack: .015}, {threshold: -38, range: -5, ...fast}], {output: 4})],
      ['Lift the quiet parts', each([20, 150, 1200, 7000, 20000], [
        {threshold: -34, range: 3, ratio: 1.6, ...slow}, {threshold: -34, range: 4, ratio: 1.8, ...slow, attack: .02}, {threshold: -38, range: 4, ratio: 1.8, ...fast}, {threshold: -46, range: 5, ratio: 1.8, ...fast}])],
      ['Dense and loud', each([20, 110, 2500, 20000], [
        {threshold: -30, range: 8, ratio: 3, knee: 10, attack: .02, release: .18}, {threshold: -30, range: 9, ratio: 3, knee: 10, attack: .012, release: .14}, {threshold: -40, range: 10, ratio: 3, knee: 10, attack: .005, release: .09}], {ahead: .005})],
      ['Firm low end', set([[20, 110, {threshold: -24, range: -6, ratio: 3, ...slow, attack: .05}]])],
      ['Kick and bass apart', set([[20, 60, {threshold: -28, range: -3, ...slow}], [60, 180, {threshold: -26, range: -6, ratio: 3, ...slow, attack: .06}]])],
      ['Less harsh', set([[2200, 5500, {threshold: -34, range: -5, ratio: 3, knee: 10, attack: .004, release: .07}]], {output: .5})],
      ['Sparkle that never hurts', set([[8000, HIGH, {threshold: -40, range: -5, ratio: 3, knee: 10, attack: .003, release: .06, gain: 2.5}]])],
      ['Punch back', each([20, 140, 4000, 20000], [
        {mode: 'expand', threshold: -20, range: 3, ratio: 1.5, knee: 8, attack: .005, release: .12}, {mode: 'expand', threshold: -20, range: 2, ratio: 1.3, knee: 8, attack: .005, release: .1}, {mode: 'expand', threshold: -32, range: 3, ratio: 1.4, knee: 8, attack: .002, release: .07}], {output: -2})],
      ['Firm middle, open sides', set([[20, 140, {place: 'side', range: 0, gain: -12}], [140, 5000, {place: 'mid', threshold: -28, range: -3, ...slow}], [2500, HIGH, {place: 'side', threshold: -40, range: 4, ratio: 1.8, ...fast}]], {output: 1.5})],
      ['Exact, linear phase', each([20, 100, 800, 5000, 20000], [
        {threshold: -24, range: -4, ...slow}, {threshold: -26, range: -3, ratio: 1.6, ...slow, attack: .03}, {threshold: -30, range: -3, ratio: 1.6, ...fast, attack: .015}, {threshold: -36, range: -3, ratio: 1.6, ...fast}], {phase: 'medium', ahead: .003, output: 2.5})]
    ]),
    ...group('Voice', [
      ['De-esser', set([[5000, 10500, {threshold: -34, range: -10, ratio: 6, knee: 6, attack: .0008, release: .05}]])],
      ['Even voice', each([90, 280, 2500, 9000], [{threshold: -28, range: -6, ratio: 2.5, knee: 10, attack: .015, release: .15}, {threshold: -28, range: -5, ratio: 2, knee: 12, attack: .01, release: .12}, {threshold: -36, range: -5, ratio: 2.5, knee: 10, attack: .003, release: .08}], {output: 4})],
      ['Too close to the microphone', set([[60, 260, {threshold: -30, range: -9, ratio: 4, knee: 8, attack: .01, release: .15}]])],
      ['Breath and air', set([[7000, HIGH, {threshold: -44, range: 6, ratio: 2, knee: 10, attack: .004, release: .1}]])]
    ]),
    ...group('Drums', [
      ['Drum punch', each([20, 120, 1500, 20000], [
        {mode: 'expand', threshold: -20, range: 4, ratio: 1.6, knee: 6, attack: .002, release: .09}, {mode: 'expand', threshold: -22, range: 3, ratio: 1.5, knee: 6, attack: .001, release: .07}, {mode: 'expand', threshold: -28, range: 3, ratio: 1.5, knee: 6, attack: .0005, release: .05}], {output: -3})],
      ['Cymbals step back', set([[5000, HIGH, {threshold: -36, range: -8, ratio: 3, knee: 10, attack: .006, release: .12}]], {output: 1})],
      ['Bring up the room', each([20, 200, 4000, 20000], [
        {threshold: -36, range: 4, ratio: 2, knee: 10, attack: .004, release: .12}, {threshold: -32, range: 9, ratio: 3, knee: 10, attack: .002, release: .1}, {threshold: -38, range: 7, ratio: 2.5, knee: 10, attack: .001, release: .08}], {ahead: .004})],
      ['Shorter kick and toms', set([[20, 180, {mode: 'expand', threshold: -26, range: -12, ratio: 2, knee: 6, attack: .001, release: .08}]])]
    ]),
    ...group('Bass, guitar and keys', [
      ['Steady bass', each([20, 160, 900], [{threshold: -26, range: -8, ratio: 4, knee: 8, attack: .015, release: .18}, {threshold: -30, range: -5, ratio: 2.5, knee: 10, attack: .008, release: .12}], {output: 1})],
      ['Quieter strings and frets', set([[1200, 6000, {threshold: -34, range: -6, ratio: 4, knee: 8, attack: .001, release: .06}]])],
      ['Tight palm mutes', set([[70, 220, {threshold: -28, range: -8, ratio: 5, knee: 6, attack: .006, release: .09}]])],
      ['Less mud', set([[180, 480, {threshold: -30, range: -6, ratio: 3, knee: 10, attack: .02, release: .18}]])],
      ['Fuller keys', each([80, 500, 5000], [{threshold: -32, range: 4, ratio: 2, knee: 12, attack: .02, release: .2}, {threshold: -34, range: 5, ratio: 2, knee: 12, attack: .012, release: .15}])]
    ]),
    ['Empty', {}]
  ];
  DAW.registerEffect(Multiband);
}
