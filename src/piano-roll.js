'use strict';
/* The piano roll: the notes of one block, on the track's own color. One canvas draws the ruler, the
   keys and the grid; an empty sheet behind it gives the scrollbars. Times on screen are project times. */
{
  const {h, clamp, noteName} = DAW, KEYS = 46, TOP = 19, INK = '#17161c', {FONT} = DAW;
  const BLACK = [1, 3, 6, 8, 10], isBlack = n => BLACK.includes(n % 12);

  DAW.PianoRoll = class {
    /* on: {snapping(), changed(), create(), key(height), say(text), frozen(channel), menu(event, place)}; `frozen` makes what to show for a frozen channel, and `changed` comes when the selected notes change. */
    constructor(el, project, transport, on) {
      Object.assign(this, {el, project, transport, on, id: null, pps: 60, key: 12, picked: new Set(), active: false, dirty: true, velocity: 100});
      this.title = h('h2'); this.track = h('span', {className: 'on-track'});
      this.part = h('select', {onchange: () => { this.part.blur(); this.setPart(this.part.value); }});
      this.partBox = h('label', {className: 'key'}, 'Instrument', this.part);
      this.loud = h('input', {type: 'range', min: 1, max: 127, 'aria-label': 'Velocity', oninput: () => this.setVelocity(+this.loud.value), onchange: () => { if (this.was) { this.was = null; project.changed(); } }});
      this.loudness = h('output');
      const zoom = (label, icon, input) => h('label', {className: 'zoom', 'aria-label': label}, DAW.icon(icon), input);
      this.wide = DAW.slider('Zoom notes horizontally', 4, 1200, () => this.pps, v => this.zoom(v));
      this.high = DAW.slider('Zoom notes vertically', 5, 30, () => this.key, v => this.setKey(v));
      this.canvas = h('canvas', {tabIndex: 0, role: 'application', 'aria-label': 'Piano roll. Arrow keys move the selected notes.'});
      this.sheet = h('div', {className: 'roll-sheet'}, this.canvas);
      this.scroller = h('div', {className: 'roll-scroll'}, this.sheet);
      this.bar = h('div', {className: 'tools'}, h('div', {className: 'roll-name'}, this.title, this.track), this.partBox,
        h('label', {className: 'key'}, 'Velocity', this.loud, this.loudness),
        h('p', {className: 'tip'}, 'Double-click to add a note, drag its end to change its length'), zoom('Zoom notes horizontally', 'wide', this.wide), zoom('Zoom notes vertically', 'high', this.high));
      this.empty = h('div', {className: 'none'});
      el.append(this.bar, this.scroller, this.empty);
      this.scroller.addEventListener('scroll', () => { this.dirty = true; });
      this.scroller.addEventListener('wheel', e => {
        if (!e.ctrlKey && !e.metaKey && !e.altKey) return;
        e.preventDefault();
        if (e.altKey) this.setKey(this.key * Math.exp(-e.deltaY * .006), e.clientY); else this.zoom(this.pps * Math.exp(-e.deltaY * .008), e.clientX);
      }, {passive: false});
      new ResizeObserver(() => this.layout()).observe(this.scroller);
      addEventListener('pointerdown', e => { const was = this.active; this.active = el.contains(e.target) || (this.active && !!e.target.closest?.('header')); if (was !== this.active) on.changed(); }, true);
      this.pointing();
      this.canvas.addEventListener('keydown', e => this.typed(e));
      this.canvas.addEventListener('focus', () => { if (!this.active) { this.active = true; on.changed(); } });
    }

    // ---------- the block on show
    get found() { return this.id ? this.project.find(this.id) : null; }
    get clip() { return this.found?.clip; }
    /* Shows a block, or with null says there is none on `channel`. */
    show(clip, channel, drum = null) {
      const turned = drum !== this.drum;
      this.drum = drum; // a single drum: only its notes are in full color, and new ones are its own
      const fresh = clip && clip.id !== this.id;
      this.id = clip?.id ?? null;
      this.bar.hidden = this.scroller.hidden = !clip;
      this.empty.hidden = !!clip;
      if (!clip) {
        this.picked.clear();
        this.empty.replaceChildren(...!channel ? [] : channel.frozen ? [this.on.frozen(channel)] : channel.type === 'audio' ? [h('p', {}, `${channel.name} plays audio files, so it has no notes to show.`)]
          : [h('p', {}, `${channel.name} has no note blocks yet.`), h('button', {type: 'button', className: 'main', onclick: () => this.on.create()}, 'Add one at the playhead')]);
        return;
      }
      this.el.dataset.type = channel.type;
      DAW.tint(this.el, drum ?? channel);
      this.sync();
      if (fresh || turned && drum) { this.picked.clear(); this.fit(); this.sync(); }
    }
    sync() {
      const {clip, channel} = this.found ?? {};
      if (!clip) return;
      const notes = new Set(clip.notes), parts = channel.type === 'midi' && channel.source.parts.length > 1 ? channel.source.parts : null;
      for (const n of this.picked) if (!notes.has(n)) this.picked.delete(n);
      this.title.textContent = clip.name;
      this.track.textContent = this.drum ? `${channel.name}: ${this.drum.name}` : channel.name;
      this.partBox.hidden = !parts;
      if (parts) {
        const used = new Set([...this.picked].map(n => channel.source.part(n).id));
        this.part.replaceChildren(...used.size > 1 ? [h('option', {value: ''}, 'Several')] : [], ...parts.map(p => h('option', {value: p.id}, p.name || p.preset)));
        this.part.value = used.size > 1 ? '' : used.size ? [...used][0] : channel.source.current.id;
      }
      const v = this.picked.size ? Math.round([...this.picked].reduce((s, n) => s + n.vel, 0) / this.picked.size) : this.velocity;
      if (!this.was) this.loud.value = v;
      this.loudness.textContent = v;
      this.layout();
    }
    pick(notes) { this.picked = new Set(notes); this.sync(); this.on.changed(); }

    // ---------- geometry
    get view() { return Math.max(40, this.scroller.clientWidth - KEYS); }
    layout() {
      const {clip} = this;
      if (!clip) return;
      this.sheet.style.width = KEYS + Math.ceil(clip.length * this.pps) + 24 + 'px';
      this.sheet.style.height = TOP + 128 * this.key + 'px';
      this.wide.sync(); this.high.sync();
      this.dirty = true;
    }
    fit() {
      const {clip} = this, seen = this.visible.map(n => n.note), mid = this.drum ? this.drum.pad.note : seen.length ? (Math.min(...seen) + Math.max(...seen)) / 2 : 60;
      this.pps = clamp((this.view - 24) / clip.length, 4, 1200);
      this.layout();
      this.scroller.scrollLeft = 0;
      this.scroller.scrollTop = (127.5 - mid) * this.key - (this.scroller.clientHeight - TOP) / 2;
    }
    zoom(pps, clientX) {
      const left = this.scroller.getBoundingClientRect().left + KEYS, x = clientX === undefined ? this.view / 2 : clientX - left, at = (this.scroller.scrollLeft + x) / this.pps;
      this.pps = clamp(pps, 4, 1200);
      this.layout();
      this.scroller.scrollLeft = at * this.pps - x;
    }
    setKey(v, clientY) {
      const {scroller: s} = this, y = clientY === undefined ? (s.clientHeight - TOP) / 2 : clientY - s.getBoundingClientRect().top - TOP, at = (s.scrollTop + y) / this.key;
      this.key = clamp(v, 5, 30);
      this.layout();
      s.scrollTop = at * this.key - y;
      this.on.key(this.key);
    }
    /* Notes inside the part of the block that the timeline shows. */
    get visible() { const k = this.clip; return k ? k.notes.filter(n => n.t >= k.offset - 1e-6 && n.t < k.offset + k.length) : []; }
    x(t) { return KEYS + (t - this.clip.offset) * this.pps - this.scroller.scrollLeft; } // t: time inside the block
    y(note) { return TOP + (127 - note) * this.key - this.scroller.scrollTop; }
    at(e) {
      const r = this.canvas.getBoundingClientRect(), x = e.clientX - r.left, y = e.clientY - r.top;
      return {x, y, t: (x - KEYS + this.scroller.scrollLeft) / this.pps + this.clip.offset, note: clamp(127 - Math.floor((y - TOP + this.scroller.scrollTop) / this.key), 0, 127)};
    }
    box(n) { const k = this.clip, x = this.x(n.t); return {x, y: this.y(n.note), w: Math.max(4, Math.min(n.d, k.offset + k.length - n.t) * this.pps), h: this.key}; }
    hit({x, y}) {
      const n = this.visible.findLast(n => { const b = this.box(n); return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; });
      if (!n) return null;
      const b = this.box(n);
      return {n, end: x > b.x + b.w - Math.min(7, b.w / 3)};
    }
    get step() { const {meter} = this.project; return meter.step(meter.spanAt(this.clip.start), 10 / this.pps); }
    /* Snaps a time inside the block to the project's grid. */
    snap(t, e, round) {
      if (!this.on.snapping() || e?.metaKey || e?.ctrlKey) return t;
      const k = this.clip, shift = k.start - k.offset;
      return this.project.meter.snap(t + shift, 10 / this.pps, round) - shift;
    }

    // ---------- changes
    keepInside(n) { const k = this.clip; n.t = clamp(n.t, k.offset, k.offset + k.length - .02); n.note = clamp(n.note, 0, 127); }
    remove() {
      const {clip, picked} = this;
      if (clip && picked.size) this.project.edit(() => { clip.notes = clip.notes.filter(n => !picked.has(n)); });
    }
    selectAll() { this.pick(this.visible); }
    /* The selected notes, for the clipboard: `at` is where the first one was in its block, and the rest are timed from it. */
    copy() {
      const list = [...this.picked].sort((a, b) => a.t - b.t);
      return list.length ? {at: list[0].t - this.clip.offset, notes: list.map(n => ({...structuredClone(n), t: n.t - list[0].t}))} : null;
    }
    /* Adds copied notes at the playhead, or where they were in their own block when the playhead is not over this one. */
    paste({at, notes}, time = this.transport.heard) {
      const {clip, found: {channel}} = this, own = new Set((channel.type === 'midi' && channel.source.parts.length > 1 ? channel.source.parts : []).map(p => p.id));
      const over = time >= clip.start && time < clip.start + clip.length - .01, from = clip.offset + (over ? time - clip.start : at);
      const list = notes.map(({v, ...n}) => ({...structuredClone(n), t: from + n.t, ...(own.has(v) ? {v} : channel.source.stamp?.())})).filter(n => n.t < clip.offset + clip.length - .01);
      if (!list.length) { this.on.say('There is no room for these notes in this block. Drag its end on the timeline to make it longer.'); return; }
      this.project.edit(() => clip.notes.push(...list));
      this.pick(list);
      if (over && !this.transport.playing) this.transport.seek(Math.min(clip.start + clip.length, time + Math.max(...notes.map(n => n.t + n.d))));
      if (list.length < notes.length) this.on.say(`${notes.length - list.length} of the notes did not fit in this block.`);
    }
    /* Copies the selected notes to the next free stretch of the grid after them. */
    duplicate() {
      const {clip} = this, from = [...this.picked];
      if (!from.length) return;
      const first = Math.min(...from.map(n => n.t)), last = Math.max(...from.map(n => n.t + n.d)), by = Math.max(this.step, Math.ceil((last - first) / this.step - .1) * this.step);
      const copies = from.map(n => ({...structuredClone(n), t: n.t + by})).filter(n => n.t < clip.offset + clip.length - .01);
      if (!copies.length) { this.on.say('There is no room after them in this block. Drag its end on the timeline to make it longer.'); return; }
      this.project.edit(() => clip.notes.push(...copies));
      this.pick(copies);
    }
    setPart(id) {
      const {channel} = this.found;
      if (!id) return;
      if (this.picked.size) this.project.edit(() => { for (const n of this.picked) n.v = id; });
      else { channel.source.now = id; this.project.changed(); }
    }
    setVelocity(v) {
      if (!this.picked.size) { this.velocity = v; this.loudness.textContent = v; return; }
      if (!this.was) { this.project.mark(); this.was = {from: this.loudness.textContent, all: new Map([...this.picked].map(n => [n, n.vel]))}; }
      for (const [n, vel] of this.was.all) n.vel = clamp(vel + v - this.was.from, 1, 127); // several keep their differences
      this.loudness.textContent = v;
      this.dirty = true;
    }
    sound(note, vel, how) {
      this.hush();
      const s = this.found?.channel.source;
      if (!s) return;
      s.noteOn(note, vel, undefined, how);
      this.sounding = {s, note, how};
      this.dirty = true;
    }
    hush() { const d = this.sounding; this.sounding = null; if (d) { d.s.noteOff(d.note, undefined, d.how); this.dirty = true; } }
    how(n) { return n.v ? {v: n.v} : {}; }

    pointing() {
      const {canvas, project} = this;
      let d = null;
      canvas.addEventListener('pointerdown', e => {
        if (DAW.forMenu(e) && this.clip) { const got = this.hit(this.at(e)); if (got && !this.picked.has(got.n)) this.pick([got.n]); return; }
        if (e.button || !this.clip) return;
        canvas.setPointerCapture(e.pointerId);
        canvas.focus({preventScroll: true});
        e.preventDefault();
        const p = this.at(e);
        if (p.y < TOP) { if (p.x >= KEYS) { d = {kind: 'head'}; this.seek(p.t); } return; }
        if (p.x < KEYS) { d = {kind: 'keys', note: p.note}; this.sound(p.note, this.velocity); return; }
        const got = this.hit(p);
        if (!got) { d = {kind: 'area', from: p, to: p, had: e.shiftKey || e.metaKey ? [...this.picked] : [], moved: false}; return; }
        const {n, end} = got;
        if (e.shiftKey || e.metaKey) { const s = new Set(this.picked); if (!s.delete(n)) s.add(n); this.pick(s); }
        else if (!this.picked.has(n)) this.pick([n]);
        if (!this.picked.has(n)) return;
        d = {kind: end ? 'size' : 'move', n, from: p, note: n.note, was: new Map([...this.picked].map(n => [n, {...n}])), moved: false, x: e.clientX, y: e.clientY, alone: !e.shiftKey && !e.metaKey};
        this.sound(n.note, n.vel, this.how(n));
      });
      canvas.addEventListener('pointermove', e => {
        if (!this.clip) return;
        const p = this.at(e);
        if (!d) { canvas.style.cursor = p.y < TOP ? 'text' : p.x < KEYS ? 'pointer' : (g => !g ? 'default' : g.end ? 'ew-resize' : 'grab')(this.hit(p)); return; }
        if (d.kind === 'head') { this.seek(p.t); return; }
        if (d.kind === 'keys') { if (p.note !== d.note) { d.note = p.note; this.sound(p.note, this.velocity); } return; }
        if (d.kind === 'area') {
          if (!d.moved && Math.hypot(p.x - d.from.x, p.y - d.from.y) < 4) return;
          d.moved = true; d.to = p; this.nudge(e);
          const [t0, t1] = [d.from.t, p.t].sort((a, b) => a - b), [n0, n1] = [d.from.note, p.note].sort((a, b) => a - b);
          this.area = {t0, t1, n0, n1};
          this.pick([...d.had, ...this.visible.filter(n => n.t < t1 && n.t + n.d > t0 && n.note >= n0 && n.note <= n1)]);
          return;
        }
        if (!d.moved && Math.hypot(e.clientX - d.x, e.clientY - d.y) < 3) return;
        if (!d.moved) { d.moved = true; project.mark(); }
        this.nudge(e);
        const own = d.was.get(d.n), k = this.clip, all = [...d.was];
        if (d.kind === 'size') {
          const by = Math.max(this.snap(own.t + own.d + p.t - d.from.t, e) - own.t, .02) - own.d;
          for (const [n, w] of all) n.d = Math.max(.02, Math.min(w.d + by, k.offset + k.length - w.t));
          this.length = d.n.d;
        } else {
          // the whole selection stops at the edges, so its shape is kept
          let by = this.snap(own.t + p.t - d.from.t, e) - own.t, up = p.note - d.from.note;
          by = clamp(by, k.offset - Math.min(...all.map(([, w]) => w.t)), k.offset + k.length - .02 - Math.max(...all.map(([, w]) => w.t)));
          up = clamp(up, -Math.min(...all.map(([, w]) => w.note)), 127 - Math.max(...all.map(([, w]) => w.note)));
          for (const [n, w] of all) { n.t = w.t + by; n.note = w.note + up; }
          if (d.n.note !== d.note) { d.note = d.n.note; this.sound(d.note, d.n.vel, this.how(d.n)); }
        }
        this.dirty = true;
        this.on.dragging();
      });
      const done = e => {
        if (!d) return;
        const was = d;
        d = null; this.area = null;
        this.hush();
        this.dirty = true;
        if (was.kind === 'area' && !was.moved) { if (!was.had.length) this.pick([]); }
        else if (was.moved && was.kind !== 'area') project.changed();
        else if (was.kind === 'move' && was.alone && e.type === 'pointerup' && this.picked.size > 1) this.pick([was.n]);
      };
      canvas.addEventListener('contextmenu', e => { if (this.clip) this.on.menu(e, this.at(e)); });
      canvas.addEventListener('pointerup', done);
      canvas.addEventListener('pointercancel', done);
      canvas.addEventListener('dblclick', e => {
        const p = this.at(e), k = this.clip;
        if (!k || p.x < KEYS || p.y < TOP || this.hit(p) || p.t >= k.offset + k.length) return;
        const {channel} = this.found, t = Math.max(k.offset, this.snap(p.t, e, Math.floor));
        const n = {t, d: Math.min(this.length ?? project.beat, k.offset + k.length - t), note: this.drum?.pad.note ?? p.note, vel: this.velocity, ...channel.source.stamp?.()};
        project.edit(() => k.notes.push(n));
        this.pick([n]);
        this.sound(n.note, n.vel, this.how(n));
        setTimeout(() => this.hush(), 180);
      });
    }
    seek(t) { const k = this.clip; this.transport.seek(k.start + clamp(t - k.offset, 0, k.length)); }
    nudge(e) {
      const r = this.scroller.getBoundingClientRect(), s = this.scroller;
      if (e.clientX > r.right - 10) s.scrollLeft += 16; else if (e.clientX < r.left + KEYS + 6 && e.clientX > r.left) s.scrollLeft -= 16;
      if (e.clientY > r.bottom - 10) s.scrollTop += 10; else if (e.clientY < r.top + TOP + 8) s.scrollTop -= 10;
    }
    typed(e) {
      const side = {ArrowRight: 1, ArrowLeft: -1}[e.key], up = {ArrowUp: 1, ArrowDown: -1}[e.key], {clip} = this;
      if (!clip || (!side && !up) || e.metaKey || e.ctrlKey || e.altKey) return;
      e.preventDefault(); e.stopPropagation();
      if (!this.picked.size) { const first = this.visible.sort((a, b) => a.t - b.t)[0]; if (first) this.pick([first]); return; }
      const all = [...this.picked], g = this.step;
      if (up && all.some(n => n.note + up * (e.shiftKey ? 12 : 1) !== clamp(n.note + up * (e.shiftKey ? 12 : 1), 0, 127))) return;
      if (side && !e.shiftKey && all.some(n => n.t + side * g < clip.offset - 1e-6 || n.t + side * g >= clip.offset + clip.length)) return;
      this.project.edit(() => { for (const n of all) {
        if (up) n.note += up * (e.shiftKey ? 12 : 1);
        else if (e.shiftKey) n.d = Math.max(Math.min(g, .02), Math.min(n.d + side * g, clip.offset + clip.length - n.t));
        else n.t += side * g;
        this.keepInside(n);
      } });
      const n = all[0];
      if (up) { this.sound(n.note, n.vel, this.how(n)); clearTimeout(this.quiet); this.quiet = setTimeout(() => this.hush(), 180); }
      const y = this.y(n.note);
      if (y < TOP || y > this.scroller.clientHeight - this.key) this.scroller.scrollTop += y - this.scroller.clientHeight / 2;
    }

    // ---------- drawing
    frame() {
      const {clip, transport: tr, scroller: s} = this;
      if (!clip) return;
      const at = tr.heard - clip.start, inside = at >= 0 && at <= clip.length;
      if (tr.playing && inside && !this.area) { // follow the playhead, a page at a time
        const x = at * this.pps - s.scrollLeft;
        if (this.wasIn && x > this.view) s.scrollLeft += this.view * .9; else if (this.wasIn && x < 0) s.scrollLeft = at * this.pps - 12;
        this.wasIn = x >= 0 && x <= this.view;
      } else this.wasIn = inside;
      const head = inside ? at : -1;
      if (this.dirty || head !== this.head) { this.dirty = false; this.head = head; this.draw(); }
    }
    draw() {
      const {clip: k, scroller: s, canvas: c, key} = this, {channel} = this.found, W = s.clientWidth, H = s.clientHeight, r = devicePixelRatio;
      if (!W || !H) return;
      if (c.width !== Math.round(W * r) || c.height !== Math.round(H * r)) { c.width = Math.round(W * r); c.height = Math.round(H * r); c.style.width = W + 'px'; c.style.height = H + 'px'; }
      const g = c.getContext('2d'), end = this.x(k.offset + k.length), {meter} = this.project, css = getComputedStyle(this.scroller);
      g.setTransform(r, 0, 0, r, 0, 0);
      const paint = DAW.paint(this.drum ?? channel), own = this.drum?.pad.note;
      g.fillStyle = paint; g.fillRect(0, 0, W, H);
      g.fillStyle = '#ffffff40'; g.fillRect(0, 0, W, H);
      const top = clamp(127 - Math.floor(s.scrollTop / key), 0, 127), low = clamp(127 - Math.ceil((s.scrollTop + H) / key), 0, 127);
      for (let n = low; n <= top; n++) {
        if (isBlack(n)) { g.fillStyle = '#17161c17'; g.fillRect(KEYS, this.y(n), W, key); }
        if (n % 12 === 0 || n % 12 === 5) { g.fillStyle = n % 12 ? '#17161c1c' : '#17161c55'; g.fillRect(KEYS, Math.round(this.y(n) + key) - .5, W, 1); }
      }
      // the grid falls on the project's bars, wherever the block starts
      const from = k.start + s.scrollLeft / this.pps, to = Math.min(from + W / this.pps, k.start + k.length), X = l => this.x(l.t - k.start + k.offset);
      for (const l of meter.lines(from, to, 10 / this.pps)) {
        g.fillStyle = ['#17161c1f', '#17161c40', '#17161c8c'][l.level];
        g.fillRect(Math.round(X(l)), TOP, 1, H);
      }
      const inks = channel.type === 'midi' && channel.source.parts.length > 1 ? new Map(channel.source.parts.map((p, i) => [p.id, DAW.partInk(i)])) : null;
      const first = inks && [...inks.values()][0];
      g.font = `600 ${Math.min(11, key - 2)}px ${FONT}`; g.textBaseline = 'middle';
      const seen = this.visible;
      for (const n of [...seen.filter(n => !this.picked.has(n)), ...seen.filter(n => this.picked.has(n))]) {
        const b = this.box(n), on = this.picked.has(n), ink = inks ? inks.get(n.v) ?? first : INK;
        if (b.x > W || b.x + b.w < KEYS || b.y > H || b.y + b.h < TOP) continue;
        g.beginPath(); g.roundRect(b.x + .5, b.y + .5, Math.max(3, b.w - 1), b.h - 1, Math.min(3, b.h / 3));
        g.fillStyle = on ? '#fff' : ink;
        g.globalAlpha = on ? 1 : own !== undefined && n.note !== own ? .13 : .42 + .58 * n.vel / 127; // softer notes are paler
        g.fill();
        g.globalAlpha = 1;
        if (on) { g.strokeStyle = ink; g.lineWidth = 2; g.stroke(); }
        if (key >= 11 && b.w > 26 && (own === undefined || n.note === own || on)) { g.fillStyle = on ? ink : '#fff'; g.fillText(noteName(n.note), Math.max(b.x, KEYS) + 5, b.y + b.h / 2 + .5); }
      }
      g.fillStyle = '#17161c59'; if (end < W) g.fillRect(end, TOP, W - end, H); // past the end of the block
      if (this.area) {
        const {t0, t1, n0, n1} = this.area, x = this.x(t0), y = this.y(n1);
        g.fillStyle = '#ffffff4d'; g.strokeStyle = INK; g.lineWidth = 1;
        g.beginPath(); g.rect(x, y, (t1 - t0) * this.pps, (n1 - n0 + 1) * key); g.fill(); g.stroke();
      }
      // keys
      g.fillStyle = '#fff'; g.fillRect(0, TOP, KEYS, H);
      for (let n = low; n <= top; n++) {
        const y = this.y(n), held = this.sounding?.note === n;
        if (held) { g.fillStyle = paint; g.fillRect(0, y, KEYS, key); }
        if (isBlack(n)) { g.fillStyle = held ? paint : INK; g.fillRect(0, y, KEYS * .58, key); }
        else if (n % 12 === 0 || n % 12 === 5) { g.fillStyle = '#17161c66'; g.fillRect(0, Math.round(y + key) - .5, KEYS, 1); }
        if (n % 12 === 0 && key >= 7) { g.fillStyle = INK; g.textAlign = 'right'; g.fillText(noteName(n), KEYS - 4, y + key / 2 + .5); g.textAlign = 'left'; }
      }
      g.fillStyle = INK; g.fillRect(KEYS - 1, TOP, 1, H);
      // ruler
      g.fillStyle = css.getPropertyValue('--case-now') || '#dcdde1'; g.fillRect(0, 0, W, TOP);
      g.fillStyle = css.getPropertyValue('--text'); g.font = `500 11px ${FONT}`;
      for (const l of meter.lines(from, to, 40 / this.pps)) {
        const x = X(l), whole = l.level === 2;
        if (x < KEYS - 1 || !l.level) continue;
        g.fillRect(Math.round(x), whole ? 4 : 10, 1, TOP);
        g.fillText(whole ? `${l.bar + 1}` : `${l.bar + 1}.${l.beat + 1}`, x + 4, 10);
      }
      if (this.head >= 0) { const x = this.x(this.head + k.offset); if (x >= KEYS - 1) { g.fillStyle = '#d3222a'; g.fillRect(x - 1, 0, 2, H); } }
      g.textBaseline = 'alphabetic';
    }
  };
}
