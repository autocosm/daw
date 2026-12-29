'use strict';
/* The string itself: a model of one, worked out sample by sample. No recording and no oscillator is in it.

   A string carries two waves, one towards the bridge and one away from it, that turn over at the ends. Each is a delay line here (a "digital waveguide", what
   Karplus-Strong grew into). They meet where the string is touched, so where that is colors the sound by itself:

     nut |<---------- long side ----------- X --- short side --->| bridge -> body
                                      pick, hammer, bow

   What happens on the way round:
   - loss: every turn takes a little off, more from the highs. The filter for it is worked out from how many seconds the note rings, so all keys agree
   - stiffness: four all-pass filters let highs travel faster, which pulls the harmonics apart as in a piano wire or a bar
   - buzz: near the bridge of a sitar the string lies on a curved piece of bone. A delay that turns with the sound itself does the same without adding energy
   - frets: a string that swings too far hits them
   - tension: a string that swings far is stretched, and sharp until it calms down
   At X, one of five things: a pick lets go of it, a felt hammer bounces off it, a bow sticks to it and slips, a magnet keeps it going, or it is filled with
   noise, as Karplus and Strong did it in 1983. Up to four strings a note share a bridge, over which they take energy from each other.

   The same code runs beside the page (an AudioWorklet, for which the browser loads this very file) or inside it, see the end. */
{
  const setUp = () => {
    const TURN = Math.PI * 2, HARMONICS = [1, 2, 3, 4, 5], LINE = 4;
    const lerp = (a, b, x) => a + (b - a) * x, clamp = (v, a, b) => v < a ? a : v > b ? b : v;

    /* One string. */
    class Wire {
      constructor(size) {
        this.mask = size - 1;
        this.far = new Float32Array(size); this.near = new Float32Array(size); // the way to the nut and back, and to the bridge and back
        this.ap = new Float64Array(LINE * 2); this.low = 0; this.last = 0; this.bone = new Float32Array(64); this.bend = 1;
        this.D = 0; this.step = 0; this.B = 8; this.was = 0; this.mix = 1; this.size = 0; // `was` is where the short side ended before X moved
        this.hv = 0; this.hx = 0; this.felt = 0; this.after = 0; this.noise = 0; this.smooth = 0;
      }
    }

    class StringVoice {
      /* `o` holds what is settled when a note begins: exciter, kind, strings, spread, couple, octave, width, hardness, harmonic, velocity (0 to 1), seed, freq, low (the lowest pitch it may get to), rise. */
      constructor(rate, o) {
        Object.assign(this, {rate, o, t: 0, on: false, off: false, done: false, power: 0, ramp: 0, seed: (o.seed * 2147483645 | 0) + 1, count: 0, dc: [0, 0, 0, 0], thud: 0, thudOf: 0, loud: 0, quiet: 0});
        const n = this.n = clamp(Math.round(o.strings) || 1, 1, 4);
        let size = 256;
        while (size < rate / Math.max(8, o.low) * 1.7 + 64) size *= 2;
        this.wires = Array.from({length: n}, () => new Wire(size));
        this.pans = this.wires.map((_, i) => { const x = n === 1 ? 0 : (i / (n - 1) * 2 - 1) * o.width, a = (x + 1) * Math.PI / 4; return [Math.cos(a) * Math.SQRT2 / Math.sqrt(n), Math.sin(a) * Math.SQRT2 / Math.sqrt(n)]; });
        this.offs = this.wires.map((_, i) => n === 1 ? 0 : i / (n - 1) * 2 - 1);
        this.y = new Float64Array(n);
      }
      rnd() { this.seed = this.seed * 16807 % 2147483647; return this.seed / 1073741823.5 - 1; }

      /* Works out the filters for the next block. */
      tune(p, n) {
        const {rate, o, t} = this, sec = t / rate, held = !this.off;
        let cents = p.detune;
        if (o.kind === 'bowed' && p.vibDepth > 0) cents += p.vibDepth * Math.sin(TURN * p.vibRate * sec) * clamp((sec - p.vibDelay) / .35 + (p.vibDelay < .02 ? 1 : 0), 0, 1);
        if (o.kind === 'sitar' && p.slide) cents -= p.slide * 100 * Math.exp(-4 * sec / Math.max(.01, p.slideTime));
        const bent = 1 + p.tension * .05 * Math.min(this.power, 1.5), mute = o.kind === 'fretted' ? p.mute : 0;
        const damp = clamp(p.damp + mute * .35 * (1 - p.damp) + (held ? 0 : .12), 0, 1);
        for (const [i, w] of this.wires.entries()) {
          const f = clamp(p.freq * 2 ** ((cents + this.offs[i] * p.spread / 2) / 1200) * bent * (o.octave && i % 2 ? 2 : 1), 8, rate / 9), N = rate / f, w0 = TURN / N;
          // loss: as many decibels a second at 4 kHz as `damp` says, on top of what makes the lowest harmonic fade by 60 in `ring` seconds
          const rings = Math.max(.01, p.ring * 2 ** (-(p.freq > 0 ? Math.log2(p.freq / 261.63) : 0) * p.keyRing) * .025 ** mute), secs = held ? rings : Math.min(rings, Math.max(.02, p.release * 1.5));
          const q = (10 ** (3 * 1000 ** damp * N / rate / 10) - 1) / 2 / (1 - Math.cos(TURN * 4000 / rate)), a = q > 1e-9 ? (Math.sqrt(4 * q + 1) - 2 * q - 1) / (2 * q) : 0;
          const here = 1 / Math.sqrt(1 + 2 * q * (1 - Math.cos(w0)));
          w.a = a; w.g = Math.min(.999995, 10 ** (-3 / secs / f) / here) * (1 + a);
          let late = Math.atan2(-a * Math.sin(w0), 1 + a * Math.cos(w0)) / w0;
          // stiffness
          const more = p.stiff ** 2 * N * .55;
          if (more > .05) { const r = 1 + more / LINE, c = w.c = (1 - r) / (1 + r); late += LINE * (1 - 2 * Math.atan2(c * Math.sin(w0), 1 + c * Math.cos(w0)) / w0); } else w.c = 0;
          // the bone under the string
          w.M = o.kind === 'sitar' && p.buzz > .001 ? clamp(Math.round(N / 90), 1, 24) : 0;
          if (w.M) late += w.M * w.bend;
          // where X is. The long side takes up all changes of pitch, as with a finger on a neck
          const room = N - late, want = Math.max(2, Math.min(Math.round(N * (this.o.exciter === 'magnet' ? .2 + .6 * p.position : clamp(p.position, .01, .5))), Math.floor(room - 5)));
          if (!w.size) { w.B = want; w.mix = 1; } else if (w.mix >= 1 && Math.abs(want - w.B) > (room - w.B < 4.5 ? 0 : Math.max(1, N * .004))) { w.was = w.B; w.B = want; w.mix = 0; }
          const D = Math.max(3, room - w.B);
          if (!w.size) { w.D = D; w.step = 0; } else w.step = (D - w.D) / n;
          w.size = N;
        }
      }
      /* Begins the note. */
      begin(p) {
        const {o} = this, {velocity: v, exciter} = o;
        this.on = true; this.t = 0;
        const hard = this.hard = clamp(o.hardness + (v - .75) * o.velTone, 0, 1);
        this.hit = v ** 1.25 * (.35 + p.force) / .85;
        for (const [i, w] of this.wires.entries()) {
          w.begins = i && exciter !== 'bow' ? Math.round(this.rate * (.0004 * i + .0002 * (1 + this.rnd()))) : 0; // a pick does not reach them all at once
          w.level = i ? 1 + this.rnd() * .12 : 1;
          w.rise = Math.max(1.5, Math.min(.005 * .012 ** hard * this.rate, .4 * w.size));
          w.k = .0008 * 90 ** hard * Math.min(4, 250 / p.freq + .4) ** -.5; // the felt
          w.mass = .012 + .05 * Math.min(1, p.freq / 1500);
        }
        this.fadeOf = Math.exp(-1 / (.25 * this.rate));
        this.dullOf = 1 - Math.exp(-TURN * (250 * 60 ** hard) / this.rate);
        this.scrapeOf = Math.exp(-1 / (.004 * this.rate)); this.scrape = p.scrape * v;
        if (o.kind === 'keys') { this.thud = p.knock * v * .9; this.thudOf = Math.exp(-1 / (.016 * this.rate)); }
        this.next = 0; this.bounces = 0;
      }
      strike(p) { // the hammer sets off
        const v = this.hit * .8 ** this.bounces;
        for (const w of this.wires) { w.hv = v * w.level; w.hx = 0; w.felt = 1; }
        this.next = o_bounce(p) ? this.t + this.rate / o_bounce(p) : Infinity;
        this.bounces = Math.min(this.bounces + 1, 6);
      }

      /* Adds `n` samples of the note to l and r, from place `from`. `p` holds the settings of this block. */
      run(l, r, from, n, p) {
        if (this.done) return;
        this.tune(p, n);
        if (!this.on) this.begin(p);
        const {o, wires, y, rate, pans} = this, {exciter} = o, count = this.n, bowed = exciter === 'bow', hammer = exciter === 'hammer', magnet = exciter === 'magnet', filled = exciter === 'noise', plucked = exciter === 'pluck';
        const pickup = o.listen === 'pickup', couple = count > 1 ? p.couple ** 2 * Math.min(.045, 3.2 / p.freq) : 0, raw = o.kind === 'raw' ? p.drum * .5 : 0, sitar = o.kind === 'sitar' ? p.buzz * 1.35 : 0;
        const fret = o.kind === 'fretted' && p.slap > .001 ? 1.1 * .1 ** p.slap : 0, touch = o.kind === 'fretted' && o.harmonic ? HARMONICS[o.harmonic] : 0, lasts = touch ? Math.max(.09 * rate, 10 * wires[0].size) : 0;
        const bowForce = 5 - 4 * clamp(p.force, 0, 1), goal = this.hit * .75, bow = .03 + .2 * o.velocity, shake = o.kind === 'bowed' ? p.tremolo : 0, rising = 1 / Math.max(.008, o.rise) / rate, dropping = 1 / .05 / rate;
        const level = {pluck: 1.8, hammer: .5, bow: .75, magnet: 1.3, noise: 1.4}[exciter] / (.35 + p.force) ** (bowed ? .1 : .6) * (pickup ? 1.5 : 1) * (exciter === 'bow' ? Math.min(1.6, (260 / p.freq) ** .4) : 1); // a real player leans on the low strings
        let power = 0;
        for (let i = 0; i < n; i++, this.t++) {
          const {t} = this;
          if (hammer && t >= this.next && !this.off) this.strike(p);
          let vb = 0;
          if (bowed) {
            this.ramp = clamp(this.ramp + (this.off ? -dropping : rising), 0, 1);
            vb = bow * this.ramp * (1 + this.rnd() * p.scrape * .5);
            if (shake > .05) vb *= Math.tanh(5 * Math.cos(Math.PI * shake * t / rate));
          }
          // the waves that arrive at X
          let sum = 0;
          for (let k = 0; k < count; k++) {
            const w = wires[k], at = this.count - w.B & w.mask;
            let b = w.near[at];
            if (w.mix < 1) b = w.near[this.count - w.was & w.mask] * (1 - w.mix) + b * w.mix;
            y[k] = b; sum += b;
          }
          sum *= couple / count;
          let L = 0, R = 0;
          for (let k = 0; k < count; k++) {
            const w = wires[k], {far, near, mask, ap} = w, now = this.count;
            // from the nut: read between two samples, with a curve through six
            w.D += w.step;
            const whole = Math.floor(w.D), d = w.D - whole + 2, at = now - whole + 2, d1 = d - 1, d2 = d - 2, d3 = d - 3, d4 = d - 4, d5 = d - 5;
            const p01 = d * d1, p23 = d2 * d3, p45 = d4 * d5;
            let a = far[at & mask] * d1 * p23 * p45 / -120 + far[at - 1 & mask] * d * p23 * p45 / 24 - far[at - 2 & mask] * p01 * d3 * p45 / 12 + far[at - 3 & mask] * p01 * d2 * p45 / 12 - far[at - 4 & mask] * p01 * p23 * d5 / 24 + far[at - 5 & mask] * p01 * p23 * d4 / 120;
            if (t < lasts) { // a finger rests on the string: only what stands still there goes on
              const x = whole + w.size / touch, j = Math.floor(x), h = x - j, m = .5 * Math.min(1, (lasts - t) / (lasts * .3));
              a = a * (1 - m) + m * (far[now - j & mask] * (1 - h) + far[now - j - 1 & mask] * h);
            }
            a = w.low = w.g * a - w.a * w.low;
            if (w.c) for (let j = 0; j < LINE * 2; j += 2) { const v = w.c * (a - ap[j + 1]) + ap[j]; ap[j] = a; ap[j + 1] = v; a = v; }
            if (w.M) {
              const {bone, M} = w, s = bone[now % M], turn = sitar * (s > 0 ? 1 : .15) * Math.min(1, Math.abs(s) * 7), sin = Math.sin(turn), cos = Math.sqrt(1 - Math.min(1, sin * sin));
              bone[now % M] = cos * a - sin * s;
              a = cos * s + sin * a;
              w.bend += ((1 - sin) / (1 + sin) - w.bend) * .0002;
            }
            if (fret && (a > fret || a < -fret)) { const over = Math.abs(a) - fret; a = Math.sign(a) * (fret + over * .25) + this.rnd() * over * .12; }
            if (raw && this.rnd() < raw * 2 - 1) a = -a;
            a = -a;
            const b = sum - y[k];
            // what touches the string
            const free = a + b;
            let push = 0;
            const s = t - w.begins;
            if (bowed) {
              const slip = vb - free;
              if (this.ramp > 0) { let z = Math.abs(bowForce * slip) + .75; z *= z; z = 1 / (z * z); push = slip * (z > 1 ? 1 : z) * Math.min(1, this.ramp * 4); }
            } else if (hammer) {
              if (w.felt) {
                w.hx += w.hv - free;
                if (w.hx > 0) { const f = Math.min(w.k * w.hx ** 2.5 / Math.max(.05, this.hit) ** 1.5 * 1, Math.max(0, w.hv - free)); push = f; w.hx -= f; w.hv -= f * w.mass; }
                else if (w.hv < 0 || w.hx < -40) w.felt = 0;
              }
              if (s < 1500) push += this.rnd() * this.scrape * .12 * (this.scrape > 1e-4 ? 1 : 0);
            } else if (s >= 0) {
              if (filled) { if (s < w.size) { w.noise += this.dullOf * (this.rnd() - w.noise); push = w.noise * this.hit * .9 / Math.sqrt(this.dullOf / (2 - this.dullOf)) * .7; } }
              else {
                const part = magnet ? .12 : 1;
                w.after = s < w.rise ? .5 - .5 * Math.cos(Math.PI * s / w.rise) : w.after * this.fadeOf;
                push = w.after * this.hit * w.level * .5 * part + (this.scrape > 1e-4 ? this.rnd() * this.scrape * .22 : 0);
                if (magnet && !this.off) { w.smooth += (w.slow ??= Math.min(.5, 4.4 * p.freq / rate)) * (free - w.smooth); w.loud = Math.max(Math.abs(w.smooth), (w.loud ?? 0) * .9996); push += w.smooth * .12 * p.force * clamp(1.2 - w.loud / goal * 1.6, 0, 1); }
              }
            }
            far[now & mask] = b + push; near[now & mask] = a + push;
            // what is heard: the push on the bridge, or how fast the string moves over a pickup
            let out;
            if (!pickup) out = near[now - (w.B >> 1) & mask];
            else {
              const x = p.pickup * w.size / 2, half = w.B / 2;
              if (x < half) out = near[now - Math.round(half - x) & mask] - near[now - Math.round(half + x) & mask];
              else out = far[now - Math.round(x - half) & mask] - far[now - Math.round(Math.max(0, w.size - w.B - x + half)) & mask];
            }
            power += a * a;
            if (w.mix < 1) w.mix = Math.min(1, w.mix + 1 / 96);
            L += out * pans[k][0]; R += out * pans[k][1];
          }
          this.scrape *= this.scrapeOf;
          if (this.thud > 1e-5) { this.thudLow = (this.thudLow ?? 0) + .035 * (this.rnd() * this.thud * 3 - (this.thudLow ?? 0)); this.thud *= this.thudOf; L += this.thudLow; R += this.thudLow; }
          this.count++;
          // what stands still is not sound
          const {dc} = this;
          dc[1] = L - dc[0] + .9985 * dc[1]; dc[0] = L; dc[3] = R - dc[2] + .9985 * dc[3]; dc[2] = R;
          l[from + i] = dc[1] * level; r[from + i] = dc[3] * level;
        }
        for (const w of wires) { w.D = w.D; w.step = 0; }
        const now = Math.sqrt(power / n / count) * 2;
        this.power += (now - this.power) * (now > this.power ? .5 : .08);
        this.quiet = !bowed && !magnet && now < 2e-6 && this.t > rate * .1 ? this.quiet + 1 : 0;
        if (this.quiet > 200) this.done = true;
        if (!(now < 1e3)) this.done = true; // never let NaN or a runaway out
      }
      end(p) { if (this.off) return; this.off = true; if (this.o.kind === 'keys' && p.lift > 0) { this.thud = p.lift * .5; this.thudOf = Math.exp(-1 / (.01 * this.rate)); } }
      /* The string as it stands now, from the nut to the bridge: how far each of `out`'s places is off its line. */
      shape(out) {
        const w = this.wires[0], M = out.length, N = w.size, half = w.B / 2, {near, far, mask} = w, now = this.count - 1;
        let y = 0;
        for (let i = M - 1; i >= 0; i--) {
          const x = (M - 1 - i) / (M - 1) * N / 2, right = x < half ? near[now - Math.round(half - x) & mask] : -far[now - Math.round(Math.max(0, N - w.B - x + half)) & mask], left = x < half ? -near[now - Math.round(half + x) & mask] : far[now - Math.round(x - half) & mask];
          out[i] = y;
          y += (right - left) / M;
        }
        const tilt = out[0]; // both ends are fixed
        for (let i = 0; i < M; i++) out[i] -= tilt * (1 - i / (M - 1));
        return out;
      }
    }
    const o_bounce = p => p.bounce > .4 ? p.bounce : 0;
    StringVoice.PARAMS = ['gate', 'freq', 'detune', 'position', 'force', 'scrape', 'ring', 'keyRing', 'damp', 'stiff', 'tension', 'spread', 'couple', 'release', 'pickup', 'mute', 'slap', 'vibDepth', 'vibRate', 'vibDelay', 'tremolo', 'knock', 'bounce', 'lift', 'buzz', 'slide', 'slideTime', 'drum'];
    return StringVoice;
  };

  /* In the audio thread. `gate` is above 0 while the key is held, 0 before it and after it, and -1 when the note is over. */
  const worker = Voice => registerProcessor('daw-string', class extends AudioWorkletProcessor {
    static get parameterDescriptors() { return Voice.PARAMS.map(name => ({name, defaultValue: 0, automationRate: name === 'gate' ? 'a-rate' : 'k-rate'})); }
    constructor({processorOptions: o}) {
      super();
      this.voice = new Voice(sampleRate, o); this.p = {}; this.asked = null;
      this.port.onmessage = ({data}) => { this.asked = data; };
    }
    process(_, [out], params) {
      const {voice, p} = this, [l, r] = out, n = l.length, {gate} = params, at = i => gate.length > 1 ? gate[i] : gate[0];
      for (const k of Voice.PARAMS) p[k] = params[k][0];
      let i = 0;
      while (i < n) {
        const g = at(i);
        if (g < 0 || voice.done) return false;
        let j = i + 1;
        while (j < n && at(j) > .5 === g > .5 && at(j) >= 0) j++;
        if (g > .5 || voice.on) { if (g <= .5) voice.end(p); voice.run(l, r, i, j - i, p); }
        i = j;
      }
      if (this.asked !== null && voice.on) { // slowed down like under a flashing lamp: it is looked at a little later in its swing each time
        const {size} = voice.wires[0], place = voice.count % size / size, miss = (place - this.asked + 1) % 1;
        if (miss * size < 128 + size * .02) { const shape = voice.shape(new Float32Array(97)); this.asked = null; this.port.postMessage(shape, [shape.buffer]); }
      }
      return true;
    }
  });

  if (typeof registerProcessor === 'function') worker(setUp());
  else {
    const Voice = DAW.StringVoice = setUp(), wait = ms => new Promise(r => setTimeout(r, ms)), loaded = new WeakMap(), ready = new WeakSet();
    let way = null; // how this window lets sound code in, as in limiter.js: 'file', 'blob', or '' for not at all
    const urls = {file: () => 'src/string-core.js', blob: () => URL.createObjectURL(new Blob([`(${worker})((${setUp})())`], {type: 'text/javascript'}))};
    const strings = DAW.strings = {
      onway() {},
      get way() { return way; },
      /* Call and wait before a note is made in a render. Resolves whether the code runs beside the page's. */
      load(ctx) {
        if (!loaded.has(ctx)) loaded.set(ctx, (async () => {
          for (const k of way === null ? ['file', 'blob'] : way ? [way] : []) {
            try { await Promise.race([ctx.audioWorklet.addModule(urls[k]()), wait(5000).then(() => { throw new Error('no answer'); })]); ready.add(ctx); if (way !== k) { way = k; strings.onway(k); } return true; }
            catch { /* the next way */ }
          }
          way = '';
          strings.onway('');
          return false;
        })());
        return loaded.get(ctx);
      },
      state: ctx => ready.has(ctx) ? true : way === '' ? false : null,
      node: (ctx, o) => new AudioWorkletNode(ctx, 'daw-string', {numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2], processorOptions: o}),
      /* The same note worked out at once, as a buffer, for where no sound code is let in. */
      buffer(ctx, o, p, seconds) {
        const n = Math.ceil(ctx.sampleRate * seconds), b = ctx.createBuffer(2, n, ctx.sampleRate), voice = new Voice(ctx.sampleRate, o), l = b.getChannelData(0), r = b.getChannelData(1);
        for (let i = 0; i < n && !voice.done; i += 128) voice.run(l, r, i, Math.min(128, n - i), p);
        for (let i = 0, m = Math.min(n, 2000); i < m; i++) { l[n - 1 - i] *= i / m; r[n - 1 - i] *= i / m; }
        return b;
      }
    };
  }
}
