'use strict';
/* Effects: the contract for anything on a channel's chain, and the first one, an equalizer.

   An effect has `input` and `output` nodes and passes sound between `body` and `wet`.
   To add one, extend Effect, give it a static `type` and `label`, and call DAW.registerEffect.
   Its editor goes in DAW.effectViews[type] (see eq-view.js). An effect made of knobs can extend
   ParamEffect instead, which gives it settings, presets and saving (see compressor.js, fx-views.js).

   An effect can react to another channel: `key` is that channel's id, and its sound arrives at `keyIn`. In the EQ, each band has its own.

   Browsers work through every node that leads somewhere, even when its sound is thrown away, so an effect that changes
   nothing (`active` is false) is unplugged: sound goes from `input` to `output` by way of `dry` alone. This needs `tail`,
   how many seconds an effect sounds on after its input ends. Say it generously.

   Automation sets the same fields as a person does and then calls `apply`, a moment ahead of time. So whatever `apply` leads to must
   not read currentTime, but use DAW.now, aim, put, at and after (see core.js). An effect with automation stays plugged in: `moved` is
   the set of its settings that move, and null otherwise. */
DAW.effects = {};
DAW.effectViews = {};
DAW.registerEffect = C => { DAW.effects[C.type] = C; };
/* Those that can be added to a track, a bus or the master. One with `static mix`, the id of a module of the Mix view, is not among them: it treats several
   tracks together, and only that module sets it up. */
