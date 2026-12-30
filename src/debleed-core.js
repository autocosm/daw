'use strict';
/* The second half of De-Bleed: turns down, frequency by frequency, what is left of the other microphone's sound. debleed.js has taken out before it what always arrives the same way.
   The same code runs as sound code of its own beside the page's (an AudioWorklet, for which the browser loads this very file) and inside the page where a window does not allow that, as in limiter.js.

   The sound is cut into short pieces that overlap, and each is taken apart into its frequencies. How loud the bleed must be at each is known: as loud as the other microphone is there, times
   what was learned (`profile`). A frequency that is not much louder than that is bleed, and goes down by up to `duck`; one that is much louder stays as it is. Pieces that nothing is taken from are
   put back together as they were. Everything comes out `latency` samples late, whatever is set. */
{
  const setUp = () => {
    const FIRST = 25, STEPS = 6, BANDS = 60, TINY = 1e-20, SETTINGS = 17; // bands of a sixth of an octave, from 25 Hz to about 23 kHz
    class Fft {
      constructor(n) {
        this.n = n; this.cos = new Float64Array(n / 2); this.sin = new Float64Array(n / 2); this.swap = new Uint32Array(n);
        for (let i = 0; i < n / 2; i++) { this.cos[i] = Math.cos(2 * Math.PI * i / n); this.sin[i] = -Math.sin(2 * Math.PI * i / n); }
        for (let i = 1, j = 0; i < n; i++) { let bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; this.swap[i] = j; }
      }
      /* In place, without scaling. With `re` and `im` the other way round it goes back. */
      run(re, im) {
        const {n, cos, sin, swap} = this;
        for (let i = 1; i < n; i++) { const j = swap[i]; if (i < j) { let x = re[i]; re[i] = re[j]; re[j] = x; x = im[i]; im[i] = im[j]; im[j] = x; } }
        for (let i = 0; i < n; i += 2) { const a = re[i + 1], b = im[i + 1]; re[i + 1] = re[i] - a; im[i + 1] = im[i] - b; re[i] += a; im[i] += b; }
        for (let half = 2, step = n >> 2; half < n; half <<= 1, step >>= 1) for (let k = 0, w = 0; k < half; k++, w += step) {
          const c = cos[w], s = sin[w];
          for (let i = k; i < n; i += half << 1) { const j = i + half, a = re[j] * c - im[j] * s, b = re[j] * s + im[j] * c; re[j] = re[i] - a; im[j] = im[i] - b; re[i] += a; im[i] += b; }
        }
      }
    }
    const power = db => 10 ** (db / 10);

    class Ducker {
      static latency(rate) { return rate > 64000 ? 4096 : 2048; }
      /* `fast` works in pieces a quarter as long: closer in time, for drums, but rougher by frequency. */
      constructor(rate, fast = false) {
        const most = Ducker.latency(rate), n = this.n = fast ? most / 4 : most, half = n / 2;
        this.rate = rate; this.hop = n / 4; this.fft = new Fft(n); this.wait = most - n; this.fast = fast;
        this.mask = most * 2 - 1; this.at = 0;
        this.in = [0, 1, 2, 3].map(() => new Float32Array(most * 2)); this.out = [0, 1].map(() => new Float32Array(most * 2));
        this.win = Float64Array.from({length: n}, (_, i) => Math.sqrt(.5 - .5 * Math.cos(2 * Math.PI * (i + .5) / n)));
        for (const k of ['xr', 'xi', 'rr', 'ri']) this[k] = new Float64Array(n);
        for (const k of ['ref', 'even', 'bleed', 'clean', 'raw', 'share']) this[k] = new Float64Array(half + 1);
        this.gain = new Float64Array(half + 1).fill(1);
        this.first = new Float64Array(half + 1); this.left = new Float64Array(half + 1); this.known = false; this.reach = 1;
        this.set_ = new Float64Array(SETTINGS); this.same = ''; this.taken = 0;
      }
      /* What was learned: in decibels for each band, how loud the bleed is beside the other microphone before and after it was cancelled in full, and how much of that Length lets through. */
      profile(p) {
        this.known = !!p; this.same = '';
        if (!p) return;
        this.reach = p.reach;
        const {n, rate} = this;
        for (let k = 0; k <= n / 2; k++) {
          const at = Math.max(0, Math.min(BANDS - 1.001, Math.log2(Math.max(k, .5) * rate / n / FIRST) * STEPS)), i = at | 0, u = at - i;
          this.first[k] = power(p.first[i] * (1 - u) + p.first[i + 1] * u); this.left[k] = power(p.left[i] * (1 - u) + p.left[i + 1] * u);
        }
      }
      /* s: duck, sense, smooth, release, tail, cancel, low, high, and three times freq, amount, width. */
      set(s) {
        const same = s.join();
        if (same === this.same) return;
        this.same = same; this.set_.set(s);
        const {n, rate, share, first, left} = this, [, sense, , , , cancel, low, high] = s, part = (1 - (1 - cancel) ** 2) * this.reach;
        for (let k = 0; k <= n / 2; k++) {
          const f = Math.max(k, .5) * rate / n;
          let db = sense;
          for (let j = 8; j < SETTINGS; j += 3) if (s[j + 1]) { const x = Math.log2(f / s[j]) / s[j + 2]; db += s[j + 1] * Math.exp(-2.77 * x * x); } // half as much at half the width to either side
          const lo = low <= 20 ? 1 : 1 / (1 + (low / f) ** 12), hi = high >= 20000 ? 1 : 1 / (1 + (f / high) ** 12), in_ = lo * hi;
          share[k] = (first[k] - (first[k] - left[k]) * part * in_) * power(db) * in_ ** 2;
        }
      }
      /* Four sounds in: left and right, and the other microphone's left and right. */
      run(l, r, a, b, outL, outR, n) {
        const {in: [il, ir, ia, ib], out: [ol, or], mask, hop, wait} = this;
        for (let i = 0; i < n; i++) {
          const at = this.at, to = at & mask;
          il[to] = l[i]; ir[to] = r[i]; ia[to] = a[i]; ib[to] = b[i];
          const from = at - this.n - wait & mask;
          outL[i] = ol[from]; outR[i] = or[from]; ol[from] = 0; or[from] = 0;
          this.at = at + 1;
          if (!(this.at % hop)) this.piece();
        }
      }
      piece() {
        const {n, hop, win, xr, xi, rr, ri, in: [il, ir, ia, ib], out: [ol, or], mask, ref, even, bleed, clean, raw, gain, share, fft, rate} = this, half = n / 2, from = this.at - n, [duck, , smooth, release, tail] = this.set_;
        const idle = !this.known || !(duck > .01);
        let changed = false;
        for (let i = 0; i < n; i++) { const p = from + i & mask, w = win[i]; xr[i] = il[p] * w; xi[i] = ir[p] * w; rr[i] = ia[p] * w; ri[i] = ib[p] * w; }
        if (idle) { gain.fill(1); clean.fill(0); this.taken = 0; }
        else {
          const floor = 10 ** (-duck / 20), step = hop / rate, keep = Math.exp(-step / .03), late = tail > .001 ? Math.exp(-6.9 * step / tail) : 0, shut = Math.exp(-step / Math.max(.003, release / 2.3)), prior = .6 + .38 * smooth, wide = Math.round((this.fast ? 1 : 3) * (.4 + 2.6 * smooth));
          fft.run(rr, ri);
          for (let k = 0; k <= half; k++) { const m = n - k & n - 1; ref[k] = (rr[k] * rr[k] + ri[k] * ri[k] + rr[m] * rr[m] + ri[m] * ri[m]) / 2; } // both sides together
          let sum = 0, some = 0;
          for (let k = -2; k <= half; k++) { // evened out over five frequencies, and a little in time
            if (k + 2 <= half) sum += ref[k + 2]; if (k - 3 >= 0) sum -= ref[k - 3];
            if (k < 0) continue;
            const now = Math.max(0, sum) / 5, was = even[k];
            even[k] = now > was ? now + (was - now) * keep * .5 : now + (was - now) * keep;
            const e = even[k] * share[k], old = bleed[k] * late;
            bleed[k] = e > old ? e : old;
            some += bleed[k];
          }
          fft.run(xr, xi);
          if (some > TINY || changed || this.taken) {
            let low = 1;
            for (let k = 0; k <= half; k++) {
              const m = n - k & n - 1, x = (xr[k] * xr[k] + xi[k] * xi[k] + xr[m] * xr[m] + xi[m] * xi[m]) / 2, e = bleed[k] * 2.2 + TINY;
              const ratio = prior * clean[k] / e + (1 - prior) * Math.max(0, x / e - 1), g = ratio / (1 + ratio); // what is there beside the bleed, judged by this piece and by the last
              clean[k] = g * g * x;
              raw[k] = g;
            }
            // evened out over neighbors, held a moment, and never below the floor
            let run = 0, count = 0;
            for (let k = -wide; k <= half; k++) {
              if (k + wide <= half) { run += raw[k + wide]; count++; } if (k - wide - 1 >= 0) { run -= raw[k - wide - 1]; count--; }
              if (k < 0) continue;
              const g = Math.max(raw[k], Math.min(1, run / count)), was = gain[k], to = floor + (1 - floor) * g, held = floor + (was - floor) * shut;
              gain[k] = to > held ? to : held;
              if (gain[k] < low) low = gain[k];
            }
            changed = low < .99999;
            this.taken = low < .99999 ? 1 : 0;
          } else { gain.fill(1); }
          if (changed) {
            for (let k = 0; k <= half; k++) { const g = gain[k], m = n - k; xr[k] *= g; xi[k] *= g; if (k && k < half) { xr[m] *= g; xi[m] *= g; } }
            fft.run(xi, xr); // back again
            for (let i = 0; i < n; i++) { const p = from + i & mask, w = win[i] / n / 2; ol[p] += xr[i] * w; or[p] += xi[i] * w; }
            return;
          }
        }
        for (let i = 0; i < n; i++) { const p = from + i & mask, w = win[i] * win[i] / 2; ol[p] += il[p] * w; or[p] += ir[p] * w; }
      }
    }
    return Ducker;
  };
  const CHANNELS = 21; // left, right, the other microphone's left and right, and the settings as steady signals, so that automation is exact in a render too
  const block = (core, i, o, a, n) => {
    const s = core.now ??= new Array(17), at = d => a || n !== d.length ? d.subarray(a, a + n) : d;
    for (let k = 0; k < 17; k++) s[k] = i[k + 4][a];
    core.set(s);
    core.run(at(i[0]), at(i[1]), at(i[2]), at(i[3]), at(o[0]), at(o[1]), n);
  };
  const worker = Ducker => class extends AudioWorkletProcessor {
    constructor({processorOptions: o}) { super(); this.core = new Ducker(sampleRate, o.fast); this.core.profile(o.profile); this.on = true; this.port.onmessage = ({data}) => { if (data === 'stop') this.on = false; else this.core.profile(data.profile); }; }
    process([i], [o]) { if (i.length > 20) block(this.core, i, o[0] ? o : [], 0, o[0].length); return this.on; }
  };

  if (typeof registerProcessor === 'function') registerProcessor('daw-debleed', worker(setUp()));
  else {
    const Ducker = DAW.Ducker = setUp(), PAGE = 4096, wait = ms => new Promise(r => setTimeout(r, ms)), loaded = new WeakMap(), ready = new WeakSet();
    const source = () => `const setUp=${setUp};const block=${block};const worker=${worker};registerProcessor('daw-debleed',worker(setUp()))`;
    const urls = {file: () => 'src/debleed-core.js', blob: () => URL.createObjectURL(new Blob([source()], {type: 'text/javascript'}))};
    let way = null; // how this window lets sound code in: 'file', 'blob', or '' for not at all
    DAW.ducker = {
      CHANNELS,
      get way() { return way; },
      /* Call and wait before one is made in an audio context. Resolves whether its code runs beside the page's. */
      load(ctx) {
        if (!loaded.has(ctx)) loaded.set(ctx, (async () => {
          for (const k of way === null ? ['file', 'blob'] : way ? [way] : []) {
            try { await Promise.race([ctx.audioWorklet.addModule(urls[k]()), wait(5000).then(() => { throw new Error('no answer'); })]); ready.add(ctx); way = k; return true; }
            catch { /* the next way */ }
          }
          way = '';
          return false;
        })());
        return loaded.get(ctx);
      },
      /* Whether `load` has come to an end there: true, false, or null for not yet. */
      state: ctx => ready.has(ctx) ? true : way === '' ? false : null,
      /* Seconds from in to out. */
      latency: ctx => (Ducker.latency(ctx.sampleRate) + (way === '' ? 2 * PAGE : 0)) / ctx.sampleRate,
      /* An audio node with the channels of `block`: {node, tell, stop}. `tell` hands it another profile. */
      node(ctx, fast, profile) {
        if (ready.has(ctx)) {
          const node = new AudioWorkletNode(ctx, 'daw-debleed', {numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2], channelCount: CHANNELS, channelCountMode: 'explicit', channelInterpretation: 'discrete', processorOptions: {fast, profile}});
          return {node, tell: profile => node.port.postMessage({profile}), stop: () => node.port.postMessage('stop')};
        }
        const node = ctx.createScriptProcessor(PAGE, CHANNELS, 2), core = new Ducker(ctx.sampleRate, fast); // old, but every window has it
        core.profile(profile);
        node.onaudioprocess = ({inputBuffer: i, outputBuffer: o}) => { const a = Array.from({length: CHANNELS}, (_, c) => i.getChannelData(c)), b = [0, 1].map(c => o.getChannelData(c)); for (let k = 0; k < PAGE; k += 128) block(core, a, b, k, 128); };
        return {node, tell: profile => core.profile(profile), stop: () => { node.onaudioprocess = null; }};
      }
    };
  }
}
