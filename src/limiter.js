'use strict';
/* The limiter: keeps the peaks of a sound, also those between two samples, under a ceiling of 1. It looks ahead, so it is on its way down before a peak comes.
   The same code runs in three places: as sound code of its own beside the page's (an AudioWorklet, for which the browser loads this very file), inside the page where
   a window does not allow that (see `DAW.limiter.node`), and over a whole song at once (`DAW.limit`). So what is heard, what is measured and what is exported agree.

   There are two stages. The first holds the lowest gain any peak within the look-ahead needs, comes back up at the release, and is averaged over the look-ahead, so that it moves
   smoothly and is all the way down when the peak is there. The second does the same within a moment for what the first let through, which is nothing unless `kind` says so. */
{
  const setUp = () => {
    const MOST = .008, QUICK = .0015, TAPS = 32, ROOM = 10 ** (-.05 / 20); // seconds of look-ahead, and of the second stage; the length of the filter that finds peaks between samples
    const PHASES = [1, 2, 3].map(p => {
      const c = Array.from({length: TAPS}, (_, i) => { const x = i - TAPS / 2 + 1 - p / 4, u = Math.PI * x / (TAPS / 2), w = .42 + .5 * Math.cos(u) + .08 * Math.cos(2 * u); return (x ? Math.sin(Math.PI * x) / (Math.PI * x) : 1) * w; }), sum = c.reduce((a, b) => a + b);
      return Float64Array.from(c, v => v / sum);
    });
    const back = (seconds, rate) => 1 - Math.exp(-1 / (seconds * rate));

    /* The lowest value of a window that moves along. */
    class Lowest {
      constructor(size) { this.mask = size - 1; this.v = new Float32Array(size).fill(1); this.line = new Float64Array(size); this.head = this.count = this.next = 0; }
      reach(to) {
        const {v, line, mask} = this;
        for (; this.next <= to; this.next++) {
          const x = v[this.next & mask];
          while (this.count && v[line[this.head + this.count - 1 & mask] & mask] >= x) this.count--;
          line[this.head + this.count++ & mask] = this.next;
        }
      }
      from(i) { const {line, mask} = this; while (this.count && line[this.head] < i) { this.head = this.head + 1 & mask; this.count--; } return this.count ? this.v[line[this.head] & mask] : 1; }
    }
    /* The average of the last `wide` values. */
    class Mean {
      constructor(size) { this.mask = size - 1; this.v = new Float64Array(size).fill(1); this.sum = 1; this.wide = 1; }
      add(i, x, wide) {
        const {v, mask} = this, at = i & mask;
        if (wide !== this.wide || !at) { v[at] = x; this.wide = wide; this.sum = 0; for (let k = 0; k < wide; k++) this.sum += v[i - k & mask]; } // now and then from the start, so that rounding never adds up
        else { this.sum += x - v[i - wide & mask]; v[at] = x; }
        return this.sum / wide;
      }
    }
    /* What one side goes through, or both when they are linked. */
    class Side {
      constructor(size) {
        this.mask = size - 1;
        this.need = new Float32Array(size).fill(1); this.done = new Float32Array(size).fill(1);
        this.a = new Lowest(size); this.b = new Lowest(size); this.even = [new Mean(size), new Mean(size), new Mean(size)];
        this.g = this.slow = this.h = 1;
      }
      copy(s) {
        for (const k of ['need', 'done']) this[k].set(s[k]);
        for (const k of ['a', 'b']) { this[k].v.set(s[k].v); this[k].line.set(s[k].line); for (const n of ['head', 'count', 'next']) this[k][n] = s[k][n]; }
        s.even.forEach((m, i) => { this.even[i].v.set(m.v); this.even[i].sum = m.sum; this.even[i].wide = m.wide; });
        this.g = s.g; this.slow = s.slow; this.h = s.h;
      }
      /* `need` is the gain that place `p` asks for. Returns the gain for the place `quick` + `most` before it. */
      step(p, need, c) {
        const {mask} = this, one = p - c.most, out = one - c.quick;
        this.need[p & mask] = need;
        this.a.v[p & mask] = Math.min(1, need * c.over);
        this.a.reach(one + c.ahead);
        const m = this.a.from(one);
        let {g} = this;
        if (c.even) { // after a long stretch of work it comes back slowly, and after a single peak at once
          g = m < g ? m : Math.min(m, g < this.slow ? g + (this.slow - g) * c.back + (1 - g) * c.late : g + (1 - g) * (this.slow > .97 ? c.back : c.late));
          this.slow += (g - this.slow) * (g < this.slow ? c.tire : c.late);
        } else { g = Math.min(m, g + (1 - g) * c.back); this.slow = g; }
        this.g = g;
        const half = c.even ? c.ahead >> 1 : 0;
        let v = this.even[0].add(one, g, c.ahead - half + 1);
        v = this.even[1].add(one, v, half + 1);
        v = Math.min(1, v);
        this.done[one & mask] = v;
        const left = this.need[one & mask] / v;
        this.b.v[one & mask] = left < 1 ? left : 1;
        this.b.reach(out + c.soon);
        this.h = Math.min(this.b.from(out), this.h + (1 - this.h) * c.fast);
        return Math.min(this.need[out & mask], this.done[out & mask] * Math.min(1, this.even[2].add(out, this.h, c.soon + 1)));
      }
    }

    class Limiter {
      static MOST = MOST;
      static KINDS = ['clean', 'balanced', 'punchy'];
      static latency(rate) { return Math.round(MOST * rate) + Math.round(QUICK * rate) + TAPS / 2; } // in samples, whatever the look-ahead is, so that turning it moves nothing
      constructor(rate) {
        const most = Math.round(MOST * rate), quick = Math.round(QUICK * rate);
        let size = 1024;
        while (size < (most + quick + TAPS) * 2) size *= 2;
        Object.assign(this, {rate, most, quick, mask: size - 1, n: size, loud: -1e9});
        this.x = [new Float32Array(size), new Float32Array(size)]; this.between = [new Float32Array(size), new Float32Array(size)]; this.top = new Float32Array(size);
        this.sides = [new Side(size), new Side(size)]; this.apart = false;
        for (const s of this.sides) { s.a.next = this.n - TAPS / 2 - most; s.b.next = s.a.next - quick; }
        this.set({release: .09, ahead: .004, link: 1, kind: 1});
      }
      set({release, ahead, link, kind}) {
        if (this.release === release && this.look === ahead && this.link === link && this.kind === kind) return;
        const {rate, most, quick} = this, wide = Math.max(0, Math.min(most, Math.round(ahead * rate)));
        Object.assign(this, {release, look: ahead, link, kind});
        this.c = {most, quick, ahead: wide, soon: Math.min(quick, wide), even: kind < .5, over: kind > 1.5 ? 10 ** (3 / 20) : 1,
          back: back(Math.max(.001, release), rate), late: back(Math.max(.001, release) * 6, rate), tire: back(Math.max(.02, release * 1.5), rate), fast: back(.012, rate)};
      }
      /* Takes `n` samples from l and r and fills outL and outR, which come `latency` samples late. `gain` gets the lower gain of the two sides and `peak` how high it came in, if they are there. */
      run(l, r, outL, outR, gain, peak, n) {
        const {x: [a, b], between: [ia, ib], top, mask, sides: [s0, s1], c, link} = this, late = c.most + c.quick, H = TAPS / 2, apart = link < .9995;
        if (apart && !this.apart) s1.copy(s0);
        this.apart = apart;
        for (let i = 0; i < n; i++) {
          const t = this.n++, u = l[i] || 0, w = r[i] || 0, p = t - H; // NaN would stay for good
          a[t & mask] = u; b[t & mask] = w;
          if (u > .5 || u < -.5 || w > .5 || w < -.5) this.loud = t;
          let pa = 0, pb = 0;
          if (t - this.loud < TAPS) for (let k = 0; k < 3; k++) { // between this sample and the next
            const f = PHASES[k];
            let va = 0, vb = 0;
            for (let j = 0, q = p - H + 1; j < TAPS; j++, q++) { va += f[j] * a[q & mask]; vb += f[j] * b[q & mask]; }
            if (va < 0) va = -va; if (vb < 0) vb = -vb;
            if (va > pa) pa = va; if (vb > pb) pb = vb;
          }
          ia[p & mask] = pa; ib[p & mask] = pb;
          const xa = Math.abs(a[p & mask]), xb = Math.abs(b[p & mask]), ha = Math.max(xa, pa, ia[p - 1 & mask]), hb = Math.max(xb, pb, ib[p - 1 & mask]), high = ha > hb ? ha : hb;
          top[p & mask] = high;
          const all = high > ROOM ? ROOM / high : 1, o = p - late;
          let ga, gb;
          if (apart) {
            const na = ha > ROOM ? ROOM / ha : 1, nb = hb > ROOM ? ROOM / hb : 1;
            ga = s0.step(p, na + (all - na) * link, c); gb = s1.step(p, nb + (all - nb) * link, c);
          } else ga = gb = s0.step(p, all, c);
          outL[i] = a[o & mask] * ga; outR[i] = b[o & mask] * gb;
          if (gain) gain[i] = ga < gb ? ga : gb;
          if (peak) peak[i] = top[o & mask];
        }
      }
    }
    return Limiter;
  };
  /* What the audio thread, or the page in its place, does with a block. Channels in: left, right, and the settings as steady signals, so that automation is exact in a render too.
     Channels out: left, right, how much was taken off (0 to 1), and how high the peaks came in. */
  const block = (core, i, o, a, n) => {
    core.set({release: i[2][a] || .09, ahead: i[3][a], link: i[4][a], kind: i[5][a]});
    const at = d => a || n !== d.length ? d.subarray(a, a + n) : d, taken = at(o[2]);
    core.run(at(i[0]), at(i[1]), at(o[0]), at(o[1]), taken, at(o[3]), n);
    for (let k = 0; k < n; k++) taken[k] = 1 - taken[k];
  };

  if (typeof registerProcessor === 'function') {
    const Limiter = setUp();
    registerProcessor('daw-limiter', class extends AudioWorkletProcessor {
      constructor() { super(); this.core = new Limiter(sampleRate); this.still = 0; this.on = true; this.port.onmessage = () => { this.on = false; }; }
      process([i], [o]) {
        const n = o[0].length, silent = i.length < 6 || !i[2][0];
        if (silent) { this.still += n; if (this.still > sampleRate) return this.on; } else this.still = 0;
        block(this.core, silent ? [...[0, 1].map(() => new Float32Array(n)), ...[.09, .004, 1, 1].map(v => new Float32Array(n).fill(v))] : i, o, 0, n);
        return this.on;
      }
    });
  } else {
    const Limiter = DAW.Limiter = setUp(), PAGE = 8192, wait = ms => new Promise(r => setTimeout(r, ms)), loaded = new WeakMap(), ready = new WeakSet();
    const source = () => `${'const setUp=' + setUp};const block=${block};{${worker}}`;
    const worker = `const Limiter=setUp();registerProcessor('daw-limiter',class extends AudioWorkletProcessor{constructor(){super();this.core=new Limiter(sampleRate);this.still=0;this.on=true;this.port.onmessage=()=>{this.on=false}}
process([i],[o]){const n=o[0].length,silent=i.length<6||!i[2][0];if(silent){this.still+=n;if(this.still>sampleRate)return this.on}else this.still=0;
block(this.core,silent?[...[0,1].map(()=>new Float32Array(n)),...[.09,.004,1,1].map(v=>new Float32Array(n).fill(v))]:i,o,0,n);return this.on}})`;
    let way = null; // how this window lets sound code in: 'file', 'blob', or '' for not at all
    const urls = {file: () => 'src/limiter.js', blob: () => URL.createObjectURL(new Blob([source()], {type: 'text/javascript'}))};
    const limiter = DAW.limiter = {
      onway() {}, // called once it is known
      get way() { return way; },
      /* Call and wait before a limiter is made in an audio context. Resolves whether its code runs beside the page's. */
      load(ctx) {
        if (!loaded.has(ctx)) loaded.set(ctx, (async () => {
          for (const k of way === null ? ['file', 'blob'] : way ? [way] : []) {
            try { await Promise.race([ctx.audioWorklet.addModule(urls[k]()), wait(5000).then(() => { throw new Error('no answer'); })]); ready.add(ctx); if (way !== k) { way = k; limiter.onway(k); } return true; }
            catch { /* the next way */ }
          }
          way = '';
          limiter.onway('');
          return false;
        })());
        return loaded.get(ctx);
      },
      /* Whether `load` has come to an end there: true, false, or null for not yet. */
      state: ctx => ready.has(ctx) ? true : way === '' ? false : null,
      /* Seconds from in to out. */
      latency: ctx => (Limiter.latency(ctx.sampleRate) + (way === '' ? 2 * PAGE : 0)) / ctx.sampleRate,
      /* An audio node with the channels described at `block`, and `stop`. */
      node(ctx) {
        if (ready.has(ctx)) {
          const node = new AudioWorkletNode(ctx, 'daw-limiter', {numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [4], channelCount: 6, channelCountMode: 'explicit', channelInterpretation: 'discrete'});
          return {node, stop: () => node.port.postMessage('stop')};
        }
        const node = ctx.createScriptProcessor(PAGE, 6, 4), core = new Limiter(ctx.sampleRate); // old, but every window has it. It comes two blocks late, and stutters when the page is very busy
        node.onaudioprocess = ({inputBuffer: i, outputBuffer: o}) => { const a = [0, 1, 2, 3, 4, 5].map(c => i.getChannelData(c)), b = [0, 1, 2, 3].map(c => o.getChannelData(c)); for (let k = 0; k < PAGE; k += 128) block(core, a, b, k, 128); };
        return {node, stop: () => { node.onaudioprocess = null; }};
      }
    };

    const breathe = () => new Promise(r => { const m = new MessageChannel(); m.port1.onmessage = () => { m.port1.close(); r(); }; m.port2.postMessage(0); });
    /* The limiter over a finished sound {left, right, rate}. `gain` and `ceiling` are in decibels, the rest as in Limiter.set, `kind` by its name, and `volume` is a number or a function of seconds for what comes after it.
       `each(l, r, from, taken)` gets the result in pieces, in order, and must not keep them; `taken` is the most that was taken off in each stretch of 512 samples. Resolves false when it was stopped. */
    DAW.limit = async ({left, right, rate}, {gain = 0, ceiling = -1, release = .09, ahead = .004, link = 1, kind = 'balanced', volume = 1, on = true}, each, {progress = () => {}, stopped = () => false} = {}) => {
      const N = 512, PIECE = N * 64, n = left.length, core = new Limiter(rate), late = on ? Limiter.latency(rate) : 0, up = 10 ** ((gain - ceiling) / 20), down = 10 ** (ceiling / 20), l = new Float32Array(N), r = new Float32Array(N), g = new Float32Array(N), high = new Float32Array(N);
      core.set({release, ahead, link, kind: Limiter.KINDS.indexOf(kind)});
      const a = new Float32Array(PIECE + N), b = new Float32Array(PIECE + N), taken = new Float32Array(PIECE / N);
      if (on) for (let i = 0; i < late; i += N) { // what comes in before the first sample goes out
        const m = Math.min(N, late - i);
        for (let k = 0; k < m; k++) { l[k] = (left[i + k] ?? 0) * up; r[k] = (right[i + k] ?? 0) * up; }
        core.run(l, r, a, b, null, null, m);
      }
      for (let from = 0; from < n; from += PIECE) {
        const size = Math.min(PIECE, n - from);
        for (let i = 0, j = 0; i < size; i += N, j++) {
          const m = Math.min(N, size - i), at = from + i + late, x = a.subarray(i, i + m), y = b.subarray(i, i + m);
          if (on) {
            for (let k = 0; k < m; k++) { const q = at + k; l[k] = q < n ? left[q] * up : 0; r[k] = q < n ? right[q] * up : 0; }
            core.run(l, r, x, y, g, high, m);
            let low = 1; for (let k = 0; k < m; k++) if (g[k] < low) low = g[k];
            taken[j] = 1 - low;
          } else { x.set(left.subarray(at, at + m)); y.set(right.subarray(at, at + m)); taken[j] = 0; }
          const v0 = volume.call ? volume((from + i) / rate) : volume, v1 = volume.call ? volume((from + i + m) / rate) : volume, k0 = on ? down : 1;
          if (v0 !== 1 || v1 !== 1 || k0 !== 1) for (let k = 0; k < m; k++) { const v = (v0 + (v1 - v0) * k / m) * k0; x[k] *= v; y[k] *= v; }
        }
        each(a.subarray(0, size), b.subarray(0, size), from, taken.subarray(0, Math.ceil(size / N)));
        progress((from + size) / n);
        await breathe();
        if (stopped()) return false;
      }
      return true;
    };
  }
}
