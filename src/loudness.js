'use strict';
/* Loudness: measuring it as streaming services do (ITU-R BS.1770, in LUFS), and bringing a finished mix to a chosen
   loudness with a limiter that keeps the peaks, also those between two samples, under a ceiling. */
{
  const breathe = () => new Promise(r => { const m = new MessageChannel(); m.port1.onmessage = () => { m.port1.close(); r(); }; m.port2.postMessage(0); });
  const db = v => 10 ** (v / 20), toDb = v => 20 * Math.log10(v + 1e-12);

  /* The two filters of BS.1770 for any sample rate: a high shelf, then a low cut. */
  const weighting = rate => {
    const at = (f, Q, make) => { const K = Math.tan(Math.PI * f / rate), a0 = 1 + K / Q + K * K; return [...make(K, a0), 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]; };
    const Vh = db(3.999843853973347), Vb = Vh ** .4996667741545416, Q = .7071752369554196;
    return [at(1681.974450955533, Q, (K, a0) => [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]), at(38.13547087602444, .5003270373238773, () => [1, -2, 1])];
  };
  DAW.weighting = weighting;
  DAW.lufs = p => lufs(p);
  const lufs = p => -.691 + 10 * Math.log10(p + 1e-20), mean = list => list.reduce((s, p) => s + p, 0) / list.length;
  /* Loudness of all blocks together, without the quiet ones. */
  const gated = blocks => {
    const heard = blocks.filter(p => lufs(p) > -70);
    if (!heard.length) return -Infinity;
    const gate = lufs(mean(heard)) - 10;
    return lufs(mean(heard.filter(p => lufs(p) > gate)));
  };
  /* Everything there is to say about a sound that comes in pieces: `add(left, right)` them in order, and `end()` gives {lufs, range, peak, short}.
     `range` is how far apart the quiet and the loud parts are (EBU Tech 3342, in LU), `peak` the true peak as a factor, and `short` the loudness of the 3 seconds before every tenth of a second. */
  DAW.Survey = class {
    constructor(rate, peaks = true) {
      Object.assign(this, {rate, hop: Math.round(rate / 10), power: [], sum: 0, n: 0, peak: 0, state: [new Float64Array(6), new Float64Array(6)], tail: peaks ? [new Float32Array(TAPS - 1), new Float32Array(TAPS - 1)] : null});
      this.filters = weighting(rate);
    }
    add(left, right) {
      const [[b0, b1, b2, a1, a2], [, , , c1, c2]] = this.filters, {hop, state} = this, size = left.length;
      for (let from = 0; from < size;) {
        const to = Math.min(size, from + hop - this.n);
        for (const [c, d] of [left, right].entries()) {
          const s = state[c];
          let [x1, x2, y1, y2, z1, z2] = s, sum = 0;
          for (let i = from; i < to; i++) {
            const x = d[i], y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2, z = y - 2 * y1 + y2 - c1 * z1 - c2 * z2;
            x2 = x1; x1 = x; y2 = y1; y1 = y; z2 = z1; z1 = z;
            sum += z * z;
          }
          s[0] = x1; s[1] = x2; s[2] = y1; s[3] = y2; s[4] = z1; s[5] = z2;
          this.sum += sum;
        }
        this.n += to - from; from = to;
        if (this.n === hop) { this.power.push(this.sum / hop); this.sum = this.n = 0; }
      }
      if (this.tail) [left, right].forEach((d, c) => { // with the end of the piece before, so that nothing between them is missed
        const had = this.tail[c], all = new Float32Array(had.length + d.length);
        all.set(had); all.set(d, had.length);
        this.peak = highest(all, this.peak);
        this.tail[c] = all.slice(-had.length);
      });
    }
    end() {
      const {power} = this, over = wide => { let s = 0; return power.map((p, i) => { s += p - (i >= wide ? power[i - wide] : 0); return Math.max(0, s) / wide; }); };
      const all = over(4).slice(3), threes = over(30), whole = threes.slice(29);
      const loud = whole.filter(p => lufs(p) > -70), gate = loud.length ? lufs(mean(loud)) - 20 : 0, list = loud.map(lufs).filter(v => v > gate).sort((a, b) => a - b), at = q => list[Math.round((list.length - 1) * q)];
      return {lufs: gated(all.length ? all : [mean(power.length ? power : [0])]), range: list.length ? at(.95) - at(.1) : 0, peak: this.peak, short: threes.map((p, i) => lufs(i < 29 ? p * 30 / (i + 1) : p))};
    }
  };
  /* Integrated loudness. `gain` is an optional curve to apply on the way, and `k` a fixed gain. */
  DAW.loudness = async ({left, right, rate}, k = 1, gain = null) => {
    const [[b0, b1, b2, a1, a2], [, , , c1, c2]] = weighting(rate), hop = Math.round(rate / 10), n = left.length, power = [];
    for (const d of [left, right]) {
      let x1 = 0, x2 = 0, y1 = 0, y2 = 0, z1 = 0, z2 = 0, i = 0;
      for (let h = 0; i < n; h++) {
        const end = Math.min(n, i + hop);
        let sum = 0;
        for (; i < end; i++) {
          const x = d[i] * (gain ? k * gain[i] : k), y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2, z = y - 2 * y1 + y2 - c1 * z1 - c2 * z2;
          x2 = x1; x1 = x; y2 = y1; y1 = y; z2 = z1; z1 = z;
          sum += z * z;
        }
        power[h] = (power[h] ?? 0) + sum;
        if (h % 200 === 199) await breathe();
      }
    }
    // blocks of .4 s, one every .1 s; the quiet ones do not count
    const whole = Math.max(1, Math.floor(n / hop) - 3), wide = Math.min(4 * hop, n), blocks = Array.from({length: whole}, (_, i) => (power[i] + (power[i + 1] ?? 0) + (power[i + 2] ?? 0) + (power[i + 3] ?? 0)) / wide);
    return gated(blocks);
  };

  /* The peak at each sample, on either side, counting what lies between it and the next (four times oversampled). */
  const TAPS = 32, PHASES = [1, 2, 3].map(p => {
    const c = Array.from({length: TAPS}, (_, i) => { const x = i - TAPS / 2 + 1 - p / 4, u = Math.PI * x / (TAPS / 2), w = .42 + .5 * Math.cos(u) + .08 * Math.cos(2 * u); return (x ? Math.sin(Math.PI * x) / (Math.PI * x) : 1) * w; }), sum = c.reduce((a, b) => a + b);
    return Float64Array.from(c, v => v / sum);
  });
  /* The highest peak of one side, if it is over `top`. Only stretches that could hold one are looked at closely. */
  const highest = (d, top) => {
    const n = d.length, before = TAPS / 2 - 1;
    for (let from = 0; from < n; from += 64) {
      const to = Math.min(n, from + 64);
      let big = 0;
      for (let i = Math.max(0, from - before), e = Math.min(n, to + TAPS / 2); i < e; i++) { const a = Math.abs(d[i]); if (a > big) big = a; }
      if (big * 1.6 < top) continue;
      for (let i = from; i < to; i++) {
        const a = Math.abs(d[i]);
        if (a > top) top = a;
        if (i >= before && i + TAPS / 2 < n && (a * 1.6 > top || Math.abs(d[i + 1]) * 1.6 > top || a * 4 > top)) for (const c of PHASES) { let v = 0; for (let t = 0, j = i - before; t < TAPS; t++, j++) v += c[t] * d[j]; if (v < 0) v = -v; if (v > top) top = v; }
      }
    }
    return top;
  };
  const peaksOf = async ({left, right}, low = 0) => {
    const n = left.length, out = new Float32Array(n), before = TAPS / 2 - 1;
    for (const d of [left, right]) for (let from = 0; from < n; from += 64) {
      const to = Math.min(n, from + 64);
      let big = 0;
      for (let i = Math.max(0, from - before), e = Math.min(n, to + TAPS / 2); i < e; i++) { const a = Math.abs(d[i]); if (a > big) big = a; }
      if (big * 2 < low) { for (let i = from; i < to; i++) out[i] = Math.max(out[i], big); continue; } // too quiet to matter
      for (let i = from; i < to; i++) {
        let top = Math.abs(d[i]);
        if (i >= before && i + TAPS / 2 < n) for (const c of PHASES) { let v = 0; for (let t = 0, j = i - before; t < TAPS; t++, j++) v += c[t] * d[j]; if (v < 0) v = -v; if (v > top) top = v; }
        if (top > out[i]) out[i] = top;
      }
      if (!(from % 1048576)) await breathe();
    }
    return out;
  };
  const most = list => { let m = 0; for (const v of list) if (v > m) m = v; return m; };
  DAW.truePeak = async mix => most(await peaksOf(mix));

  /* The limiter's gain at every sample when the mix is turned up by `k`. It starts down a moment before a peak, so nothing
     gets through, and comes back up over about a tenth of a second. */
  const limit = (peaks, k, ceiling, rate, out) => {
    const n = peaks.length, ahead = Math.max(1, Math.round(.004 * rate)), back = 1 - Math.exp(-1 / (.09 * rate)), line = new Int32Array(ahead + 2);
    const need = i => { const p = peaks[i] * k; return p > ceiling ? ceiling / p : 1; };
    let head = 0, size = 0, g = 1, low = 1, slot = 0;
    const push = i => { // `line` holds the places of the lowest gains to come, lowest first
      const v = need(i);
      while (size && need(line[(head + size - 1) % line.length]) >= v) size--;
      line[(head + size++) % line.length] = i;
    };
    for (let i = 0; i < Math.min(ahead, n); i++) push(i);
    g = size ? need(line[head]) : 1; // a peak right at the start finds it down already
    const held = new Float64Array(ahead + 1).fill(g); // the last gains, averaged so that it moves smoothly
    let sum = g * (ahead + 1);
    for (let i = 0; i < n; i++) {
      if (i + ahead < n) push(i + ahead);
      while (size && line[head] < i) { head = (head + 1) % line.length; size--; }
      const m = size ? need(line[head]) : 1;
      g = Math.min(m, g + (1 - g) * back);
      sum += g - held[slot]; held[slot] = g; slot = slot === ahead ? 0 : slot + 1;
      const v = Math.min(1, sum / (ahead + 1));
      out[i] = v;
      if (v < low) low = v;
    }
    return low;
  };

  /* Changes `mix` in place so that it is as loud as `lufs`, with no peak over `ceiling` decibels.
     How far the limiter may go depends on the goal, see DAW.Goal.most. Resolves {lufs, peak, limited, short}: what came out, how far the limiter went, and whether the goal would have taken more. */
  DAW.master = async (mix, {lufs, ceiling = -1, progress = () => {}, stopped = () => false}) => {
    const {left, right, rate} = mix, top = db(ceiling), hardest = DAW.Goal.most(lufs), was = await DAW.loudness(mix);
    if (was === -Infinity) return {lufs: was, peak: 0, limited: 0, short: true};
    progress(.2);
    let gain = lufs - was, peaks = await peaksOf(mix, top / db(gain + hardest + 2)), low = 1, now = lufs, short = false;
    progress(.5);
    const curve = new Float32Array(left.length), roof = ceiling + hardest - toDb(most(peaks)); // turned up no further than this
    if (gain > roof) { gain = roof; short = true; }
    const room = db(-.05) * top;
    for (let i = 0; i < 9; i++) {
      low = limit(peaks, db(gain), room, rate, curve);
      await breathe();
      now = await DAW.loudness(mix, db(gain), curve);
      if (stopped()) return null;
      progress(.5 + .45 * (i + 1) / 9);
      const off = lufs - now;
      if (i === 8 || Math.abs(off) < .05 || (off > 0 && gain >= roof)) break;
      gain = Math.min(roof, gain + off * (off > 0 && low < .9 ? low < .2 ? 2.2 : 1.5 : 1)); // a working limiter eats some of what is added, and more the harder it works
    }
    short = now < lufs - .3;
    const k = db(gain);
    for (const d of [left, right]) for (let i = 0; i < d.length; i++) d[i] *= k * curve[i];
    peaks = null;
    const peak = await DAW.truePeak(mix);
    if (peak > top) now -= toDb(peak / top);
    if (peak > top) for (const d of [left, right]) for (let i = 0; i < d.length; i++) d[i] *= top / peak;
    progress(1);
    return {lufs: now, peak: Math.min(peak, top), limited: -toDb(low), short};
  };
}
