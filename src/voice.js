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
      if (start !== this.freq) this.glideTo(note, t);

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
      this.note = note;
      this.freq = mtof(note);
      const tau = Math.max(this.p.glide, .001) / 4;
      for (const o of this.oscs) {
        o.frequency.cancelScheduledValues(t);
        o.frequency.setTargetAtTime(o.frequency.aimed = this.freq * this.ratio(o.kind), t, tau);
      }
      if (this.fm) this.fm.gain.setTargetAtTime(this.fm.gain.aimed = this.p.fm * this.freq, t, tau);
      for (const d of this.lates ?? []) d.delayTime.setTargetAtTime(d.delayTime.aimed = this.p.oscAWidth / (this.freq * this.ratio('A')), t, tau);
      this.cables?.glide(note, t);
    }
  }
  DAW.Voice = Voice;
}
