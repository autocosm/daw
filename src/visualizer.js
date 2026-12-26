'use strict';
/* The Field, a visualizer: each sound as a colored body, low notes at the bottom and high at the top, left to right as it is panned.
   How far a body reaches to each side is how wide the sound is in stereo; a mono sound is a compact body. Wherever a
   sound is louder it is brighter, a little fuller and in front, row by row, so one sound can be in front in the bass
   and behind another in the treble. What a sidechain takes away is left as a faint trace while the body draws in and
   drops behind. At the right end, always, stands the selected sound's EQ, turned on its side: a node for each band, louder to the right.

   SoundMap draws and edits; it is used twice: for one channel in its EQ, in place of its curve, and for the whole mix, where
   MixView lays it over the timeline's lanes and leaves the track headers beside it.
   Every edit goes to the channel's own pan and EQ. The measuring is in placement.js. */
{
  const {h, clamp, Placement} = DAW, {ROWS, RANGE, freqOf, rowOf} = Placement;
  const BACK = [28, 26, 38], rgb = hex => [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16));
  const blend = (c, t) => `rgb(${c.map((v, i) => Math.round(BACK[i] + (v - BACK[i]) * t)).join()})`;
  const MARKS = [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000];
  const FEW = [20, 100, 1000, 10000], HEAD = 1; // for a small picture; and decibels of room above the loudest average
  const {FONT} = DAW, TURN = 12, HEAVY = 110, PER_DB = 4.5; // pixels a decibel beside the body; the most, in decibels, that moving a sound up or down asks of a shelf, and the fewest pixels that takes
  const ROOM = 13 * PER_DB; // from the middle of the EQ beside the body to either end
  const hz = f => DAW.format({unit: 'Hz'}, f), dbs = v => DAW.format({unit: 'dB', bipolar: true}, Math.abs(v) < .05 ? 0 : v), pan = v => DAW.format({unit: 'pan'}, v);

  /* ---------- pan and EQ as one movement */
  const eqOf = c => c.effects.find(e => e.constructor.type === 'eq' && e.on);
  const cuts = b => b.type === 'lowcut' || b.type === 'highcut', gains = b => b.type === 'bell' || b.type.endsWith('shelf');
  const {BAND_HUES} = DAW, LETTER = {both: '', left: ' L', right: ' R', mid: ' M', side: ' S'};
  const LOW_SHELF = 1, HIGH_SHELF = 6, ICONS = {}; // the EQ's shelf bands
  const flat = b => gains(b) && Math.abs(b.gain) < .05 && !DAW.effects.eq.dips(b), shapes = b => b.on && !flat(b);
  /* What band i would do at row r with some settings changed. */
  const bandWith = (eq, i, changes, r) => { const b = eq.bands[i]; eq.bands[i] = {...b, ...changes}; const v = eq.bandDb(i, freqOf(r)); eq.bands[i] = b; return v; };
  /* Moving a sound up or down is a tilt: the low shelf goes one way as the high shelf goes the other. This
     places them around the sound if they are free, and works out where the sound's middle ends up for each amount of tilt. */
  function tilt(placement, c, eq = eqOf(c)) {
    const ear = placement.ear(c);
    if (!eq || !ear?.heard) return null;
    const lo = LOW_SHELF, hi = HIGH_SHELF;
    if ([lo, hi].some(i => shapes(eq.bands[i]) && eq.bands[i].place !== 'both')) return null;
    const mid = placement.middle(c, i => ear.eq[i]), oct = ROWS / Math.log2(1000);
    const place = (i, r) => { const b = eq.bands[i]; return shapes(b) ? {freq: b.freq, gain: b.gain} : {freq: Math.round(freqOf(clamp(r, 0, ROWS - 1))), gain: 0}; };
    const low = place(lo, Math.min(mid - oct * .6, placement.below(c, .3))), high = place(hi, Math.max(mid + oct * .6, placement.below(c, .7)));
    const min = Math.min(0, Math.max(low.gain - TURN, -TURN - high.gain)), max = Math.max(0, Math.min(low.gain + TURN, TURN - high.gain));
    const base = Float32Array.from({length: ROWS}, (_, r) => ear.eq[r] - (eq.bands[lo].on ? eq.bandDb(lo, freqOf(r)) : 0) - (eq.bands[hi].on ? eq.bandDb(hi, freqOf(r)) : 0));
    const steps = Array.from({length: 17}, (_, n) => {
      const by = min + (max - min) * n / 16, L = {type: 'lowshelf', freq: low.freq, gain: low.gain - by}, H = {type: 'highshelf', freq: high.freq, gain: high.gain + by};
      const curve = Float32Array.from(base, (v, r) => v + bandWith(eq, lo, L, r) + bandWith(eq, hi, H, r));
      return {by, at: placement.middle(c, i => curve[i])};
    });
    for (let n = 1; n < steps.length; n++) steps[n].at = Math.max(steps[n].at, steps[n - 1].at); // it only ever goes up
    return {
      eq, mid, bottom: steps[0].at, top: steps.at(-1).at, min, max,
      /* The tilt that brings the middle to row `at`. */
      reach(at) {
        const n = steps.findIndex(s => s.at >= at);
        if (n < 0) return max;
        if (n === 0) return min;
        const a = steps[n - 1], b = steps[n];
        return a.by + (b.by - a.by) * (b.at > a.at ? (at - a.at) / (b.at - a.at) : 1);
      },
      apply(by) {
        eq.setBand(lo, {type: 'lowshelf', place: 'both', freq: low.freq, gain: low.gain - by, on: true});
        eq.setBand(hi, {type: 'highshelf', place: 'both', freq: high.freq, gain: high.gain + by, on: true});
        return `Low shelf ${hz(low.freq)} ${dbs(eq.bands[lo].gain)}, High shelf ${hz(high.freq)} ${dbs(eq.bands[hi].gain)}`;
      }
    };
  }
  const middle = ({stereo, pan, left, right}) => stereo ? (left + right) / 2 : pan;
  /* Pans a channel so that its middle is at `to`. The two sides of a stereo channel stay as far apart as they fit. */
  const widths = new WeakMap(); // the width a channel had before the edge squeezed it
  function panTo(c, to) {
    to = clamp(to, -1, 1);
    if (!c.strip.stereo) { c.setStrip({pan: +to.toFixed(3)}); return; }
    const {left, right} = c.strip, was = widths.get(c), half = was && was.left === left && was.right === right ? was.half : (right - left) / 2;
    const room = 1 - Math.abs(to), now = clamp(half, -room, room), next = {left: +(to - now).toFixed(3), right: +(to + now).toFixed(3)};
    widths.set(c, {...next, half});
    c.setStrip(next);
  }

  /* on: {begin(channel, key) before a change, changed(), select(channel), selected(), rebuilt(), say(text), menu(channel, event)} */
  class SoundMap {
    constructor(el, placement, {project, transport, single = false, on}) {
      Object.assign(this, {el, placement, project, transport, single, on, focus: null, shapes: new Map(), labels: [], nodes: [], W: 0, H: 0, drag: null, plan: null});
      this.canvas = h('canvas', {tabIndex: 0, role: 'application'});
      this.empty = h('p', {className: 'map-empty'});
      el.append(this.canvas, this.empty);
      this.edits();
    }
    /* The EQ it shows of a channel. In an EQ's own view, that one. */
    eqOf(c) { return this.single && c.effects.includes(this.eq) ? this.eq : eqOf(c); }
    get channels() { return this.single ? [this.on.selected()].filter(Boolean) : [...this.project.channels, ...this.project.buses.filter(b => b.fx)]; } // what comes out of an effects bus is heard beside the tracks
    get focused() { return this.single ? this.on.selected() : this.channels.find(c => c.id === this.focus); }
    setFocus(c) { if (!this.single && this.focus !== (c?.id ?? null)) { this.focus = c?.id ?? null; this.plan = null; this.band = -1; } }

    // ---------- geometry
    x(p) { return this.left + this.thick + (p + 1) / 2 * this.across; }
    y(r) { return this.up + (1 - (r + .5) / ROWS) * this.high; }
    row(y) { return (1 - (y - this.up) / this.high) * ROWS - .5; }
    half(level) { return clamp((level - this.floor) / RANGE, 0, 1) * this.thick; }
    fit() {
      const k = devicePixelRatio, W = this.el.clientWidth, H = this.el.clientHeight;
      if (W !== this.W || H !== this.H || this.canvas.width !== Math.round(W * k)) { this.W = W; this.H = H; this.canvas.width = Math.round(W * k); this.canvas.height = Math.round(H * k); }
      this.left = 46; this.up = 8; this.high = H - 30;
      this.thick = Math.min(W * .085, H * .25, 84);
      this.railX = W - ROOM - 14; this.end = this.railX - ROOM - 16; // the EQ has a place of its own, where no sound reaches
      this.across = Math.max(20, this.end - this.left - this.thick * 2);
      return W > 120 && H > 60;
    }

    // ---------- drawing
    frame() {
      if (!this.fit()) return;
      const {placement} = this, list = this.channels.filter(c => placement.ear(c)?.heard), focus = this.focused;
      this.shapes = new Map();
      for (const c of list) this.shapes.set(c, placement.shape(c));
      if (this.single && this.eq && this.had !== `${this.eq.id} ${this.eq.pick}`) { this.had = `${this.eq.id} ${this.eq.pick}`; this.band = this.eq.pick; }
      if (this.single && this.of !== focus) { this.of = focus; this.scale = new Placement.Scale(); } // one sound on its own fills the picture
      if (this.single && !this.drag) this.scale.follow(placement, list, performance.now() / 1000);
      this.floor = (this.single ? this : placement).scale.top + HEAD - RANGE;
      for (const s of this.shapes.values()) {
        s.half = Float32Array.from(s.level, v => s.audible ? this.half(v) : 0);
        s.was = Float32Array.from(s.level, (v, i) => s.audible ? this.half(v - s.duck[i]) : 0);
        s.big = Math.max(...s.half);
        s.core = this.edges(s, s.half, 0); s.full = this.edges(s, s.half); s.ghost = this.edges(s, s.was);
      }
      // the selected sound's average stays put under the live one, so there is always something steady to hold
      this.still = focus && this.shapes.has(focus) ? placement.shape(focus, 1) : null;
      if (this.still) { this.still.half = Float32Array.from(this.still.level, v => this.still.audible ? this.half(v) : 0); this.still.full = this.edges(this.still, this.still.half); }
      const g = this.canvas.getContext('2d'), k = devicePixelRatio;
      g.setTransform(k, 0, 0, k, 0, 0);
      g.clearRect(0, 0, this.W, this.H);
      this.grid(g);
      this.bodies(g, focus);
      this.middles(list);
      const names = this.names(g, list, focus);
      names(false);
      if (focus && this.shapes.has(focus)) this.handles(g, focus);
      if (list.length && !(this.shapes.has(focus) && this.eqOf(focus))) this.noRail(g, focus);
      names(true);
      if (this.drag?.text) this.readout(g);
      this.words(list);
    }
    grid(g) {
      const base = this.up + this.high;
      g.font = `500 11px ${FONT}`; g.lineWidth = 1;
      for (const f of this.high < 170 ? FEW : MARKS) {
        const y = Math.round(this.y(rowOf(f)));
        g.fillStyle = '#ffffff16'; g.fillRect(this.left, y, this.end - this.left, 1);
        g.fillStyle = '#b5b3c2'; g.textAlign = 'right'; g.fillText(f >= 1000 ? f / 1000 + ' kHz' : f + ' Hz', this.left - 6, clamp(y + 4, 11, base));
      }
      g.textAlign = 'center';
      for (const p of [-1, -.5, 0, .5, 1]) {
        const x = Math.round(this.x(p));
        g.fillStyle = p ? '#ffffff16' : this.drag?.center ? '#fff' : '#ffffff3a'; g.fillRect(x, this.up, 1, this.high);
        g.fillStyle = '#b5b3c2'; g.fillText(p ? `${Math.abs(p) * 100} ${p < 0 ? 'L' : 'R'}` : 'Center', x, base + 16);
      }
      g.textAlign = 'left';
    }
    /* The left and right edges of a body, in pixels a row: its stereo width, and `half` more for its loudness. */
    edges(s, half, much = 1) {
      const lo = new Float32Array(ROWS), hi = new Float32Array(ROWS);
      for (let i = 0; i < ROWS; i++) {
        const w = s.wide[i] * much * Math.min(1, half[i] / this.thick * 4); // it closes where the sound ends
        lo[i] = this.x(Math.max(-1, s.pan[i] - w)) - half[i]; hi[i] = this.x(Math.min(1, s.pan[i] + w)) + half[i];
      }
      return {lo, hi};
    }
    /* A path round rows a to b between two edges. */
    outline({lo, hi}, a, b, over = .5) {
      const p = new Path2D(), at = (v, r) => { const i = clamp(Math.floor(r), 0, ROWS - 1), t = clamp(r - i, 0, 1); return v[i] * (1 - t) + v[Math.min(ROWS - 1, i + 1)] * t; };
      const rows = []; // a little further at each end, to meet the next stretch
      if (a > 0) rows.push(a - over);
      for (let r = a; r <= b; r++) rows.push(r);
      if (b < ROWS - 1) rows.push(b + over);
      for (const r of rows) p.lineTo(at(lo, r), this.y(r));
      for (const r of rows.reverse()) p.lineTo(at(hi, r), this.y(r));
      p.closePath();
      return p;
    }
    stretches(test) { const out = []; let a = -1; for (let i = 0; i <= ROWS; i++) { const on = i < ROWS && test(i); if (on && a < 0) a = i; if (!on && a >= 0) { out.push([a, i - 1]); a = -1; } } return out; }
    bodies(g, focus) {
      const all = [...this.shapes], paint = new Map(), only = this.single || !focus, bus = !this.single && this.on.selected(), group = bus?.type === 'bus' ? bus : null; // a selected bus lights up what plays into it
      for (const [c, s] of all) { // farther back is darker
        const color = rgb(DAW.glow(c)), fill = g.createLinearGradient(0, this.up + this.high, 0, this.up), dim = group ? c === group || c.sendTo(group.id) || c.buses.includes(group) ? 1 : .3 : only || c === focus ? 1 : .3;
        for (let i = 0; i <= 24; i++) { const r = Math.round(i / 24 * (ROWS - 1)); fill.addColorStop(i / 24, blend(color, dim * (.42 + .58 * (s.half[r] / this.thick) ** .8))); }
        paint.set(c, {fill, trace: `rgba(${color.join()},${.3 * dim})`, wide: blend(color, .5 * dim), faint: `rgba(${color.join()},${.2 * dim})`, edge: `rgb(${color.join()})`, edge2: blend(color, .85 * dim), line: `rgba(${color.join()},${only ? .75 : .35})`});
      }
      // what ducking took away, behind everything
      for (const [c, s] of all) for (const [a, b] of this.stretches(i => s.was[i] - s.half[i] > .7)) {
        g.fillStyle = paint.get(c).trace; g.fill(this.outline(s.ghost, a, b));
      }
      // row by row, the louder in front; the one being worked on is in front of them all
      const ranks = new Map(all.map(([c]) => [c, new Uint8Array(ROWS)]));
      for (let i = 0; i < ROWS; i++) all.map(([c, s]) => [c, c === focus && !this.single ? 1e9 : s.half[i]]).sort((a, b) => a[1] - b[1]).forEach(([c], n) => { ranks.get(c)[i] = n; });
      for (let n = 0; n < all.length; n++) {
        if (n === all.length - 1 && this.still && this.placement.rest < 1) for (const [a, b] of this.stretches(i => this.still.half[i] > .4)) {
          const ink = paint.get(focus);
          g.fillStyle = ink.faint; g.fill(this.outline(this.still.full, a, b));
          this.sides(g, this.still.full, a, b, ink.edge, 1.5);
        }
        for (const [c, s] of all) {
          const rank = ranks.get(c), ink = paint.get(c);
          for (const [a, b] of this.stretches(i => rank[i] === n && s.half[i] > .4)) {
            const wide = s.wide.some((w, i) => i >= a && i <= b && w > .03);
            if (wide) { g.globalAlpha = .82; g.fillStyle = ink.wide; g.fill(this.outline(s.full, a, b, .8)); g.globalAlpha = 1; }
            g.fillStyle = ink.fill; g.fill(this.outline(s.core, a, b, .8));
            this.sides(g, s.full, a, b, wide ? ink.edge2 : `rgb(${BACK.join()})`, 1.5);
          }
        }
      }
      // an outline over the top, so that a sound hidden behind another can still be found
      if (!this.single) for (const [c, s] of all) if (c !== focus) for (const [a, b] of this.stretches(i => s.half[i] > 1.5)) this.sides(g, s.full, a, b, paint.get(c).line, 1);
    }
    sides(g, edges, a, b, color, width) {
      g.strokeStyle = color; g.lineWidth = width; g.lineJoin = 'round';
      for (const x of [edges.lo, edges.hi]) { g.beginPath(); for (let i = a; i <= b; i++) g.lineTo(x[i], this.y(i)); g.stroke(); }
    }
    /* Where each name and grip goes: the middle of the average sound, so that it does not jump about with every note. */
    middles(list) {
      const now = performance.now();
      this.spots ??= new WeakMap();
      for (const c of list) {
        const ear = this.placement.ear(c), key = ear.eqKey, old = this.spots.get(c), {strip} = c;
        if (old && old.key === key && now - old.at < 250) { old.pan = middle(strip) + old.lean; continue; }
        const row = this.placement.middle(c, i => ear.curve()[i]);
        const s = this.placement.shape(c, 1), r = Math.round(clamp(row, 0, ROWS - 1)), lean = s.pan[r] - middle(strip);
        const near = old && old.key === key && !this.drag; // glide, unless a hand is moving it
        this.spots.set(c, {at: now, key, row: near ? old.row + (row - old.row) * .3 : row, lean: Math.abs(lean) < .5 ? lean : 0, pan: 0});
        const spot = this.spots.get(c);
        spot.pan = middle(strip) + spot.lean;
      }
    }
    /* Finds room for the names, and returns what draws the selected one's (true) or the others' (false). */
    names(g, list, focus) {
      g.font = `600 12px ${FONT}`; g.textBaseline = 'middle';
      const shown = this.single ? [] : list.map(c => { const s = this.spots.get(c), w = g.measureText(c.name).width + 12; return {c, w, x: clamp(this.x(s.pan), this.left + w / 2 + 2, this.end - w / 2 - 2), y: this.y(s.row), tall: 18, fixed: c === focus}; }).sort((a, b) => a.y - b.y);
      const own = shown.find(l => l.fixed);
      if (own) { shown.push({x: own.x, y: own.y - 12, w: own.w, tall: 44, fixed: true}); own.y -= 24; } // the grip needs room as well
      for (let n = 0; n < 16; n++) for (const a of shown) for (const b of shown) if (a !== b && a !== own && b !== own && Math.abs(a.x - b.x) < (a.w + b.w) / 2 && Math.abs(a.y - b.y) < (a.tall + b.tall) / 2) {
        const by = ((a.tall + b.tall) / 2 - Math.abs(a.y - b.y)) / 2 + .1, first = a.y < b.y || (a.y === b.y && shown.indexOf(a) < shown.indexOf(b));
        if (!a.fixed) a.y += first ? -by : by;
        if (!b.fixed) b.y += first ? by : -by;
      }
      this.labels = shown.filter(l => l.c);
      for (const l of this.labels) l.y = clamp(l.y, this.up + 9, this.up + this.high - 9);
      return mine => { g.font = `600 12px ${FONT}`; g.textBaseline = 'middle'; for (const l of this.labels) if (mine === (l.c === focus)) {
        const s = this.shapes.get(l.c), dim = focus && l.c !== focus ? .55 : s.audible && (s.big > 1 || this.placement.rest > .5) ? 1 : .55;
        g.globalAlpha = dim;
        g.fillStyle = DAW.glow(l.c); g.beginPath(); g.roundRect(l.x - l.w / 2, l.y - 8.5, l.w, 17, 8.5); g.fill();
        g.strokeStyle = l.c === focus ? '#fff' : '#1c1a26'; g.lineWidth = 1.5; g.stroke();
        g.fillStyle = l.c.type === 'bus' ? '#17161c' : DAW.inkOn(l.c); g.textAlign = 'center'; g.fillText(l.c.name, l.x, l.y + .5);
      }
      g.globalAlpha = 1; g.textAlign = 'left'; g.textBaseline = 'alphabetic'; };
    }
    /* On the selected sound: how far pan and EQ can take it, its EQ bands along the edge, and the grip. */
    handles(g, c) {
      const spot = this.spots.get(c), s = this.still, x = this.x(spot.pan), y = this.y(spot.row), eq = this.eqOf(c), hue = DAW.glow(c);
      const key = this.placement.ear(c).eqKey, now = performance.now();
      if (!this.drag && (!this.plan || this.plan.c !== c || this.plan.key !== key || now - this.plan.at > 1500)) this.plan = {c, key, at: now, tilt: tilt(this.placement, c, this.eqOf(c))};
      const t = this.plan?.tilt;
      g.strokeStyle = '#ffffff8c'; g.lineWidth = 1; g.setLineDash([3, 4]);
      const line = (...p) => { g.beginPath(); g.moveTo(p[0], p[1]); g.lineTo(p[2], p[3]); g.stroke(); };
      line(this.x(-1), y, this.x(1), y);
      if (t) line(x, this.y(t.bottom), x, this.y(t.top));
      g.setLineDash([]);
      if (t) for (const r of [t.bottom, t.top]) line(x - 6, this.y(r), x + 6, this.y(r));
      for (const p of [-1, 1]) line(this.x(p), y - 6, this.x(p), y + 6);
      this.nodes = [];
      if (eq) this.rail(g, c, eq);
      this.spreaders(g, c, y);
      g.beginPath(); g.arc(x, y, 10, 0, 7); g.fillStyle = '#fff'; g.fill(); g.lineWidth = 3; g.strokeStyle = '#1c1a26'; g.stroke();
      g.strokeStyle = '#1c1a26'; g.lineWidth = 1.6; g.lineCap = 'round'; g.beginPath(); // four small arrows
      for (const [a, b] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) { g.moveTo(x, y); g.lineTo(x + a * 6, y + b * 6); g.moveTo(x + a * 6 - (a || 1.8) * (a ? 2 : 1), y + b * 6 - (b || 1.8) * (b ? 2 : 1)); g.lineTo(x + a * 6, y + b * 6); g.lineTo(x + a * 6 - (a ? a * 2 : -1.8), y + b * 6 - (b ? b * 2 : -1.8)); }
      g.stroke(); g.lineCap = 'butt';
      this.grip = {x, y};
      const hot = !this.drag && this.over?.part === 'edge' && this.over;
      if (hot) { g.beginPath(); g.arc(hot.x, hot.y, 4.5, 0, 7); g.fillStyle = '#fff'; g.fill(); }
    }
    /* L and R, as on the pan knob. They stand outside the body, joined by a bar as long as the sound is spread. */
    spreaders(g, c, y) {
      const {strip} = c, hue = DAW.glow(c), off = this.thick + 15, [l, r] = strip.stereo ? [strip.left, strip.right] : [strip.pan, strip.pan];
      const ends = {left: Math.max(this.left + 10, this.x(l) - off), right: Math.min(this.end - 10, this.x(r) + off)};
      g.strokeStyle = hue; g.lineWidth = 3; g.beginPath(); g.moveTo(this.x(l), y); g.lineTo(this.x(r), y); g.stroke();
      this.ends = [];
      for (const [side, x] of Object.entries(ends)) {
        const hot = this.drag?.which === side || (!this.drag && this.over?.which === side);
        g.globalAlpha = strip.stereo || hot ? 1 : .75;
        g.beginPath(); g.arc(x, y, 9, 0, 7); g.fillStyle = strip.stereo || hot ? '#fff' : '#1c1a26'; g.fill(); g.strokeStyle = strip.stereo ? '#1c1a26' : '#fff'; g.lineWidth = 2; g.stroke();
        g.fillStyle = strip.stereo || hot ? '#17161c' : '#fff'; g.font = `700 11px ${FONT}`; g.textAlign = 'center'; g.fillText(side === 'left' ? 'L' : 'R', x, y + 4); g.textAlign = 'left';
        g.globalAlpha = 1;
        this.ends.push({side, x, y});
      }
    }
    /* What stands in the EQ's place without one, so that the picture keeps its layout. */
    noRail(g, focus) {
      g.fillStyle = '#ffffff0a'; g.beginPath(); g.roundRect(this.railX - ROOM - 8, this.up, ROOM * 2 + 16, this.high, 8); g.fill();
      g.fillStyle = '#b5b3c2'; g.font = `500 11px ${FONT}`; g.textAlign = 'center';
      (focus ? ['No EQ', 'on this track'] : ['Select a sound', 'to see its EQ']).forEach((l, i) => g.fillText(l, this.railX, this.up + this.high / 2 - 3 + i * 15));
      g.textAlign = 'left';
    }
    /* The EQ on its side, always at the right end: up is frequency, right is louder. */
    rail(g, c, eq) {
      const {still} = this, x0 = this.railX, X = db => x0 + clamp(db, -14, 14) * PER_DB, base = this.up + this.high;
      if (this.band >= 0 && eq.pick >= 0) this.band = eq.pick; // it may have been changed in the EQ's own editor
      const picked = this.band >= 0 ? eq.exists(this.band) ? this.band : eq.whole(this.band) : -1, hover = !this.drag && this.over?.band >= 0 ? this.over.band : -1;
      // the stretch of the sound that the picked band, or the one under the pointer, works on
      for (const i of new Set([hover, picked])) if (i >= 0) {
        const b = eq.bands[i], [from, to] = this.reachOf(b), mark = rgb(BAND_HUES[i]).join(), much = i === picked ? .5 : .28;
        for (const [a, z] of this.stretches(r => r >= from && r <= to && still.half[r] > .4)) { g.fillStyle = `rgba(${mark},${much})`; g.fill(this.outline(still.full, a, z)); }
        const r = clamp(Math.round(rowOf(b.freq)), 0, ROWS - 1), y = this.y(r), edge = still.half[r] > .4 ? still.full.hi[r] : this.x(still.pan[r]);
        g.strokeStyle = `rgba(${mark},${i === picked ? 1 : .6})`; g.lineWidth = 1.5; g.beginPath(); g.moveTo(edge, y); g.lineTo(X(gains(b) ? b.gain : 0), y); g.stroke();
      }
      for (const db of [-12, -6, 0, 6, 12]) { g.fillStyle = db ? '#ffffff1c' : '#ffffff73'; g.fillRect(Math.round(X(db)), this.up, 1, this.high); }
      // louder is to the right: a legend at the top, where a level would be written on an upright EQ
      g.fillStyle = '#e4e2ec'; g.font = `700 18px ${FONT}`; g.textAlign = 'center';
      g.fillText('\u2212', X(-9), this.up + 17); g.fillText('+', X(9), this.up + 17);
      const line = (part, color, width) => { g.strokeStyle = color; g.lineWidth = width; g.lineJoin = 'round'; g.beginPath(); for (let r = 0; r < ROWS; r += 1.5) g.lineTo(X(eq.totalDb(freqOf(r), null, part)), this.y(r)); g.stroke(); };
      const parts = [...(eq.splits('left', 'right') ? [['left', '#6fd3ff'], ['right', '#ff9a8f']] : []), ...(eq.splits('mid', 'side') ? [['mid', '#f4e9c8'], ['side', '#d9a2ff']] : [])];
      if (parts.length) for (const [p, color] of parts) line(p, color, 1.8); else line('both', '#fff', 2);
      g.textAlign = 'center';
      eq.bands.forEach((b, i) => {
        if (!eq.exists(i)) return;
        const n = {i, x: X(gains(b) ? b.gain : 0), y: clamp(this.y(rowOf(b.freq)), this.up + 8, base - 8)}, idle = !shapes(b), hue = BAND_HUES[i];
        for (const o of this.nodes) if (Math.abs(o.y - n.y) < 14 && Math.abs(o.x - n.x) < 16) n.x = o.x + 17;
        this.nodes.push(n);
        g.globalAlpha = b.on ? 1 : .55;
        g.beginPath(); g.arc(n.x, n.y, i === picked ? 9 : 7.5, 0, 7);
        g.fillStyle = idle ? '#1c1a26' : hue; g.fill(); g.strokeStyle = i === picked || i === hover ? '#fff' : idle ? hue : '#1c1a26'; g.lineWidth = i === picked ? 2.5 : 1.5; g.stroke();
        g.fillStyle = idle ? hue : '#17161c'; 
        if (DAW.effects.eq.numbered(i)) { const name = eq.label(i); g.font = `700 ${name.length > 1 ? 8 : 10.5}px ${FONT}`; g.fillText(name, n.x, n.y + (name.length > 1 ? 2.8 : 3.8)); }
        else { g.save(); g.translate(n.x - 5.5, n.y - 5.5); g.scale(11 / 24, 11 / 24); g.strokeStyle = g.fillStyle; g.lineWidth = 3.4; g.lineCap = g.lineJoin = 'round'; g.stroke(ICONS[b.type] ??= DAW.iconPath(b.type)); g.restore(); }
        g.globalAlpha = 1;
      });
      g.textAlign = 'left';
      const b = eq.bands[picked];
      if (b && eq.exists(picked) && !this.drag) { // what the picked band is set to
        const n = this.nodes.find(n => n.i === picked), text = this.tell(b, picked);
        g.font = `600 12px ${FONT}`;
        const w = g.measureText(text).width + 14, x = clamp(n.x - w / 2, this.left + 2, this.W - w - 4), y = n.y > this.up + 34 ? n.y - 32 : n.y + 14;
        g.fillStyle = '#fff'; g.beginPath(); g.roundRect(x, y, w, 19, 6); g.fill(); g.fillStyle = '#17161c'; g.fillText(text, x + 7, y + 13.5);
      }
    }
    tell(b, i) { const eq = DAW.effects.eq, own = eq.numbered(i); return `${own ? `Band ${eq.name(b, i)}` : eq.name(b, i) + LETTER[b.place]}: ${hz(b.freq)}${gains(b) ? ' ' + dbs(b.gain) : ''}`; }
    /* The rows a band mostly works on. */
    reachOf(b) {
      const r = rowOf(b.freq), oct = ROWS / Math.log2(1000), side = clamp(.7 / b.q, .12, 1.6) * oct;
      return b.type === 'lowshelf' || b.type === 'lowcut' ? [0, r] : b.type === 'highshelf' || b.type === 'highcut' ? [r, ROWS] : [r - side, r + side];
    }
    /* The band a click at row r means: the nearest that does something there, or else the nearest at all. */
    bandAt(eq, r) {
      const far = eq.bands.map((b, i) => ({i, b, far: Math.abs(rowOf(b.freq) - r)})).filter(({b}) => b.on).sort((a, b) => a.far - b.far);
      return (far.find(({b, far}) => shapes(b) && far < 5) ?? far.find(({b}) => gains(b)) ?? far[0])?.i ?? -1;
    }
    pickBand(c, i) {
      this.band = i;
      const eq = this.eqOf(c);
      if (eq && i >= 0) { eq.pick = i; if (eq.part !== 'both' && eq.bands[i].place !== 'both' && eq.bands[i].place !== eq.part) eq.setPart('both'); this.on.changed(); }
    }
    readout(g) {
      const lines = this.drag.text; g.font = `600 12px ${FONT}`;
      const w = Math.max(...lines.map(l => g.measureText(l).width)) + 18, hh = lines.length * 16 + 10, {x, y} = this.drag.now;
      const bx = x + 22 + w > this.W ? Math.max(4, x - 22 - w) : x + 22, by = clamp(y - hh / 2, 4, this.H - hh - 4);
      g.fillStyle = '#fff'; g.beginPath(); g.roundRect(bx, by, w, hh, 6); g.fill();
      g.fillStyle = '#17161c'; lines.forEach((l, i) => g.fillText(l, bx + 9, by + 17 + i * 16));
    }
    words(list) {
      const any = c => c.type === 'bus' ? c.comers.some(any) : !!c.clips.length; // whether there is something to hear
      const silent = this.channels.filter(c => !list.includes(c) && any(c)), names = new Intl.ListFormat('en').format(silent.map(c => c.name));
      const text = !this.channels.some(any) && !list.length ? (this.single ? `${this.focused?.type === 'bus' ? 'Nothing plays into this bus' : 'This track has no sound'} yet.` : 'There is nothing to show yet. Add some sounds in Tracks first.')
        : !list.length ? 'Press Play. Each sound shows up here once it has been heard.'
        : silent.length && !this.single ? `Not heard yet: ${names}` : this.placement.rest > .9 ? 'Stopped. These are the averages of what has played.' : '';
      if (text !== this.said) { this.said = text; this.empty.textContent = text; this.empty.hidden = !text; }
      this.empty.classList.toggle('big', !list.length);
      const c = this.focused, label = c && list.includes(c) ? `${c.name}: ${pan(middle(c.strip))}. Arrow keys pan it and tilt its EQ, or change the gain of the band you picked.` : 'Sounds by frequency, pan and loudness';
      if (this.canvas.ariaLabel !== label) this.canvas.ariaLabel = label;
    }

    // ---------- working on it
    hit(x, y) {
      const f = this.focused, r = Math.round(this.row(y)), inside = (c, extra) => r >= 0 && r < ROWS && [this.shapes.get(c), c === f && this.still].some(s => s && s.half[r] > .4 && x >= s.full.lo[r] - extra && x <= s.full.hi[r] + extra);
      if (f && this.still) {
        const end = this.ends?.find(n => Math.hypot(x - n.x, y - n.y) < 12);
        if (end) return {c: f, part: 'spread', which: end.side};
        const n = this.nodes.find(n => Math.hypot(x - n.x, y - n.y) < 11);
        if (n) return {c: f, part: 'node', band: n.i};
        if (this.grip && Math.hypot(x - this.grip.x, y - this.grip.y) < 14) return {c: f, part: 'body'};
      }
      const l = this.labels.find(l => Math.abs(x - l.x) < l.w / 2 && Math.abs(y - l.y) < 9);
      if (l) return {c: l.c, part: 'body'};
      if (f && r >= 0 && r < ROWS && this.still) {
        const s = this.still, {lo: {[r]: lo}, hi: {[r]: hi}} = s.full, side = x < (lo + hi) / 2 ? -1 : 1, edge = side < 0 ? lo : hi, off = (x - edge) * side, eq = this.eqOf(f), band = eq ? this.bandAt(eq, r) : -1;
        if (s.half[r] > 5 && off < 7 && off > -Math.min(6, s.half[r] * .35)) return {c: f, part: 'edge', side, x: edge, y};
        if (inside(f, 0)) return {c: f, part: 'body', band, region: true};
      }
      const c = [...this.shapes.keys()].filter(c => inside(c, 4)).sort((a, b) => this.shapes.get(b).half[r] - this.shapes.get(a).half[r] || 0)[0];
      return c ? {c, part: 'body'} : null;
    }
    point(e) { const b = this.canvas.getBoundingClientRect(); return [e.clientX - b.left, e.clientY - b.top]; }
    /* The channel's EQ, or a new one if it has none that is on. */
    needEq(c) {
      let eq = this.eqOf(c);
      if (!eq) { eq = c.addEffect('eq'); this.on.rebuilt(); }
      else if (!eq.on) eq.setOn(true);
      return eq;
    }
    edits() {
      const {canvas, on} = this;
      canvas.addEventListener('pointerdown', e => {
        if (e.button || DAW.forMenu(e)) return;
        const [x, y] = this.point(e), hit = this.hit(x, y);
        canvas.focus({preventScroll: true});
        e.preventDefault();
        if (!hit) { this.band = -1; this.setFocus(null); return; }
        const {c} = hit;
        this.setFocus(c); on.select(c);
        canvas.setPointerCapture(e.pointerId);
        const spot = this.spots.get(c);
        this.drag = {...hit, x, y, now: {x, y}, pan: middle(c.strip), row: spot.row, strip: {...c.strip}, alone: e.altKey, side: hit.side ?? 1, moved: false, fineX: 0, fineY: 0};
        if (hit.part === 'node') this.pickBand(c, hit.band);
        if (hit.part === 'body') delete this.drag.band;
        this.drag.click = hit.region ? hit.band : undefined;
        this.placement.frozen = true;
      });
      canvas.addEventListener('contextmenu', e => {
        const c = this.hit(...this.point(e))?.c;
        e.preventDefault();
        if (c) { this.setFocus(c); on.select(c); on.menu(c, e); }
      });
      canvas.addEventListener('pointermove', e => {
        const [x, y] = this.point(e), d = this.drag;
        if (!d) {
          const hit = this.over = this.hit(x, y);
          canvas.style.cursor = !hit ? 'default' : hit.part === 'edge' || hit.part === 'spread' ? 'ew-resize' : hit.part === 'node' ? 'move' : 'grab';
          return;
        }
        // Shift slows the movement down
        const fine = e.shiftKey ? .15 : 1;
        d.fineX += (x - d.now.x) * fine; d.fineY += (y - d.now.y) * fine;
        d.now = {x, y};
        if (!d.moved && Math.hypot(d.fineX, d.fineY) < 3) return;
        canvas.style.cursor = d.part === 'body' ? 'grabbing' : canvas.style.cursor;
        if (!d.moved) { d.moved = true; on.begin(d.c); }
        if (d.part === 'body') this.carry(d); else if (d.part === 'spread') this.widen(d); else this.sculpt(d);
        on.changed();
      });
      const end = () => { const d = this.drag; if (!d) return; if (!d.moved && d.click !== undefined) this.pickBand(d.c, d.click); this.drag = null; this.plan = null; this.placement.frozen = false; };
      for (const n of ['pointerup', 'pointercancel']) canvas.addEventListener(n, end);
      canvas.addEventListener('dblclick', e => { // back to the middle, or a band back to flat
        const hit = this.hit(...this.point(e));
        if (!hit || hit.part === 'edge') return;
        if (hit.region) return; // two clicks on one spot only pick a band
        on.begin(hit.c);
        if (hit.part === 'spread') { const {strip} = hit.c, at = middle(strip); hit.c.setStrip({stereo: true, ...(strip.stereo ? {} : {left: at, right: at}), [hit.which]: hit.which === 'left' ? -1 : 1}); }
        else if (hit.part === 'node') { const eq = this.eqOf(hit.c), b = eq.bands[hit.band]; eq.setBand(hit.band, cuts(b) || !gains(b) ? {on: false} : {gain: 0}); }
        else panTo(hit.c, 0);
        on.changed();
      });
      canvas.addEventListener('wheel', e => {
        const hit = this.hit(...this.point(e)), eq = hit?.part === 'node' && this.eqOf(hit.c);
        if (!eq || eq.bands[hit.band].type.endsWith('shelf')) { this.onwheel?.(e); return; }
        e.preventDefault();
        on.begin(hit.c, 'map-q' + hit.band);
        eq.setBand(hit.band, {q: eq.bands[hit.band].q * Math.exp((e.deltaY || e.deltaX) * (e.shiftKey ? .0006 : .003))});
        on.changed();
      }, {passive: false});
      canvas.addEventListener('keydown', e => {
        if (e.key === 'Escape' && this.band >= 0) { this.band = -1; e.stopPropagation(); return; }
        const c = this.focused, side = {ArrowRight: 1, ArrowLeft: -1}[e.key], up = {ArrowUp: 1, ArrowDown: -1}[e.key];
        if (!c || (!side && !up) || e.metaKey || e.ctrlKey || e.altKey) return;
        e.preventDefault();
        on.begin(c, 'map-key' + c.id);
        if (side) panTo(c, middle(c.strip) + side * (e.shiftKey ? .005 : .02));
        else if (this.band >= 0 && this.eqOf(c) && gains(this.eqOf(c).bands[this.band])) { const eq = this.eqOf(c); eq.setBand(this.band, {gain: eq.bands[this.band].gain + up * (e.shiftKey ? .1 : .5), on: true}); on.say(this.tell(eq.bands[this.band], this.band)); }
        else { this.needEq(c); const t = tilt(this.placement, c, this.eqOf(c)); if (t) on.say(t.apply(clamp(up * (e.shiftKey ? .1 : .5), t.min, t.max))); }
        this.plan = null;
        on.changed();
      });
    }
    /* Moves the whole sound: across is pan, up and down is EQ. Each waits for a clear move its own way, so
       that a sound can be panned without its EQ creeping. */
    carry(d) {
      const {c} = d, slack = 9, past = v => Math.abs(v) < slack ? 0 : v - Math.sign(v) * slack;
      if (!d.wide && Math.abs(d.fineX) >= slack) d.wide = true;
      if (!d.tall && Math.abs(d.fineY) >= slack) { d.tall = true; this.needEq(c); this.placement.ear(c).curve(); d.tilt = tilt(this.placement, c, this.eqOf(c)); if (!d.tilt) this.on.say(`A shelf in ${c.name}’s EQ works on one part of the sound only, so it can only be panned here.`); }
      d.center = false;
      if (d.wide) {
        let to = d.pan + past(d.fineX) / this.across * 2;
        if (Math.abs(to) < .025) { to = 0; d.center = true; }
        panTo(c, to);
      }
      if (d.tilt) {
        // where EQ can only take it a short way, it follows more slowly than the pointer, for a steady hand
        const lift = -past(d.fineY) / this.high * ROWS, room = Math.abs((lift > 0 ? d.tilt.top : d.tilt.bottom) - d.tilt.mid);
        let by = d.tilt.reach(d.tilt.mid + lift * Math.min(1, room / (HEAVY / this.high * ROWS)));
        if (Math.abs(by) < .2) by = 0;
        d.eqText = d.tilt.apply(by);
      }
      const {stereo, left, right} = c.strip;
      d.text = [d.wide ? `Pan ${stereo ? `${pan(left)} to ${pan(right)}` : pan(c.strip.pan)}` : '', ...(d.eqText ?? '').split(', ')].filter(Boolean);
    }
    /* Moves L and R apart or together about where the sound is. With Option held, only the one that was taken. */
    widen(d) {
      const {c, strip, which} = d, by = d.fineX / this.across * 2, sign = which === 'left' ? -1 : 1, was = strip.stereo ? strip : {left: strip.pan, right: strip.pan};
      let next;
      if (d.alone) next = {left: was.left, right: was.right, [which]: clamp(was[which] + by, -1, 1)};
      else {
        const mid = (was.left + was.right) / 2;
        let half = clamp((was.right - was.left) / 2 + by * sign, 0, 1 - Math.abs(mid));
        if (half < .025) half = 0;
        next = {left: mid - half, right: mid + half};
      }
      c.setStrip({stereo: true, left: +next.left.toFixed(3), right: +next.right.toFixed(3)});
      if (!d.told && Math.abs(by) > .1) { d.told = true; if (this.placement.same(c)) this.on.say(`${c.name} is the same on both sides, so spreading it changes nothing you can hear.`); }
      d.text = [`Width ${Math.round(Math.abs(next.right - next.left) * 50)}%`, `${pan(c.strip.left)} to ${pan(c.strip.right)}`];
    }
    /* Pulls the edge in or out at one frequency: a band's gain, with its frequency following up and down. */
    sculpt(d) {
      const {c} = d, eq = this.needEq(c);
      if (d.band === undefined) {
        const r = this.row(d.y), near = eq.bands.map((b, i) => ({b, i, far: Math.abs(rowOf(b.freq) - r)})), taken = near.filter(({b, far, i}) => gains(b) && b.on && far < (i === this.band ? 14 : shapes(b) ? 5 : 0)).sort((a, b) => a.far - b.far)[0];
        const free = taken ?? near.filter(({i}) => eq.free(i)).sort((a, b) => a.far - b.far)[0];
        if (!free) { this.on.say(`All four numbered EQ bands on ${c.name} are in use. Drag one of them instead.`); d.band = -1; return; }
        d.band = free.i;
        if (!taken) eq.setBand(d.band, {type: 'bell', freq: freqOf(r), gain: 0, q: 1, duck: 0, key: '', place: 'both', on: true});
        this.pickBand(c, d.band);
      }
      if (d.band < 0) return;
      const b = eq.bands[d.band];
      d.start ??= {row: rowOf(b.freq), gain: b.gain};
      let gain = d.start.gain + d.fineX * d.side / PER_DB;
      if (Math.abs(gain) < .3) gain = 0;
      const lift = Math.abs(d.fineY) < 5 && !d.lifted ? 0 : (d.lifted = true, d.fineY);
      eq.setBand(d.band, {freq: freqOf(clamp(d.start.row - lift / this.high * ROWS, 0, ROWS - 1)), ...(gains(b) ? {gain} : {}), on: true});
      d.text = [this.tell(eq.bands[d.band], d.band)];
    }
  }

  /* The whole mix, over the timeline's lanes. The headers stay. */
  class MixView {
    constructor(el, timeline, map) {
      Object.assign(this, {el, timeline, map, on: false, was: ''});
      map.onwheel = e => { timeline.scroller.scrollTop += e.deltaY; };
      timeline.rowsEl.addEventListener('pointerdown', e => {
        const row = this.on && e.target.closest('.strip')?.parentElement;
        if (row) for (const r of timeline.rows.values()) if (r.el === row) map.setFocus(r.channel);
      });
    }
    show(on) {
      this.on = on;
      this.el.hidden = !on;
      this.el.parentElement.classList.toggle('mixing', on);
      if (!on) release(this.map);
      this.seen = this.map.on.selected();
    }
    frame() {
      const {timeline: t, el, map} = this, s = t.scroller, now = map.on.selected();
      const top = [t.ruler, document.getElementById('global')].reduce((sum, x) => sum + (x?.offsetHeight ?? 0), 0);
      const box = [t.gutter, top, s.offsetWidth - s.clientWidth, s.offsetHeight - s.clientHeight].join();
      if (box !== this.was) { this.was = box; const [a, b, c, d] = box.split(','); Object.assign(el.style, {left: a + 'px', top: b + 'px', right: c + 'px', bottom: d + 'px'}); }
      if (now !== this.seen) { this.seen = now; map.setFocus(now); } // chosen somewhere else
      map.frame();
    }
  }
  const release = map => { map.setFocus(null); map.drag = null; map.placement.frozen = false; };
  DAW.SoundMap = SoundMap;
  DAW.MixView = MixView;
}
