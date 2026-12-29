'use strict';
/* Stunts: eight tricks held on eight keys while the song runs on. Each is a stretch of time in which something else is heard than what
   comes in: a piece again and again, the last beat backward, silence. The song itself never stops underneath, so letting go always lands in it.

   The sound of it is made in a Box, which keeps the last seconds of what comes in and plays from them. The same code runs beside the page's for live sound
   and in an export (an AudioWorklet, for which the browser loads this very file). A box is told in frames of the audio clock when each stunt begins and ends,
   so a stunt sounds the same when it is played, when its block plays, and in a file.

   What a stunt plays at a moment is worked out from the time since it began and from nothing else, by `where`. The picture in Play uses the same function.

   project.stunts holds the eight `pads` ({kind, set}) and the `list` of blocks: {id, start, length, kind, set, to, ride}. `to` lists the tracks it takes, and is
   empty for the whole mix. `ride` is how the mouse moved the amount and the filter: [[seconds into it, amount, filter], ...]. */
{
  const setUp = () => {
    const SIZE = 1 << 19, HISTORY = 5, JOIN = .003; // frames kept, seconds that surely are, seconds of every crossfade
    const PATTERNS = {even: [1], gallop: [1, 0, 1, 1], off: [0, 1], three: [1, 0, 0, 1, 0, 0, 1, 0]};
    /* The longest stretch of beats, 32 or a half of that or a quarter..., in which the sound falls no further behind than there is history. */
    const reach = (beat, lag) => { let m = 32; while (m > .5 && m * beat * lag > HISTORY) m /= 2; return m; };
    /* The piece a stunt is in after `u` beats: {i, at, len}. `i` counts them, `at` is where it began. */
    const piece = (kind, p, beat, u) => {
      u = Math.max(0, u);
      const even = len => { const i = Math.floor(u / len + 1e-9); return {i, at: i * len, len}; };
      if (kind === 'stutter') {
        const L = p.length, x = u / L, least = .0625, step = (from, share, i) => { const len = Math.max(least, share * L) / L, k = Math.floor((x - from) / len + 1e-9); return {i: i + k, at: (from + k * len) * L, len: len * L}; };
        if (p.then === 'halving') return x < 2 ? step(0, 1, 0) : x < 3 ? step(2, .5, 2) : x < 4 ? step(3, .25, 4) : step(4, .125, 8);
        if (p.then === 'growing') return x < 1 ? step(0, .25, 0) : x < 2 ? step(1, .5, 4) : step(2, 1, 6);
        return even(L);
      }
      if (kind === 'halve') return even(p.length || reach(beat, 1 - Math.min(.99, p.speed)));
      if (kind === 'backward') return even(p.then === 'on' ? reach(beat, 2) : p.length);
      if (kind === 'brake') return p.then === 'again' ? even(p.length) : {i: 0, at: 0, len: Infinity};
      if (kind === 'echo') return even(p.length);
      return {i: 0, at: 0, len: Infinity};
    };
    /* What is heard `u` beats after the start: {from, gain}, with `from` in beats from the start as well, below 0 for what came before it.
       `beat` is a quarter note in seconds and `phase` how far into its bar the stunt began. */
    const where = (kind, p, beat, u, phase = 0, q = piece(kind, p, beat, u)) => {
      const v = u - q.at;
      switch (kind) {
        case 'stutter': return {from: v * 2 ** (p.pitch * q.i / 12) % p.length, gain: (1 - p.fade) ** q.i};
        case 'halve': return {from: q.at + v * p.speed, gain: 1};
        case 'backward': return {from: (p.then === 'same' ? 0 : q.at) - v, gain: 1};
        case 'brake': { const x = Math.min(1, v / p.length), c = p.bend + 1; return {from: q.at + p.length * (1 - (1 - x) ** c) / c, gain: Math.min(1, (1 - x) * 8)}; }
        case 'gate': { const x = (u + phase) / p.length, k = Math.floor(x + 1e-9), on = PATTERNS[p.pattern] ?? PATTERNS.even; return {from: u, gain: on[k % on.length] && x - k < p.open ? 1 : 0}; }
        case 'echo': return {from: v - p.length, gain: .9 * (1 - p.fade) ** q.i};
        case 'drop': return {from: u, gain: p.length ? Math.max(0, 1 - u / p.length) : 0};
        default: return {from: u, gain: 1};
      }
    };
    /* How far the filter has opened, from -1 (only lows) to 1 (only highs). Thin goes there over its time, the others are there at once. */
    const filtered = (kind, p, u, turned = p.filter) => kind === 'thin' ? turned * (p.length ? Math.min(1, u / p.length) : 1) : turned;

    /* A short reverb that hears everything and is itself only heard when something is cut off, so that a room does not vanish at once. */
    class Ring {
      constructor(rate) {
        this.rate = rate;
        this.lines = [.0317, .0371, .0413, .0439, .0531, .0599, .0673, .0737].map(s => new Float32Array(Math.round(s * rate)));
        this.pass = [.0047, .0061, .0113, .0129].map(s => new Float32Array(Math.round(s * rate)));
        this.at = new Int32Array(8); this.ap = new Int32Array(4); this.low = new Float32Array(8); this.back = new Float32Array(8); this.s = new Float32Array(8);
        this.step = 1 / (.004 * rate); this.gate = 0; this.left = 0; this.l = this.r = 0;
        this.last(.9);
      }
      last(seconds) { for (let i = 0; i < 8; i++) this.back[i] = 10 ** (-3 * this.lines[i].length / this.rate / seconds); }
      open(seconds) { if (seconds < .02) return; this.last(seconds); this.left = Math.round(seconds * 1.15 * this.rate); }
      shut() { this.left = Math.min(this.left, 1); }
      /* One sample in. Leaves the sound in l and r. */
      run(l, r) {
        const {lines, pass, at, ap, low, back, s} = this;
        if (this.left > 0) { if (!--this.left) this.last(.9); if (this.gate < 1) this.gate = Math.min(1, this.gate + this.step); } else if (this.gate > 0) this.gate = Math.max(0, this.gate - this.step);
        const open = 1 - this.gate;
        l *= open; r *= open;
        for (let k = 0; k < 4; k++) { const d = pass[k], i = ap[k], x = k & 1 ? r : l, y = d[i] - .6 * x; d[i] = x + .6 * y; ap[k] = i + 1 === d.length ? 0 : i + 1; if (k & 1) r = y; else l = y; }
        let sum = 0;
        for (let k = 0; k < 8; k++) { low[k] += .55 * (lines[k][at[k]] - low[k]) + 1e-20; sum += s[k] = low[k] * back[k]; }
        sum *= .25;
        for (let k = 0; k < 8; k++) { lines[k][at[k]] = s[k] - sum + (k & 1 ? r : l) * .35; at[k] = at[k] + 1 === lines[k].length ? 0 : at[k] + 1; }
        this.l = this.gate * (s[0] - s[2] + s[4] - s[6]); this.r = this.gate * (s[1] - s[3] + s[5] - s[7]);
      }
    }

    /* Two filters in a row, one that takes lows out and one that takes highs out. Both let everything through at 0. */
    class Filter {
      constructor(rate) { this.rate = rate; this.z = new Float64Array(16); this.hp = 18; this.lp = 20000; this.key = null; }
      aim(f, extra, soft) {
        const hp = f > 0 ? 18 * 330 ** f : 18, lp = Math.min(this.rate * .45, (f < 0 ? 20000 * .009 ** -f : 20000) * extra);
        this.hp = soft ? this.hp * (hp / this.hp) ** .2 : hp; this.lp = soft ? this.lp * (lp / this.lp) ** .2 : lp;
      }
      cook(edge) {
        const set = (f, q) => { const g = Math.tan(Math.PI * f / this.rate), k = 1 / q, a1 = 1 / (1 + g * (g + k)); return [k, a1, g * a1, g * g * a1]; };
        this.a = set(this.hp, edge); this.c = set(this.hp, .6); this.b = set(this.lp, .707);
      }
      /* `steep`: the lows go twice as fast. */
      run(x, side, steep) {
        const {z} = this, one = (x, c, o, high) => { const v3 = x - z[o + 1], v1 = c[1] * z[o] + c[2] * v3, v2 = z[o + 1] + c[2] * z[o] + c[3] * v3; z[o] = 2 * v1 - z[o]; z[o + 1] = 2 * v2 - z[o + 1]; return high ? x - c[0] * v1 - v2 : v2; };
        const o = side * 8;
        x = one(x, this.a, o, true);
        if (steep) x = one(x, this.c, o + 2, true);
        return one(x, this.b, o + 4, false);
      }
    }

    /* One stunt as it sounds. */
    class Voice {
      constructor(box, e) {
        Object.assign(this, {box, e, wet: 0, dry: 0, over: false, q: null, was: null, filter: new Filter(box.rate), kept: null, grain: null, seen: 0, gate: null, amount: null, l: 0, r: 0, seed: true});
        this.fall = box.step;
      }
      /* What it plays again and again is put aside, or a long stunt would lose it. */
      keep(now) {
        const {e: {kind, start, beat, p}, box} = this;
        if (!(kind === 'stutter' || kind === 'echo' || kind === 'backward' && p.then === 'same')) return;
        const join = Math.ceil(JOIN * box.rate) + 4, L = Math.round(p.length * beat), from = kind === 'stutter' ? start - 4 : start - L - join, size = L + 2 * join + 8;
        if (!this.kept || this.kept.from !== from || this.kept.size !== size) this.kept = {from, size, next: from, l: new Float32Array(size), r: new Float32Array(size)};
        const k = this.kept, to = Math.min(now, from + size);
        for (; k.next < to; k.next++) { k.l[k.next - from] = box.at(0, k.next); k.r[k.next - from] = box.at(1, k.next); }
      }
      sample(c, i) { const k = this.kept; return k && i >= k.from && i < k.next ? (c ? k.r : k.l)[i - k.from] : this.box.at(c, i); }
      /* The sound at a place between two samples. */
      read(c, pos) {
        const i = Math.floor(pos), f = pos - i, b = this.sample(c, i);
        if (f < 1e-6) return b;
        const a = this.sample(c, i - 1), d = this.sample(c, i + 1), g = this.sample(c, i + 2), m = (d - a) / 2, n = (g - b) / 2;
        return ((2 * (b - d) + m + n) * f + 3 * (d - b) - 2 * m - n) * f * f + m * f + b;
      }
      /* The frame that piece `q` plays at time `t`, with a side for each ear in an echo that goes from one to the other. */
      place(q, t) {
        const {e: {kind, start, beat, p}} = this, base = start + Math.round(q.at * beat), v = t - base, L = Math.round(p.length * beat);
        switch (kind) {
          case 'stutter': { const r = p.pitch ? 2 ** (p.pitch * q.i / 12) : 1; return start + v * r % L; }
          case 'halve': return base + v * p.speed;
          case 'backward': return (p.then === 'same' ? start : base) - v;
          case 'brake': { const x = Math.min(1, v / L), c = p.bend + 1; return base + L * (1 - (1 - x) ** c) / c; }
          case 'echo': return start - L + v % L;
          default: return t;
        }
      }
      loud(q, t) {
        const {kind, start, beat, p} = this.e, v = t - start - Math.round(q.at * beat);
        switch (kind) {
          case 'stutter': return p.fade ? (1 - p.fade) ** q.i : 1;
          case 'echo': return .9 * (1 - p.fade) ** q.i;
          case 'brake': return Math.min(1, Math.max(0, 1 - v / (p.length * beat)) * 8);
          case 'drop': return p.length ? Math.max(0, 1 - (t - start) / (p.length * beat)) : 0;
          default: return 1;
        }
      }
      /* Half speed at the same pitch: grains that overlap, each moved a little to where it fits the one before. */
      stretch(q, t, fresh) {
        const {box, e} = this, hop = Math.round(.032 * box.rate);
        let g = this.grain;
        if (!g || fresh || t >= g.at + hop) {
          const old = g ? g.from + t - g.at : t, base = e.start + Math.round(q.at * e.beat), want = Math.round(base + (t - base) * e.p.speed), first = fresh || t === base;
          let best = want;
          if (!first) {
            const span = Math.min(Math.round(.009 * box.rate), t - want), wide = Math.round(.014 * box.rate);
            let top = -Infinity;
            for (let d = -Math.round(.009 * box.rate); d <= span; d += 3) {
              let sum = 0, all = 1e-6;
              for (let k = 1; k < wide; k += 5) { const x = box.at(0, want + d - k) + box.at(1, want + d - k), y = box.at(0, old - k) + box.at(1, old - k); sum += x * y; all += x * x; }
              const fit = sum / Math.sqrt(all);
              if (fit > top) { top = fit; best = want + d; }
            }
          }
          g = this.grain = {at: t, from: best, old, fade: first ? Math.round(JOIN * box.rate) : hop};
        }
        const k = t - g.at, x = Math.min(1, k / g.fade), up = .5 - .5 * Math.cos(Math.PI * x);
        for (const c of [0, 1]) { const v = box.at(c, g.from + k) * up + (up < 1 ? box.at(c, g.old + k) * (1 - up) : 0); if (c) this.r = v; else this.l = v; }
      }
      /* Adds its sound from time `t` on for `n` frames into outL and outR, from `a` on. */
      run(t, n, xl, xr, outL, outR, a) {
        const {box, e, filter} = this, {kind, start, beat, p, ride} = e, {rate, step} = box, join = Math.round(JOIN * rate), soft = 1 / (.0025 * rate), sec = beat / rate;
        this.keep(t + n);
        const pat = PATTERNS[p.pattern] ?? PATTERNS.even, thin = kind === 'thin', plain = !ride && !p.filter && kind !== 'thin' && !(kind === 'echo' && p.dark);
        for (let i = 0; i < n; i++) {
          const now = t + i, u = (now - start) / beat;
          if (!(i & 31)) {
            let am = p.amount, fi = p.filter;
            if (ride?.length) { const s = (now - start) / rate; let k = ride.length - 1; while (k > 0 && ride[k][0] > s) k--; const [t0, a0, f0] = ride[k], next = ride[k + 1]; if (next && s > t0) { const x = (s - t0) / (next[0] - t0); am = a0 + (next[1] - a0) * x; fi = f0 + (next[2] - f0) * x; } else { am = a0; fi = f0; } }
            this.want = am; this.amount ??= am;
            if (!plain) { filter.aim(filtered(kind, p, u, fi), kind === 'echo' && p.dark ? .5 ** (p.dark * 3 * (this.q?.i ?? 0)) : 1, !this.seed); filter.cook(thin ? .707 + p.edge * 3 : .707); this.seed = false; }
          }
          this.amount += (this.want - this.amount) * .004;
          // which piece it is in
          let fresh = false;
          if (!this.q || (now - start) >= this.end) {
            const q = piece(kind, p, sec, u + 1e-6);
            if (this.q && q.i !== this.q.i) { this.was = this.q; this.since = now; fresh = true; }
            this.q = q; this.end = Math.round((q.at + q.len) * beat);
          }
          let l, r;
          if (kind === 'halve' && !p.tape) { this.stretch(this.q, now, fresh); l = this.l; r = this.r; }
          else if (kind === 'gate' || kind === 'drop' || thin) { l = xl[a + i]; r = xr[a + i]; }
          else { const at = this.place(this.q, now); l = this.read(0, at); r = this.read(1, at); }
          let g = 1, h = 1;
          if (kind === 'gate') { const x = (u + e.phase) / p.length, k = Math.floor(x + 1e-6), want = pat[k % pat.length] && x - k < p.open ? 1 : 0; this.gate = this.gate === null ? want : want > this.gate ? Math.min(want, this.gate + soft) : Math.max(want, this.gate - soft); g = this.gate; }
          else if (kind !== 'halve' && !thin && kind !== 'backward') g = this.loud(this.q, now);
          const pan = q => kind === 'echo' && p.sides === 'across' ? q.i & 1 ? [.25, 1] : [1, .25] : null, side = kind === 'echo' ? pan(this.q) : null;
          l *= side ? g * side[0] : g; r *= side ? g * side[1] : g;
          if (this.was && (kind !== 'halve' || p.tape)) { // out of the piece before
            const x = (now - this.since) / join;
            if (x >= 1) this.was = null;
            else { const at = this.place(this.was, now), old = pan(this.was) ?? [1, 1]; h = this.loud(this.was, now) * (1 - x); l = l * x + this.read(0, at) * h * old[0]; r = r * x + this.read(1, at) * h * old[1]; }
          }
          if (!plain) { l = filter.run(l, 0, thin); r = filter.run(r, 1, thin); }
          // how much of it there is
          if (this.over) { this.wet = Math.max(0, this.wet - this.fall); this.dry = Math.max(0, this.dry - step); } else { this.wet = Math.min(1, this.wet + step); this.dry = Math.min(1, this.dry + step); }
          const w = this.wet * this.amount, d = this.dry * (1 - this.amount);
          l *= w; r *= w;
          outL[a + i] += l + xl[a + i] * d; outR[a + i] += r + xr[a + i] * d;
          box.wl[a + i] += l; box.wr[a + i] += r;
        }
      }
      get done() { return this.over && this.wet <= 0 && this.dry <= 0; }
    }

    /* Where a stunt is cut off from the room it was in: as it begins, and as it ends. Echo has a tail of its own. */
    const CUTS = {stutter: [0, 1], halve: [0, 1], backward: [1, 1], brake: [0, 1], gate: [0, 0], echo: [0, 0], thin: [0, 0], drop: [1, 0]};
    class Box {
      constructor(rate) {
        this.rate = rate; this.step = 1 / (JOIN * rate);
        this.x = [new Float32Array(SIZE), new Float32Array(SIZE)];
        this.next = null; this.floor = -Infinity; // the frame to be written next, and the first that counts
        this.events = []; this.now = null; this.voices = []; this.through = 1;
        this.wl = new Float32Array(128); this.wr = new Float32Array(128);
        this.song = null; this.stunt = null;
      }
      at(c, i) { return i < this.floor || i >= this.next || i <= this.next - SIZE ? 0 : this.x[c][i & SIZE - 1]; }
      /* events: [{key, kind, start, end, beat, phase, p, ride, tail, live}], times in frames. `beat` is in frames too. */
      set({events, floor, quiet}) {
        this.events = events;
        if (floor !== undefined) this.floor = floor;
        if (events.length && !this.song) { this.song = new Ring(this.rate); this.stunt = new Ring(this.rate); }
        for (const v of this.voices) { const e = events.find(x => x.key === v.e.key); if (e) v.e = e; }
        if (quiet) { this.song?.shut(); this.stunt?.shut(); for (const v of this.voices) if (v.over) v.fall = this.step; }
        this.quiet = !!quiet;
      }
      find(t) { let best = null; for (const e of this.events) if (e.start <= t && t < e.end && (!best || !!e.live > !!best.live || !!e.live === !!best.live && e.start >= best.start)) best = e; return best; }
      turn(e) {
        const old = this.now, tail = old && !this.quiet ? old.e.tail / this.rate : 0;
        if (old) {
          old.over = true;
          if (old.e.kind === 'echo' && tail > .02) old.fall = 1 / (old.e.tail * 1.5);
          if (CUTS[old.e.kind][1]) this.stunt.open(tail);
        }
        this.now = e ? new Voice(this, e) : null;
        if (!e) return;
        this.voices.push(this.now);
        if (!old && CUTS[e.kind][0]) this.song.open(e.tail / this.rate);
      }
      run(l, r, outL, outR, n, t) {
        const [a, b] = this.x, M = SIZE - 1;
        if (this.next === null || t - this.next >= SIZE) this.floor = Math.max(this.floor, t);
        else for (let i = this.next; i < t; i++) a[i & M] = b[i & M] = 0; // it stood still meanwhile
        for (let i = 0; i < n; i++) { a[t + i & M] = l[i]; b[t + i & M] = r[i]; }
        this.next = t + n;
        if (!this.now && !this.voices.length && !this.events.length && this.through === 1 && !(this.song?.left > 0) && !(this.stunt?.left > 0)) { outL.set(l.subarray(0, n)); outR.set(r.subarray(0, n)); return; }
        this.wl.fill(0); this.wr.fill(0);
        for (let i = 0; i < n;) {
          const e = this.find(t + i);
          if ((e?.key ?? null) !== (this.now?.e.key ?? null)) this.turn(e);
          let end = n;
          for (const x of this.events) for (const k of [x.start - t, x.end - t]) if (k > i && k < end) end = k;
          for (let k = i; k < end; k++) { this.through = this.now ? Math.max(0, this.through - this.step) : Math.min(1, this.through + this.step); outL[k] = l[k] * this.through; outR[k] = r[k] * this.through; }
          for (const v of this.voices) v.run(t + i, end - i, l, r, outL, outR, i);
          this.voices = this.voices.filter(v => !v.done);
          const {song, stunt, wl, wr} = this;
          if (song) for (let k = i; k < end; k++) { song.run(l[k], r[k]); stunt.run(wl[k], wr[k]); outL[k] += song.l + stunt.l; outR[k] += song.r + stunt.r; }
          i = end;
        }
      }
    }
    return {Box, piece, where, filtered, PATTERNS};
  };

  const enlist = setUp => {
    const {Box} = setUp(), BIN = 512, LOT = 8;
    registerProcessor('daw-stunts', class extends AudioWorkletProcessor {
      constructor({processorOptions: o} = {}) {
        super();
        this.box = new Box(sampleRate); this.on = true; this.watch = false; this.peak = 0; this.bins = []; this.zero = new Float32Array(128);
        if (o?.events) this.box.set(o);
        this.port.onmessage = ({data}) => { if (data === 'stop') this.on = false; else if ('watch' in data) this.watch = data.watch; else this.box.set(data); };
      }
      process([i], [o]) {
        const l = i[0] ?? this.zero, r = i[1] ?? l;
        this.box.run(l, r, o[0], o[1], l.length, currentFrame);
        if (this.watch) { // how loud the song is, for the picture
          for (let k = 0; k < l.length; k++) { const a = Math.abs(l[k]), b = Math.abs(r[k]); if (a > this.peak) this.peak = a; if (b > this.peak) this.peak = b; }
          const end = currentFrame + l.length;
          if (end % BIN === 0) { this.bins.push(this.peak); this.peak = 0; if (this.bins.length >= LOT) { this.port.postMessage({end, bin: BIN, peaks: this.bins}); this.bins = []; } }
        }
        return this.on;
      }
    });
  };

  if (typeof registerProcessor === 'function') enlist(setUp);
  else {
    const {clamp} = DAW, {Box, piece, where, filtered, PATTERNS} = setUp();
    const NOTES = [[.125, '1/32'], [.25, '1/16'], [.5, '1/8'], [1, '1/4'], [2, '1/2'], [4, '1/1']], notes = (from, to) => NOTES.filter(n => n[0] >= from && n[0] <= to);
    const length = (label, options, def) => ({id: 'length', label, options, def}), percent = (id, label, def, min = 0, max = 1) => ({id, label, def, min, max, unit: '%'});
    /* The settings of each kind, besides the three that all have. `length` is what Up and Down change. */
    const KINDS = {
      stutter: {label: 'Stutter', text: 'Repeats,\nfaster and faster', color: '#a9bd45', icon: 'M3 4v16M8 4v16M13 6v12M16.500 6v12M20 8v8M22.500 8v8',
        schema: [length('Length', notes(.25, 2), .5), {id: 'then', label: 'Then', def: 'halving', options: [['same', 'Same'], ['halving', 'Halving'], ['growing', 'Growing']]}, {id: 'pitch', label: 'Pitch each', def: 0, min: -12, max: 12, step: 1, unit: 'st', bipolar: true}, percent('fade', 'Fade each', 0, 0, .5)]},
      halve: {label: 'Halve', text: 'Half speed,\nsame pitch', color: '#d2c23e', icon: 'M2 19C4 3 8 3 10 19M10 19c1.500-9 4.500-9 6 0M16 19c1-4 3-4 4 0h2',
        schema: [length('Catch up', [[1, '1/4'], [2, '1/2'], [4, '1/1'], [8, '2/1'], [0, 'Never']], 4), {id: 'tape', label: 'Pitch', def: false, options: [[false, 'Stays'], [true, 'Falls']]}, percent('speed', 'Speed', .5, .25, .9)]},
      backward: {label: 'Backward', text: 'Plays the\nlast beat in reverse', color: '#5fb4ff', icon: 'M22 12H3M9.500 5 3 12l6.500 7',
        schema: [length('Length', notes(.25, 4), 1), {id: 'then', label: 'Then', def: 'each', options: [['each', 'Each one'], ['same', 'Same one'], ['on', 'Further back']]}]},
      brake: {label: 'Brake', text: 'Slows down\nlike a record', color: '#c792ff', icon: 'M3 5c9 0 7 14 18 14',
        schema: [length('Takes', notes(.5, 4), 2), {id: 'then', label: 'Then', def: 'once', options: [['once', 'Silence'], ['again', 'Again']]}, {id: 'bend', label: 'Curve', def: 1, min: .3, max: 3, unit: '×', curve: 'log'}]},
      gate: {label: 'Gate', text: 'Chops it\nto a rhythm', color: '#00cbbb', icon: 'M2 18V6h5v12h5V6h5v12h5',
        schema: [length('Step', notes(.125, 1), .25), {id: 'pattern', label: 'Rhythm', def: 'even', options: [['even', 'Even'], ['gallop', 'Gallop'], ['off', 'Off beat'], ['three', 'In threes']]}, percent('open', 'Open', .5, .1, .95)]},
      echo: {label: 'Echo', text: 'Throws the\nlast hit away', color: '#ff80a2', icon: 'M3 3v18M8 7v12M13 11v7M17.500 14v4M21.500 16v2',
        schema: [length('Length', [...notes(.25, .5), [.75, '1/8 dot'], ...notes(1, 2)], .5), {id: 'sides', label: 'Sides', def: 'across', options: [['still', 'In place'], ['across', 'Left, right']]}, percent('fade', 'Fade each', .28, .05, .8), percent('dark', 'Darker', .3)]},
      thin: {label: 'Thin', text: 'Takes the\nlows out', color: '#ffb05c', icon: 'M2 19c9 0 7-14 13-14h7',
        schema: [length('Takes', [[0, 'At once'], ...notes(1, 4), [8, '2/1'], [16, '4/1']], 4), percent('edge', 'Edge', .25)], filter: .75},
      drop: {label: 'Drop', text: 'Silence,\nthen all at once', color: '#e5e3ee', icon: 'M2 12h5M17 12h5M8 7l8 10M16 7 8 17',
        schema: [length('Takes', [[0, 'At once'], ...notes(.25, 2)], 0)], tail: 1}
    };
    /* What all of them have. The mouse can move the first two. */
    const COMMON = [percent('amount', 'Amount', 1), {id: 'filter', label: 'Filter', def: 0, min: -1, max: 1, bipolar: true, unit: 'tone'}, {id: 'tail', label: 'Tail', def: .5, min: 0, max: 4, unit: 'beats'}];
    const ORDER = Object.keys(KINDS), schema = kind => [...KINDS[kind].schema, ...COMMON], fresh = kind => Object.fromEntries(schema(kind).map(s => [s.id, KINDS[kind][s.id] !== undefined && COMMON.includes(s) ? KINDS[kind][s.id] : s.def]));
    /* Settings with everything they need and nothing else, whatever a file held. */
    const clean = (kind, d) => { const all = fresh(kind); for (const s of schema(kind)) { const v = d?.[s.id]; if (s.options ? s.options.some(o => o[0] === v) : Number.isFinite(v)) all[s.id] = s.options ? v : clamp(v, s.min, s.max); } return all; };
    const block = d => {
      if (!KINDS[d?.kind] || !Number.isFinite(d.start) || !(d.length > 0)) return null;
      const ride = Array.isArray(d.ride) ? d.ride.filter(p => Array.isArray(p) && p.length === 3 && p.every(Number.isFinite)) : [];
      return {id: String(d.id || DAW.uid()), start: Math.max(0, d.start), length: d.length, kind: d.kind, set: clean(d.kind, d.set), to: Array.isArray(d.to) ? d.to.map(String) : [], ...ride.length && {ride}, ...d.mute && {mute: true}};
    };
    const START = JSON.stringify(ORDER.map(kind => ({kind, set: fresh(kind)})));
    const GRIDS = [[0, 'At once'], [.25, 'Next 16th'], [.5, 'Next eighth'], [1, 'Next beat'], [4, 'Next bar']];

    DAW.Stunts = class {
      static KINDS = KINDS; static ORDER = ORDER; static COMMON = COMMON; static GRIDS = GRIDS; static PATTERNS = PATTERNS;
      static Box = Box; static piece = piece; static where = where; static filtered = filtered; static fresh = fresh; static clean = clean; static later = (ride, by) => later(ride, by);
      constructor(project) { this.project = project; this.load(); }
      /* `undoing`: only the blocks go back. What the keys do is not an undo step. */
      load(d, undoing) {
        this.list = (Array.isArray(d?.list) ? d.list : []).map(block).filter(Boolean).sort((a, b) => a.start - b.start);
        if (undoing) return;
        this.pads = JSON.parse(START).map((p, i) => { const s = d?.pads?.[i]; return KINDS[s?.kind] ? {kind: s.kind, set: clean(s.kind, s.set)} : p; });
        const grid = (v, def) => GRIDS.some(g => g[0] === v) ? v : def;
        this.to = Array.isArray(d?.to) ? d.to.map(String) : [];
        this.starts = grid(d?.starts, .5); this.ends = grid(d?.ends, 1);
        this.mouse = !!d?.mouse;
      }
      get used() { return !!this.list.length || JSON.stringify(this.pads) !== START || !!this.to.length || this.starts !== .5 || this.ends !== 1 || this.mouse; }
      toJSON() { const {list, pads, to, starts, ends, mouse} = this; return {list, pads, to, starts, ends, mouse}; }
      /* The blocks that are not muted. */
      get heard() { return this.list.filter(k => !k.mute); }
      get(id) { return this.list.find(k => k.id === id); }
      sort() { this.list.sort((a, b) => a.start - b.start); }
      add(d) { const k = block({...structuredClone(d), id: DAW.uid()}); this.list.push(k); this.sort(); return k; }
      remove(id) { this.list = this.list.filter(k => k.id !== id); }
      /* Cuts a block in two at a time. The second part is a stunt of its own, which begins there. Returns it, or null. */
      split(id, t) {
        const k = this.get(id), end = k.start + k.length;
        if (t < k.start + .01 || t > end - .01) return null;
        const right = {...structuredClone(k), id: DAW.uid(), start: t, length: end - t, ...k.ride && {ride: later(k.ride, t - k.start)}};
        k.length = t - k.start;
        this.list.push(right); this.sort();
        return right;
      }
      /* Cuts at both ends of a stretch of time, and returns the blocks inside. */
      isolate(from, to) {
        for (const t of [from, to]) for (const k of [...this.list]) if (k.start < t && k.start + k.length > t) this.split(k.id, t);
        return this.list.filter(k => k.start > from - .011 && k.start + k.length < to + .011);
      }
      /* Moves what comes from a time on. */
      shift(from, by) { for (const k of this.list) if (k.start > from - .001) k.start = Math.max(0, k.start + by); this.sort(); }
      /* Clears the lane between two times, for a stunt on the same tracks to take the place. Returns how many are gone as a whole. */
      clear(from, to, tracks) {
        const same = k => [...k.to].sort().join() === [...tracks].sort().join();
        let gone = 0;
        this.list = this.list.flatMap(k => {
          const end = k.start + k.length;
          if (!same(k) || k.start >= to - .001 || end <= from + .001) return [k];
          const rest = [];
          if (k.start < from - .02) rest.push({...k, length: from - k.start});
          if (end > to + .02) { const by = to - k.start; rest.push({...k, id: DAW.uid(), start: to, length: end - to, ...k.ride && {ride: later(k.ride, by)}}); }
          if (!rest.length) gone++;
          return rest;
        });
        return gone;
      }
      scale(k) { for (const b of this.list) { b.start *= k; b.length *= k; for (const p of b.ride ?? []) p[0] *= k; } }
      /* A name for the tracks it takes, or '' for the whole mix. */
      whom(to) { const all = to.map(id => this.project.channel(id)?.name).filter(Boolean); return !to.length ? '' : all.length > 2 ? `${all.length} tracks` : all.join(' and ') || 'no track'; }
      say(k) { const {kind, set} = k, more = kind === 'stutter' && set.then !== 'same' ? `, ${set.then}` : ''; return KINDS[kind].label + more; }
    };
    const later = (ride, by) => { const i = Math.max(0, ride.findLastIndex(p => p[0] <= by)); return ride.slice(i).map(([t, a, f]) => [Math.max(0, t - by), a, f]); };

    const loaded = new WeakMap(), wait = ms => new Promise(r => setTimeout(r, ms));
    let way = null; // how this window lets sound code in
    const urls = {file: () => 'src/stunts.js', blob: () => URL.createObjectURL(new Blob([`(${enlist})(${setUp})`], {type: 'text/javascript'}))};
    /* Call and wait before a box is made in an audio context. Resolves whether it can be. */
    DAW.Stunts.ready = ctx => {
      if (!loaded.has(ctx)) loaded.set(ctx, (async () => {
        for (const k of way ? [way] : ['file', 'blob']) {
          try { await Promise.race([ctx.audioWorklet.addModule(urls[k]()), wait(5000).then(() => { throw new Error('no answer'); })]); way = k; return true; }
          catch { /* the next way */ }
        }
        return false;
      })());
      return loaded.get(ctx);
    };
    DAW.Stunts.box = (ctx, options) => new AudioWorkletNode(ctx, 'daw-stunts', {numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2], channelCount: 2, channelCountMode: 'explicit', processorOptions: options ?? {}});
  }
}
