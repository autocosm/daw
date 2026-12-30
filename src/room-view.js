'use strict';
/* The floor plan of a Room (room.js), as a module of Mix with a panel of its own, and in the Effects view.
   RoomPlan draws one Room and moves what stands in it. `on`: {begin(key) before a change, changed(), chosen() and choose(key) for the sound that is
   picked, menu(strip, event)}. */
{
  const {h, clamp} = DAW, Room = DAW.effects.room, {MATERIALS, SURFACES, KINDS} = Room, RAD = Math.PI / 180;
  const HUES = {curtain: '#c98a8a', absorber: '#77748a', carpet: '#9b86b8', wood: '#c69c5f', plaster: '#d9d4c6', brick: '#b8705c', glass: '#9fd4e8', concrete: '#9a9ca6'};
  const font = (size, weight = 600) => `${weight} ${size}px ${DAW.FONT}`, meters = v => DAW.format({unit: 'm'}, v), WALLS = ['front', 'right', 'back', 'left'];
  const setting = id => Room.schema.find(p => p.id === id);

  /* The sounds in a Room: [{key, name, strip}]. */
  const soundsIn = (room, chain) => [...room.sounds.keys()].map(key => { const strip = key ? DAW.engine.strip(key) : chain; return {key, strip, name: strip?.name ?? 'Everything'}; }).filter(s => s.strip);
  /* Every Room in the project: [{room, chain}]. */
  const roomsOf = engine => engine.chains.flatMap(chain => chain.effects.filter(e => e.constructor === Room).map(room => ({room, chain})));

  class RoomPlan {
    constructor(plot, on) {
      Object.assign(this, {plot, on, room: null, chain: null, drag: null, hits: [], scale: 0});
      this.canvas = h('canvas', {tabIndex: 0, role: 'application', 'aria-label': 'Floor plan of the room'});
      plot.append(this.canvas);
      this.edits();
    }
    get sounds() { return this.room ? soundsIn(this.room, this.chain) : []; }
    get now() { const all = this.sounds, key = this.on.chosen(); return all.find(s => s.key === key) ?? (all.length === 1 ? all[0] : null); }

    // ---------- drawing
    frame() {
      const {canvas, plot, room} = this, W = plot.clientWidth, H = plot.clientHeight, k = devicePixelRatio;
      if (!W || !H || !room) return;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); }
      const g = canvas.getContext('2d'), p = room.params;
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);
      const side = Math.min(92, W * .16), low = this.low = H < 150, fit = Math.min((W - 2 * side) / p.width, (H - (low ? 26 : 58)) / p.depth); // no room for words around a low picture
      if (!this.drag?.wall) this.scale = fit; // a wall that is dragged goes with the pointer
      const s = this.scale, w = p.width * s, d = p.depth * s, x0 = (W - w) / 2, y0 = (H - d) / 2;
      Object.assign(this, {x0, y0});
      const X = x => x0 + x * s, Y = y => y0 + y * s;
      this.hits = [];
      g.fillStyle = '#282632'; g.fillRect(x0, y0, w, d);
      const step = [1, 2, 5, 10].find(m => m * s >= 16) ?? 10;
      g.fillStyle = '#ffffff10';
      for (let x = step; x < p.width; x += step) g.fillRect(Math.round(X(x)), y0, 1, d);
      for (let y = step; y < p.depth; y += step) g.fillRect(x0, Math.round(Y(y)), w, 1);
      this.walls(g, X, Y, w, d);
      const mics = room.mics, mid = {x: p.micX * p.width, y: p.micY * p.depth}, now = this.now, small = Math.min(w, d) < 260, r = small ? 9 : 16;
      g.save(); g.beginPath(); g.rect(x0, y0, w, d); g.clip();
      const reach = room.reach * s;
      g.setLineDash([4, 5]); g.strokeStyle = '#ffffff70'; g.lineWidth = 1.2; g.beginPath(); g.arc(X(mid.x), Y(mid.y), reach, 0, 7); g.stroke(); g.setLineDash([]);
      if (now) this.paths(g, now, mid, X, Y);
      g.restore();
      if (reach > 34 && reach < w * .42 && !small) { g.font = font(11.5, 500); g.fillStyle = '#c9c7d4'; g.textAlign = 'center'; const y = Y(mid.y) + reach + 14 < y0 + d - 4 ? Y(mid.y) + reach + 14 : Math.max(y0 + 14, Y(mid.y) - reach - 6); g.fillText('Closer than this, more direct than room', clamp(X(mid.x), x0 + 112, x0 + w - 112), y); }
      this.pair(g, mics, mid, X, Y, small);
      const was = this.drag?.key !== undefined && this.drag.moved && this.drag.was;
      if (was) { g.setLineDash([2, 4]); g.strokeStyle = '#fff'; g.lineWidth = 1.5; g.beginPath(); g.arc(X(was.x * p.width), Y(was.y * p.depth), r, 0, 7); g.stroke(); g.setLineDash([]); }
      const all = this.sounds;
      for (const q of all.toSorted((a, b) => (a === now) - (b === now) || (a.key === now?.key) - (b.key === now?.key))) this.sound(g, q, q.key === now?.key, X, Y, r, small);
      if (now && this.drag?.moved && this.drag.key !== undefined) { const {far} = room.at(now.key); this.note(g, `${meters(far)} from the mics, arrives after ${Math.round(far / .343)} ms`, X(room.at(now.key).x), Y(room.at(now.key).y) - r - 14, W); }
    }
    note(g, text, x, y, W) { g.font = font(12); const w = g.measureText(text).width + 14; x = clamp(x - w / 2, 4, W - w - 4); y = Math.max(20, y); g.fillStyle = '#1c1a26e6'; g.beginPath(); g.roundRect(x, y - 14, w, 20, 6); g.fill(); g.fillStyle = '#fff'; g.textAlign = 'left'; g.fillText(text, x + 7, y); }
    walls(g, X, Y, w, d) {
      const {params: p} = this.room, {x0, y0} = this, T = 9;
      const boxes = {front: [x0 - T, y0 - T, w + 2 * T, T], back: [x0 - T, y0 + d, w + 2 * T, T], left: [x0 - T, y0, T, d], right: [x0 + w, y0, T, d]};
      g.font = font(12);
      for (const id of WALLS) {
        const [x, y, a, b] = boxes[id], what = p[id], flat = a > b, long = flat ? a : b, hue = HUES[what];
        g.fillStyle = hue;
        if (what === 'curtain') for (let i = 0; i < long; i += 7) g.fillRect(flat ? x + i : x, flat ? y : y + i, flat ? Math.min(4.5, a - i) : a, flat ? b : Math.min(4.5, b - i)); else g.fillRect(x, y, a, b);
        if (what === 'brick' || what === 'wood') { g.fillStyle = '#1c1a2666'; for (let i = what === 'wood' ? 24 : 12; i < long; i += what === 'wood' ? 24 : 12) g.fillRect(flat ? x + i : x, flat ? y : y + i, flat ? 1 : a, flat ? b : 1); }
        this.hits.push({wall: id, box: [x - 5, y - 5, a + 10, b + 10]});
        // the handle in the middle, and the names outside
        const cx = x + a / 2, cy = y + b / 2;
        g.fillStyle = '#fff'; g.strokeStyle = '#1c1a26'; g.lineWidth = 1.5; g.beginPath(); g.roundRect(cx - (flat ? 15 : 5), cy - (flat ? 5 : 15), flat ? 30 : 10, flat ? 10 : 30, 5); g.fill(); g.stroke();
        this.hits.push({wall: id, handle: true, box: [cx - 18, cy - 18, 36, 36]});
        if (this.low) continue;
        g.fillStyle = hue; const name = MATERIALS[what][0];
        if (id === 'front') { g.textAlign = 'left'; g.fillText(name, x0, y - 6); } else if (id === 'back') { g.textAlign = 'left'; g.fillText(name, x0, y + b + 15); } else { g.textAlign = id === 'left' ? 'right' : 'left'; g.fillText(name, id === 'left' ? x - 7 : x + a + 7, y0 + 18); }
      }
      if (this.low) return;
      g.fillStyle = '#fff'; g.textAlign = 'right'; g.fillText(meters(p.width), x0 + w, y0 + d + T + 15); g.textAlign = 'left'; g.fillText(meters(p.depth), x0 + w + T + 12, y0 + d / 2 + 4);
    }
    /* The straight way to the microphones, and those by way of one wall. */
    paths(g, {key, strip}, mid, X, Y) {
      const {params: p} = this.room, a = this.room.at(key), color = DAW.glow(strip);
      g.lineWidth = 1.4; g.setLineDash([6, 5]);
      for (const id of WALLS) {
        const wide = id === 'left' || id === 'right', wall = id === 'right' ? p.width : id === 'back' ? p.depth : 0, [u, v] = wide ? [Math.abs(a.x - wall), Math.abs(mid.x - wall)] : [Math.abs(a.y - wall), Math.abs(mid.y - wall)], t = u / (u + v || 1);
        const x = wide ? wall : a.x + (mid.x - a.x) * t, y = wide ? a.y + (mid.y - a.y) * t : wall;
        g.globalAlpha = .25 + .65 * Math.sqrt(1 - MATERIALS[p[id]][1][3]); g.strokeStyle = g.fillStyle = color;
        g.beginPath(); g.moveTo(X(a.x), Y(a.y)); g.lineTo(X(x), Y(y)); g.lineTo(X(mid.x), Y(mid.y)); g.stroke();
        g.beginPath(); g.arc(X(x), Y(y), 5, 0, 7); g.fill();
      }
      g.setLineDash([]); g.globalAlpha = 1; g.strokeStyle = '#fff'; g.lineWidth = 2; if (p.direct === 'off') g.setLineDash([2, 4]);
      g.beginPath(); g.moveTo(X(a.x), Y(a.y)); g.lineTo(X(mid.x), Y(mid.y)); g.stroke(); g.setLineDash([]);
    }
    pair(g, mics, mid, X, Y, small) {
      const {pattern} = this.room.params, even = {omni: 1, cardioid: .5, eight: 0}[pattern], R = small ? 13 : 23, two = mics.filter((m, i) => i < 2 || i === 2);
      g.strokeStyle = '#ffffffb0'; g.fillStyle = '#ffffff24'; g.lineWidth = 1.4;
      for (const m of two) { g.beginPath(); for (let i = 0; i <= 48; i++) { const t = i / 48 * 2 * Math.PI, v = Math.abs(even + (1 - even) * Math.cos(t)) * R * 1.5, a = t + m.face * RAD; g.lineTo(X(m.x) + Math.sin(a) * v, Y(m.y) - Math.cos(a) * v); } g.fill(); g.stroke(); }
      g.strokeStyle = '#fff'; g.lineWidth = 2.5; g.beginPath(); g.moveTo(X(mics[0].x), Y(mics[0].y)); g.lineTo(X(mics[1].x), Y(mics[1].y)); g.stroke();
      for (const m of two) { g.fillStyle = '#fff'; g.strokeStyle = '#1c1a26'; g.lineWidth = 1.5; g.beginPath(); g.arc(X(m.x), Y(m.y), small ? 4.5 : 6, 0, 7); g.fill(); g.stroke(); }
      const apart = Math.abs(X(mics[0].x) - X(mics[1].x)) > 22, x = X(mid.x), y = Y(mid.y) + (small ? 20 : 25);
      g.font = font(11); g.fillStyle = '#fff'; g.textAlign = 'center';
      if (apart && Math.abs(this.room.params.turn) < 60) { g.fillText('L', X(mics[0].x) - 14, Y(mics[0].y) + 4); g.fillText('R', X(mics[1].x) + 14, Y(mics[1].y) + 4); }
      g.beginPath(); g.roundRect(x - 23, y - 9, 46, 18, 9); g.fill(); g.fillStyle = '#17161c'; g.font = font(12); g.fillText('Mics', x, y + 4);
      this.hits.push({mics: true, box: [x - 26, y - 34, 52, 46]});
    }
    sound(g, {key, name, strip}, now, X, Y, r, small) {
      const at = this.room.at(key), place = this.room.place(key), x = X(at.x), y = Y(at.y), color = DAW.glow(strip), a = (place.turn - 90) * RAD, R = r + (small ? 14 : 19), low = small ? (place.turn > 90 && place.turn < 270 ? -1 : 1) * (r + 9) : 0;
      g.globalAlpha = strip.audible === false ? .45 : 1;
      if (place.kind !== 'omni') { g.save(); g.globalAlpha *= .4; g.fillStyle = color; g.beginPath(); g.moveTo(x, y); g.arc(x, y, R, a - .72, a + .72); g.fill(); g.restore(); }
      g.fillStyle = color; g.beginPath(); g.arc(x, y, r, 0, 7); g.fill();
      if (now) { g.strokeStyle = '#fff'; g.lineWidth = 2.5; g.stroke(); }
      this.hits.push({key, box: [x - r - 2, y - r - 2, 2 * r + 4, 2 * r + 4]});
      if (now && place.kind !== 'omni') { const hx = x + Math.cos(a) * R, hy = y + Math.sin(a) * R; g.fillStyle = '#fff'; g.strokeStyle = '#1c1a26'; g.lineWidth = 1.5; g.beginPath(); g.arc(hx, hy, 5.5, 0, 7); g.fill(); g.stroke(); this.hits.push({key, face: true, box: [hx - 10, hy - 10, 20, 20]}); }
      g.font = font(small ? 11 : 12); let text = name; while (text.length > 2 && g.measureText(text).width > 92) text = text.slice(0, -2) + '…';
      const h2 = small ? 7.5 : 9, w = g.measureText(text).width + (small ? 10 : 14);
      g.fillStyle = color; g.strokeStyle = '#1c1a26'; g.lineWidth = 1.5; g.beginPath(); g.roundRect(x - w / 2, y + low - h2, w, 2 * h2, h2); g.fill(); g.stroke(); g.fillStyle = '#17161c'; g.textAlign = 'center'; g.fillText(text, x, y + low + 4); g.globalAlpha = 1;
      this.hits.push({key, box: [x - w / 2, y + low - 9, w, 18]});
    }

    // ---------- with the pointer and the keys
    point(e) { const r = this.canvas.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; }
    hit(x, y) { const inside = ({box: [a, b, w, h]}) => x >= a && x <= a + w && y >= b && y <= b + h; return this.hits.findLast(q => inside(q) && q.face) ?? this.hits.findLast(q => inside(q) && q.key !== undefined) ?? this.hits.findLast(q => inside(q) && q.mics) ?? this.hits.findLast(inside); }
    /* Where a point is in the room, as shares of its width and depth, and whether it is inside. */
    share(x, y) { const p = this.room.params, u = (x - this.x0) / this.scale / p.width, v = (y - this.y0) / this.scale / p.depth; return {x: clamp(u, 0, 1), y: clamp(v, 0, 1), inside: u >= 0 && u <= 1 && v >= 0 && v <= 1}; }
    materials(e, id) { DAW.menu(e, Object.entries(MATERIALS).map(([k, [text]]) => ({text, on: this.room.params[id] === k, run: () => { this.on.begin(''); this.room.set(id, k); this.on.changed(); }})), `${SURFACES.find(s => s[0] === id)[1]} wall`); }
    edits() {
      const {canvas, on} = this;
      canvas.addEventListener('pointerdown', e => {
        if (e.button || DAW.forMenu(e) || !this.room) return;
        const [x, y] = this.point(e), q = this.hit(x, y), p = this.room.params;
        if (!q) return;
        canvas.setPointerCapture(e.pointerId);
        if (q.key !== undefined) on.choose(q.key);
        this.drag = {...q, x, y, moved: false, was: q.key !== undefined ? {...this.room.place(q.key)} : {x: p.micX, y: p.micY, width: p.width, depth: p.depth}, by: [0, 0]};
      });
      canvas.addEventListener('pointermove', e => {
        const d = this.drag, [x, y] = this.point(e);
        if (!d) { const q = this.room && this.hit(x, y); canvas.style.cursor = !q ? '' : q.wall ? q.handle ? /left|right/.test(q.wall) ? 'ew-resize' : 'ns-resize' : 'pointer' : 'grab'; return; }
        const k = e.shiftKey ? .2 : 1, {room, scale} = this, p = room.params;
        d.by[0] += (x - d.x) * k; d.by[1] += (y - d.y) * k; d.x = x; d.y = y;
        if (!d.moved && Math.hypot(...d.by) < 3) return;
        if (d.wall && !d.handle) return;
        if (!d.moved) { d.moved = true; on.begin(''); canvas.style.cursor = d.wall ? canvas.style.cursor : 'grabbing'; }
        const [dx, dy] = d.by;
        if (d.face) { const at = room.at(d.key), to = Math.atan2(y - this.y0 - at.y * scale, x - this.x0 - at.x * scale) / RAD + 90; room.setPlace(d.key, {turn: Math.round((to + 360) % 360)}); }
        else if (d.key !== undefined) room.setPlace(d.key, {x: d.was.x + dx / scale / p.width, y: d.was.y + dy / scale / p.depth});
        else if (d.mics) { room.params.micX = clamp(d.was.x + dx / scale / p.width, 0, 1); room.set('micY', clamp(d.was.y + dy / scale / p.depth, 0, 1)); }
        else { const wide = d.wall === 'left' || d.wall === 'right', id = wide ? 'width' : 'depth', out = (wide ? dx : dy) * (d.wall === 'left' || d.wall === 'front' ? -2 : 2) / scale, s = setting(id); room.set(id, Math.round(clamp(d.was[id] + out, s.min, s.max) * 10) / 10); } // the room stays in the middle, so the other wall goes along
        on.changed();
      });
      const end = e => { const d = this.drag; this.drag = null; if (d?.wall && !d.moved && e.type === 'pointerup') this.materials(e, d.wall); };
      for (const n of ['pointerup', 'pointercancel']) canvas.addEventListener(n, end);
      canvas.addEventListener('dblclick', e => { // it faces the microphones again
        const q = this.room && this.hit(...this.point(e));
        if (q?.key === undefined) return;
        on.begin(''); this.aim(q.key); on.changed();
      });
      canvas.addEventListener('contextmenu', e => { const q = this.room && this.hit(...this.point(e)), s = q?.key !== undefined && this.sounds.find(s => s.key === q.key)?.strip; if (s) { e.preventDefault(); on.menu?.(s, e); } else if (q?.wall) this.materials(e, q.wall); });
      canvas.addEventListener('keydown', e => {
        const side = {ArrowRight: 1, ArrowLeft: -1}[e.key] ?? 0, deep = {ArrowDown: 1, ArrowUp: -1}[e.key] ?? 0, {now, room} = this;
        if (!now || (!side && !deep) || e.metaKey || e.ctrlKey) return;
        e.preventDefault(); e.stopPropagation();
        const p = room.params, by = e.shiftKey ? .02 : .1, place = room.place(now.key);
        on.begin('room ' + (e.altKey ? 'turn ' : 'move ') + now.key);
        room.setPlace(now.key, e.altKey ? {turn: (place.turn + (side || deep) * 5 + 360) % 360} : {x: place.x + side * by / p.width, y: place.y + deep * by / p.depth});
        on.changed();
      });
    }
    /* Turns a sound to the microphones. */
    aim(key) { const {room} = this, p = room.params, a = room.at(key); room.setPlace(key, {turn: Math.round((Math.atan2(p.micX * p.width - a.x, a.y - p.micY * p.depth) / RAD + 360) % 360)}); }
  }

  /* Knobs and choices for settings of whichever Room `get` gives. */
  const controlsFor = (get, touch, done) => ({
    knob: (id, more) => DAW.knob({group: 'Room', ...setting(id), ...more}, () => get()?.params[id] ?? setting(id).def, v => { touch('room ' + id); get().set(id, v); done(); }),
    choice: (id, more) => DAW.choice({group: 'Room', ...setting(id), ...more}, () => get()?.params[id], v => { touch(''); get().set(id, v); done(); }),
    pick: (id, label) => { const el = h('select', {'aria-label': label, onchange: () => { touch(''); get().set(id, el.value); el.blur(); done(); }}, setting(id).options.map(([v, t]) => h('option', {value: v}, t))); el.sync = () => { el.value = get()?.params[id]; }; return el; }
  });

  // ---------- the module in Mix
  class RoomView {
    constructor(on) {
      Object.assign(this, {on, picked: null, id: null, ink: '#fff', color: '#5b5e69'});
      this.plot = h('div', {className: 'room-plot'});
      this.plan = new RoomPlan(this.plot, {begin: k => on.begin(k), changed: () => this.done(), chosen: () => this.picked, choose: k => this.choose(k), menu: (s, e) => on.map.menu(s, e)});
      this.tray = h('div', {className: 'room-tray'});
      this.times = h('canvas', {role: 'img', 'aria-label': 'When each reflection arrives'}); this.head = h('h3');
      this.aside = h('aside', {className: 'mix-aside'}, this.head, h('div', {className: 'room-times'}, this.times));
      this.start = h('div', {className: 'room-start'}, h('p', {}, 'Put sounds and microphones in a room, and where they stand becomes the reverb.'), this.add = h('button', {type: 'button', onclick: () => this.make()}, 'Add a Room'), this.adds = h('p'));
      this.el = h('div', {className: 'room mix-fill'}, h('div', {className: 'room-main'}, this.tray, this.plot), this.aside, this.start);
      this.panel = h('div', {className: 'mix-panel room-panel'});
      this.build();
    }
    get all() { return roomsOf(this.on.engine); }
    get it() { const {all} = this; return all.find(x => x.room.id === this.id) ?? all.find(x => x.chain.fx) ?? all[0] ?? null; }
    get room() { return this.it?.room; }
    show(what) { if (what) this.id = what.id; this.seen = undefined; this.sync(); }
    hide() { this.plan.drag = null; }
    done() { this.on.changed(); this.look(); }
    choose(key) { this.picked = key; const s = this.plan.sounds.find(s => s.key === key); if (s && s.strip !== this.on.engine.main) this.on.select(s.strip); this.look(); }
    /* An effects bus with a Room, and a send to it from the selected track. */
    make() {
      const s = this.on.selected(), {project} = this.on;
      this.on.edit(() => { const b = project.addEffectsBus('room', s && s.type !== 'bus' ? [s] : []); this.id = b.effects[0].id; });
      this.picked = s?.id ?? null;
      this.sync();
    }
    /* Tracks that could stand in it and do not. */
    get outside() { const {it} = this; return it?.chain.fx ? this.on.project.channels.filter(c => !c.sendTo(it.chain.id) && this.on.engine.canSend(c, it.chain.id)) : []; }
    bring(c, place) {
      const {chain, room} = this.it;
      this.on.edit(() => { this.on.project.addSend(c, chain.id); if (place) { room.setPlace(c.id, place); this.plan.aim(c.id); } });
      this.choose(c.id);
    }
    takeOut() {
      const {it} = this, s = this.plan.now?.strip;
      if (!s || !it.chain.fx) return;
      this.on.edit(() => s.setSends(s.sends.filter(x => x.to !== it.chain.id)));
      this.picked = null; this.look();
    }

    build() {
      const {knob, choice, pick} = controlsFor(() => this.room, k => this.on.begin(k), () => this.done()), send = () => { const {now} = this.plan, id = this.it?.chain.id; return now?.key ? now.strip.sends.find(x => x.to === id) : null; };
      const place = (id, p) => DAW.knob({group: 'Sound', id, ...p}, () => this.plan.now ? this.room.place(this.plan.now.key)[id] : p.def, v => { const {now} = this.plan; if (!now) return; this.on.begin(`room ${id} ${now.key}`); this.room.setPlace(now.key, {[id]: v}); this.done(); });
      this.which = h('select', {'aria-label': 'Room to show', onchange: () => { this.id = this.which.value; this.picked = null; this.which.blur(); this.sync(); }});
      this.preset = h('div', {className: 'room-preset'});
      this.rings = h('p');
      this.sizes = ['width', 'depth', 'height', 'decay', 'scatter', 'air'].map(id => knob(id));
      this.walls = ['front', 'back', 'left', 'right', 'ceiling', 'floor'].map(id => pick(id, setting(id).label));
      this.setup = choice('setup'); this.pattern = choice('pattern');
      this.pairs = [knob('spread'), knob('micZ'), knob('angle'), knob('turn')];
      this.kind = DAW.choice({id: 'kind', label: 'Kind', group: 'Kind', options: Object.entries(KINDS).map(([k, [text]]) => [k, text])}, () => this.plan.now && this.room.place(this.plan.now.key).kind, v => { const {now} = this.plan; this.on.begin(''); this.room.setPlace(now.key, {kind: v}); this.done(); });
      this.send = DAW.knob({...DAW.SEND, group: 'Sound', label: 'Send', short: 'Send'}, () => send()?.level ?? DAW.SEND.def, v => { send()?.set({level: v}); this.done(); });
      this.mine = [place('turn', {label: 'Facing', def: 180, min: 0, max: 360, unit: '°'}), place('z', {label: 'Height', def: 1.5, min: .1, max: 20, curve: 'log', unit: 'm'})];
      this.far = h('p'); this.title = h('h3');
      this.out = h('button', {type: 'button', onclick: () => this.takeOut()}, 'Take out');
      this.turned = h('button', {type: 'button', onclick: () => { this.on.begin(''); this.plan.aim(this.plan.now.key); this.done(); }}, 'Face the mics');
      this.direct = choice('direct'); this.backs = ['early', 'tail', 'level', 'mix'].map(id => knob(id));
      this.solo = h('button', {type: 'button', onclick: () => { const {chain} = this.it; chain.setStrip({solo: !chain.strip.solo}); this.done(); }}, 'Listen to the room alone');
      this.all_ = [...this.sizes, ...this.walls, this.setup, this.pattern, ...this.pairs, this.direct, ...this.backs];
      this.sound = h('section', {className: 'room-sound'}, this.title, this.kind, h('div', {className: 'way-knobs'}, this.send, this.mine), this.far, h('div', {className: 'mix-row'}, this.turned, this.out));
      this.panel.append(
        h('section', {}, h('div', {className: 'mix-row'}, this.which, this.preset), h('div', {className: 'room-six'}, this.sizes), this.rings),
        h('section', {}, h('h3', {}, 'Surfaces'), ...this.walls.map((el, i) => h('label', {className: 'mix-line'}, h('span', {}, setting(['front', 'back', 'left', 'right', 'ceiling', 'floor'][i]).label), el))),
        h('section', {}, h('h3', {}, 'Mics'), this.setup, this.pattern, h('div', {className: 'way-knobs'}, this.pairs)),
        this.sound,
        h('section', {}, h('h3', {}, 'What comes back'), this.direct, h('div', {className: 'way-knobs'}, this.backs), this.solo));
    }
    /* The project changed, or what is selected. */
    sync() {
      const {it, all} = this, now = this.on.selected();
      this.plan.room = it?.room ?? null; this.plan.chain = it?.chain ?? null; this.id = it?.room.id ?? null;
      this.start.hidden = !!it; this.panel.inert = !it; this.panel.classList.toggle('idle', !it);
      this.el.firstChild.hidden = this.aside.hidden = !it;
      if (!it) { const s = now && now.type !== 'bus' ? now : null; this.adds.textContent = s ? `This makes an effects bus with a Room on it, and sends ${s.name} there.` : 'This makes an effects bus with a Room on it. Then bring tracks in.'; return; }
      if (now !== this.seen) { this.seen = now; const mine = this.plan.sounds.find(s => s.strip === now); if (mine) this.picked = mine.key; }
      this.which.replaceChildren(...all.map(({room, chain}) => h('option', {value: room.id}, chain.name))); this.which.value = it.room.id; this.which.hidden = all.length < 2;
      if (this.made !== it.room) { this.made = it.room; this.chooser = DAW.presetChoice(it.room, {touch: k => this.on.begin(k), changed: () => this.on.changed()}, () => this.look()); this.preset.replaceChildren(this.chooser); }
      const out = this.outside, key = out.map(c => c.id + c.name + c.color).join() + it.chain.fx;
      if (key !== this.had) {
        this.had = key;
        this.tray.replaceChildren(...out.length ? [h('span', {}, 'Bring in'), ...out.map(c => { const b = h('button', {type: 'button', onclick: () => { if (!this.dragged) this.bring(c); }}, `+ ${c.name}`); b.style.setProperty('--a', DAW.glow(c)); this.carry(b, c); return b; })] : []);
      }
      this.tray.hidden = !out.length;
      this.look();
    }
    /* A track can also be dragged to its place. */
    carry(b, c) {
      let from = null;
      b.addEventListener('pointerdown', e => { if (e.button) return; from = [e.clientX, e.clientY]; this.dragged = false; b.setPointerCapture(e.pointerId); });
      b.addEventListener('pointermove', e => { if (!from) return; const [dx, dy] = [e.clientX - from[0], e.clientY - from[1]]; if (!this.dragged && Math.hypot(dx, dy) < 5) return; this.dragged = true; this.tray.classList.add('carries'); b.style.transform = `translate(${dx}px,${dy}px)`; });
      b.addEventListener('pointerup', e => { if (!from) return; from = null; b.style.transform = ''; this.tray.classList.remove('carries'); if (!this.dragged) return; const at = this.plan.share(...this.plan.point(e)); if (at.inside) this.bring(c, {x: at.x, y: at.y}); setTimeout(() => { this.dragged = false; }); });
      b.addEventListener('pointercancel', () => { from = null; b.style.transform = ''; this.tray.classList.remove('carries'); this.dragged = false; });
    }
    look() {
      const {it} = this;
      if (!it) return;
      const {room, chain} = it, {now} = this.plan;
      for (const c of this.all_) c.sync();
      this.chooser?.sync();
      this.backs[3].hidden = !!chain.fx;
      const t = room.decays; this.rings.textContent = `Rings for ${DAW.format({unit: 's'}, (t[2] + t[3] + t[4]) / 3)}, lows ${DAW.format({unit: 's'}, t[0])}.`;
      this.title.textContent = now ? now.name : 'No sound picked';
      for (const el of [this.kind, this.far, this.turned, ...this.mine]) el.hidden = !now;
      this.send.hidden = this.out.hidden = !now?.key;
      if (now) {
        const {kind} = room.place(now.key), {far} = room.at(now.key);
        for (const c of [this.kind, this.send, ...this.mine]) c.sync();
        this.mine[0].hidden = this.turned.hidden = kind === 'omni';
        this.far.textContent = `${meters(far)} from the mics. Arrives after ${Math.round(far / .343)} ms.`;
      }
      this.solo.hidden = !chain.fx; this.solo.setAttribute('aria-pressed', !!chain.strip?.solo);
      this.head.textContent = now ? `${now.name} at the mics` : 'At the mics';
      this.stale = true;
    }
    frame() {
      const {room} = this.plan;
      if (!room) return;
      const key = JSON.stringify(room.params); // automation turns things too
      if (key !== this.known && performance.now() - (this.at ?? 0) > 90) { this.known = key; this.at = performance.now(); this.look(); }
      this.plan.frame(); this.arrivals();
    }
    /* What arrives at the microphones, from top to bottom in milliseconds. */
    arrivals() {
      const {times: c, plan: {room, now}} = this, W = c.clientWidth, H = c.clientHeight, k = devicePixelRatio;
      if (!W || !H) return;
      const key = now ? JSON.stringify([room.params, room.place(now.key), now.strip.color, W, H, k]) : `${W} ${H}`;
      if (key === this.drawn) return;
      this.drawn = key;
      c.width = Math.round(W * k); c.height = Math.round(H * k);
      const g = c.getContext('2d'), LONG = .09, X = 42, y = t => 8 + t / LONG * (H - 14);
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H); g.font = font(11, 500); g.textAlign = 'right';
      for (let ms = 0; ms <= 80; ms += H > 170 ? 20 : 40) { g.fillStyle = '#ffffff22'; g.fillRect(X, Math.round(y(ms / 1000)), W - X - 2, 1); g.fillStyle = '#c9c7d4'; g.fillText(ms ? `${ms} ms` : '0', X - 6, y(ms / 1000) + 4); }
      if (!now) return;
      const all = room.echoes(now.key), top = Math.max(...all.map(e => e.level), 1e-6), color = DAW.glow(now.strip);
      for (const e of all.filter(e => e.t < LONG).sort((a, b) => b.times - a.times)) {
        const w = clamp((20 * Math.log10(e.level / top) + 42) / 42, 0, 1) * (W - X - 4);
        if (w < 1) continue;
        g.globalAlpha = e.times > 1 ? .55 : 1; g.fillStyle = !e.times ? '#fff' : e.times === 1 ? color : '#a7a4b5';
        if (!e.times && room.params.direct === 'off') { g.globalAlpha = .7; for (let x = 0; x < w; x += 6) g.fillRect(X + x, y(e.t) - 1, 3, 2.5); } else g.fillRect(X, y(e.t) - 1, w, e.times > 1 ? 1.4 : 2.6);
      }
      g.globalAlpha = 1;
    }
  }
  DAW.Mix.register({id: 'room', label: 'Room', make: on => new RoomView(on)});
  DAW.Mix.modules.splice(1, 0, ...DAW.Mix.modules.splice(DAW.Mix.modules.findIndex(m => m.id === 'room'), 1)); // beside the Field

  // ---------- in the Effects view: the plan, and the knobs for the room as a whole
  DAW.effectViews.room = (room, host) => {
    let key = [...room.sounds.keys()][0] ?? '';
    const plot = h('div', {className: 'plot'}), chain = () => DAW.engine.chains.find(c => c.effects.includes(room)), done = () => { host.changed(); sync(); };
    const plan = new RoomPlan(plot, {begin: k => host.touch(k), changed: done, chosen: () => key, choose: k => { key = k; }});
    const {knob, choice} = controlsFor(() => room, k => host.touch(k), done), preset = DAW.presetChoice(room, host, () => sync()), direct = choice('direct');
    const knobs = ['width', 'depth', 'height', 'decay', 'scatter', 'air', 'early', 'tail', 'level', 'mix'].map(id => knob(id));
    const more = h('button', {type: 'button', onclick: () => DAW.Mix.open('room', room)}, 'Open in Mix');
    const el = h('div', {className: 'eq'}, h('div', {className: 'tools'}, preset, direct, more), plot, h('div', {className: 'side'}, h('div', {className: 'knobs many'}, knobs), h('p', {className: 'mix-hint'}, 'Drag sounds, microphones and walls. Click a wall to choose what it is made of. The rest is in Mix, under Room.')));
    function sync() { for (const c of [...knobs, preset, direct]) c.sync(); plan.room = room; plan.chain = chain(); more.hidden = !!DAW.mastering?.on; el.classList.toggle('bypassed', !room.on); }
    sync();
    return {el, sync, frame: () => plan.frame(), close() {}};
  };
}