DAW.offered = () => Object.values(DAW.effects).filter(E => !E.mix);
{
  const {clamp} = DAW;

  /* An analyser for an editor to draw from. It keeps everything that leads to it at work, so it is only connected while
     somebody reads it. `from` returns the nodes to listen to. `inside` says that they stop when the effect is unplugged. */
  const read = new Set();
  let closer = null;
  class Glass {
    constructor(effect, options, from, inside = false) { Object.assign(this, {effect, from, inside, joined: null}); this.analyser = Object.assign(effect.ctx.createAnalyser(), options); }
    /* The analyser, to read now. */
    get node() {
      this.at = performance.now();
      if (!this.joined) {
        this.join();
        read.add(this);
        if (this.inside) this.effect.settle();
        closer ??= setInterval(() => {
          for (const g of [...read]) if (performance.now() - g.at > 1000) g.close();
          if (!read.size) { clearInterval(closer); closer = null; }
        }, 500);
      }
      return this.analyser;
    }
    join() { this.joined = this.from().filter(Boolean); for (const n of this.joined) n.connect(this.analyser); }
    part() { for (const n of this.joined ?? []) n.disconnect(this.analyser); this.joined = null; }
    /* Call when `from` returns other nodes than before. */
    move() { if (this.joined) { this.part(); this.join(); } }
    close() { if (!this.joined) return; this.part(); read.delete(this); if (this.inside) this.effect.settle(); }
  }

  const LINGER = 4; // seconds an effect stays ready after it is switched off, so that comparing with and without is instant
  class Effect {
    constructor(ctx) {
      this.ctx = ctx;
      this.born = ctx.currentTime;
      this.id = DAW.uid();
      this.on = true;
      const g = v => { const n = ctx.createGain(); n.gain.value = v; return n; };
      this.input = g(1); this.output = g(1);
      this.dry = g(0); this.body = g(1); this.wet = g(1);
      this.input.connect(this.dry).connect(this.output);
      this.input.connect(this.body);
      this.wet.connect(this.output);
      this.ends = [this.wet]; // what plays into `meets` besides `dry`
      this.meets = this.output;
      this.used = true;    // sound goes through it, not past it
      this.wanted = true;  // it should be plugged in: `used`, or an editor looks inside
      this.fed = true;     // `body` gets sound
      this.plugged = true; // `ends` lead to the output, so that it runs
      this.glasses = [];
      this.key = '';
      this.keyIn = ctx.createDelay(.01); // no delay, but lets two channels react to each other: a loop needs a delay in it
      this.keyIn.delayTime.value = 0;
      this.keyWire = new DAW.Wire(ctx, this.keyIn);
      this.keyNode = null;
    }
    /* The engine calls this with two functions that take the id of a channel: `tap` gives its sound, or null, and `wait` the seconds to
       hold that back, so that it is in time with what comes out here (see Engine.route). */
    listenTo(tap, wait = () => 0) { this.setKeyNode(tap(this.key), wait(this.key)); }
    setKeyNode(node, wait = 0) {
      this.keyWire.set(node, wait);
      if (node === this.keyNode) return;
      this.keyNode = node;
      this.keyed();
    }
    /* The ids of the channels it is listening to now. */
    get hears() { return this.keyNode ? [this.key] : []; }
    /* The ids of the channels that have to arrive in time, whether or not they are there. */
    get heeds() { return this.key ? [this.key] : []; }
    get latency() { return 0; } // seconds the sound takes to pass through, on or off
    get sooner() { return 0; } // how many seconds before its sound comes out it needs the other channel's
    keyed() {} // the channel listened to has changed
    dispose() { this.setKeyNode(null); clearTimeout(this.timer); for (const g of this.glasses) g.close(); }
    setOn(on) { const was = this.on; this.on = on; this.settle(); if (was !== on) DAW.turned(this, [['on', was]]); }
    get tail() { return .05; }
    get warmth() { return .03; } // seconds it needs, once plugged in, before it sounds as it should
    glass(...a) { const g = new Glass(this, ...a); this.glasses.push(g); return g; }
    /* Call after anything that `active` depends on has changed. Plugs the effect in or lets it rest, without a click. */
    settle() {
      const dues = this.latency + ' ' + this.heeds;
      if (dues !== this.dues) { const had = this.dues; this.dues = dues; if (had !== undefined) DAW.engines.get(this.ctx)?.route(); } // everything else has to line up with it anew
      const use = this.using, want = use || !!this.moved?.has('on') || this.glasses.some(g => g.inside && g.joined), fresh = DAW.now(this.ctx) - this.born < .05, cold = !this.fed;
      if (want !== this.wanted) {
        this.wanted = want;
        clearTimeout(this.timer);
        if (want) this.plug();
        else if (fresh) this.unplug(); // nothing has come through yet
        else this.timer = setTimeout(() => { // first its input ends, and then it sounds out, or old echoes would be heard when it is plugged in again
          this.input.disconnect(this.body); this.fed = false;
          this.timer = setTimeout(() => this.unplug(), this.tail * 1000 + 100);
        }, LINGER * 1000);
      }
      if (use !== this.used) { this.used = use; this.blend(fresh ? null : cold ? this.warmth : 0); }
      this.onuse?.();
    }
    /* Lets the sound through or past it, `wait` seconds from now. At once, without a fade, when `wait` is null. */
    blend(wait = 0) {
      const {ctx} = this, t = DAW.now(ctx), over = ctx.ahead === undefined && ctx.horizon > t;
      this.levels.forEach((v, i) => { const {gain} = [this.dry, this.wet][i]; if (over) gain.cancelScheduledValues(t); if (wait === null) gain.setValueAtTime(v, t); else gain.setTargetAtTime(v, t + wait, .008); });
    }
    /* How much of the sound goes past it, and how much through it. */
    get levels() { return this.used ? [0, 1] : [1, 0]; }
    plug() {
      if (!this.fed) { this.input.connect(this.body); this.fed = true; }
      if (this.plugged) return;
      this.plugged = true;
      for (const n of this.ends) n.connect(this.meets);
      this.woke();
    }
    unplug() {
      if (this.fed) { this.input.disconnect(this.body); this.fed = false; }
      if (this.plugged) for (const n of this.ends) n.disconnect(this.meets);
      this.plugged = false;
    }
    woke() {} // it runs again after it, or its channel, stood still
    get active() { return this.on; } // whether it changes the sound at all
    get engaged() { return this.moved ? this.on || this.moved.has('on') : this.active; } // the same, for the whole song
    get using() { return this.moved ? this.on : this.active; } // whether sound has to go through it
    get widens() { return false; } // whether it makes the two sides differ when they come in the same, see Strip.sense
    /* For `widens`: whether the settings named here say so, or may do so somewhere in the song. */
    either(test, ...ids) { return test || !!this.moved && ids.some(id => this.moved.has(id)); }
    toJSON() { return {id: this.id, type: this.constructor.type, on: this.on, key: this.key}; }
    fromJSON(d) { if (d.id) this.id = String(d.id); this.key = String(d.key ?? ''); this.setOn(d.on !== false); }
  }
  DAW.Effect = Effect;

  /* An effect whose settings are a schema of knobs and choices, like a sound source's. */
  class ParamEffect extends Effect {
    static schema = [];
    static presets = []; // [name, params]
    constructor(ctx) {
      super(ctx);
      this.params = Object.fromEntries(this.constructor.schema.map(p => [p.id, p.def]));
      this.preset = this.constructor.presets[0]?.[0] ?? '';
    }
    get(id) { return this.params[id]; }
    set(id, v) {
      const was = {...this.params};
      this.params[id] = v; this.preset = '';
      this.apply(); this.settle();
      this.turned(was);
    }
    turned(was) { DAW.turned(this, Object.keys(was).filter(k => was[k] !== this.params[k]).map(k => [k, was[k]])); }
    /* Whether it is one that adds something of its own to the plain sound, such as a reverb. */
    get adds() { return this.constructor.schema.some(p => p.id === 'mix' && p.def < 1); }
    usePreset([name, params]) {
      const wet = this.wetOnly && this.params.mix === 1; // on an effects bus, see Bus in core.js
      for (const p of this.constructor.schema) this.params[p.id] = params[p.id] ?? p.def;
      if (wet) this.params.mix = 1;
      this.preset = name;
      this.apply();
      this.settle();
    }
    apply() {} // send `params` to the nodes
    aim(param, v) { DAW.aim(this.ctx, param, v); }
    toJSON() { return {...super.toJSON(), preset: this.preset, params: {...this.params}}; }
    fromJSON(d) {
      super.fromJSON(d);
      for (const p of this.constructor.schema) {
        const v = d.params?.[p.id];
        this.params[p.id] = p.options ? (p.options.some(o => o[0] === v) ? v : p.def) : Number.isFinite(v) ? clamp(v, p.min, p.max) : p.def;
      }
      this.preset = String(d.preset ?? '');
      this.apply();
      this.settle();
    }
  }
  DAW.ParamEffect = ParamEffect;

  /* ---------- level detection
     Turns a sound into the gain a compressor would apply to it, as a signal that can drive any
     gain. The browser's compressor does the work: it turns both of its channels down by whatever
     the louder one needs, so a very quiet constant beside the sound comes out as the gain. */
  const DC = 1e-5, steady = new WeakMap();
  const constant = ctx => {
    if (!steady.has(ctx)) { const c = ctx.createConstantSource(); c.offset.value = DC; c.start(); steady.set(ctx, c); }
    return steady.get(ctx);
  };
  /* The compressor's level curve, in decibels: straight up to the threshold, a bend `knee` wide, then the ratio. */
  DAW.compression = ({threshold, ratio, knee}) => {
    const lin = db => 10 ** (db / 20), log = x => 20 * Math.log10(x), T = lin(threshold), end = threshold + knee;
    const bend = (x, k) => x < T ? x : T + (1 - Math.exp(-k * (x - T))) / k;
    let lo = .1, hi = 10000, k = 5;
    for (let i = 0; i < 15; i++) {
      const x = lin(end), slope = (log(bend(x * 1.001, k)) - log(bend(x, k))) / log(1.001);
      if (slope < 1 / ratio) hi = k; else lo = k;
      k = Math.sqrt(lo * hi);
    }
    const top = log(bend(lin(end), k));
    return db => db < end ? log(bend(lin(db), k)) : top + (db - end) / ratio;
  };
  /* A room for reverbs that can change while it sounds: from then on the new one gets what comes in, and the old one rings out. */
  DAW.Rooms = class {
    constructor(ctx, normalize) {
      Object.assign(this, {ctx, normalize, now: null, old: []});
      this.input = ctx.createGain(); this.output = ctx.createGain();
    }
    change(buffer) {
      const {ctx, now: old} = this, t = DAW.now(ctx), now = this.now = {gate: ctx.createGain(), node: DAW.stereo(ctx.createConvolver()), fade: ctx.createGain()};
      now.node.normalize = this.normalize; now.node.buffer = buffer;
      this.input.connect(now.gate).connect(now.node).connect(now.fade).connect(this.output);
      const drop = x => { this.old = this.old.filter(o => o !== x); if (x.gate) this.input.disconnect(x.gate); x.gate = null; x.fade.disconnect(); };
      if (!old) return;
      if (!t) { drop(old); return; } // nothing has come through yet
      now.gate.gain.value = 0; now.gate.gain.setValueAtTime(0, t); now.gate.gain.linearRampToValueAtTime(1, t + .03);
      old.gate.gain.setValueAtTime(1, t); old.gate.gain.linearRampToValueAtTime(0, t + .03);
      old.fade.gain.setValueAtTime(1, t); old.fade.gain.setTargetAtTime(0, t, .25);
      this.old.push(old);
      DAW.after(ctx, 1.4, () => drop(old));
      if (this.old.length > 4) DAW.at(ctx, () => { if (this.old.length > 4) drop(this.old[0]); }); // each is a lot of work
    }
  };

  /* ---------- filters made of a recorded answer, for what no chain of simple filters can do
     A Fourier transform in place, without scaling: from frequencies to a sound. From a sound to frequencies it gives the mirror image, with `im` the other way round. */
  const tables = new Map();
  DAW.fft = (re, im) => {
    const n = re.length;
    let t = tables.get(n);
    if (!t) {
      const half = n / 2, cos = new Float32Array(half), sin = new Float32Array(half), swap = new Uint32Array(n);
      for (let i = 0; i < half; i++) { cos[i] = Math.cos(2 * Math.PI * i / n); sin[i] = Math.sin(2 * Math.PI * i / n); }
      for (let i = 1, j = 0; i < n; i++) { let bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; swap[i] = j; }
      t = {cos, sin, swap};
      if (n <= 32768) tables.set(n, t);
    }
    const {cos, sin, swap} = t;
    for (let i = 1; i < n; i++) { const j = swap[i]; if (i < j) { let x = re[i]; re[i] = re[j]; re[j] = x; x = im[i]; im[i] = im[j]; im[j] = x; } }
    for (let i = 0; i < n; i += 2) { const a = re[i + 1], b = im[i + 1]; re[i + 1] = re[i] - a; im[i + 1] = im[i] - b; re[i] += a; im[i] += b; }
    for (let half = 2, step = n >> 2; half < n; half <<= 1, step >>= 1) for (let k = 0, w = 0; k < half; k++, w += step) {
      const c = cos[w], s = sin[w];
      for (let i = k; i < n; i += half << 1) { const j = i + half, a = re[j] * c - im[j] * s, b = re[j] * s + im[j] * c; re[j] = re[i] - a; im[j] = im[i] - b; re[i] += a; im[i] += b; }
    }
  };

  /* A filter with any level and any phase at every frequency. It is worked out as a sound (see DAW.answers) that a convolver plays for
     every sample that comes in, and its middle is what stands for now, so everything comes out half its length late.

     A convolver cannot be changed while it sounds. So a new one runs beside the old until it is full, and then they cross over, up to
     about ten times a second. `make` gives the sound, one Float32Array for each channel: one for both sides, two for left and right, or
     four for what goes from left to left, from left to right, from right to left and from right to right. */
  DAW.Fir = class {
    constructor(ctx, taps) {
      Object.assign(this, {ctx, taps, now: null, olds: new Set(), born: DAW.now(ctx), free: 0, later: null});
      this.input = ctx.createGain(); this.output = ctx.createGain();
      this.input.channelCount = 2; this.input.channelCountMode = 'explicit';
    }
    /* About as long at any sample rate. */
    static taps(quality, rate) { return {low: 4096, medium: 8192, high: 16384}[quality] * (rate > 64000 ? 2 : 1); }
    get full() { return (this.long ?? this.taps) / this.ctx.sampleRate; } // seconds until a new one sounds as it should
    unit(make) {
      const {ctx} = this, parts = make(), buffer = ctx.createBuffer(parts.length, parts[0].length, ctx.sampleRate), node = DAW.stereo(ctx.createConvolver()), fade = ctx.createGain();
      parts.forEach((d, c) => buffer.copyToChannel(d, c));
      this.long = parts[0].length;
      node.normalize = false; node.buffer = buffer;
      this.input.connect(node).connect(fade).connect(this.output);
      return {node, fade};
    }
    drop(u) { this.input.disconnect(u.node); u.fade.disconnect(); this.olds.delete(u); }
    change(make) {
      const {ctx} = this, now = DAW.now(ctx), old = this.now, live = !(ctx instanceof OfflineAudioContext);
      DAW.forget(this.later); this.later = null;
      if (!old || now - this.born < .03 || (live ? ctx.state === 'suspended' : ctx.ahead === undefined && !ctx.currentTime)) { // nobody has heard it yet
        for (const u of [old, ...this.olds]) if (u) this.drop(u);
        this.now = this.unit(make); this.free = 0;
        return;
      }
      if (now < this.free) { this.later = DAW.after(ctx, this.free - now + .001, () => { this.later = null; this.change(make); }); return; }
      const next = this.now = this.unit(make), at = Math.max(now, ctx.currentTime + this.full + .01), end = this.free = at + .04;
      next.fade.gain.value = 0; next.fade.gain.setValueAtTime(0, at); next.fade.gain.linearRampToValueAtTime(1, end);
      old.fade.gain.setValueAtTime(1, at); old.fade.gain.linearRampToValueAtTime(0, end);
      this.olds.add(old);
      DAW.after(ctx, end - now + .05, () => { if (this.olds.has(old)) this.drop(old); });
    }
    dispose() { DAW.forget(this.later); this.later = null; }
  };
  /* The sound of a filter for DAW.Fir. `parts` lists what each channel does to a frequency, as [re, im] with Float32Arrays that run from 0
     to `taps`, which is half the sample rate. `im` may be null. */
  DAW.answers = (taps, parts) => {
    const n = taps * 2, half = taps / 2, out = [];
    for (let c = 0; c < parts.length; c += 2) { // the answers of two channels are the real and the imaginary part of one transform
      const re = new Float32Array(n), im = new Float32Array(n), pair = [parts[c], parts[c + 1]].filter(Boolean);
      pair.forEach(([a, b], second) => {
        for (let k = 0; k <= taps; k++) {
          const x = a[k], y = b && k && k < taps ? b[k] : 0, m = (n - k) % n;
          if (!second) { re[k] += x; im[k] += y; if (m !== k) { re[m] += x; im[m] -= y; } }
          else { re[k] -= y; im[k] += x; if (m !== k) { re[m] += y; im[m] += x; } } // the same, a quarter turn on
        }
      });
      DAW.fft(re, im);
      pair.forEach((_, second) => {
        const from = second ? im : re, d = new Float32Array(taps);
        for (let i = 1; i < taps; i++) { const x = (i - half) / half, w = .42 + .5 * Math.cos(Math.PI * x) + .08 * Math.cos(2 * Math.PI * x); d[i] = from[(i - half + n) % n] / n * w; }
        out.push(d);
      });
    }
    return out;
  };

  class Follower {
    /* `average` reacts to how loud the sound is on the whole, not to its single peaks. `through` is the first and the last of some nodes
       that the level goes through on its way to the detector. */
    constructor(ctx, average = false, through = null) {
      this.ctx = ctx;
      const gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
      this.input = gain(1);
      this.input.channelCount = 2; this.input.channelCountMode = 'explicit';
      // the louder side, max(|L|, |R|), is |(L+R)/2| + |(L-R)/2|
      const split = ctx.createChannelSplitter(2), join = ctx.createChannelMerger(2);
      this.level = gain(1);
      this.input.connect(split);
      for (const side of [1, -1]) {
        const sum = gain(1), l = gain(1 / 16), r = gain(side / 16), abs = ctx.createWaveShaper();
        abs.curve = new Float32Array([8, 0, 8]); // eight times the usual range, so loud sounds are not cut short
        split.connect(l, 0); split.connect(r, 1);
        l.connect(sum); r.connect(sum);
        sum.connect(abs).connect(this.level);
      }
      this.node = ctx.createDynamicsCompressor();
      if (average) {
        const slow = ctx.createBiquadFilter(), up = gain(Math.PI / 2); // so that a steady tone reads the same either way
        slow.type = 'lowpass'; slow.frequency.value = 25; slow.Q.value = -6;
        this.level.connect(slow).connect(up).connect(through?.[0] ?? join, 0, 0);
      } else this.level.connect(through?.[0] ?? join, 0, 0);
      through?.[1].connect(join, 0, 0);
      constant(ctx).connect(join, 0, 1);
      this.join = join;
      const out = ctx.createChannelSplitter(2);
      this.output = gain(0);
      join.connect(this.node).connect(out);
      out.connect(this.output, 1);
    }
    set(p) {
      for (const k of ['threshold', 'ratio', 'knee', 'attack', 'release']) DAW.put(this.ctx, this.node[k], p[k]);
      const boost = 10 ** (-DAW.compression(p)(0) / 20 * .6); // the browser adds this much make-up gain; take it off
      DAW.put(this.ctx, this.output.gain, 1 / DC / boost);
    }
    get reduction() { return this.node.reduction; } // decibels, 0 or less
    dispose() { constant(this.ctx).disconnect(this.join); this.output.disconnect(); this.input.disconnect(); }
  }
  DAW.Follower = Follower;

  /* ---------- the maths of one filter stage
     These are the filters the browser runs (Web Audio's BiquadFilterNode), written out so the
     curve on screen is computed from the same coefficients. Magnitude is in decibels. */
  const coefs = (type, f0, gain, q, sr) => {
    const w0 = 2 * Math.PI * Math.min(f0, sr / 2) / sr, c = Math.cos(w0), s = Math.sin(w0), A = 10 ** (gain / 40);
    let b0, b1, b2, a0, a1, a2;
    if (type === 'peaking') { const k = s / (2 * q); b0 = 1 + k * A; b1 = -2 * c; b2 = 1 - k * A; a0 = 1 + k / A; a1 = -2 * c; a2 = 1 - k / A; }
    else if (type === 'notch') { const k = s / (2 * q); b0 = 1; b1 = -2 * c; b2 = 1; a0 = 1 + k; a1 = -2 * c; a2 = 1 - k; }
    else if (type === 'bandpass') { const k = s / (2 * q); b0 = k; b1 = 0; b2 = -k; a0 = 1 + k; a1 = -2 * c; a2 = 1 - k; }
    else if (type === 'highpass' || type === 'lowpass') {
      const k = s / (2 * q), h = type === 'highpass' ? 1 + c : 1 - c;
      b0 = h / 2; b1 = type === 'highpass' ? -h : h; b2 = h / 2; a0 = 1 + k; a1 = -2 * c; a2 = 1 - k;
    } else { // shelves, with the fixed slope the browser uses
      const k = s / 2 * Math.SQRT2 * Math.sqrt(A) * 2, m = type === 'lowshelf' ? 1 : -1;
      b0 = A * (A + 1 - m * (A - 1) * c + k); b1 = m * 2 * A * (A - 1 - m * (A + 1) * c); b2 = A * (A + 1 - m * (A - 1) * c - k);
      a0 = A + 1 + m * (A - 1) * c + k; a1 = -m * 2 * (A - 1 + m * (A + 1) * c); a2 = A + 1 + m * (A - 1) * c - k;
    }
    return [b0, b1, b2, a0, a1, a2];
  };
  const stageDb = DAW.biquadDb = (type, f0, gain, q, sr, f) => {
    const [b0, b1, b2, a0, a1, a2] = coefs(type, f0, gain, q, sr), w = 2 * Math.PI * f / sr, z1 = Math.cos(w), y1 = Math.sin(w), z2 = Math.cos(2 * w), y2 = Math.sin(2 * w);
    const num = (b0 + b1 * z1 + b2 * z2) ** 2 + (b1 * y1 + b2 * y2) ** 2, den = (a0 + a1 * z1 + a2 * z2) ** 2 + (a1 * y1 + a2 * y2) ** 2;
    return 10 * Math.log10(Math.max(num / den, 1e-14));
  };

  /* How loud one or more stages let through each of the frequencies from 0 to half the sample rate, times what is in `out`. */
  const louden = (out, list, sr) => {
    const n = out.length - 1, all = list.map(s => coefs(s.type, s.freq, s.gain, s.q, sr)).map(([b0, b1, b2, a0, a1, a2]) => [(b0 + b1 + b2) ** 2, -4 * (b0 * b1 + 4 * b0 * b2 + b1 * b2), 16 * b0 * b2, (a0 + a1 + a2) ** 2, -4 * (a0 * a1 + 4 * a0 * a2 + a1 * a2), 16 * a0 * a2]);
    if (all.length) for (let k = 0; k <= n; k++) {
      const p = Math.sin(Math.PI * k / n / 2) ** 2;
      let x = 1;
      for (const [b0, b1, b2, a0, a1, a2] of all) x *= Math.max(0, b0 + p * (b1 + p * b2)) / (a0 + p * (a1 + p * a2));
      out[k] *= Math.sqrt(x);
    }
    return out;
  };

  const TYPES = [['lowcut', 'Low cut'], ['lowshelf', 'Low shelf'], ['bell', 'Bell'], ['notch', 'Notch'], ['highshelf', 'High shelf'], ['highcut', 'High cut']];
  const NODE = {lowcut: 'highpass', highcut: 'lowpass', bell: 'peaking', notch: 'notch', lowshelf: 'lowshelf', highshelf: 'highshelf'};
  const B = (type, freq, on = true) => ({type, freq, gain: 0, q: type === 'bell' ? 1 : .71, slope: 12, duck: 0, key: '', threshold: -30, attack: .005, release: .12, place: 'both', on}); // `key` and what follows: which channel turns it down, by up to `duck`, and how it reacts
  /* What a band works on: both sides alike, one side, what the sides share (mid) or where they differ (side). */
  const PLACES = [['both', 'Stereo'], ['left', 'Left'], ['right', 'Right'], ['mid', 'Mid'], ['side', 'Side']];
  const SHARE = {both: 1, left: .5, right: .5, mid: 1, side: 0}; // about how much of a band is heard in the sound as a whole
  const TAPS = {both: [.5, .5], left: [1, 0], right: [0, 1], mid: [.5, .5], side: [.5, -.5]}; // left and right that make up a part
  /* Bands 0, 1, 6 and 7 always are what FIXED says. Bands 2 to 5 are the numbered nodes, each a bell or a notch. A node can be split into two:
     band i then works on the left (or the mid), and band i + HALF on the right (or the side). Bands 8 to 11 are off while their node is whole. */
  const FIXED = {lowcut: 0, lowshelf: 1, highshelf: 6, highcut: 7}, HALF = 6, NODES = [2, 3, 4, 5];
  const MODES = [['both', 'Stereo'], ['left', 'L/R'], ['mid', 'M/S']], TWIN = {left: 'right', mid: 'side'}, FIRST = {both: 'both', left: 'left', right: 'left', mid: 'mid', side: 'mid'};
  const BELLS = [220, 550, 1400, 3500];
  const FLAT = () => [B('lowcut', 30, false), B('lowshelf', 90), ...BELLS.map(f => B('bell', f)), B('highshelf', 9000), B('highcut', 18000, false), ...BELLS.map(f => B('bell', f, false))];
  const round = b => b.type === 'bell' || b.type === 'notch';
  const hasGain = b => b.type === 'bell' || b.type.endsWith('shelf');
  const isCut = b => b.type === 'lowcut' || b.type === 'highcut';
  /* The filter stages of a band. Cuts stack stages for steepness, with Butterworth resonances;
     the band's own Q raises or lowers the sharpest of them. */
  const stages = b => {
    if (!isCut(b)) return [{type: NODE[b.type], freq: b.freq, gain: b.gain, q: b.q}];
    const n = Math.round(b.slope / 12);
    return Array.from({length: n}, (_, k) => {
      const q = 1 / (2 * Math.cos((2 * k + 1) * Math.PI / (4 * n)));
      return {type: NODE[b.type], freq: b.freq, gain: 0, q: k === n - 1 ? q * b.q / .71 : q};
    });
  };

  class EQ extends Effect {
    static type = 'eq';
    static label = 'EQ';
    static TYPES = TYPES;
    static PLACES = PLACES;
    static MODES = MODES;
    static RANGE = {freq: [20, 20000], gain: [-24, 24], q: [.1, 30], duck: [0, 24]};
    static DUCK = {threshold: [-60, 0], attack: [.001, .2], release: [.02, 1]};
    static flat = FLAT;
    static PHASES = [['', 'Natural'], ['low', 'Low'], ['medium', 'Medium'], ['high', 'High']]; // or how exact it is with linear phase
    static presets = [
      ['Flat', {}],
      ['Vocal clarity', {0: {on: true, freq: 90, slope: 24}, 2: {freq: 280, gain: -2.5, q: 1.2}, 5: {freq: 3800, gain: 2.5, q: .9}, 6: {freq: 11000, gain: 2}}],
      ['Kick punch', {0: {on: true, freq: 28, slope: 24}, 2: {freq: 60, gain: 3.5, q: 1.1}, 3: {freq: 380, gain: -5, q: 1.2}, 5: {freq: 4200, gain: 3, q: 1.2}}],
      ['Snare snap', {0: {on: true, freq: 80, slope: 12}, 2: {freq: 200, gain: 2.5, q: 1.3}, 3: {freq: 600, gain: -3, q: 1.5}, 5: {freq: 5000, gain: 3, q: .8}}],
      ['Bass definition', {0: {on: true, freq: 32, slope: 24}, 1: {freq: 80, gain: 2}, 2: {freq: 250, gain: -3, q: 1}, 4: {freq: 900, gain: 2.5, q: 1}, 7: {on: true, freq: 8000, slope: 12}}],
      ['Acoustic guitar', {0: {on: true, freq: 85, slope: 12}, 2: {freq: 200, gain: -3, q: 1.2}, 5: {freq: 5000, gain: 2, q: .8}, 6: {freq: 11000, gain: 1.5}}],
      ['Make room for vocals', {4: {freq: 1800, gain: -2, q: .7}, 5: {freq: 3400, gain: -3, q: .9}}],
      ['Rumble filter', {0: {on: true, freq: 35, slope: 48}}],
      ['Telephone', {0: {on: true, freq: 420, slope: 24}, 4: {freq: 1700, gain: 5, q: 1.2}, 7: {on: true, freq: 3200, slope: 24}}],
      ['Mono low end', {0: {on: true, freq: 120, slope: 24, place: 'side'}}],
      ['Airy sides', {6: {freq: 8000, gain: 3, place: 'side'}}],
      ['Gentle master lift', {1: {freq: 70, gain: 1}, 2: {freq: 300, gain: -.8, q: .7}, 6: {freq: 12000, gain: 1.5}}]
    ];
    constructor(ctx) {
      super(ctx);
      this.bands = FLAT();
      this.gain = 0; // output, dB
      this.linear = ''; // or 'low', 'medium' or 'high'
      this.keys = new Map(); // id of a channel that bands listen to -> {node, wire, into}: its sound, the way here, and where it arrives
      this.past = new DAW.Wire(ctx, this.dry); // what goes past it has to come as late
      this.input.disconnect(this.dry); this.past.set(this.input);
      this.probeWire = new DAW.Wire(ctx, this.output);
      this.preset = 'Flat';
      this.trim = ctx.createGain();
      this.trim.connect(this.wet);
      // hearing one band alone: a band-pass beside the chain
      this.probe = ctx.createBiquadFilter(); this.probe.type = 'bandpass';
      this.probeGain = ctx.createGain(); this.probeGain.gain.value = 0;
      const gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
      const sides = node => { const both = gain(1), split = ctx.createChannelSplitter(2); both.channelCount = 2; both.channelCountMode = 'explicit'; node.connect(both).connect(split); return split; };
      const from = sides(this.body), to = ctx.createChannelMerger(2);
      this.probeCells = [[0, 0], [1, 0], [0, 1], [1, 1]].map(([a, b]) => { const g = gain(a === b ? 1 : 0); from.connect(g, a); g.connect(to, 0, b); return g; });
      to.connect(this.probe).connect(this.probeGain); // -> output, see listen
      this.listening = -1;
      this.show = ''; // id of a channel to draw in the graph
      this.shown = null;
      // the spectrum shows the part of the sound that is being looked at
      this.part = 'both'; this.pick = -1; // both belong to the editor and are not saved
      const fine = {fftSize: 8192, smoothingTimeConstant: .82, minDecibels: -110, maxDecibels: 0};
      this.taps = [this.input, this.output].map(node => { const from = sides(node); return [0, 1].map(k => { const g = gain(.5); from.connect(g, k); return g; }); });
      this.spectra = {pre: this.glass(fine, () => this.taps[0]), post: this.glass(fine, () => this.taps[1]), other: this.glass(fine, () => [this.shown])};
      this.build();
    }
    /* The engine calls this with the node to draw, or null. */
    setShownNode(node) {
      if (node === this.shown) return;
      this.shown = node;
      this.spectra.other.move();
    }
    get hears() { return [...new Set([...this.chain.ducks.map(d => d.key), ...this.shown && this.spectra.other.joined ? [this.show] : []])]; }
    get pre() { return this.spectra.pre.node; }
    get post() { return this.spectra.post.node; }
    get other() { return this.spectra.other.node; }
    setPart(part) { this.part = part; for (const t of this.taps) t.forEach((g, k) => { g.gain.value = TAPS[part][k]; }); }
    /* Whether any band that is on works on one of these parts. */
    splits(...parts) { return this.bands.some(b => b.on && parts.includes(b.place)); }
    setOn(on) { super.setOn(on); if (this.listening >= 0) this.listen(this.listening); }
    /* A narrow band rings, and the lower it is the longer. */
    get tail() { return .1 + Math.max(0, ...(this.linear ? this.bands.filter(b => this.ducks(b)) : this.bands.filter(b => b.on)).map(b => 4 * Math.max(b.q, isCut(b) ? 2 : .7) / b.freq)) + this.latency * 2; }
    get warmth() { return .03 + this.latency * 2; }
    /* With linear phase, what comes out is half as late as the filter is long, whether or not it is on. */
    get latency() { return this.linear ? DAW.Fir.taps(this.linear, this.ctx.sampleRate) / 2 / this.ctx.sampleRate : 0; }
    setLinear(v) { this.linear = v; this.apply(); }
    get using() { return this.listening >= 0 || super.using; }
    get active() { return this.on && (Math.abs(this.gain) > .01 || this.bands.some(b => b.on && (isCut(b) || b.type === 'notch' || Math.abs(b.gain) > .01 || this.ducks(b)))); }
    /* Whether a band is set to turn down when a channel plays, and whether it does: that channel may be gone. */
    static dips(b) { return b.duck > 0 && !!b.key && hasGain(b); }
    get heeds() { return [...new Set(this.bands.filter(EQ.dips).map(b => b.key))]; }
    ducks(b) { return b.on && EQ.dips(b) && !!this.keys.get(b.key)?.node; }
    /* Joins every channel that a band listens to. */
    listenTo(tap, wait = () => 0) {
      const want = new Set(this.bands.map(b => b.key).filter(Boolean)), had = this.shape();
      for (const [id, k] of this.keys) if (!want.has(id)) { k.wire.set(null); this.keys.delete(id); }
      for (const id of want) {
        const k = this.keys.get(id) ?? {node: null, into: this.ctx.createDelay(.01)}; // like `keyIn`
        if (!this.keys.has(id)) { k.into.delayTime.value = 0; k.wire = new DAW.Wire(this.ctx, k.into); this.keys.set(id, k); }
        k.node = tap(id);
        k.wire.set(k.node, wait(id));
      }
      if (this.shape() !== had || this.chain.shape !== had) this.apply();
    }

    get widens() { return this.engaged && this.bands.some((b, i) => this.either(b.on, `b${i}.on`) && (b.place === 'left' || b.place === 'right')); }
    shape() { return this.linear + this.bands.map(b => b.on && (!this.linear || this.ducks(b)) ? b.type + (isCut(b) ? b.slope : '') + (this.ducks(b) ? 'd' + b.key : '') + b.place : '-').join(); }
    /* What the bands do to each frequency when nothing but its level is changed, for DAW.Fir. A band that ducks changes all the time, so it stays a filter of its own. */
    answers() {
      const {ctx, bands} = this, taps = DAW.Fir.taps(this.linear, ctx.sampleRate), sr = ctx.sampleRate, busy = this.bands.filter(b => b.on && !this.ducks(b)), has = (...p) => busy.some(b => p.includes(b.place));
      const of = (place, base) => louden(base ? base.slice() : new Float32Array(taps + 1).fill(1), busy.filter(b => b.place === place).flatMap(stages), sr), both = of('both');
      if (!has('left', 'right', 'mid', 'side')) return DAW.answers(taps, [[both]]);
      const left = of('left', both), right = of('right', both);
      if (!has('mid', 'side')) return DAW.answers(taps, [[left], [right]]);
      const mid = of('mid'), side = of('side'), mix = (a, way) => [a.map((x, k) => x * (mid[k] + way * side[k]) / 2)];
      return DAW.answers(taps, [mix(left, 1), mix(left, -1), mix(right, -1), mix(right, 1)]);
    }
    /* Everything that `answers` depends on. */
    get sought() { return JSON.stringify(this.bands.filter(b => b.on && !this.ducks(b)).map(b => [b.type, b.freq, b.gain, b.q, b.slope, b.place])); }
    bend(fir) {
      const {sought} = this;
      if (fir.sought === sought) return;
      fir.sought = sought;
      fir.change(() => this.answers());
    }
    /* Builds the filter chain and fades over to it, so switching a band never clicks. A new follower starts out closed for a tenth of
       a second, so a chain with one waits that long before it is heard, while the one before it plays on. */
    build() {
      const {ctx} = this, t = DAW.now(ctx), old = this.chain, now = {fade: ctx.createGain(), start: ctx.createGain(), nodes: [], ducks: [], shape: this.shape(), made: t, at: t, prev: null, fir: this.linear ? new DAW.Fir(ctx, DAW.Fir.taps(this.linear, ctx.sampleRate)) : null}, works = b => b.on && (!now.fir || this.ducks(b));
      now.start.channelCount = 2; now.start.channelCountMode = 'explicit';
      if (old) now.fade.gain.value = 0; // before it is joined up: the sound does not wait for the rest of this
      const run = (last, place) => { this.bands.forEach((b, i) => {
        if (!works(b) || b.place !== place) return;
        stages(b).forEach((s, k) => {
          const n = ctx.createBiquadFilter();
          n.type = s.type;
          this.aim(n, s, null);
          last = last.connect(n);
          now.nodes.push({n, i, k});
          if (this.ducks(b)) { // the other channel -> this band's part of it -> how far to turn down, in decibels -> the band's gain
            const hear = ctx.createBiquadFilter(), follow = new Follower(ctx), db = ctx.createWaveShaper();
            hear.type = {lowshelf: 'lowpass', highshelf: 'highpass'}[b.type] ?? 'bandpass';
            const {into} = this.keys.get(b.key);
            into.connect(hear).connect(follow.input);
            follow.output.connect(db).connect(n.gain);
            now.ducks.push({i, key: b.key, into, hear, follow, db});
          }
        });
      }); return last; };
      // left and right to mid and side, which is also the way back
      const turn = node => {
        const split = ctx.createChannelSplitter(2), merge = ctx.createChannelMerger(2);
        node.connect(split);
        for (const [a, b] of [[0, 0], [1, 0], [0, 1], [1, 1]]) { const g = ctx.createGain(); g.gain.value = a && b ? -Math.SQRT1_2 : Math.SQRT1_2; split.connect(g, a); g.connect(merge, 0, b); }
        return merge;
      };
      if (now.fir) { this.bend(now.fir); now.start.connect(now.fir.input); }
      let last = run(now.fir?.output ?? now.start, 'both');
      for (const pair of [['left', 'right'], ['mid', 'side']]) {
        if (!this.bands.some(b => works(b) && pair.includes(b.place))) continue;
        const split = ctx.createChannelSplitter(2), merge = ctx.createChannelMerger(2), ms = pair[0] === 'mid';
        (ms ? turn(last) : last).connect(split);
        pair.forEach((place, k) => { const g = ctx.createGain(); split.connect(g, k); run(g, place).connect(merge, 0, k); });
        last = ms ? turn(merge) : merge;
      }
      last.connect(now.fade).connect(this.trim);
      this.body.connect(now.start);
      this.chain = now;
      this.aimDucks(null);
      if (!old) return;
      const drop = c => { this.body.disconnect(c.start); c.fade.disconnect(); c.fir?.dispose(); this.dropDucks(c); }, early = old.prev && t < old.at, heard = early ? old.prev : old;
      if (early) { DAW.forget(old.timer); drop(old); } // replaced before it was heard
      const at = now.at = Math.max(now.ducks.length && t > heard.made + .2 ? t + .13 : t, now.fir && t > heard.made + .05 ? t + now.fir.full + .02 : t), out = heard.fade.gain, into = now.fade.gain;
      now.prev = heard;
      into.setValueAtTime(0, t); into.setValueAtTime(0, at); into.linearRampToValueAtTime(1, at + .02);
      out.cancelScheduledValues(t); out.setValueAtTime(1, t); out.setValueAtTime(1, at); out.linearRampToValueAtTime(0, at + .02);
      now.timer = DAW.after(ctx, at - t + .08, () => { drop(heard); now.prev = null; });
    }
    dropDucks(chain) { for (const d of chain.ducks) { d.into.disconnect(d.hear); d.follow.dispose(); } chain.ducks = []; }
    aimDucks(t) {
      for (const d of this.chain.ducks) {
        const b = this.bands[d.i], to = (p, v) => t === null ? p.value = p.aimed = v : DAW.aim(this.ctx, p, v);
        to(d.hear.frequency, b.freq);
        to(d.hear.Q, b.type === 'bell' ? Math.min(b.q, 4) : -3);
        d.follow.set({threshold: b.threshold, attack: b.attack, release: b.release, ratio: 20, knee: 6});
        if (d.amount !== b.duck) { // from gain to decibels, no lower than the band's limit
          const most = d.amount = b.duck;
          DAW.at(this.ctx, () => { d.db.curve = Float32Array.from({length: 8193}, (_, i) => i <= 4096 ? 0 : Math.max(-most, 20 * Math.log10((i - 4096) / 4096))); });
        }
      }
    }
    /* How far band i is turned down at this moment, in decibels. A new follower's meter takes a while to come to rest. */
    duckDb(i) { const d = this.chain.ducks.find(d => d.i === i); return d && this.ctx.currentTime > this.chain.made + .7 ? Math.max(-this.bands[i].duck, Math.min(0, d.follow.reduction)) : 0; }
    dispose() { super.dispose(); this.chain.fir?.dispose(); for (const k of this.keys.values()) k.wire.set(null); this.setShownNode(null); this.dropDucks(this.chain); if (this.chain.prev) this.dropDucks(this.chain.prev); }
    aim(n, s, t) {
      const cut = s.type === 'highpass' || s.type === 'lowpass';
      const to = (param, v) => t === null ? param.value = param.aimed = v : DAW.aim(this.ctx, param, v);
      to(n.frequency, Math.min(s.freq, this.ctx.sampleRate / 2));
      to(n.gain, s.gain);
      to(n.Q, cut ? 20 * Math.log10(s.q) : s.q); // the browser wants decibels here for cuts
    }
    apply() {
      if (this.chain.shape !== this.shape()) this.build();
      else {
        const t = DAW.now(this.ctx), all = this.bands.map(stages);
        if (this.chain.fir) this.bend(this.chain.fir);
        for (const {n, i, k} of this.chain.nodes) this.aim(n, all[i][k], t);
        this.aimDucks(t);
      }
      DAW.aim(this.ctx, this.trim.gain, 10 ** (this.gain / 20));
      this.past.set(this.input, this.latency);
      if (this.listening >= 0) this.listen(this.listening);
      this.settle();
    }
    setBand(i, {type, ...changes}) {
      if (!this.exists(i)) return;
      if (EQ.numbered(i)) { // for a numbered node, `place` also splits it, or makes it whole
        const {place} = changes;
        delete changes.place;
        if (place && place !== this.bands[i].place) { this.split(i, FIRST[place], false); if (place !== 'both') i = this.whole(i) + (place === FIRST[place] ? 0 : HALF); }
        if (type === 'bell' || type === 'notch') changes.type = type;
      }
      const was = this.bands.map(b => ({...b})), b = Object.assign(this.bands[i], changes), R = {...EQ.RANGE, ...EQ.DUCK};
      for (const k in R) b[k] = clamp(b[k], ...R[k]);
      if (this.halved(i)) for (const k of ['type', 'key', ...Object.keys(EQ.DUCK)]) this.bands[this.whole(i)][k] = this.bands[this.whole(i) + HALF][k] = b[k]; // one node, one kind, listening to one channel
      this.preset = '';
      this.apply();
      DAW.turned(this, was.flatMap((w, k) => EQ.MOVES.filter(f => w[f] !== this.bands[k][f] && w.place === this.bands[k].place).map(f => [`b${k}.${f}`, w[f]])));
    }
    static MOVES = ['on', 'type', 'slope', ...Object.keys(EQ.RANGE), ...Object.keys(EQ.DUCK)]; // what automation can move in a band
    static numbered(i) { return i > 1 && i !== FIXED.highshelf && i !== FIXED.highcut; }
    /* The band that stands for the whole node of band i. */
    whole(i) { return i > 7 ? i - HALF : i; }
    exists(i) { return i < 8 || this.bands[i - HALF].place !== 'both'; }
    /* Whether band i is one half of a split node. */
    halved(i) { return EQ.numbered(i) && this.bands[this.whole(i)].place !== 'both'; }
    /* Whether a numbered node is whole and does nothing, so that it can be used for something new. */
    free(i) { const b = this.bands[i]; return NODES.includes(i) && b.place === 'both' && (!b.on || (b.type === 'bell' && Math.abs(b.gain) < .05 && !EQ.dips(b))); }
    /* What a band is called: its kind, or its node's number, as in 2 or 2.L. */
    static name({type, place}, i) { return EQ.numbered(i) ? String(i > 7 ? i - HALF - 1 : i - 1) + (place === 'both' ? '' : '.' + place[0].toUpperCase()) : TYPES.find(t => t[0] === type)[1]; }
    label(i) { return EQ.name(this.bands[i], i); }
    /* Makes the node of band i whole ('both') or two halves: 'left' for left and right, 'mid' for mid and side. Both halves start as the
       node was, so the sound stays the same. Made whole again, the node takes the settings of band i. Returns the band to go on with. */
    split(i, mode, now = true) {
      const at = this.whole(i), was = this.bands[at].place, {on, ...from} = this.bands[i];
      if (mode === was) return i;
      if (mode === 'both') { this.bands[at] = {...from, on, place: 'both'}; this.bands[at + HALF] = FLAT()[at + HALF]; i = at; }
      else {
        if (was === 'both') this.bands[at + HALF] = {...from, on};
        this.bands[at].place = mode; this.bands[at + HALF].place = TWIN[mode];
      }
      this.preset = '';
      if (now) this.apply();
      return i;
    }
    /* EQs saved before the nodes had fixed kinds had eight bands of any kind. Returns the same sound as one saved EQ of today, followed by
       another if there were more bands of one kind than fit. For a short while a split node could be a bell on one side and a notch on
       the other; those become two nodes. */
    static update(d) {
      if (!Array.isArray(d.bands) || !d.bands.length) return [d];
      if (d.key) { // before version 12, all bands listened to one channel, in one way
        const how = Object.fromEntries(Object.keys(EQ.DUCK).filter(k => Number.isFinite(d.ducking?.[k])).map(k => [k, d.ducking[k]]));
        d = {...d, key: '', show: d.show ?? d.key, bands: d.bands.map(s => s?.duck > 0 ? {...how, key: d.key, ...s} : s)};
      }
      const mixed = d.bands.length > 8 && NODES.some(i => (d.bands[i]?.place ?? 'both') !== 'both' && d.bands[i].type !== d.bands[i + HALF]?.type);
      if (d.bands.length > 8 && !mixed) return [d];
      const list = d.bands.map((s, i) => ({...clean(s, FLAT()[i]), at: i})), bands = FLAT(), extra = [], order = ['left', 'mid', 'both'];
      const works = b => b.on && (!hasGain(b) || Math.abs(b.gain) > .01 || b.duck > 0);
      const first = (a, b) => works(b) - works(a) || order.indexOf(FIRST[a.place]) - order.indexOf(FIRST[b.place]);
      const strip = ({at, ...b}) => b;
      for (const type in FIXED) {
        const [best, ...rest] = list.filter(b => b.type === type).sort((a, b) => first(a, b) || (b.at === FIXED[type]) - (a.at === FIXED[type]));
        if (best) bands[FIXED[type]] = strip(best);
        extra.push(...rest.filter(works));
      }
      // numbered nodes: what works on the left pairs up with what works on the right, and mid with side
      const nodes = [], far = (a, b) => Math.abs(Math.log(a.freq / b.freq));
      for (const b of list.filter(round).sort(first)) {
        const half = b.place === FIRST[b.place] ? 0 : 1, mode = FIRST[b.place], busy = works(b);
        const mate = mode !== 'both' && nodes.filter(n => n.mode === mode && n.busy === busy && !n.parts[half] && n.parts[1 - half].type === b.type).sort((x, y) => far(x.parts[1 - half], b) - far(y.parts[1 - half], b))[0];
        if (mate) mate.parts[half] = b; else { const parts = []; parts[half] = b; nodes.push({mode, busy, parts, at: b.at}); }
      }
      const open = new Set(NODES), use = (n, i) => {
        open.delete(i);
        const [a, b] = n.parts, flat = {...FLAT()[i], freq: (a ?? b).freq, ...(a ?? b).type === 'notch' && {type: 'notch', on: false}}; // does nothing
        bands[i] = {...a ? strip(a) : flat, place: n.mode};
        if (n.mode !== 'both') bands[i + HALF] = {...b ? strip(b) : flat, place: TWIN[n.mode]};
      };
      if (extra.length || nodes.filter(n => n.busy).length > NODES.length) { // left and right come before mid and side, so if there are two EQs, those move to the second
        const later = list.filter(b => works(b) && FIRST[b.place] === 'mid'), sooner = list.filter(b => !later.includes(b));
        if (later.length && sooner.some(b => works(b) && FIRST[b.place] === 'left')) return [...EQ.update({...d, bands: sooner.map(strip)}), ...EQ.update({...d, id: d.id && d.id + '-ms', preset: '', gain: 0, bands: later.map(strip)})];
      }
      const busy = nodes.filter(n => n.busy), kept = busy.slice(0, NODES.length), later = [];
      for (const n of kept) if (open.has(n.at)) use(n, n.at); else later.push(n);
      for (const n of later) use(n, [...open].sort((x, y) => far(FLAT()[x], n.parts[0] ?? n.parts[1]) - far(FLAT()[y], n.parts[0] ?? n.parts[1]))[0]);
      for (const n of nodes) if (!n.busy && open.has(n.at)) use(n, n.at);
      for (const n of busy.slice(NODES.length)) extra.push(...n.parts.filter(Boolean));
      return [{...d, bands}, ...extra.length ? EQ.update({...d, id: d.id && d.id + '-2', preset: '', gain: 0, bands: extra.map(strip)}) : []];
    }
    setGain(v) { const was = this.gain; this.gain = clamp(v, -24, 24); this.preset = ''; this.apply(); if (was !== this.gain) DAW.turned(this, [['gain', was]]); }
    usePreset([name, changes]) {
      this.bands = FLAT();
      for (const i in changes) Object.assign(this.bands[i], changes[i]);
      this.gain = 0;
      this.apply();
      this.preset = name;
    }
    /* Hear only what is around band i; -1 returns to normal. */
    listen(i) {
      this.listening = i;
      const t = this.ctx.currentTime, on = i >= 0;
      if (on) { // one part is played in the middle
        const {place} = this.bands[i], [l, r] = TAPS[place], cells = place === 'both' ? [1, 0, 0, 1] : [l, r, l, r];
        this.probeCells.forEach((g, k) => { g.gain.value = cells[k]; });
      }
      if (on) { this.probe.frequency.setTargetAtTime(this.bands[i].freq, t, .01); this.probe.Q.setTargetAtTime(isCut(this.bands[i]) ? 1 : Math.max(this.bands[i].q, .7), t, .01); }
      clearTimeout(this.quiet);
      if (on) { this.probeWire.set(this.probeGain, this.latency); this.probing = true; }
      else if (this.probing) this.quiet = setTimeout(() => { this.probeWire.set(null); this.probing = false; }, 300);
      this.probeGain.gain.setTargetAtTime(on ? 1 : 0, t, .01);
      this.settle();
      this.blend();
    }
    get levels() { return this.listening >= 0 ? [0, 0] : super.levels; }
    bandDb(i, f, add = 0) {
      const b = {...this.bands[i]};
      b.gain += add;
      let db = 0;
      for (const s of stages(b)) db += stageDb(s.type, s.freq, s.gain, s.q, this.ctx.sampleRate, f);
      return db;
    }
    /* The whole curve. `add` holds decibels to add to each band, for drawing ducking as it happens.
       `part` is 'both' for only the bands that work on both sides, or 'left', 'right', 'mid' or 'side' for what that
       part goes through. Without it, the curve is about how the sound changes as a whole. */
    totalDb(f, add, part) {
      let db = this.gain;
      this.bands.forEach((b, i) => { const share = !part ? SHARE[b.place] : b.place === 'both' || b.place === part ? 1 : 0; if (b.on && share) db += share * this.bandDb(i, f, add?.[i]); });
      return db;
    }
    toJSON() { return {...super.toJSON(), show: this.show, ...this.linear && {linear: this.linear}, gain: this.gain, preset: this.preset, bands: this.bands.map(b => ({...b}))}; }
    fromJSON(d) {
      d = EQ.update(d)[0];
      super.fromJSON(d);
      this.show = String(d.show ?? '');
      this.linear = EQ.PHASES.some(p => p[0] === d.linear) ? d.linear : '';
      const saved = d.bands;
      this.bands = FLAT().map((b, i) => { const out = clean(saved?.[i], b); if (EQ.numbered(i) ? !round(out) : out.type !== b.type) out.type = b.type; return out; });
      for (const i of NODES) { // the two halves of a node go together
        const mode = this.bands[i].place = FIRST[this.bands[i].place];
        if (mode === 'both') { this.bands[i + HALF] = FLAT()[i + HALF]; continue; }
        const [a, b] = [this.bands[i], this.bands[i + HALF]], [from, to] = a.key || !b.key ? [a, b] : [b, a];
        b.place = TWIN[mode];
        for (const k of ['key', ...Object.keys(EQ.DUCK)]) to[k] = from[k];
      }
      this.gain = +d.gain || 0;
      this.preset = String(d.preset ?? '');
      this.apply();
    }
  }
  /* A band as saved, with anything missing or impossible as in `b`. */
  const clean = (s, b) => {
    const out = {...b};
    for (const k in b) if (typeof s?.[k] === typeof b[k]) out[k] = s[k];
    if (!TYPES.some(t => t[0] === out.type)) out.type = b.type;
    if (![12, 24, 48].includes(out.slope)) out.slope = 12;
    if (!(out.place in SHARE)) out.place = 'both';
    for (const [k, r] of Object.entries({...EQ.RANGE, ...EQ.DUCK})) out[k] = clamp(out[k], ...r);
    return out;
  };
  EQ.isCut = isCut; EQ.hasGain = hasGain;
  DAW.registerEffect(EQ);
}
