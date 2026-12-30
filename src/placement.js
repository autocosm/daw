'use strict';
/* Placement: where every channel's sound sits, by frequency, pan and loudness. The Field draws it.

   Each channel and bus gets an Ear. It listens after the effects and before pan and volume. Pan and volume are
   plain gains, so they are worked out here, which also makes turning a knob show at once. So are the EQ, pan
   and volume of the buses a channel goes through.
   For every row (a twelfth of an octave) an ear keeps three numbers: the energy on the left, on the right,
   and how far the two sides move together. From those come the position and the width at that frequency.

   `live` follows the sound as it plays. `held` is its average with the EQ taken out, so that a sound
   can still be seen and moved when it is silent. */
{
  const {clamp} = DAW, SIZE = 4096, ROWS = 120, LOW = 20, OCTAVES = Math.log2(1000);
  const freqOf = row => LOW * 2 ** ((row + .5) / ROWS * OCTAVES), rowOf = f => Math.log2(f / LOW) / OCTAVES * ROWS - .5;
  const db = x => 10 * Math.log10(x + 1e-20);
  const QUIET = 1e-10, TAIL = 1e-5; // mean square of what counts as silence, and of an ending that is as good as over

  /* ---------- two spectra from one transform: mid is its real input, side its imaginary one. The two are read a moment apart,
     so the audio can move on in between. That would make left and right look different where they are the same; a side
     signal that is silent stays silent whenever it is read. */
  const window_ = Float32Array.from({length: SIZE}, (_, i) => .5 - .5 * Math.cos(2 * Math.PI * i / SIZE));
  const SCALE = 2 / (SIZE * window_.reduce((s, w) => s + w * w, 0)); // so that the bins add up to the mean square
  const COS = Float32Array.from({length: SIZE / 2}, (_, i) => Math.cos(2 * Math.PI * i / SIZE));
  const SIN = Float32Array.from({length: SIZE / 2}, (_, i) => -Math.sin(2 * Math.PI * i / SIZE));
  const BITS = Math.log2(SIZE), FLIP = Uint16Array.from({length: SIZE}, (_, i) => { let r = 0; for (let b = 0; b < BITS; b++) r = r << 1 | i >> b & 1; return r; });
  const re = new Float32Array(SIZE), im = new Float32Array(SIZE), HALF = SIZE / 2;
  const bins = [new Float32Array(HALF), new Float32Array(HALF), new Float32Array(HALF)]; // left, right and how they move together
  function transform(mid, side) {
    for (let i = 0; i < SIZE; i++) { const j = FLIP[i], w = window_[i]; re[j] = mid[i] * w; im[j] = side[i] * w; }
    for (let n = 2; n <= SIZE; n *= 2) {
      const half = n / 2, step = SIZE / n;
      for (let s = 0; s < SIZE; s += n) for (let k = 0, t = 0; k < half; k++, t += step) {
        const a = s + k, b = a + half, x = re[b] * COS[t] - im[b] * SIN[t], y = re[b] * SIN[t] + im[b] * COS[t];
        re[b] = re[a] - x; im[b] = im[a] - y; re[a] += x; im[a] += y;
      }
    }
    for (let k = 1; k < HALF; k++) {
      const a = re[k], b = im[k], c = re[SIZE - k], d = im[SIZE - k];
      const M = ((a + c) ** 2 + (b - d) ** 2) / 4 * SCALE, S = ((b + d) ** 2 + (a - c) ** 2) / 4 * SCALE, X = ((a + c) * (b + d) - (b - d) * (a - c)) / 4 * SCALE;
      bins[0][k] = Math.max(0, M + S + 2 * X); bins[1][k] = Math.max(0, M + S - 2 * X); bins[2][k] = M - S;
    }
  }
  /* Which bins make up a row: [first, last, share of the first, share of the last], or a point between two when rows are finer. */
  const layouts = new Map();
  const layout = rate => {
    if (!layouts.has(rate)) layouts.set(rate, Array.from({length: ROWS}, (_, i) => {
      const hz = rate / SIZE, a = LOW * 2 ** (i / ROWS * OCTAVES) / hz + .5, b = LOW * 2 ** ((i + 1) / ROWS * OCTAVES) / hz + .5; // bin k covers k to k + 1 here
      if (b - a >= 1) return {a, b, from: Math.floor(a), to: Math.min(HALF - 1, Math.floor(b))};
      const mid = Math.max(1, (a + b) / 2 - .5);
      return {point: Math.floor(mid), share: mid % 1, wide: b - a};
    }));
    return layouts.get(rate);
  };
  const row = (x, r) => {
    if (r.wide) return (x[r.point] * (1 - r.share) + x[r.point + 1] * r.share) * r.wide;
    let sum = -x[r.from] * (r.a - r.from) - x[r.to] * Math.max(0, r.to + 1 - r.b);
    for (let k = r.from; k <= r.to; k++) sum += x[k];
    return sum;
  };

  const again = new Float32Array(SIZE);
  const trio = () => [0, 1, 2].map(() => new Float32Array(ROWS));

  class Ear {
    constructor(channel) {
      const {ctx} = channel.engine;
      this.channel = channel; this.ctx = ctx;
      this.split = ctx.createChannelSplitter(2);
      this.sides = [0, 1].map(i => { const a = ctx.createAnalyser(); a.fftSize = SIZE; for (const k of [0, 1]) { const g = ctx.createGain(); g.gain.value = i && k ? -.5 : .5; this.split.connect(g, k); g.connect(a); } return a; });
      // some sounds sit a little off zero, which cannot be heard but would show up as deep bass
      this.input = ctx.createBiquadFilter(); this.input.type = 'highpass'; this.input.frequency.value = LOW; this.input.Q.value = 0;
      this.input.connect(this.split);
      this.on = false; // whether it listens now
      this.input.channelCount = 2; this.input.channelCountMode = 'explicit';
      this.wave = [new Float32Array(SIZE), new Float32Array(SIZE)];
      this.live = trio(); this.held = trio(); this.now = trio();
      this.plain = trio(); // what it heard last, without the EQ and what others take off, for whoever keeps a longer memory (see clash.js)
      this.duck = new Float32Array(ROWS); // decibels taken off by other channels at this moment
      this.eq = new Float32Array(ROWS); this.eqKey = null;
      this.heard = 0; // how many times something was heard
      this.power = 0; this.at = 0;
    }
    /* Listening keeps everything on the channel at work, so it only does so while it is read. */
    turn(on) {
      if (on === this.on) return;
      this.on = on;
      if (on) { this.channel.tap.connect(this.input); this.since = performance.now(); }
      else this.channel.tap.disconnect(this.input);
    }
    /* Whether it has heard enough since then to be read. */
    get full() { return this.on && performance.now() - this.since > 1100 * SIZE / this.ctx.sampleRate; }
    dispose() { this.turn(false); }
    /* The channel's EQ curve now, in decibels a row, without ducking. */
    curve() {
      const eqs = this.channel.effects.filter(e => e.constructor.type === 'eq' && e.on), key = JSON.stringify(eqs.map(e => [e.gain, e.bands]));
      if (key !== this.eqKey) {
        this.eqKey = key;
        const sum = part => Float32Array.from({length: ROWS}, (_, i) => eqs.reduce((sum, e) => sum + e.totalDb(freqOf(i), null, part), 0));
        this.eq = eqs.length ? sum('both') : new Float32Array(ROWS);
        const split = eqs.some(e => e.splits('left', 'right', 'mid', 'side'));
        this.parts = split ? ['left', 'right', 'mid', 'side'].map(p => sum(p).map((x, i) => 10 ** ((x - this.eq[i]) / 20))) : null; // as gains
      }
      return this.eq;
    }
    /* Sends a trio through the EQ bands that work on one side, the mid or the side, or takes them back out. */
    through(trio, back = false) {
      this.curve();
      if (!this.parts) return trio;
      const [LL, RR, LR] = trio, [l, r, m, s] = this.parts, out = [new Float32Array(ROWS), new Float32Array(ROWS), new Float32Array(ROWS)];
      const gain = x => back ? 1 / Math.max(x, .05) : x;
      for (let i = 0; i < ROWS; i++) {
        let a = LL[i], b = RR[i], x = LR[i];
        const sides = () => { const p = gain(l[i]), q = gain(r[i]); a *= p * p; b *= q * q; x *= p * q; };
        const middle = () => { const p = gain(m[i]), q = gain(s[i]), M = (a + b) / 2 + x, S = (a + b) / 2 - x, X = (a - b) / 2, MM = M * p * p, SS = S * q * q, MS = X * p * q; a = (MM + SS) / 2 + MS; b = (MM + SS) / 2 - MS; x = (MM - SS) / 2; };
        if (back) { middle(); sides(); } else { sides(); middle(); }
        out[0][i] = Math.max(0, a); out[1][i] = Math.max(0, b); out[2][i] = x;
      }
      return out;
    }
    /* What sidechains take off: EQ bands that duck, and compressors that listen to another channel. */
    ducking(dt) {
      let flat = 0;
      const bands = [];
      for (const e of this.channel.effects) {
        if (!e.on) continue;
        if (e.constructor.type === 'eq') e.bands.forEach((b, i) => { if (e.ducks(b)) { const by = e.duckDb(i); if (by < -.05) bands.push([e, i, by]); } });
        if (e.constructor.type === 'compressor' && e.keyNode) { const {mix} = e.params; flat += 20 * Math.log10(1 - mix + mix * 10 ** (e.reduction / 20)); }
      }
      const k = 1 - Math.exp(-dt / .035);
      for (let i = 0; i < ROWS; i++) {
        let by = flat;
        for (const [e, b, d] of bands) by += (e.bandDb(b, freqOf(i), d) - e.bandDb(b, freqOf(i))) * (e.bands[b].place === 'both' ? 1 : .5); // about half of it is heard when only one part ducks
        this.duck[i] += (by - this.duck[i]) * k;
      }
    }
    /* Reads mid and side, as near to one moment as it can: if mid has changed by the time side is read, it tries again. */
    read() {
      const [m, s] = this.sides, [M, S] = this.wave;
      for (let n = 0; n < 5; n++) {
        m.getFloatTimeDomainData(M); s.getFloatTimeDomainData(S); m.getFloatTimeDomainData(again);
        let same = true;
        for (let i = SIZE - 1; same && i > 0; i -= 97) same = M[i] === again[i];
        if (same) return;
      }
    }
    listen(clock) {
      const dt = clamp(clock - this.at, .001, .5), {live, held, now} = this;
      this.at = clock;
      if (this.on) this.read(); else for (const w of this.wave) w.fill(0); // the channel is asleep
      let power = 0;
      for (const w of this.wave) for (let i = 0; i < SIZE; i++) power += w[i] * w[i];
      this.power = power *= 2 / SIZE;
      this.ducking(dt);
      const sound = power > QUIET;
      if (sound) {
        transform(...this.wave);
        const rows = layout(this.ctx.sampleRate);
        for (let c = 0; c < 3; c++) for (let i = 0; i < ROWS; i++) now[c][i] = row(bins[c], rows[i]);
      }
      const up = 1 - Math.exp(-dt / .018), down = 1 - Math.exp(-dt / .075);
      for (let i = 0; i < ROWS; i++) {
        const k = sound && now[0][i] + now[1][i] > live[0][i] + live[1][i] ? up : down;
        for (let c = 0; c < 3; c++) live[c][i] += ((sound ? now[c][i] : 0) - live[c][i]) * k;
      }
      if (!sound) { for (const x of this.plain) x.fill(0); return; }
      const eq = this.curve(), plain = this.through(now, true), k = Math.max(1 - Math.exp(-dt / 2.5), 1 / ++this.heard);
      for (let i = 0; i < ROWS; i++) {
        const g = Math.max(10 ** ((eq[i] + this.duck[i]) / 10), 1e-3); // deep cuts leave too little to work back from
        for (let c = 0; c < 3; c++) held[c][i] += ((this.plain[c][i] = plain[c][i] / g) - held[c][i]) * k;
      }
    }
  }

  /* ---------- from energies to a shape */
  const TILT = 1, SPREAD = 1.7; // decibels: lift an octave, so treble is not lost, and fall a row either side of a peak, as in hearing
  const level = new Float32Array(ROWS), from = new Uint8Array(ROWS), soft = new Float32Array(ROWS);
  const smooth = (x, times) => { for (let n = 0; n < times; n++) { soft.set(x); for (let i = 0; i < ROWS; i++) x[i] = (soft[Math.max(0, i - 1)] + 2 * soft[i] + soft[Math.min(ROWS - 1, i + 1)]) / 4; } };
  /* Fills `level` with decibels a row, peaks joined into one body. `from` says which peak a row belongs to. */
  function body(energy) {
    for (let i = 0; i < ROWS; i++) { level[i] = db(energy(i)) + TILT * (i / ROWS * OCTAVES - 5.6); from[i] = i; }
    for (let i = 1; i < ROWS; i++) if (level[i - 1] - SPREAD > level[i]) { level[i] = level[i - 1] - SPREAD; from[i] = from[i - 1]; }
    for (let i = ROWS - 2; i >= 0; i--) if (level[i + 1] - SPREAD > level[i]) { level[i] = level[i + 1] - SPREAD; from[i] = from[i + 1]; }
    smooth(level, 3);
    return level;
  }

  /* Sends a trio through the pan and volume of a channel or bus. */
  function strip([L, R, both], c) {
    const m = c.matrix, v = c.strip.volume <= -60 ? 0 : 10 ** (c.strip.volume / 10);
    for (let i = 0; i < ROWS; i++) {
      const l = L[i], r = R[i], x = both[i];
      L[i] = Math.max(0, m.ll ** 2 * l + 2 * m.ll * m.rl * x + m.rl ** 2 * r) * v;
      R[i] = Math.max(0, m.lr ** 2 * l + 2 * m.lr * m.rr * x + m.rr ** 2 * r) * v;
      both[i] = (m.ll * m.lr * l + (m.ll * m.rr + m.rl * m.lr) * x + m.rl * m.rr * r) * v;
    }
  }

  /* The loudness that fills the picture. It rises to the loudest peak at once and sinks slowly, so that a quiet mix is as easy
     to read as a loud one. When stopped it settles on the averages, which are what is shown then. */
  class Scale {
    top = -30; at = 0; set = false;
    follow(placement, channels, clock) {
      const dt = clamp(clock - this.at, 0, .5), {rest} = placement;
      let live = -200, held = -200;
      for (const c of channels) if (placement.ear(c)?.heard) { held = Math.max(held, placement.shape(c, 1).peak); if (rest < 1) live = Math.max(live, placement.shape(c, 0).peak); }
      this.at = clock;
      if (held < -120) return;
      const to = rest > .5 ? held : Math.max(held, live), by = to - this.top;
      this.top = !this.set ? to : by > 0 ? this.top + by * (1 - Math.exp(-dt / .06)) : this.top + Math.max(by, -dt * (rest > .5 ? 20 : 1.5));
      this.set = true;
    }
  }
  class Placement {
    constructor(engine) { this.engine = engine; this.ears = new Map(); this.turn = 0; this.rest = 1; this.scale = new Scale(); this.frozen = false; }
    ear(channel) { return this.ears.get(channel); }
    /* Call once a frame. `full` when something is on screen; otherwise one channel a frame is enough to know the averages. */
    listen(full, playing) {
      const {channels, strips, ctx} = this.engine, clock = performance.now() / 1000, began = performance.now();
      for (const [c, ear] of this.ears) if (!strips.includes(c)) { ear.dispose(); this.ears.delete(c); }
      for (const c of strips) if (!this.ears.has(c)) this.ears.set(c, new Ear(c));
      if (!channels.length || ctx.state !== 'running') { this.rest = 1; for (const ear of this.ears.values()) ear.turn(false); return; }
      if (full) {
        for (const ear of this.ears.values()) ear.turn(!ear.channel.asleep);
        for (let n = strips.length; n > 0; n--) { // with very many channels, some wait for the next frame
          const ear = this.ears.get(strips[this.turn = (this.turn + 1) % strips.length]);
          if (ear.full || !ear.on) ear.listen(clock);
          if (performance.now() - began > 7) break;
        }
      } else this.sample(strips, clock);
      if (playing || channels.some(c => this.ears.get(c).power > TAIL)) this.sounded = clock;
      const still = clock - (this.sounded ?? -9) > .35;
      this.rest = clamp(this.rest + (still ? .08 : -.2), 0, 1);
      if (this.frozen) return;
      if (clock - (this.scaled ?? 0) > .05) { this.scaled = clock; this.scale.follow(this, channels.filter(c => c.audible), clock); }
    }
    /* Off screen, it goes from one channel to the next and listens to each for a moment. */
    sample(strips, clock) {
      const ear = this.ears.get(strips[this.turn % strips.length]);
      if (this.sampled !== ear) { this.sampled = ear; this.left = 6; for (const x of this.ears.values()) x.turn(x === ear && !x.channel.asleep); }
      if (ear.on && !ear.channel.asleep) { if (!ear.full) return; ear.listen(clock); if (--this.left > 0) return; }
      this.turn = (this.turn + 1) % strips.length;
    }
    /* What the EQs of the buses a channel goes through add to its curve, in decibels a row. */
    later(c) {
      const sum = new Float32Array(ROWS);
      for (const b of c.buses) this.ears.get(b)?.curve().forEach((v, i) => { sum[i] += v; });
      return sum;
    }
    /* A channel as it is in the mix: {level, pan, wide, duck, peak}, each a number a row. `level` is in decibels, `pan` runs
       from -1 to 1, `wide` is how far the sound reaches to each side of that. `rest` 0 is the live sound and 1 the average, or
       another one that is given as `kept`. */
    shape(c, rest = this.rest, kept) {
      if (c.idle) rest = 1; // not played now, so what is known of it is its average
      const ear = this.ears.get(c), {live} = ear, eq = ear.curve(), held = ear.through(kept ?? ear.held), duck = Float32Array.from(ear.duck);
      const out = {level: new Float32Array(ROWS), pan: new Float32Array(ROWS), wide: new Float32Array(ROWS), duck, peak: -200, audible: c.audible};
      let sound = trio();
      for (let i = 0; i < ROWS; i++) { const g = rest * 10 ** (eq[i] / 10); for (let c = 0; c < 3; c++) sound[c][i] = live[c][i] * (1 - rest) + held[c][i] * g; }
      strip(sound, c);
      for (const b of c.buses) { // then through each bus
        const on = this.ears.get(b);
        if (!on) continue;
        const curve = on.curve();
        sound = on.through(sound);
        for (let i = 0; i < ROWS; i++) { const g = 10 ** ((curve[i] + on.duck[i] * (1 - rest)) / 10); for (const x of sound) x[i] *= g; duck[i] += on.duck[i]; }
        strip(sound, b);
      }
      const [L, R, both] = sound;
      out.level.set(body(i => L[i] + R[i]));
      for (let i = 0; i < ROWS; i++) {
        const j = from[i], l = L[j], r = R[j], x = both[j], sum = l + r;
        out.peak = Math.max(out.peak, out.level[i]);
        if (sum < 1e-18) continue;
        out.pan[i] = Math.atan2(Math.sqrt(r), Math.sqrt(l)) / (Math.PI / 4) - 1;
        // what lies along the direction the sound comes from, and what lies across it, which is what makes it wide
        const cross = 2 * Math.sqrt(l * r) * x / sum, along = (l * l + r * r) / sum + cross, across = Math.max(0, 2 * l * r / sum - cross);
        out.wide[i] = across < along * 1e-3 ? 0 : Math.min(1, Math.atan2(Math.sqrt(across), Math.sqrt(Math.max(0, along))) / (Math.PI / 4));
      }
      smooth(out.pan, 3); smooth(out.wide, 3);
      return out;
    }
    /* The visual middle of the average sound, as a row, if its EQ had this curve (decibels a row). Null if never heard. */
    middle(c, curve) {
      const ear = this.ears.get(c);
      if (!ear?.heard) return null;
      const [l, r] = ear.through(ear.held), more = this.later(c), lv = body(i => (l[i] + r[i]) * 10 ** ((curve(i) + more[i]) / 10));
      let top = -200, sum = 0, at = 0;
      for (const x of lv) top = Math.max(top, x);
      for (let i = 0; i < ROWS; i++) { const w = Math.max(0, lv[i] - top + Placement.RANGE) ** 2; sum += w; at += w * i; }
      return sum ? at / sum : null;
    }
    /* Whether both sides of the average sound are the same, so that placing them apart cannot be heard. */
    same(c) {
      const {held: [l, r, x]} = this.ears.get(c), sum = a => a.reduce((s, v) => s + v, 0), L = sum(l), R = sum(r);
      return Math.max(0, L + R - 2 * sum(x)) < (L + R) * 1e-3;
    }
    /* Rows that `share` (0 to 1) of the average sound lies below. */
    below(c, share) {
      const ear = this.ears.get(c), [l, r] = ear.through(ear.held), eq = ear.curve(), more = this.later(c), lv = body(i => (l[i] + r[i]) * 10 ** ((eq[i] + more[i]) / 10));
      let top = -200;
      for (const x of lv) top = Math.max(top, x);
      const w = Array.from(lv, x => Math.max(0, x - top + Placement.RANGE) ** 2), all = w.reduce((a, b) => a + b, 0);
      let sum = 0;
      return w.findIndex(x => (sum += x) >= all * share);
    }
    dispose() { for (const e of this.ears.values()) e.dispose(); this.ears.clear(); }
  }
  Object.assign(Placement, {ROWS, RANGE: 42, freqOf, rowOf, Scale});
  DAW.Placement = Placement;
}
