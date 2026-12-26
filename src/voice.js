'use strict';
/* Voice: one sounding note, shared by the Waveform, Synth and stand-in MIDI sources.
   oscillators + noise -> filter -> amp envelope -> destination
   Patch cables (routing.js) can move most of what is in it. Without any, none of that is made. */
{
  const {mtof} = DAW;
  const SHAPE_GAIN = {sine: 1, triangle: 1, sawtooth: .7, ramp: .7, square: .5, pulse: .55};

  /* Attack is linear; decay and release are exponential. The current value is worked out
     here because cancelAndHoldAtTime is missing in some browsers. */
  class Env {
    constructor(param, {a, d, s, peak = 1, base = 0}, t) {
      Object.assign(this, {param, a: Math.max(a, .002), tau: Math.max(d, .005) / 4, s, peak, base, t});
      param.setValueAtTime(base, t);
      param.linearRampToValueAtTime(base + peak, t + this.a);
      // if the audio thread is already past the attack it skips the ramp, so state the peak too
      param.setValueAtTime(base + peak, t + this.a);
      param.setTargetAtTime(base + peak * s, t + this.a, this.tau);
    }
    at(time) {
      if (this.off && time >= this.off.t) return this.base + (this.off.v - this.base) * Math.exp(-(time - this.off.t) / this.off.tau);
      const x = time - this.t;
      if (x <= 0) return this.base;
      if (x < this.a) return this.base + this.peak * x / this.a;
      return this.base + this.peak * (this.s + (1 - this.s) * Math.exp(-(x - this.a) / this.tau));
    }
    end(time, tau) {
      const v = this.at(time), rising = !this.off && time > this.t && time < this.t + this.a;
      this.param.cancelScheduledValues(time);
      // canceling removes an attack still under way, so redraw it up to this moment
      if (rising) this.param.linearRampToValueAtTime(v, time);
      this.param.setValueAtTime(v, time);
      this.param.setTargetAtTime(this.base, time, tau);
      this.off = {t: time, v, tau}; // a later kill() must continue from the release tail
    }
  }
  DAW.Env = Env;

  const pulseCache = new WeakMap();
  function pulseWave(ctx, width) {
    let m = pulseCache.get(ctx);
    if (!m) pulseCache.set(ctx, m = new Map());
    const key = Math.round(width * 100);
    if (!m.has(key)) {
      const N = 512, re = new Float32Array(N), im = new Float32Array(N);
      for (let n = 1; n < N; n++) re[n] = 2 / (n * Math.PI) * Math.sin(n * Math.PI * key / 100);
      m.set(key, ctx.createPeriodicWave(re, im));
    }
    return m.get(key);
  }
  let rampWave = new WeakMap();
  function setShape(osc, shape, width) {
    const ctx = osc.context;
    if (shape === 'pulse') osc.setPeriodicWave(pulseWave(ctx, width));
    else if (shape === 'ramp') { // falling saw
      if (!rampWave.has(ctx)) {
        const N = 1024, re = new Float32Array(N), im = new Float32Array(N);
        for (let n = 1; n < N; n++) im[n] = 2 / (n * Math.PI);
        rampWave.set(ctx, ctx.createPeriodicWave(re, im));
      }
      osc.setPeriodicWave(rampWave.get(ctx));
    } else osc.type = shape;
  }

  /* A random number, 0 to 1, for a note that starts at clock time `t`. Live it is any number. In an export or a background recording it
     follows from the note and its place in the song, so that parts recorded at different times join in the middle of a note. */
  DAW.chance = (ctx, t, note = 0) => {
    const at = ctx instanceof OfflineAudioContext ? DAW.engines.get(ctx)?.songTime(t) ?? null : null;
    if (at === null) return Math.random();
    let x = Math.imul(Math.round(at * 1000 + .137) + 1, 2654435761) ^ Math.imul(note + 1, 40503); // .137: or times on a half would round either way
    x = Math.imul(x ^ x >>> 15, 1 | x); x ^= x + Math.imul(x ^ x >>> 7, 61 | x);
    return ((x ^ x >>> 14) >>> 0) / 4294967296;
  };

  const noiseCache = new WeakMap();
  DAW.noiseBuffer = (ctx, color = 'white') => {
    let m = noiseCache.get(ctx);
    if (!m) noiseCache.set(ctx, m = {});
    if (!m[color]) {
      const n = ctx.sampleRate * 3, buf = m[color] = ctx.createBuffer(1, n, ctx.sampleRate), d = buf.getChannelData(0);
      let a = 0, b = 0, c = 0, seed = 4711; // the same noise every time, see `chance`
      for (let i = 0; i < n; i++) {
        seed = seed * 16807 % 2147483647;
        const w = seed / 1073741823.5 - 1;
        if (color === 'pink') { // Paul Kellet's economy filter, about -3 dB per octave
          a = .99765 * a + w * .099046; b = .963 * b + w * .2965164; c = .57 * c + w * 1.0526913;
          d[i] = (a + b + c + w * .1848) * .25;
        } else d[i] = w * .6;
      }
    }
    return m[color];
  };

  /* What every sounding note has, whatever makes its sound: `amp`, the volume envelope on `vca`, then tremolo and a way out, and
     sources that stop together. It ends with `lfo`, which is always among them. */
  class Note {
    constructor(ctx, dest, p, note) {
      Object.assign(this, {ctx, dest, p, note, freq: mtof(note), sources: []});
      this.vca = ctx.createGain();
      this.vca.gain.value = 0;
      this.trem = ctx.createGain(); // after the envelope, so the two do not fight over one param
      this.vca.connect(this.trem).connect(dest);
      this.last = this.trem;
      this.lfo = ctx.createOscillator();
      this.lfo.onended = () => { this.last.disconnect(); this.onended?.(); };
    }
    addSource(s, t, offset) {
      if (offset === undefined) s.start(t); else s.start(t, offset);
      this.sources.push(s);
      if (this.over) s.stop(this.over);
    }
    /* Puts one more node before the way out, the first time a cable needs it. */
    extra(name, make) {
      if (!this[name]) { this[name] = make(); this.last.disconnect(); this.last.connect(this[name]); this.last = this[name]; this.last.connect(this.dest); }
      return this[name];
    }
    /* What cables can move in any note, see routing.js. */
    get common() {
      const {ctx} = this;
      return {
        volume: {span: 1, to: () => {
          if (!this.push) { // cables add up, but only from silence to twice as loud
            const gain = this.extra('swell', () => ctx.createGain());
            this.push = ctx.createGain();
            const limit = ctx.createWaveShaper(); limit.curve = new Float32Array([-1, 0, 1]);
            this.push.connect(limit).connect(gain.gain);
          }
          return [[this.push, 1]];
        }},
        pan: {span: 1, to: () => [[this.extra('panner', () => { const pan = ctx.createStereoPanner(); pan.channelCount = 2; pan.channelCountMode = 'explicit'; return pan; }).pan, 1]]}, // in the middle, nothing changes
        lfo1: {span: 4800, to: () => [[this.lfo.detune, 1]]}
      };
    }
    release(t) { this.finish(t, this.p.release); }
    kill(t) { this.finish(t, .015); }
    finish(t, r) {
      r = Math.max(r, .015);
      this.amp.end(t, r / 5);
      if (this.fenv && r > .02) for (const e of [this.fenv, this.fenv2]) e?.end(t, Math.max(this.p.fRelease, .015) / 5);
      if (r > .02) this.cables?.end(t, r);
      this.over = t + r * 1.6 + .02;
      for (const s of this.sources) s.stop(this.over);
    }
  }
  DAW.Note = Note;

  /* ---------- oscillator B on the filter
     The browser's filter keeps its last two samples, and when its cutoff swings about twice as fast as it rings, each swing pushes them
     up a little more. The note then grows without end within milliseconds, and leaves nothing but NaN in every echo after it. How far a
     cutoff or a resonance may swing without that follows from trying it out in numbers, for a new note a few milliseconds.
     `settles` says whether the filter calms down by itself, `calm` how much of the swing is safe: 1 for most sounds, which stay as they
     are. */
  const CALM = .3, LOUD = 30, SHAKES = new Map(), WAVE = 512, STEPS = 256; // it has to calm down at least this share as fast as when nothing moves it, and may not make a noise this many times louder meanwhile
  /* One turn of a wave as the browser plays it, at a pitch of `share` of half the sample rate. It has a table for every third of an octave
     with the overtones that fit, goes over from one to the next, and scales down what swings over at the corners. */
  const TURN = Float32Array.from({length: WAVE}, (_, i) => Math.sin(2 * Math.PI * i / WAVE));
  const shakes = (shape, share) => {
    const place = Math.round(20 * (1 + Math.max(0, 3 * Math.log2(share * 2048)))) / 20, key = shape === 'sine' ? shape : shape + place;
    if (!SHAKES.has(key)) {
      const table = Math.floor(place), fits = n => 2048 * 2 ** (-n / 3), out = new Float32Array(WAVE + 1), saw = shape === 'sawtooth', soft = shape === 'triangle';
      for (let k = 1; k < WAVE / 2 && (k === 1 || shape !== 'sine' && k <= fits(table)); k += saw ? 1 : 2) {
        const size = shape === 'sine' ? 1 : soft ? 8 / (Math.PI * k) ** 2 * (k % 4 === 1 ? 1 : -1) : (saw ? k % 2 ? 2 : -2 : 4) / (Math.PI * k) / 1.179, some = k <= fits(table + 1) ? size : size * (table + 1 - place);
        for (let i = 0; i <= WAVE; i++) out[i] += some * TURN[i * k % WAVE];
      }
      if (SHAKES.size > 500) SHAKES.clear();
      SHAKES.set(key, out);
    }
    return SHAKES.get(key);
  };
  const NOISE = Int8Array.from({length: 1024}, (seed => () => ((seed = Math.imul(seed, 48271) + 11 | 0) >> 16 & 1) * 2 - 1)(7));
  function settles({rate, hz, shape, cutoff, cents, q, lift, type}) {
    const top = rate / 2, wave = shakes(shape, hz / top), turn = hz / rate * WAVE, once = rate / hz, first = Math.round(once * Math.max(1, Math.min(6, Math.round(1500 / once)))), n = Math.round(once * Math.max(4, Math.min(16, Math.round(4500 / once)), Math.ceil(600 / once)));
    /* What it keeps of the last two samples it gave, and how much it lets in, for every place between the lowest and the highest cutoff. */
    const band = type === 'bandpass', [one, two] = {lowpass: [2, 1], highpass: [-2, 1], bandpass: [0, -1]}[type], A = new Float64Array(STEPS + 2), B = new Float64Array(STEPS + 2), C = new Float64Array(STEPS + 2);
    for (let i = 0; i <= STEPS + 1; i++) {
      const x = i / STEPS * 2 - 1, w = Math.PI * Math.min(cutoff * 2 ** (cents * x / 1200) / top, 1), res = q + lift * x, a = Math.sin(w) / (2 * (band ? Math.max(.001, res) : 10 ** (res / 20))), c = Math.cos(w);
      A[i] = 2 * c / (1 + a); B[i] = (a - 1) / (1 + a); C[i] = (band ? a : type === 'lowpass' ? (1 - c) / 2 : (1 + c) / 2) / (1 + a);
    }
    const open = cents ? (Math.log2(top / cutoff) * 1200 / cents + 1) * STEPS / 2 : cutoff < top ? STEPS + 1 : -1, up = cents >= 0, all = type === 'lowpass' ? 1 : 0; // from there on, the browser lets everything through, or nothing
    const flat = band && lift ? (1 - q / lift) * STEPS / 2 : -1; // where the resonance of a band falls to nothing, everything passes too
    const w = Math.PI * Math.min(cutoff / top, .95), lean = 2 * Math.cos(w); // how large it rings, wherever in its own wave it is, follows from this
    const still = cutoff < top ? Math.log((1 - Math.sin(w) / (2 * (band ? Math.max(.001, q) : 10 ** (q / 20)))) / (1 + Math.sin(w) / (2 * (band ? Math.max(.001, q) : 10 ** (q / 20))))) / 2 : -9;
    return (once < 24 ? [0, .25, .5, .75] : [0]).every(late => { // with few samples in a turn, it matters where in the wave they are
      let y = 1, z = 0, sum = 0, at = late * turn, over = false, u = 0, v = 0; // y and z ring by themselves, u and v are of a noise that comes in
      for (let i = 1; i <= first + n; i++) {
        const s = at | 0, k = Math.max(0, Math.min(STEPS, (wave[s] + (wave[s + 1] - wave[s]) * (at - s) + 1) * STEPS / 2)), j = k | 0, part = k - j, bare = band && (lift > 0 ? k <= flat : lift < 0 && k >= flat), pass = bare || (up ? k >= open : k <= open);
        const a = pass ? 0 : A[j] + (A[j + 1] - A[j]) * part, b = pass ? 0 : B[j] + (B[j + 1] - B[j]) * part, x = NOISE[i & 1023];
        if ((at += turn) >= WAVE) at -= WAVE;
        const now = pass ? (bare ? x : all * x) : (C[j] + (C[j + 1] - C[j]) * part) * (x + one * NOISE[i - 1 & 1023] + two * NOISE[i - 2 & 1023]) + a * u + b * v, next = a * y + b * z;
        v = u; u = now; z = y; y = next;
        if (u > LOUD || u < -LOUD) return false;
        if (i % 16 && i !== first && i !== first + n) continue;
        const size = Math.sqrt(y * y + z * z - lean * y * z);
        if (!(size > 1e-30)) { over = true; y = 1; z = 0; continue; } // it has forgotten all that was
        if (i > first) sum += Math.log(size);
        y /= size; z /= size;
      }
      return over || sum / n < CALM * still;
    });
  }
  /* The largest share of the swing with which all that `list` makes settle. Of what the filter only passes, a sweep or a slide, not every
     spot can be tried: unless all of the swing is safe there, that takes a share so small that nothing up to it can run away, except close
     to half the sample rate, where only an even smaller one may do. */
  const known = new Map();
  function calm(key, list, {cents, lift, q, band, sweeps}) {
    if (!known.has(key)) {
      if (known.size > 2000) known.clear();
      const all = list(), tries = [];
      let sure = 100, k = 20, worst = 0;
      const small = share => { const more = Math.abs(lift) * share; return Math.abs(cents) * share <= 1200 * Math.log2(1 + .4 / (band ? q + more : 10 ** ((q + more) / 20))) && !(band && more > q / 2); };
      while (sure > 0 && !small(sure / 100)) sure--;
      const holds = (o, share) => settles({...o, cents: o.cents * share / 20, lift: o.lift * share / 20});
      const safe = share => tries[share] ??= holds(all[worst], share) && all.every((o, i) => holds(o, share) || (worst = i, false));
      if (!safe(20)) {
        if (sweeps) k = 0; else do k--; while (k > sure / 5 && !(safe(k) && safe(k - 1))); // two in a row, or it may be luck
        if (k <= sure / 5) k = [sure / 5, sure / 10, sure / 20].find(x => x && safe(x)) ?? 0;
      }
      known.set(key, k / 20);
    }
    return known.get(key);
  }

  class Voice extends Note {
    constructor(ctx, dest, p, note, velocity, t, fromFreq) {
      super(ctx, dest, p, note);
      const uses = (...ends) => DAW.Routing.uses(p, ...ends);
      const start = p.glide > .001 && fromFreq ? fromFreq : this.freq;
      this.oscs = [];
      this.filter = ctx.createBiquadFilter();
      this.mix = ctx.createGain();
      this.filtered = p.filterType !== 'off';
      if (this.filtered) {
        let last = this.mix.connect(this.filter);
        if (p.slope === 24) last = last.connect(this.steep = ctx.createBiquadFilter()); // twice as steep
        last.connect(this.vca);
      } else this.mix.connect(this.vca);

      this.lfoPitch = ctx.createGain(); this.lfoFilter = ctx.createGain(); this.lfoAmp = ctx.createGain();
      this.lfo.connect(this.lfoPitch); this.lfo.connect(this.lfoFilter); this.lfo.connect(this.lfoAmp);
      this.lfoFilter.connect(this.filter.detune); if (this.steep) this.lfoFilter.connect(this.steep.detune); this.lfoAmp.connect(this.trem.gain);
      this.addSource(this.lfo, t);

      // Oscillator A, with unison copies spread in pitch and stereo
      this.gainA = ctx.createGain(); this.gainA.connect(this.mix);
      const n = Math.round(p.unison) || 1;
      this.uni = [];
      for (let i = 0; i < n; i++) {
        const pos = n === 1 ? 0 : i / (n - 1) * 2 - 1;
        const o = this.addOsc('A', start, t), from = uses('width') && p.oscAShape === 'pulse' ? this.widen(o, start) : o;
        this.uni.push([o, pos]);
        if (n > 1) {
          const pan = ctx.createStereoPanner();
          pan.pan.value = pos * p.width;
          from.connect(pan).connect(this.gainA);
        } else from.connect(this.gainA);
      }
      if (p.oscBLevel > 0 || p.fm > 0 || uses('levelB', 'fm', 'from oscB')) {
        this.oscB = this.addOsc('B', start, t);
        this.gainB = ctx.createGain();
        this.oscB.connect(this.gainB).connect(this.mix);
        this.fm = ctx.createGain();
        this.oscB.connect(this.fm);
        for (const [o] of this.uni) this.fm.connect(o.frequency);
      }
      if (p.sub > 0) {
        this.sub = this.addOsc('S', start, t);
        this.gainS = ctx.createGain();
        this.sub.connect(this.gainS).connect(this.mix);
      }
      if (p.noise > 0 || uses('noise')) {
        const s = ctx.createBufferSource();
        s.buffer = DAW.noiseBuffer(ctx, p.noiseColor); s.loop = true;
        if (p.noiseTrack) s.playbackRate.value = DAW.clamp(2 ** ((note - 60) / 12), .05, 16);
        this.gainN = ctx.createGain();
        s.connect(this.gainN).connect(this.mix);
        this.addSource(s, t, DAW.chance(ctx, t, note) * 2);
      }
      this.tweak(p, true);
      if (start !== this.freq) { this.slid = start; this.glideTo(note, t); }

      const vel = (velocity / 127) ** 1.5;
      this.amp = new Env(this.vca.gain, {a: p.attack, d: p.decay, s: p.sustain, peak: .25 * vel}, t);
      if (this.filtered) this.fenv = new Env(this.filter.detune, {
        a: p.fAttack, d: p.fDecay, s: p.fSustain,
        base: (note - 60) * 100 * p.keyTrack, peak: p.fAmount * 1200 * (1 - p.fVel + p.fVel * velocity / 127)
      }, t);
      if (this.steep) { this.sweep = ctx.createConstantSource(); this.addSource(this.sweep, t); this.sweep.connect(this.steep.detune); this.sweep.offset.value = 0; this.fenv2 = new Env(this.sweep.offset, {a: p.fAttack, d: p.fDecay, s: p.fSustain, base: this.fenv.base, peak: this.fenv.peak}, t); }
      this.start = [note, velocity, t];
      this.pitches = this.oscs.map(o => o.detune);
      if (DAW.Routing.list(p).length) this.cables = new DAW.Routing.Cables(this, note, velocity, t);
    }
    /* A pulse whose width can move: a saw less the same saw a little later. Its width is how much later. */
    widen(o, freq) {
      const {ctx} = this, late = ctx.createDelay(.1), less = ctx.createGain(), out = ctx.createGain();
      less.gain.value = -1;
      o.connect(less).connect(out); o.connect(late).connect(out);
      (this.lates ??= []).push(late); (this.wides ??= []).push(out);
      return out;
    }
    /* What cables can move, see routing.js. */
    get reaches() {
      const {oscs, uni, lates = [], filter, steep} = this, pitch = o => [o.detune, 1];
      return this.reached ??= {
        pitch: {span: 2400, to: () => oscs.map(pitch)},
        pitchB: {span: 2400, to: () => this.oscB ? [pitch(this.oscB)] : []},
        width: {span: .45, to: () => lates.map(d => [d.delayTime, 1 / (this.freq * this.ratio('A'))])},
        levelA: {span: 1, to: () => [[this.gainA.gain, .7 / Math.sqrt(uni.length)]]},
        levelB: {span: 1, to: () => this.gainB ? [[this.gainB.gain, .7]] : []},
        noise: {span: 1, to: () => this.gainN ? [[this.gainN.gain, 1]] : []},
        fm: {span: 8, to: () => this.fm ? [[this.fm.gain, this.freq]] : []},
        cutoff: {span: 7200, to: () => this.filtered ? [filter, steep].filter(Boolean).map(f => [f.detune, 1]) : []},
        resonance: {span: 24, to: () => this.filtered ? [[filter.Q, this.p.filterType === 'bandpass' ? .5 : 1]] : []},
        ...this.common
      };
    }
    jack(id) { return id === 'oscB' ? this.oscB : null; }
    /* How much of what cables do from oscillator B to the filter is safe with the settings `p`, and on the way there from `was`: `cents` to
       the cutoff and `lift` to the resonance. `reach` gives the least and the most that the other cables add to one of `reaches`, and `from`
       is a pitch from which the note slides. */
    calm(p, was, cents, lift, reach, from = this.freq) {
      if (!this.filtered || p.filterType === 'off' || !cents && !lift) return 1;
      const {fenv, bent = 0} = this, rate = this.ctx.sampleRate, band = p.filterType === 'bandpass', steep = p.slope === 24, sum = (...all) => [0, 1].map(i => all.reduce((n, x) => n + x[i], 0));
      const both = id => Math.max(p[id], was[id]), swing = v => [-v, v], way = v => [Math.min(0, v), Math.max(0, v)], tune = x => 1200 * x.oscBOct + 100 * x.oscBSemi + x.oscBFine;
      const wide = sum(reach('cutoff'), way(fenv.peak), [fenv.base, fenv.base], swing(both('lfoFilter') * 1200), way(1200 * Math.log2(was.cutoff / p.cutoff)));
      const high = sum(reach('pitch'), reach('pitchB'), swing(both('lfoPitch') + bent * 100), way(tune(was) - tune(p)));
      const low = Math.min(from, this.freq) * 2 ** ((tune(p) + high[0]) / 1200), top = Math.max(from, this.freq) * 2 ** ((tune(p) + high[1]) / 1200), mid = Math.sqrt(low * top), half = 600 * Math.log2(top / low);
      const loud = both('resonance') + reach('resonance')[1], q = band ? .5 + loud * .5 : loud + (steep ? 2.33 : 0), stages = [{q, lift: band ? lift / 2 : lift}, ...steep ? [{q: band ? .7 : -5.33, lift: 0}] : []];
      /* What counts most is how fast the swing is next to the cutoff, so this goes through all that the two can be to each other, and
         through the pitches meanwhile: some are in step with the sample rate, which helps or harms. */
      const list = () => {
        const out = [], first = wide[0] - half - 50, last = wide[1] + half + 50, n = Math.min(240, Math.ceil((last - first) / 10));
        const add = (hz, cutoff) => { for (const x of stages) out.push({rate, hz: Math.min(hz, rate * .49), shape: p.oscBShape, cutoff: p.cutoff * 2 ** (cutoff / 1200), cents, type: p.filterType, ...x}); };
        for (let i = 0; i <= n; i++) {
          const at = first + (last - first) * i / n, least = Math.min(half, Math.max(-half, wide[0] - at)), up = least + (Math.min(half, Math.max(least, wide[1] - at)) - least) * (i * .618 % 1);
          add(mid * 2 ** (up / 1200), at + up);
        }
        for (let k = Math.ceil(rate / top); k <= Math.min(24, rate / low); k++) for (const at of [0, .5, 1]) add(rate / k, wide[0] + (wide[1] - wide[0]) * at);
        return out;
      };
      return calm([rate, p.oscBShape, p.filterType, p.slope, p.cutoff, cents, lift, q, ...wide, low, top].join(' '), list, {cents, lift: stages[0].lift, q, band, sweeps: wide[1] - wide[0] + 2 * half > 200});
    }
    /* The pitch wheel goes up to `most` semitones away. */
    bend(most, t) { if (most > (this.bent ?? 0)) { this.bent = most; this.cables?.recalm(t); } }
    addOsc(kind, freq, t) {
      const o = this.ctx.createOscillator();
      o.kind = kind;
      o.frequency.value = freq * this.ratio(kind);
      this.lfoPitch.connect(o.detune);
      this.addSource(o, t);
      this.oscs.push(o);
      return o;
    }
    ratio(kind) {
      const p = this.p;
      if (kind === 'S') return .5;
      return kind === 'A' ? 2 ** (p.oscAOct + p.oscASemi / 12) : 2 ** (p.oscBOct + p.oscBSemi / 12);
    }
    /* Apply live setting changes to a note that is already sounding. */
    tweak(p, first) {
      const old = this.p, {ctx} = this;
      if (!first) this.cables?.brace(p); // before anything moves
      this.p = p;
      const to = (param, v) => first ? param.value = param.aimed = v : DAW.aim(ctx, param, v, .015, true);
      for (const o of this.oscs) {
        const [shape, w] = o.kind === 'A' ? [p.oscAShape, p.oscAWidth] : o.kind === 'B' ? [p.oscBShape, p.oscBWidth] : ['sine', .5];
        if (this.lates && o.kind === 'A') { if (first) o.type = 'sawtooth'; }
        else if (first || o.shape !== shape || (shape === 'pulse' && o.w !== w)) { if (first) setShape(o, shape, w); else DAW.at(ctx, () => setShape(o, shape, w)); o.shape = shape; o.w = w; }
        if (first) o.frequency.aimed = o.frequency.value; else to(o.frequency, this.freq * this.ratio(o.kind));
      }
      for (const [o, pos] of this.uni) to(o.detune, p.oscAFine + pos * p.spread);
      for (const g of this.wides ?? []) to(g.gain, .5 / Math.max(p.oscAWidth, 1 - p.oscAWidth)); // as loud as the wave without a cable
      for (const d of this.lates ?? []) to(d.delayTime, p.oscAWidth / (this.freq * this.ratio('A')));
      to(this.gainA.gain, p.oscALevel * SHAPE_GAIN[p.oscAShape] / Math.sqrt(this.uni.length));
      if (this.oscB) {
        to(this.oscB.detune, p.oscBFine);
        to(this.gainB.gain, p.oscBLevel * SHAPE_GAIN[p.oscBShape]);
        to(this.fm.gain, p.fm * this.freq);
      }
      if (this.gainS) to(this.gainS.gain, p.sub);
      if (this.gainN) to(this.gainN.gain, p.noise);
      if (this.filtered && p.filterType !== 'off') {
        const kind = p.filterType, other = !first && old.filterType !== kind;
        if (first) this.filter.type = kind;
        if (other) DAW.at(ctx, () => { this.filter.type = kind; if (this.steep) this.steep.type = kind; });
        to(this.filter.frequency, p.cutoff);
        const band = p.filterType === 'bandpass', {steep} = this;
        to(this.filter.Q, band ? .5 + p.resonance * .5 : p.resonance + (steep ? 2.33 : 0)); // two stages this far apart are flat together
        if (steep) { if (first) steep.type = kind; to(steep.frequency, p.cutoff); to(steep.Q, band ? .7 : -5.33); }
      }
      if (this.wave !== p.lfoShape) { const wave = this.wave = p.lfoShape; if (first) this.lfo.type = wave; else DAW.at(ctx, () => { this.lfo.type = wave; }); }
      to(this.lfo.frequency, p.lfoRate);
      to(this.lfoPitch.gain, p.lfoPitch);
      to(this.lfoFilter.gain, p.lfoFilter * 1200);
      to(this.lfoAmp.gain, p.lfoAmp / 2);
      to(this.trem.gain, 1 - p.lfoAmp / 2);
      if (first) return;
      if (this.cables) this.cables.set(p); else if (DAW.Routing.list(p).length) this.cables = new DAW.Routing.Cables(this, this.note, this.start[1], this.start[2]);
    }
    glideTo(note, t) {
      const from = this.freq;
      this.note = note;
      this.freq = mtof(note);
      this.cables?.glide(note, t, from); // first, so that it is safe when the pitch moves
      const tau = Math.max(this.p.glide, .001) / 4;
      for (const o of this.oscs) {
        o.frequency.cancelScheduledValues(t);
        o.frequency.setTargetAtTime(o.frequency.aimed = this.freq * this.ratio(o.kind), t, tau);
      }
      if (this.fm) this.fm.gain.setTargetAtTime(this.fm.gain.aimed = this.p.fm * this.freq, t, tau);
      for (const d of this.lates ?? []) d.delayTime.setTargetAtTime(d.delayTime.aimed = this.p.oscAWidth / (this.freq * this.ratio('A')), t, tau);
    }
  }
  DAW.Voice = Voice;
}
