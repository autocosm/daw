'use strict';
/* Room: a reverb that is drawn. Sounds and a pair of microphones stand in a room, and where they stand is the reverb. Its editors are in room-view.js.

   Every sound has a place of its own. That works on an effects bus with the Room as its first effect: then each send goes in through a door of its own here (`admit`)
   and not through the bus (see Send in core.js). Everywhere else, all that comes in is one sound, whose key is ''.

   Two things are worked out from the settings, as recordings that convolvers play:
   - The early part of each sound, 120 ms long (DAW.roomEarly): the sound mirrored in every wall, up to four times over. Each of these reflections takes
     its time to each microphone, loses what the walls take at each frequency, what the sound does not send that way and what the microphone does
     not hear from there. With Direct sound on, the way straight to the microphones is the first of them.
   - The tail, one for all sounds (DAW.roomTail): noise that dies away at each frequency in the time that the walls and the size of the room give,
     by Eyring's formula, as loud beside the direct sound as it would be there.
   So a sound that moves needs a new early part, some milliseconds of work, and the tail goes on. */
{
  const {clamp, fft} = DAW, SOUND = 343, EARLY = .12, BANDS = [125, 250, 500, 1000, 2000, 4000, 8000], RAD = Math.PI / 180;
  /* What a surface takes away at each of the bands, as a share of the energy. */
  const MATERIALS = {
    curtain: ['Curtain', [.14, .35, .55, .72, .7, .65, .65]],
    absorber: ['Absorber', [.2, .55, .85, .95, .95, .93, .92]],
    carpet: ['Carpet', [.08, .24, .5, .6, .65, .7, .7]],
    wood: ['Wood panels', [.28, .22, .17, .09, .1, .11, .11]],
    plaster: ['Plaster', [.14, .1, .06, .05, .04, .04, .05]],
    brick: ['Brick', [.03, .03, .03, .04, .05, .07, .09]],
    glass: ['Glass', [.18, .06, .04, .03, .02, .02, .03]],
    concrete: ['Concrete', [.01, .01, .015, .02, .02, .03, .04]]
  };
  const SURFACES = [['left', 'Left', 'brick'], ['right', 'Right', 'glass'], ['front', 'Front', 'curtain'], ['back', 'Back', 'wood'], ['floor', 'Floor', 'wood'], ['ceiling', 'Ceiling', 'plaster']];
  const AIR = [0, .0001, .0003, .0006, .001, .0025, .008]; // what a meter of air takes at each band
  /* The usual pairs: pattern, meters between the two, degrees between the ways they face. */
  const SETUPS = {spaced: ['cardioid', .96, 56], xy: ['cardioid', 0, 90], ortf: ['cardioid', .17, 110], blumlein: ['eight', 0, 90], tree: ['omni', 2, 60]};
  const OMNI = {omni: 1, cardioid: .5, eight: 0}; // how much of a microphone hears from everywhere alike
  /* What a sound sends to its back at each band, beside 1 to its front. */
  const KINDS = {singer: ['Voice', [.95, .85, .7, .55, .45, .3, .2]], amp: ['Amp', [.8, .6, .45, .3, .2, .12, .08]], omni: ['All round', [1, 1, 1, 1, 1, 1, 1]]};

  // ---------- the room by numbers
  const takes = (p, id) => MATERIALS[p[id]][1];
  /* Seconds in which each band falls by 60 decibels. */
  const decays = p => {
    const {width: W, depth: D, height: H} = p, V = W * D * H, areas = {left: D * H, right: D * H, front: W * H, back: W * H, floor: W * D, ceiling: W * D}, S = Object.values(areas).reduce((a, b) => a + b);
    return BANDS.map((_, b) => { const a = SURFACES.reduce((sum, [id]) => sum + areas[id] * takes(p, id)[b], 0) / S; return clamp(p.decay * .161 * V / (-S * Math.log(1 - Math.min(.98, a)) + 4 * AIR[b] * V), .05, 12); });
  };
  const between = (list, f) => { const x = clamp(Math.log2(f / BANDS[0]), 0, BANDS.length - 1), i = Math.min(BANDS.length - 2, Math.floor(x)); return list[i] + (list[i + 1] - list[i]) * (x - i); };
  /* How far from a sound the room is as loud as the sound itself. */
  const reach = p => { const t = decays(p); return .057 * Math.sqrt(p.width * p.depth * p.height / ((t[2] + t[3] + t[4]) / 3)); };
  /* Large rooms are quieter than small ones. This takes part of that back, so that another room does not need another fader. */
  const makeup = p => 1.8 * reach(p) ** .6;
  /* The microphones: {side, x, y, z, face, gain}, `face` in degrees with 0 to the front. The third of a tree is in front and on both sides. */
  const mics = p => {
    const t = p.turn * RAD, x = p.micX * p.width, y = p.micY * p.depth, z = Math.min(p.micZ, p.height - .1), half = p.spread / 2, inside = (v, most) => clamp(v, .05, most - .05);
    const at = (side, along, ahead, face, gain = 1) => ({side, x: inside(x + Math.cos(t) * along + Math.sin(t) * ahead, p.width), y: inside(y + Math.sin(t) * along - Math.cos(t) * ahead, p.depth), z, face: p.turn + face, gain});
    const list = [at(0, -half, 0, -p.angle / 2), at(1, half, 0, p.angle / 2)];
    if (p.setup === 'tree') for (const side of [0, 1]) list.push(at(side, 0, p.spread * .75, 0, .6));
    return list;
  };
  /* A sound's place in meters. */
  const spot = (p, {x, y, z}) => ({x: clamp(x * p.width, .1, p.width - .1), y: clamp(y * p.depth, .1, p.depth - .1), z: clamp(z, .1, p.height - .1)});
  /* Every way from a sound to a microphone: [{t, level (one a band), times, hits}]. `hits` counts the walls, `path` says which wall if it was one. */
  const ways = (p, place, mic, direct) => {
    const from = spot(p, place), size = [p.width, p.depth, p.height], src = [from.x, from.y, from.z], ear = [mic.x, mic.y, mic.z], out = [], walls = SURFACES.map(([id]) => takes(p, id));
    const back = KINDS[place.kind][1], fx = Math.sin(place.turn * RAD), fy = -Math.cos(place.turn * RAD), ax = Math.sin(mic.face * RAD), ay = -Math.cos(mic.face * RAD), even = OMNI[p.pattern], keep = Math.sqrt(1 - .6 * p.scatter);
    const far = EARLY * SOUND, most = size.map(s => Math.min(4, Math.ceil(far / s) + 1));
    for (let i = -most[0]; i <= most[0]; i++) for (let j = -most[1]; j <= most[1]; j++) for (let k = -most[2]; k <= most[2]; k++) {
      const n = [i, j, k], times = Math.abs(i) + Math.abs(j) + Math.abs(k);
      if (times > 4 || (!times && !direct)) continue;
      const d = n.map((m, a) => m * size[a] + (m % 2 ? size[a] - src[a] : src[a]) - ear[a]), r = Math.max(.3, Math.hypot(...d));
      if (r > far) continue;
      const leaves = -((i % 2 ? -d[0] : d[0]) * fx + (j % 2 ? -d[1] : d[1]) * fy) / r, hears = even + (1 - even) * (d[0] * ax + d[1] * ay) / r;
      const near = n.map(m => m > 0 ? Math.floor(m / 2) : Math.ceil(-m / 2)), wide = n.map(m => m > 0 ? Math.ceil(m / 2) : Math.floor(-m / 2)); // times it met the left, front or floor, and the wall across
      const base = hears * mic.gain * keep ** times / r, level = new Float32Array(BANDS.length);
      for (let b = 0; b < BANDS.length; b++) {
        let e = 1;
        for (let a = 0; a < 3; a++) { if (near[a]) e *= (1 - walls[2 * a][b]) ** near[a]; if (wide[a]) e *= (1 - walls[2 * a + 1][b]) ** wide[a]; }
        level[b] = base * Math.sqrt(e) * (back[b] + (1 - back[b]) * (1 + leaves) / 2) * Math.exp(-AIR[b] * r / 2);
      }
      out.push({t: r / SOUND, level, times, n});
    }
    return out;
  };

  // ---------- the recordings
  const buffer = (ctx, sides) => { const b = ctx.createBuffer(2, sides[0].length, ctx.sampleRate); sides.forEach((d, c) => b.copyToChannel(d, c)); return b; };
  const kept = new Map(), once = (key, make) => { // the last ones, because an export or an undo asks for the same again
    const had = kept.get(key) ?? make();
    kept.delete(key); kept.set(key, had);
    if (kept.size > 60) kept.delete(kept.keys().next().value);
    return had;
  };
  DAW.roomEarly = (ctx, p, place) => once('early' + ctx.sampleRate + earlyKey(p, place), () => {
    const sr = ctx.sampleRate, n = Math.ceil(EARLY * sr), N = 2 ** Math.ceil(Math.log2(n * 1.25)), gain = makeup(p), trains = BANDS.map(() => [new Float32Array(N), new Float32Array(N)]), fade = Math.round(.045 * sr);
    for (const mic of mics(p)) for (const w of ways(p, place, mic, p.direct === 'on')) {
      const at = w.t * sr, i = Math.floor(at), f = at - i; // between two samples: a curve through four of them
      if (i + 2 >= n || i < 1) continue;
      const end = clamp((n - i) / fade, 0, 1), k = gain * end * (2 - end), c = [-f * (f - 1) * (f - 2) / 6, (f + 1) * (f - 1) * (f - 2) / 2, -(f + 1) * f * (f - 2) / 2, (f + 1) * f * (f - 1) / 6];
      for (let b = 0; b < BANDS.length; b++) { const d = trains[b][mic.side]; for (let q = 0; q < 4; q++) d[i - 1 + q] += c[q] * w.level[b] * k; }
    }
    // each band keeps its own part of the frequencies. Both sides go through one transform, as its real and imaginary part
    const re = new Float32Array(N), im = new Float32Array(N), half = N / 2;
    trains.forEach(([a, b], band) => {
      fft(a, b);
      for (let k = 0; k <= half; k++) {
        const x = Math.log2(Math.max(k, .5) * sr / N / BANDS[0]), share = band === 0 && x < 0 || band === BANDS.length - 1 && x > band ? 1 : Math.max(0, 1 - Math.abs(x - band));
        if (!share) continue;
        re[k] += a[k] * share; im[k] += b[k] * share;
        if (k && k < half) { re[N - k] += a[N - k] * share; im[N - k] += b[N - k] * share; }
      }
    });
    fft(im, re); // the same transform with the two swapped is the way back
    return buffer(ctx, [re, im].map(d => { const out = d.slice(0, n); for (let i = 0; i < n; i++) out[i] /= N; for (let i = 0, m = Math.round(.004 * sr); i < m; i++) out[n - 1 - i] *= i / m; return out; }));
  });
  /* How much the two sides of the tail have in common: near each other and facing one way, two microphones hear the same room. */
  const alike = p => { const a = OMNI[p.pattern], b = 1 - a, x = 2 * Math.PI * 500 * p.spread / SOUND; return clamp((a * a + b * b * Math.cos(p.angle * RAD) / 3) / (a * a + b * b / 3) * (x < .01 ? 1 : Math.sin(x) / x), -.6, .95); };
  const tailLength = p => clamp(Math.max(...decays(p)) * .95 + .06, .15, 10);
  DAW.roomTail = (ctx, p) => once('tail' + ctx.sampleRate + tailKey(p), () => {
    const sr = ctx.sampleRate, n = Math.ceil(tailLength(p) * sr), sides = [new Float32Array(n), new Float32Array(n)], t = decays(p), {width: W, depth: D, height: H} = p;
    DAW.wash(n, sr, sides, f => 1 / Math.sqrt(1 + (f / 15000) ** 4) / Math.sqrt(1 + (30 / Math.max(f, 1)) ** 4), f => between(t, f), 40961);
    const energy = d => { let sum = 1e-12; for (const x of d) sum += x * x; return sum; }, common = alike(p), other = Math.sqrt(1 - common * common), first = 2 * W * D * H / (W * D + W * H + D * H) / SOUND; // the time between two walls, on average
    const level = makeup(p) / reach(p) * Math.sqrt(.75 * (p.pattern === 'omni' ? 1 : 1 / 3)), rise = first * (2.2 - 1.6 * p.scatter);
    for (const d of sides) { const k = level / Math.sqrt(energy(d)); for (let i = 0; i < n; i++) d[i] *= k; }
    const [a, b] = sides, ends = Math.round(Math.min(.05, n / sr / 4) * sr);
    for (let i = 0; i < n; i++) {
      const s = i / sr - first, k = (s <= 0 ? 0 : 1 - Math.exp(-s / rise)) * Math.min(1, (n - 1 - i) / ends);
      b[i] = (a[i] * common + b[i] * other) * k; a[i] *= k;
    }
    return buffer(ctx, sides);
  });
  const SHAPE = ['width', 'depth', 'height', 'decay', 'scatter', 'pattern', 'spread', 'angle', ...SURFACES.map(s => s[0])];
  const tailKey = p => SHAPE.map(k => p[k]).join();
  const earlyKey = (p, place) => [...SHAPE.map(k => p[k]), p.setup, p.micX, p.micY, p.micZ, p.turn, p.direct, place.x, place.y, place.z, place.kind, place.turn].join();

  // ---------- the effect
  const SPOTS = [[.5, .24], [.3, .3], [.7, .3], [.17, .47], [.83, .47], [.4, .12], [.6, .12], [.12, .2], [.88, .2], [.25, .1], [.75, .1], [.5, .42], [.1, .7], [.9, .7], [.36, .45], [.64, .45], [.2, .88], [.8, .88]];
  const size = (id, label, def, min, max) => ({id, label, def, min, max, curve: 'log', unit: 'm'}), level = (id, label) => ({id, label, def: 0, min: -60, max: 12, curve: 'fader', unit: 'vol'});
  DAW.registerEffect(class Room extends DAW.ParamEffect {
    static type = 'room';
    static mix = 'room'; // not an effect to choose: the Room in the Mix view makes it and holds its controls
    static label = 'Room';
    static MATERIALS = MATERIALS;
    static SURFACES = SURFACES;
    static KINDS = KINDS;
    static BANDS = BANDS;
    static schema = [
      size('width', 'Width', 12, 2, 40), size('depth', 'Depth', 6.8, 2, 60), size('height', 'Height', 3.4, 2, 25),
      {id: 'decay', label: 'Decay', def: 1, min: .25, max: 4, curve: 'log', unit: '%'},
      {id: 'scatter', label: 'Scatter', def: .35, min: 0, max: 1, unit: '%'},
      {id: 'air', label: 'Air', def: -2, min: -18, max: 6, unit: 'dB', bipolar: true},
      ...SURFACES.map(([id, label, def]) => ({id, label, def, options: Object.entries(MATERIALS).map(([k, m]) => [k, m[0]])})),
      {id: 'setup', label: 'Mics', def: 'spaced', options: [['spaced', 'Spaced'], ['xy', 'XY'], ['ortf', 'ORTF'], ['blumlein', 'Blumlein'], ['tree', 'Tree']]},
      {id: 'pattern', label: 'Pattern', def: 'cardioid', options: [['omni', 'Omni'], ['cardioid', 'Cardioid'], ['eight', 'Figure 8']]},
      {id: 'micX', label: 'Mics across', def: .47, min: 0, max: 1, unit: '%'},
      {id: 'micY', label: 'Mics deep', def: .72, min: 0, max: 1, unit: '%'},
      {id: 'spread', label: 'Spread', def: .96, min: 0, max: 6, place: v => Math.sqrt(v), from: x => x * x, unit: 'm'},
      {id: 'micZ', label: 'Height', def: 1.9, min: .2, max: 20, curve: 'log', unit: 'm'},
      {id: 'angle', label: 'Angle', def: 56, min: 0, max: 180, unit: '°'},
      {id: 'turn', label: 'Turn', def: 0, min: -180, max: 180, unit: '°', bipolar: true},
      {id: 'direct', label: 'Direct sound', def: 'off', options: [['off', 'Off'], ['on', 'On']]},
      level('early', 'Early'), level('tail', 'Tail'), level('level', 'Return'),
      {id: 'mix', label: 'Mix', def: .3, min: 0, max: 1, unit: '%', hidden: true} // only for one on a single track
    ];
    static presets = [
      ['Live room', {}],
      ['Vocal booth', {width: 2.4, depth: 2.2, height: 2.4, front: 'absorber', back: 'absorber', left: 'curtain', right: 'curtain', floor: 'carpet', ceiling: 'absorber', setup: 'xy', spread: 0, angle: 90, micZ: 1.6, scatter: .2}],
      ['Drum room', {width: 7.5, depth: 6, height: 4.2, front: 'wood', back: 'brick', left: 'wood', right: 'wood', floor: 'wood', ceiling: 'wood', micY: .8, micZ: 2.4, spread: 1.6, angle: 40, air: 0}],
      ['Stairwell', {width: 3, depth: 5, height: 14, front: 'concrete', back: 'concrete', left: 'concrete', right: 'plaster', floor: 'concrete', ceiling: 'plaster', decay: .7, pattern: 'omni', micZ: 4, spread: .6, air: -4}],
      ['Garage', {width: 6, depth: 6.5, height: 2.6, front: 'concrete', back: 'brick', left: 'brick', right: 'brick', floor: 'concrete', ceiling: 'plaster', decay: .6, scatter: .5, micZ: 1.5, setup: 'ortf', spread: .17, angle: 110}],
      ['Church', {width: 17, depth: 36, height: 14, front: 'plaster', back: 'wood', left: 'plaster', right: 'plaster', floor: 'concrete', ceiling: 'wood', decay: .55, micY: .5, micZ: 4, setup: 'ortf', spread: .17, angle: 110, scatter: .6, air: -3}],
      ['Concert hall', {width: 24, depth: 40, height: 16, front: 'wood', back: 'curtain', left: 'plaster', right: 'plaster', floor: 'wood', ceiling: 'plaster', decay: .6, micY: .42, micZ: 3.5, setup: 'tree', pattern: 'omni', spread: 2, angle: 60, scatter: .7}],
      ['Glass box', {width: 5, depth: 5, height: 3, front: 'glass', back: 'glass', left: 'glass', right: 'glass', floor: 'concrete', ceiling: 'glass', decay: .5, scatter: .1, setup: 'blumlein', pattern: 'eight', spread: 0, angle: 90, air: 1}]
    ];
    constructor(ctx) {
      super(ctx);
      const gain = (v, wide = 2) => { const g = ctx.createGain(); g.gain.value = v; g.channelCount = wide; g.channelCountMode = 'explicit'; return g; };
      this.make = gain;
      this.places = {};         // key of a sound -> {x, y, z, turn, kind}: x and y as shares of the room, z in meters, and where it faces in degrees
      this.sounds = new Map();  // key -> its nodes
      this.through = gain(1); this.back = gain(0); this.near = gain(1); this.far = gain(1); this.deep = gain(1, 1); this.sum = gain(1);
      this.shelf = ctx.createBiquadFilter(); this.shelf.type = 'highshelf'; this.shelf.frequency.value = 5000;
      this.body.connect(this.through).connect(this.wet);
      this.tailRoom = new DAW.Rooms(ctx, false);
      this.deep.connect(this.tailRoom.input); this.tailRoom.output.connect(this.far);
      this.near.connect(this.sum); this.far.connect(this.sum);
      this.sum.connect(this.shelf).connect(this.back).connect(this.wet);
      this.callers([], true);
      this.apply();
    }
    get active() { return this.on && this.params.mix > 0; }
    get widens() { return this.engaged; }
    get tail() { return tailLength(this.params) + EARLY + .1; }
    get heft() { return Math.ceil(this.sounds.size / 2); } // for Load

    // ---------- who comes in
    /* Where the send of a strip goes in, or undefined when this takes nobody by himself: while it is off, the bus works as without it. */
    admit(key) { return this.on || this.moved?.has('on') ? this.sound(key).input : undefined; }
    settle() { super.settle(); const open = this.on || !!this.moved?.has('on'); if (this.open !== undefined && this.open !== open) { this.open = open; DAW.engines.get(this.ctx)?.route(); } this.open = open; }
    /* The engine calls this with the keys of all that come in by a door, and whether anything else may come in by the bus. */
    callers(keys, others) {
      const want = new Set(others ? [...keys, ''] : keys);
      for (const [key, s] of this.sounds) if (!want.has(key)) { if (!key) this.body.disconnect(s.input); s.input.disconnect(); s.fold.disconnect(); s.room.output.disconnect(); clearTimeout(s.timer); this.sounds.delete(key); }
      if (others && !this.sounds.has('')) this.body.connect(this.sound('').input);
      this.oncallers?.();
    }
    sound(key) {
      let s = this.sounds.get(key);
      if (s) return s;
      const {ctx} = this;
      s = {key, input: this.make(1), fold: this.make(1, 1), room: new DAW.Rooms(ctx, false)};
      s.input.connect(s.fold).connect(s.room.input);
      s.room.output.connect(this.near); s.fold.connect(this.deep);
      if (key) s.input.connect(this.through); // what the Mix knob leaves of the plain sound
      this.sounds.set(key, s);
      if (this.shape !== undefined) this.early(s, true);
      return s;
    }
    /* Where a sound stands. One that is new goes to the first free spot and faces the microphones. */
    place(key) {
      const {places, params: p} = this;
      if (!places[key]) {
        const taken = [...this.sounds.keys()].filter(k => k && k !== key && places[k]).map(k => places[k]), [x, y] = SPOTS.find(([x, y]) => !taken.some(t => Math.hypot(t.x - x, t.y - y) < .09)) ?? [.5, .3];
        const strip = DAW.engines.get(this.ctx)?.strip(key);
        places[key] = {x, y, z: 1.5, turn: Math.round(Math.atan2((p.micX - x) * p.width, -(p.micY - y) * p.depth) / RAD + 360) % 360, kind: strip?.type === 'drums' || strip?.type === 'drum' ? 'omni' : 'amp'};
      }
      return places[key];
    }
    /* Moves a sound, turns it or makes it another kind. */
    setPlace(key, changes) {
      this.places[key] = clean({...this.place(key), ...changes});
      const s = this.sounds.get(key);
      if (s) this.early(s);
    }

    // ---------- sound
    set(id, v) {
      if (id === 'setup' && v !== this.params.setup) { const [pattern, spread, angle] = SETUPS[v]; Object.assign(this.params, {pattern, spread, angle}); }
      super.set(id, v);
    }
    apply() {
      if (!this.shelf) return;
      const p = this.params, m = p.mix, all = SHAPE.concat('setup', 'micX', 'micY', 'micZ', 'turn', 'direct').map(k => p[k]).join(), deep = tailKey(p);
      this.aim(this.through.gain, Math.min(1, 2 - 2 * m));
      this.aim(this.back.gain, Math.min(1, 2 * m) * DAW.gainOf(p.level));
      this.aim(this.near.gain, DAW.gainOf(p.early)); this.aim(this.far.gain, DAW.gainOf(p.tail));
      this.aim(this.shelf.gain, p.air);
      if (all !== this.shape) { this.shape = all; for (const s of this.sounds.values()) this.early(s); }
      if (deep !== this.deepShape) {
        this.deepShape = deep;
        clearTimeout(this.timer_);
        if (this.atOnce || !this.impulse) this.late(); else this.timer_ = setTimeout(() => this.late(), 120); // wait until a knob rests
      }
    }
    /* Whether there is no time to wait: automation, or a render that has not begun. */
    get atOnce() { const {ctx} = this; return ctx.ahead !== undefined || (ctx instanceof OfflineAudioContext && !ctx.currentTime); }
    late() { const next = DAW.roomTail(this.ctx, this.params); if (next !== this.impulse) this.tailRoom.change(this.impulse = next); }
    /* A new early part for one sound, at most every 70 ms while it is dragged. */
    early(s, now = this.atOnce || !s.impulse) {
      const make = () => { s.timer = null; s.last = performance.now(); if (this.sounds.get(s.key) !== s) return; const next = DAW.roomEarly(this.ctx, this.params, this.place(s.key)); if (next !== s.impulse) s.room.change(s.impulse = next); };
      if (now) { clearTimeout(s.timer); make(); }
      else s.timer ??= setTimeout(make, Math.max(0, 70 - performance.now() + (s.last ?? 0)));
    }
    dispose() { super.dispose(); clearTimeout(this.timer_); for (const s of this.sounds.values()) clearTimeout(s.timer); }

    // ---------- for the picture
    get decays() { return decays(this.params); }
    get reach() { return reach(this.params); }
    get mics() { return mics(this.params); }
    /* A sound's place in meters, and how far it is from the middle of the microphones. */
    at(key) { const p = this.params, a = spot(p, this.place(key)); return {...a, far: Math.hypot(a.x - p.micX * p.width, a.y - p.micY * p.depth, a.z - Math.min(p.micZ, p.height - .1))}; }
    /* What arrives at the microphones from a sound: [{t, level, times, n}], the soonest first. `n` is how often it was mirrored across, along and up. */
    echoes(key) {
      const {params: p, place} = this, [a, b] = mics(p), mic = {...a, x: p.micX * p.width, y: p.micY * p.depth}, other = {...mic, face: b.face}, pl = this.place(key);
      const right = ways(p, pl, other, true);
      return ways(p, pl, mic, true).map((w, i) => ({t: w.t, times: w.times, n: w.n, level: Math.sqrt((w.level[3] ** 2 + right[i].level[3] ** 2) / 2)})).sort((x, y) => x.t - y.t);
    }
    toJSON() { return {...super.toJSON(), places: structuredClone(this.places)}; }
    fromJSON(d) {
      this.places = Object.fromEntries(Object.entries(d.places ?? {}).map(([k, v]) => [k, clean(v)]));
      super.fromJSON(d);
      for (const s of this.sounds.values()) this.early(s);
    }
  });
  const clean = d => ({x: num(d?.x, .5, 0, 1), y: num(d?.y, .3, 0, 1), z: num(d?.z, 1.5, 0, 25), turn: num(d?.turn, 180, 0, 360), kind: d?.kind in KINDS ? d.kind : 'amp'});
  const num = (v, def, min, max) => Number.isFinite(v) ? clamp(v, min, max) : def;
}
