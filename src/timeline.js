'use strict';
/* The timeline: a ruler, a row for each channel, and the playhead.
   Each row has one canvas the width of the window that draws what is in view,
   with a plain element over each clip for its label, its handles, focus and dragging.
   Several blocks can be selected: `chosen` has their ids, and `selected` is the one that was taken last. What a
   press on a row does is up to the tool in use, see tools.js. */
{
  const {h, clamp, VOLUME, PAN, Blocks} = DAW, {end} = Blocks, INK = '#17161c';
  const frost = hex => '#' + [1, 3, 5].map(i => Math.round(parseInt(hex.slice(i, i + 2), 16) * .38 + [222, 238, 247][i >> 1] * .62).toString(16).padStart(2, '0')).join(''); // the paint of a frozen track
  /* Where a gain lies in a block `high` tall, and back: +24 dB at the top, −36 dB at the bottom, and 0 dB a little above the middle. */
  const {min: LOW, max: TOP} = Blocks.GAIN, BASE = Blocks.place(LOW), SPAN = Blocks.place(TOP) - BASE, room = high => Math.max(4, high - 26);
  const gainY = (db, high) => { return 21 + (1 - (Blocks.place(clamp(db, LOW, TOP)) - BASE) / SPAN) * room(high); };
  const gainAt = (y, high) => { return Math.abs(y - gainY(0, high)) < 1 ? 0 : clamp(Blocks.from((1 - (y - 21) / room(high)) * SPAN + BASE), LOW, TOP); };
  const LABEL = 16; // height kept clear for the clip's name
  const DRUM = 28;  // height of the row of a single drum, with its line

  DAW.Timeline = class {
    /* on: {select(channel), source(channel, type), freeze(channel), selected(), clip(), loop(on), effects(), save(), snapping(),
       close(channel), open(clip), fold(open), dye(channel, event), menu(kind, what, event), folded(channel), place(strip, to) for another place in the list, pattern(clip) to open a drum pattern in Play} */
    constructor(project, transport, on) {
      Object.assign(this, {project, transport, on, pps: 40, row: 66, selected: null, chosen: new Set(), marked: new Set(), dirty: true});
      const $ = id => document.getElementById(id);
      this.scroller = $('scroller'); this.sheet = $('sheet'); this.ruler = $('ruler'); this.rowsEl = $('rows'); this.head = $('playhead');
      this.rulerCanvas = this.ruler.querySelector('canvas');
      this.rows = new Map(); this.drums = new Map();
      this.scroller.addEventListener('scroll', () => { this.dirty = true; });
      new ResizeObserver(() => this.layout()).observe(this.scroller);
      this.scroller.addEventListener('wheel', e => {
        if (!e.ctrlKey && !e.metaKey && !e.altKey) return; // a trackpad pinch arrives as Control and wheel
        e.preventDefault();
        if (e.altKey && Math.abs(e.deltaY) >= Math.abs(e.deltaX)) { this.zoomRows(this.row * Math.exp(-e.deltaY * .006), e.clientY); return; }
        if (e.altKey) { this.zoom(this.pps * Math.exp(-e.deltaX * .008), e.clientX); return; }
        this.zoom(this.pps * Math.exp(-e.deltaY * .008), e.clientX);
      }, {passive: false});
      this.strip = $('loopstrip'); this.loopEl = $('loop');
      /* A line at each end of the loop, from the ruler down through every track, with a flag that says where it is. */
      this.ends = ['start', 'end'].map(key => { const flag = h('b'), el = h('div', {className: 'guide', hidden: true}, flag); this.sheet.append(el); return {key, el, flag}; });
      this.loopEdits();
      this.wide = DAW.slider('Zoom horizontally', 2, 1500, () => this.pps, v => this.zoom(v));
      this.high = DAW.slider('Zoom vertically', 34, 260, () => this.row, v => this.zoomRows(v));
      $('zoom-wide').append(this.wide); $('zoom-high').append(this.high);
      this.placing(this.rulerCanvas, true);
      this.placing(this.head.firstElementChild, true);
      this.globals = new DAW.ProjectTrack($('global'), this, on);
    }

    // ---------- loop range
    /* The strip above the ruler: drag empty space for a new range, the range to move it, an end to resize it.
       A press also selects the range or the end, and `held` is what is being dragged: 'l', 'r', 'body' or 'new'. */
    loopEdits() {
      const {project, strip, loopEl} = this, least = .1;
      let d = null;
      strip.addEventListener('pointerdown', e => {
        if (e.button) return;
        strip.setPointerCapture(e.pointerId);
        const l = project.loop, edge = e.target.closest('.edge'), part = edge?.classList[1] ?? (e.target.closest('#loop') ? 'body' : 'new');
        d = {part, x: e.clientX, from: this.snap(this.timeAt(e.clientX), e), grab: this.timeAt(e.clientX) - l.start, start: l.start, end: l.end, moved: false};
        e.preventDefault();
        if (part === 'new') document.activeElement?.blur?.(); else (edge ?? loopEl).focus({preventScroll: true});
      });
      strip.addEventListener('pointermove', e => {
        if (!d || (!d.moved && Math.abs(e.clientX - d.x) < 3)) return;
        d.moved = true; this.held = d.part;
        this.nudge(e.clientX);
        const l = project.loop, raw = this.timeAt(e.clientX), t = this.snap(raw, e);
        if (d.part === 'new') { l.start = Math.min(d.from, t); l.end = Math.max(d.from, t); l.on = true; }
        else if (d.part === 'body') { l.start = this.snap(raw - d.grab, e); l.end = l.start + d.end - d.start; }
        else if (d.part === 'l') l.start = Math.min(t, d.end - least);
        else l.end = Math.max(t, d.start + least);
        this.placeLoop();
      });
      const done = () => {
        if (!d) return;
        const {moved, part, start, end} = d, l = project.loop;
        d = null; this.held = '';
        if (!moved) { if (part === 'body') this.on.loop(!l.on); return; }
        if (l.end - l.start < least) { l.start = start; l.end = end; }
        this.on.loop(l.on);
        if (part === 'new') loopEl.focus({preventScroll: true});
      };
      strip.addEventListener('pointerup', done);
      strip.addEventListener('pointercancel', done);
      loopEl.addEventListener('focusin', () => this.placeEnds());
      loopEl.addEventListener('focusout', () => this.placeEnds());
      loopEl.addEventListener('keydown', e => {
        const s = {ArrowLeft: -1, ArrowRight: 1}[e.key], l = project.loop, end = {l: 'start', r: 'end'}[e.target.classList[1]];
        if (e.key === 'Enter' && !end) { e.preventDefault(); this.on.loop(!l.on); return; }
        if (!s || e.metaKey || e.ctrlKey || e.altKey) return;
        e.preventDefault();
        const step = t => this.project.meter.step(this.project.meter.spanAt(t), 10 / this.pps);
        if (end) { // to the next grid line, or with Shift a hundredth of a second
          const t = e.shiftKey ? l[end] + s * .01 : this.project.meter.snap(l[end] + s * step(l[end]), 10 / this.pps);
          l[end] = end === 'start' ? clamp(t, 0, l.end - least) : Math.max(l.start + least, t);
        } else { const by = Math.max(-l.start, s * step(l.start)); l.start += by; l.end += by; }
        this.on.loop(l.on);
      });
    }
    /* Which end of the loop is selected: 'l', 'r', 'both' or ''. */
    get chosenEnd() {
      const at = document.activeElement, held = this.held || (at === this.loopEl ? 'body' : this.loopEl.contains(at) ? at.classList[1] : '');
      return held === 'body' || held === 'new' ? 'both' : held;
    }
    placeEnds() {
      const {loop: l, meter} = this.project, chosen = this.chosenEnd, has = l.end > l.start, off = this.scroller.scrollLeft, {view} = this;
      const seen = this.ends.map(({key, el, flag}, i) => {
        const x = l[key] * this.pps - off, side = 'lr'[i], on = has && (chosen === 'both' || chosen === side);
        el.hidden = !has || !(l.on || chosen) || x < -.5;
        el.style.left = `calc(var(--gutter) + ${Math.round(l[key] * this.pps)}px)`;
        el.classList.toggle('on', l.on);
        el.classList.toggle('now', on);
        this.loopEl.querySelector('.edge.' + side).classList.toggle('now', on);
        flag.hidden = !on;
        if (!on || el.hidden || x > view) return null;
        flag.textContent = meter.say(l[key]);
        const w = flag.offsetWidth;
        // beside its line and outside the range, unless there is no room there
        return {flag, x, w, left: i ? (x + w > view - 4 ? x - w : x) : x - w < 0 ? x : x - w};
      });
      const [a, b] = seen;
      if (a && b && a.left + a.w + 3 > b.left) { if (a.left >= a.x) b.left = a.left + a.w + 3; else a.left = b.left - a.w - 3; } // keep them apart
      for (const f of seen) if (f) f.flag.style.transform = `translateX(${f.left - f.x}px)`;
    }
    placeLoop() {
      const l = this.project.loop;
      this.loopEl.hidden = !(l.end > l.start);
      this.loopEl.style.left = l.start * this.pps + 'px';
      this.loopEl.style.width = (l.end - l.start) * this.pps + 'px';
      this.loopEl.classList.toggle('on', l.on);
      this.loopEl.setAttribute('aria-label', `Loop from ${this.project.meter.say(l.start)} to ${this.project.meter.say(l.end)}, ${l.on ? 'on' : 'off'}`);
      for (const [side, key] of [['l', 'start'], ['r', 'end']]) {
        const el = this.loopEl.querySelector('.edge.' + side);
        el.setAttribute('aria-valuenow', +l[key].toFixed(3)); el.setAttribute('aria-valuetext', this.project.meter.say(l[key]));
      }
      this.placeEnds();
      this.strip.classList.toggle('none', !(l.end > l.start));
      this.dirty = true;
    }

    // ---------- geometry
    get gutter() { return this.ruler.firstElementChild.offsetWidth; }
    /* Height of what stays at the top: the ruler and the project track. */
    get above() { return this.ruler.offsetHeight + this.globals.el.offsetHeight; }
    get view() { return Math.max(50, this.scroller.clientWidth - this.gutter); }
    timeAt(clientX) { return Math.max(0, (clientX - this.scroller.getBoundingClientRect().left - this.gutter + this.scroller.scrollLeft) / this.pps); }
    get span() { return Math.max(this.project.end + 30, this.project.loop.end + 5, 60, this.transport.position + 10, this.view / this.pps); }
    layout() {
      const width = this.gutter + Math.ceil(this.span * this.pps);
      this.wide.sync();
      if (width !== this.width) this.sheet.style.width = (this.width = width) + 'px';
      this.dirty = true;
    }
    zoom(pps, clientX) {
      const left = this.scroller.getBoundingClientRect().left + this.gutter;
      if (clientX === undefined) { // keep the playhead still if it is in view
        const x = this.transport.heard * this.pps - this.scroller.scrollLeft;
        clientX = left + (x >= 0 && x <= this.view ? x : this.view / 2);
      }
      const t = this.timeAt(clientX);
      this.pps = clamp(pps, 1, 3000);
      this.layout();
      this.scroller.scrollLeft = t * this.pps - (clientX - left);
      for (const r of this.rows.values()) this.placeClips(r);
      this.placeLoop();
      this.globals.place();
      this.on.save();
    }
    /* Sets the height of every row and keeps what is at `clientY`, or the middle, where it is. */
    zoomRows(row, clientY) {
      const s = this.scroller, under = this.above, y = clientY === undefined ? (s.clientHeight - under) / 2 : clientY - s.getBoundingClientRect().top - under;
      const rows = [...this.rowsEl.querySelectorAll('.channel,.auto-row,.drum-row')], place = el => el.getBoundingClientRect().top - this.rowsEl.getBoundingClientRect().top, top = s.scrollTop + Math.max(0, y);
      const near = rows.findLast(el => place(el) <= top) ?? rows[0], at = near ? (top - place(near)) / near.offsetHeight : 0;
      this.row = Math.round(clamp(row, 34, 260));
      document.body.style.setProperty('--row', this.row + 'px');
      document.body.style.setProperty('--auto-row', Math.round(clamp(this.row * .6, 30, 120)) + 'px');
      this.rowsEl.classList.toggle('slim', this.row < 54); // no room for two lines of controls
      this.rowsEl.classList.toggle('mid', this.row >= 54 && this.row < 66);
      if (near) s.scrollTop = place(near) + at * near.offsetHeight - Math.max(0, y);
      this.high.sync();
      this.dirty = true;
      this.on.save();
    }
    /* The whole song and every row. */
    fitAll() {
      const room = this.scroller.clientHeight - this.above, n = this.project.channels.length, lanes = this.lanes?.open ? this.rowsEl.querySelectorAll('.auto-row:not(.more)').length : 0, rest = this.lanes?.open ? this.rowsEl.querySelectorAll('.more').length * 25 + 15 : 0, slim = this.drums.size * DRUM;
      this.zoomRows((room - rest - slim) / Math.max(1, n + lanes * .6)); this.fit(); this.scroller.scrollTop = 0;
    }
    fit() { this.scroller.scrollLeft = 0; this.zoom(this.view / Math.max(this.project.end * 1.04, 8), 0); this.scroller.scrollLeft = 0; }
    snap(t, e) {
      if (!this.on.snapping() || e?.metaKey || e?.ctrlKey) return Math.max(0, t);
      return Math.max(0, this.project.meter.snap(t, 10 / this.pps));
    }

    /* Brings a channel's row into view. */
    reveal(c) { (this.drums.get(c) ?? this.rows.get(c.id))?.el.scrollIntoView({block: 'nearest', inline: 'nearest'}); }

    // ---------- rows
    build() {
      const keep = this.rows;
      this.rows = new Map();
      for (const c of this.project.channels) this.rows.set(c.id, keep.get(c.id) ?? this.makeRow(c));
      const had = this.drums, parts = c => c.unfolded ? c.kit.map(d => { this.drums.set(d, had.get(d) ?? this.makeDrum(d)); return this.drums.get(d).el; }) : [];
      this.drums = new Map(); // a slim row for each drum of an open group
      const tail = this.lanes?.build(); // what is below the last track, while automation is on show
      DAW.arrange(this.rowsEl, [...[...this.rows.values()].flatMap(r => [r.el, ...tail ? [this.lanes.slot(r.channel)] : [], ...parts(r.channel)]), ...tail ? [tail] : []]);
      this.sync();
    }
    /* Shows or hides the drums of a group. */
    fold(c, open = !c.unfolded) { c.unfolded = open; this.build(); this.on.folded(c); }
    /* A row is dragged up and down by its header. */
    grab(head, me, list) { DAW.carry(head, {me, list, scroller: () => this.scroller, head: () => this.above, move: (s, to) => { this.on.place(s, to); }}); }
    /* A drum of a group: its controls on one line, and its own hits in the blocks of the group. */
    makeDrum(d) {
      const {on, project} = this, r = {strip: d}, set = v => { d.setStrip(v); this.sync(); on.save(); };
      const flip = (key, text, label) => h('button', {type: 'button', className: key, 'aria-label': label, onclick: () => set({[key]: !d.strip[key]})}, text);
      r.name = DAW.nameField('name', 'Drum name', () => d.name, v => project.edit(() => { d.name = v; }));
      r.mute = flip('mute', 'M', 'Mute'); r.solo = flip('solo', 'S', 'Solo');
      r.fx = h('button', {type: 'button', className: 'fx', onclick: () => { on.select(d); on.effects(); }}, 'FX');
      const dial = p => DAW.slimKnob(p, d.name, () => d.strip[p.id], v => { d.setStrip({[p.id]: v}); on.save(); });
      r.pan = dial(PAN); r.volume = dial(VOLUME); r.level = h('i');
      r.dye = h('button', {type: 'button', className: 'dye', onclick: e => on.dye(d, e)});
      r.head = h('div', {className: 'strip drum-strip'}, r.dye, r.name, h('div', {className: 'keys'}, r.mute, r.solo, r.fx), r.pan, r.volume, h('div', {className: 'level'}, r.level));
      r.head.addEventListener('pointerdown', e => {
        if (DAW.forMenu(e)) e.preventDefault();
        on.select(d);
        if (!e.target.closest('button,.knob,.typed')) this.pick(d.id);
      });
      r.head.addEventListener('focusin', () => on.select(d));
      r.canvas = h('canvas');
      r.lane = h('div', {className: 'lane', role: 'img'}, r.canvas);
      r.lane.addEventListener('pointerdown', e => { on.select(d); if (e.button || DAW.forMenu(e)) return; this.choose(null); this.transport.seek(this.timeAt(e.clientX)); on.save(); });
      r.lane.addEventListener('dblclick', e => { const t = this.timeAt(e.clientX), k = d.host.clips.findLast(k => k.kind === 'notes' && t >= k.start && t < end(k)); if (k) on.pattern(k); });
      r.el = h('div', {className: 'drum-row'}, r.head, r.lane);
      r.el.addEventListener('contextmenu', e => { if (e.target === r.name && !r.name.readOnly && !e.ctrlKey) return; on.menu('strip', d, e); });
      this.grab(r.head, d, () => d.host.kit.map(x => [x, [this.drums.get(x).el]]));
      return r;
    }
    syncDrums(now) {
      for (const [d, r] of this.drums) {
        const {mute, solo} = d.strip, fx = d.effects.some(e => e.active);
        DAW.tint(r.el, d);
        r.el.style.setProperty('--group', DAW.paint(d.host));
        r.el.classList.toggle('on', d === now); r.el.classList.toggle('silent', !d.audible); r.el.classList.toggle('picked', this.marked.has(d.id));
        r.name.sync(); r.pan.sync(); r.volume.sync();
        r.lane.setAttribute('aria-label', `Hits of ${d.name}`); r.dye.setAttribute('aria-label', `Color of ${d.name}`);
        r.mute.setAttribute('aria-pressed', mute); r.solo.setAttribute('aria-pressed', solo);
        r.fx.classList.toggle('lit', fx); r.fx.setAttribute('aria-label', `Effects on ${d.name}${fx ? ', in use' : ''}`);
      }
    }
    makeRow(c) {
      const {on, project} = this, r = {channel: c, clips: new Map()};
      r.name = DAW.nameField('name', 'Channel name', () => c.name, v => project.edit(() => { c.name = v; }));
      const flip = (key, text, label) => h('button', {type: 'button', className: key, 'aria-label': label, onclick: () => { c.setStrip({[key]: !c.strip[key]}); this.sync(); on.save(); }}, text);
      r.mute = flip('mute', 'M', 'Mute'); r.solo = flip('solo', 'S', 'Solo');
      r.mode = h('button', {type: 'button', className: 'mode', onclick: () => project.edit(() => c.setMode(c.nextMode))});
      r.type = h('select', {className: 'source', 'aria-label': 'Sound source', onchange: () => { r.type.blur(); on.source(c, r.type.value); }},
        Object.entries(DAW.types).map(([t, C]) => h('option', {value: t}, C.label)));
      r.fx = h('button', {type: 'button', className: 'fx', onclick: () => { on.select(c); on.effects(); }}, 'FX');
      r.ice = h('button', {type: 'button', className: 'ice', onclick: () => on.freeze(c)}, DAW.icon('ice'));
      const dial = p => DAW.knob(p, () => c.strip[p.id], v => { c.setStrip({[p.id]: v}); on.save(); });
      r.pan = dial(PAN); r.sides = DAW.stereoPan(() => c.strip, v => { c.setStrip(v); on.save(); }); r.volume = dial(VOLUME);
      r.level = h('i');
      r.dye = h('button', {type: 'button', className: 'dye', onclick: e => on.dye(c, e)});
      r.close = h('button', {type: 'button', className: 'close', onclick: () => on.close(c)}, DAW.icon('close'));
      r.tape = h('span', {className: 'on-tape', role: 'img', 'aria-label': 'Plays from a recording', hidden: true}, DAW.icon('tape')); // see prints.js
      r.fold = h('button', {type: 'button', className: 'unfold', onclick: () => this.fold(c)}, DAW.icon('fold'));
      r.head = h('div', {className: 'strip'}, r.dye, r.close, r.fold, r.tape, h('div', {className: 'who'}, h('div', {className: 'id'}, r.name, r.type),
        h('div', {className: 'keys'}, r.mute, r.solo, r.mode, r.fx, r.ice)),
        r.pan, r.sides, r.volume, h('div', {className: 'level'}, r.level));
      r.head.addEventListener('pointerdown', e => {
        // pressing the header itself, not one of its controls, marks the channel for the Delete button
        const own = !e.target.closest('button,select,.knob');
        if (DAW.forMenu(e)) { e.preventDefault(); on.select(c); if (!this.marked.has(c.id)) this.pick(c.id); return; }
        if (own && (DAW.adds(e) || e.shiftKey)) { // or marks several, as files are chosen in the Finder
          e.preventDefault();
          this.pickMore(c.id, e.shiftKey);
          return;
        }
        on.select(c);
        if (own) this.pick(c.id);
      });
      r.head.addEventListener('contextmenu', e => { if (e.target === r.name && !r.name.readOnly && !e.ctrlKey) return; on.menu('strip', c, e); });
      r.head.addEventListener('focusin', e => { on.select(c); if (e.target === r.name && !this.marked.has(c.id)) this.pick(c.id); });
      r.canvas = h('canvas');
      r.lane = h('div', {className: 'lane', role: 'group'}, r.canvas);
      r.lane.addEventListener('pointerdown', e => {
        if (DAW.forMenu(e)) { if (!e.target.closest('.clip') && !this.tools.covers(c, this.timeAt(e.clientX))) { on.select(c); this.choose(null); } return; }
        this.tools.press(e, c, r);
      }, true);
      for (const n of ['pointermove', 'pointerleave']) r.lane.addEventListener(n, e => this.tools.hover(e, r));
      r.lane.addEventListener('contextmenu', e => {
        const id = e.target.closest('.clip')?.dataset.id;
        if (e.target.closest('input')) return;
        if (this.tools.covers(c, this.timeAt(e.clientX)) && e.clientX) on.menu('area', c, e); else if (id) on.menu('clip', id, e); else on.menu('lane', c, e);
      });
      r.el = h('div', {className: 'channel'}, r.head, r.lane);
      this.grab(r.head, c, () => project.channels.map(x => [x, [this.rows.get(x.id).el, ...this.lanes?.open ? [this.lanes.slot(x)] : [], ...x.unfolded ? x.kit.map(d => this.drums.get(d).el) : []]])); // with all that is below it
      return r;
    }
    sync() {
      const {project} = this, now = this.on.selected();
      for (const r of this.rows.values()) {
        const c = r.channel, s = c.strip;
        r.el.dataset.type = r.type.value = c.type;
        DAW.tint(r.el, c);
        r.dye.setAttribute('aria-label', `Color of ${c.name}`);
        r.el.classList.toggle('on', c === now);
        r.el.classList.toggle('silent', !c.audible);
        r.el.classList.toggle('picked', this.marked.has(c.id));
        r.name.sync();
        r.lane.setAttribute('aria-label', `${c.name} clips`);
        r.close.setAttribute('aria-label', `Delete ${c.name}`);
        r.mute.setAttribute('aria-pressed', s.mute); r.solo.setAttribute('aria-pressed', s.solo);
        r.pan.hidden = s.stereo; r.sides.hidden = !s.stereo;
        DAW.showMode(r.mode, c); // one circle, two that overlap, or two apart
        r.el.classList.toggle('frozen', !!c.frozen);
        r.type.disabled = !!c.frozen;
        r.tape.hidden = !c.print;
        r.ice.hidden = c.type === 'audio';
        r.fold.hidden = c.type !== 'drums'; r.fold.setAttribute('aria-expanded', !!c.unfolded); r.fold.setAttribute('aria-label', `${c.unfolded ? 'Hide' : 'Show'} the drums of ${c.name}`);
        r.ice.disabled = !c.frozen && !project.canFreeze(c);
        r.ice.setAttribute('aria-pressed', !!c.frozen); r.ice.setAttribute('aria-label', c.frozen ? `Unfreeze ${c.name}` : `Freeze ${c.name}`);
        for (const k of [r.pan, r.sides, r.volume]) k.sync();
        const want = new Set(c.clips.map(k => k.id));
        for (const [id, el] of r.clips) if (!want.has(id)) { el.remove(); r.clips.delete(id); }
        for (const k of c.clips) if (!r.clips.has(k.id)) { const el = this.makeClip(k.id); r.clips.set(k.id, el); r.lane.append(el); }
        this.placeClips(r);
      }
      this.syncDrums(now);
      for (const [id, key] of [['no-mute', 'mute'], ['no-solo', 'solo']]) {
        const n = [...project.engine.strips, ...project.engine.drums].filter(s => s.strip[key]).length, b = document.getElementById(id);
        b.disabled = !n; b.setAttribute('aria-pressed', !!n); b.setAttribute('aria-label', n ? `Turn off every ${key}, ${n} on` : `Turn off every ${key}`);
      }
      this.lamps();
      this.placeLoop();
      this.globals.place();
      this.layout();
    }
    /* Lights FX on channels whose effects change the sound. */
    lamps() {
      for (const [d, r] of this.drums) r.fx.classList.toggle('lit', d.effects.some(e => e.active));
      for (const {fx, channel: c} of this.rows.values()) {
        const on = c.effects.some(e => e.active);
        fx.classList.toggle('lit', on);
        fx.setAttribute('aria-label', `Effects on ${c.name}${on ? ', in use' : ''}`);
      }
    }
    placeClips(r) {
      for (const k of r.channel.clips) {
        const el = r.clips.get(k.id);
        if (!el) continue;
        el.style.left = k.start * this.pps + 'px';
        el.style.width = Math.max(4, k.length * this.pps) + 'px';
        el.firstElementChild.textContent = k.name;
        if (k.kind === 'audio') this.showGain(el, k);
        el.setAttribute('aria-label', `${k.name}, ${k.kind === 'audio' ? 'audio' : `${k.notes.length} notes`}, starts at ${DAW.clock(k.start)}${k.mute ? ', muted' : ''}`);
        el.setAttribute('aria-pressed', this.chosen.has(k.id));
        el.classList.toggle('hushed', !!k.mute);
        if (k.kind === 'audio' && (el.gripped || (this.chosen.has(k.id) && this.chosen.size < 20))) this.placeGrips(el, k);
      }
      this.tools?.paint();
      this.dirty = true;
    }

    /* The gain of a selected block of audio in dB, in its lower left corner. Dragging it up or down changes it, as dragging the line does. */
    showGain(el, k) {
      const wide = k.length * this.pps, had = el.querySelector('.amount');
      if (!this.chosen.has(k.id) || this.lanes?.open || wide < 60) { had?.remove(); return; }
      const box = had ?? h('i', {className: 'amount'}, h('b', {className: 'loud'})), text = Blocks.sayGain(k) + (wide < 84 ? '' : ' dB');
      if (box.firstChild.textContent !== text) box.firstChild.textContent = text;
      if (!had) el.append(box);
    }

    /* What of the gain line is at a place on a block: ['point', which corner], ['line'] or null. It is only drawn, without elements of its own. */
    onLine(el, k, e) {
      const wide = k.length * this.pps;
      if (k.kind !== 'audio' || wide < 12 || this.lanes?.open) return null;
      const r = el.getBoundingClientRect(), x = e.clientX - r.left, y = e.clientY - r.top, high = r.height;
      let best = null, least = 8;
      if (wide >= 48) for (const p of Blocks.corners(k)) { const at = this.cornerX(k, p), d = Math.hypot(at - x, gainY(Blocks.db(k, at / this.pps), high) - y); if (d < least) { least = d; best = p; } }
      if (best) return ['point', best];
      return Math.abs(gainY(Blocks.db(k, x / this.pps), high) - y) <= 4 ? ['line'] : null;
    }
    /* The points at the edges are drawn a little inside, beside the handles that trim. */
    cornerX(k, p) { const wide = k.length * this.pps; return clamp((p.t - k.offset) * this.pps, 12, wide - 12); }

    /* The handles for the fades of a block: one where each fade ends, and one on its curve that bends it. They are made once they are
       needed, since hundreds of blocks with handles would make scrolling slower. */
    placeGrips(el, k) {
      const wide = k.length * this.pps, tall = this.row - 7, now = [k.fadeIn, k.fadeOut, k.bendIn, k.bendOut, this.pps, tall, wide < 34].join();
      if (el.gripped === now) return;
      if (!el.gripped) el.append(...['fade l', 'fade r', 'bow l', 'bow r'].map(className => h('i', {className})));
      el.gripped = now;
      el.classList.toggle('tight', wide < 34); // no room for them
      for (const [side, long = 0, bend, place] of [['l', k.fadeIn, k.bendIn, 'left'], ['r', k.fadeOut, k.bendOut, 'right']]) {
        const grip = el.querySelector('.fade.' + side), bow = el.querySelector('.bow.' + side), x = long * this.pps;
        grip.style[place] = x + 'px';
        bow.hidden = x < 24;
        bow.style[place] = x / 2 + 'px'; bow.style.top = (1 - Blocks.rise(.5, bend)) * tall + 'px';
      }
    }

    // ---------- placing the playhead and scrubbing
    /* `el` places the playhead on a press and scrubs on a drag. */
    placing(el, grab) {
      let on = false, x0 = 0, moved = false;
      el.addEventListener('pointerdown', e => {
        if (e.button || DAW.forMenu(e) || (!grab && e.target.closest('.sign button'))) return;
        el.setPointerCapture(e.pointerId);
        on = true; moved = false; x0 = e.clientX;
        this.transport.beginScrub();
        if (el !== this.head.firstElementChild) this.transport.scrubTo(this.timeAt(e.clientX), false);
        e.preventDefault();
        document.activeElement?.blur?.();
      });
      el.addEventListener('pointermove', e => {
        if (!on || (!moved && Math.abs(e.clientX - x0) < 3)) return;
        moved = true;
        this.nudge(e.clientX);
        this.transport.scrubTo(this.timeAt(e.clientX));
      });
      for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => { if (on) { on = false; this.transport.endScrub(); this.on.save(); } });
    }
    /* Dragging past an edge scrolls the timeline. */
    nudge(clientX) {
      const r = this.scroller.getBoundingClientRect(), left = r.left + this.gutter;
      if (clientX > r.right - 12) this.scroller.scrollLeft += 24;
      else if (clientX < left + 12) this.scroller.scrollLeft -= 24;
    }
    /* Marks a channel as the thing Delete acts on. Choosing a clip or empty space clears it. */
    pick(id) { this.anchor = id; this.mark(id ? [id] : []); }
    /* The one marked channel, or null. */
    get picked() { return this.marked.size === 1 ? [...this.marked][0] : null; }
    pickMore(id, range) {
      const ids = this.project.engine.strips.map(c => c.id), from = ids.indexOf(this.anchor), to = ids.indexOf(id);
      if (range && from >= 0) { this.mark(ids.slice(Math.min(from, to), Math.max(from, to) + 1)); return; }
      this.anchor = id;
      const next = new Set(this.marked);
      if (!next.delete(id)) next.add(id);
      this.mark(next);
    }
    mark(ids) {
      this.marked = new Set(ids);
      if (this.marked.size) this.choose(null, true);
      for (const r of this.rows.values()) r.el.classList.toggle('picked', this.marked.has(r.channel.id));
      for (const [d, r] of this.drums) r.el.classList.toggle('picked', this.marked.has(d.id));
      this.on.clip();
    }
    choose(id, keep) { this.chooseAll(id ? [id] : [], id, keep); }
    /* Selects several blocks. `last` is the one that the panels below show. */
    chooseAll(ids, last = [...ids].at(-1) ?? null, keep = false) {
      if (this.marked.size && !keep) this.pick(null);
      this.globals?.stunts.clear();
      const next = new Set(ids);
      if (next.size && this.tools?.area) this.tools.setArea(null);
      if (this.selected === last && next.size === this.chosen.size && [...next].every(id => this.chosen.has(id))) return;
      this.selected = last; this.chosen = next; this.dirty = true;
      for (const r of this.rows.values()) for (const k of r.channel.clips) {
        const el = r.clips.get(k.id), on = next.has(k.id);
        el?.setAttribute('aria-pressed', on);
        if (el && k.kind === 'audio') this.showGain(el, k);
        if (el && on && k.kind === 'audio' && next.size < 20) this.placeGrips(el, k);
      }
      this.on.clip();
    }
    /* Adds a block to the selected ones, or takes it out. */
    alsoChoose(id) { const ids = new Set(this.chosen), {stunts} = this.globals, also = [...stunts.chosen]; if (!ids.delete(id)) ids.add(id); this.chooseAll(ids); if (also.length) stunts.choose(also, true); }

    // ---------- clips
    makeClip(id) {
      const {project, on} = this, sound = project.find(id).clip.kind === 'audio', of = () => project.find(id);
      const el = h('div', {className: 'clip', tabIndex: 0, role: 'button'}, h('span'), h('i', {className: 'edge l'}), h('i', {className: 'edge r'}));
      el.dataset.id = id;
      if (sound) el.addEventListener('pointerenter', () => { const f = of(); if (f) this.placeGrips(el, f.clip); });
      if (sound) el.addEventListener('pointermove', e => {
        if (d || e.buttons) return;
        const {clip, channel} = of(), on = this.tools.now === 'pointer' && !channel.frozen && (e.target === el) && !this.tools.covers(channel, this.timeAt(e.clientX)) ? this.onLine(el, clip, e) : null;
        el.style.cursor = !on ? '' : on[1] && !on[1].edge ? 'move' : 'ns-resize';
      });
      let d = null, hit = ['body']; // what is being dragged, see `lift`, and what was pressed last
      el.addEventListener('pointerdown', e => {
        const {channel} = of(), t = this.timeAt(e.clientX);
        if (DAW.forMenu(e)) { on.select(channel); if (!this.chosen.has(id) && !this.tools.covers(channel, t)) this.choose(id); this.focusClip(el); return; }
        if (e.button) return;
        const area = this.tools.covers(channel, t), [part, side] = area ? ['body'] : e.target === el ? this.onLine(el, of().clip, e) ?? ['body'] : e.target.classList;
        hit = [part, side];
        e.preventDefault();
        on.select(channel);
        if (e.shiftKey && part === 'body') { this.alsoChoose(id); this.focusClip(el); return; }
        const had = this.chosen.has(id);
        if (e.shiftKey && part === 'line' && !had) this.alsoChoose(id);
        el.setPointerCapture(e.pointerId);
        d = {had, shift: e.shiftKey, id, el, part, side, area, t, x: e.clientX, y: e.clientY, copy: e.altKey, moved: false};
        if (!area && !this.chosen.has(id)) this.choose(id);
        this.focusClip(el);
      });
      el.addEventListener('pointermove', e => {
        if (!d || d.told) return;
        if (!d.moved) {
          const {x, y, part} = d, still = Math.abs(e.clientX - x) < 4;
          if (part === 'point' ? Math.hypot(e.clientX - x, e.clientY - y) < 3 : part === 'bow' || part === 'loud' || part === 'line' ? Math.abs(e.clientY - y) < 3 : still && (part !== 'body' || this.rowAt(e.clientY) === of().channel)) return;
          if (!this.lift(d)) { d.told = true; return; }
          d.last = d.y; d.by = 0;
        }
        if (['body', 'edge', 'fade'].includes(d.part)) this.nudge(e.clientX);
        const rows = () => d.items.map(x => this.rows.get(project.find(x.clip.id).channel.id)), touched = new Set(rows());
        this[{body: 'carry', edge: 'trim', fade: 'stretch', bow: 'bow', loud: 'ride', line: 'slide', point: 'shape'}[d.part]](d, e);
        for (const r of rows()) touched.add(r);
        for (const r of touched) this.placeClips(r);
        if (d.tricks.length) this.globals.stunts.place();
        this.layout();
      });
      const done = e => {
        if (!d) return;
        const {moved, told, x, t, area, items, part, had, shift} = d;
        d = null;
        clearTimeout(this.later); this.riding = null; this.dirty = true;
        if (told) return;
        if (moved) {
          const full = [...new Set(items.filter(({clip, from}) => { const to = project.find(clip.id).channel; return to !== from && !project.adopt(clip, from, to); }).map(({clip}) => project.find(clip.id).channel.name))];
          project.stunts.sort(); project.changed();
          if (full.length) on.say(`${full[0]} already has 16 instruments, so some notes now play its first one.`);
          return;
        }
        if (e.type !== 'pointerup' || part === 'fade' || part === 'bow' || part === 'loud' || part === 'point') return;
        if (part === 'line' && shift) { if (had) this.alsoChoose(id); return; }
        if (area) this.tools.setArea(null);
        this.choose(id);
        this.transport.seek(this.timeAt(x)); on.save(); // a plain press also places the playhead
      };
      el.addEventListener('pointerup', done);
      el.addEventListener('pointercancel', done);
      el.addEventListener('focus', () => { const f = of(); if (f && !this.taking) { on.select(f.channel); if (!this.chosen.has(id)) this.choose(id); } });
      el.addEventListener('dblclick', e => {
        const {clip, channel} = of(), [part, side] = hit, key = side === 'l' ? 'In' : 'Out';
        if (this.tools.now !== 'pointer') return;
        if (part === 'loud') { this.louder(-Infinity); return; }
        if (part === 'line' || part === 'point') { this.dot(clip, channel, part === 'line' ? this.timeAt(e.clientX) - clip.start + clip.offset : side.t, part === 'point'); return; }
        if (part !== 'fade' && part !== 'bow') { on.open(clip); return; }
        if (!channel.frozen && clip['fade' + key]) project.edit(() => Blocks.set(clip, part + key === 'bow' + key ? 'bend' + key : 'fade' + key, 0)); // a straight line, or no fade
      });
      el.addEventListener('keydown', e => {
        const s = {ArrowLeft: -1, ArrowRight: 1}[e.key];
        if (e.key === 'Enter') { e.preventDefault(); on.open(of().clip); }
        const up = {ArrowUp: 1, ArrowDown: -1}[e.key];
        if (up && e.altKey && !e.metaKey && !e.ctrlKey && sound) { e.preventDefault(); this.louder(up * (e.shiftKey ? .1 : 1)); return; }
        if (!s || e.metaKey || e.ctrlKey || e.altKey) return;
        e.preventDefault();
        const list = project.blocks(this.chosen).filter(x => !x.channel.frozen), {clip} = of();
        if (!list.length) { on.cold(of().channel); return; }
        project.edit(() => {
          const pairs = this.crossings(list), by = Math.max(-Math.min(...list.map(x => x.clip.start)), s * (e.shiftKey ? .01 : project.meter.step(project.meter.spanAt(clip.start), 10 / this.pps)));
          for (const x of list) x.clip.start += by;
          project.recross(pairs);
        });
      });
      return el;
    }
    /* Focuses a block without selecting only that one. */
    focusClip(el) { this.taking = true; el.focus({preventScroll: true}); this.taking = false; }
    crossings(list) { return [...new Set(list.map(x => x.channel))].flatMap(c => this.project.crossed(c)); }

    // ---------- dragging blocks
    /* Starts a drag of the selected blocks, or of the part of blocks inside the marquee, which is cut out for it. `items` are what moves, with
       what they were, and `lead` is the one under the pointer. False if nothing may be moved. */
    lift(d) {
      const {project, tools} = this, {channel} = project.find(d.id);
      if (channel.frozen) { this.on.cold(channel); return false; }
      project.mark();
      let list = d.area ? project.isolate(tools.tracks(), tools.area.from, tools.area.to) : project.blocks(this.chosen).filter(x => !x.channel.frozen);
      if (d.part !== 'body' && d.part !== 'edge') list = list.filter(x => x.clip.kind === 'audio' && (d.part !== 'point' || x.clip.id === d.id));
      d.tricks = d.part === 'body' ? tools.lifted(d) : []; // stunts that are selected too go along
      d.pairs = this.crossings(list);
      d.items = list.map(({channel, clip}) => ({clip, from: channel, at: project.channels.indexOf(channel), was: {...clip}}));
      d.lead = d.items.find(x => d.area ? x.from === channel && x.was.start <= d.t && end(x.was) >= d.t : x.clip.id === d.id) ?? d.items[0];
      d.rows = 0; d.moved = true;
      if (d.copy && d.part === 'body') { // copies stay where the blocks were
        for (const {clip, from} of d.items) from.clips.push({...structuredClone(clip), id: DAW.uid()});
        d.pairs = [];
      }
      if (d.area || d.copy) { this.sync(); if (d.area) { this.chooseAll(d.items.map(x => x.clip.id), d.lead.clip.id); this.globals.stunts.choose(d.tricks.map(x => x.k.id), true); this.focusClip(d.el); } }
      return true;
    }
    carry({items, lead, pairs, t, el, ...d}, e) {
      const {project} = this, {channels} = project, by = Math.max(-Math.min(...[...items, ...d.tricks].map(x => x.was.start)), this.snap(this.timeAt(e.clientX) - (t - lead.was.start), e) - lead.was.start);
      for (const {clip, was} of items) clip.start = was.start + by;
      for (const {k, was} of d.tricks) k.start = was.start + by;
      const to = this.rowAt(e.clientY), rows = channels.indexOf(to) - lead.at, now = channels.indexOf(project.find(lead.clip.id).channel) - lead.at;
      if (to && rows !== now && items.every(x => channels[x.at + rows] === x.from || project.takes(channels[x.at + rows], x.clip))) {
        for (const {clip, at} of items) this.rehouse(clip, channels[at + rows], clip.id === d.id ? e.pointerId : null);
        this.on.select(to);
      }
      project.recross(pairs);
    }
    /* Moves a block to another channel, and its element along. */
    rehouse(clip, to, pointerId) {
      const {channel} = this.project.find(clip.id), from = this.rows.get(channel.id), into = this.rows.get(to.id), el = from.clips.get(clip.id);
      if (channel === to) return;
      channel.clips = channel.clips.filter(k => k !== clip); to.clips.push(clip);
      from.clips.delete(clip.id); into.clips.set(clip.id, el);
      if (pointerId === null) into.lane.append(el); else this.moveElement(into.lane, el, pointerId);
    }
    trim({items, lead, side, pairs}, e) {
      const {pool} = this.project, by = this.snap(this.timeAt(e.clientX), e) - (side === 'l' ? lead.was.start : end(lead.was));
      for (const {clip, was} of items) {
        if (side === 'l') {
          const start = clamp(was.start + by, Math.max(0, was.start - was.offset), end(was) - .02);
          Object.assign(clip, {start, offset: was.offset + start - was.start, length: end(was) - start});
        } else clip.length = clamp(was.length + by, .02, clip.kind === 'audio' ? Math.max(was.length, (pool.get(clip.fileId)?.buffer?.duration ?? 0) - was.offset) : Infinity);
        for (const key of ['fadeIn', 'fadeOut', 'bendIn', 'bendOut']) if (was[key]) clip[key] = was[key]; else delete clip[key];
        Blocks.fit(clip);
      }
      this.project.recross(pairs);
    }
    /* Drags the end of a fade. In a crossfade the other block follows. */
    stretch({items, lead, side, pairs}, e) {
      const {project} = this, k = lead.clip, t = this.timeAt(e.clientX), long = Math.max(0, side === 'l' ? t - k.start : end(k) - t), key = side === 'l' ? 'fadeIn' : 'fadeOut', pair = items.length === 1 && pairs.find(p => p[side === 'l' ? 1 : 0] === k);
      if (pair) { const s = Math.max(long, .005); if (side === 'l') project.crossfade(pair[0], k, k.start, k.start + s); else project.crossfade(k, pair[1], end(k) - s, end(k)); }
      else for (const {clip, was} of items) { Blocks.set(clip, key, long); const bend = side === 'l' ? 'bendIn' : 'bendOut'; if (clip[key] && was[bend]) clip[bend] = was[bend]; }
      this.on.say(`${pair ? 'Crossfade' : side === 'l' ? 'Fade in' : 'Fade out'}: ${k[key] ? DAW.format({unit: 's'}, k[key]) : 'none'}`);
    }
    /* Drags a fade's curve up or down. */
    bow({items, lead, side, pairs, y}, e) {
      const key = side === 'l' ? 'bendIn' : 'bendOut', other = pairs.find(p => p[side === 'l' ? 1 : 0] === lead.clip), bend = clamp((lead.was[key] ?? 0) + (y - e.clientY) / 70, -1, 1);
      for (const {clip} of items) if (clip[side === 'l' ? 'fadeIn' : 'fadeOut']) Blocks.set(clip, key, bend);
      if (other && items.length === 1) Blocks.set(other[side === 'l' ? 0 : 1], side === 'l' ? 'bendOut' : 'bendIn', bend);
    }
    /* Drags the gain up or down, that of all selected blocks by as much, until one of them can go no further. With Shift it moves slower. */
    ride(d, e) {
      const {min, max} = Blocks.GAIN, had = d.items.flatMap(x => Blocks.corners(x.was).map(p => p.v));
      d.by = clamp(d.by + (d.last - e.clientY) * (e.shiftKey ? .02 : .2), min - Math.min(...had), max - Math.max(...had));
      d.last = e.clientY;
      for (const {clip, was} of d.items) Blocks.set(clip, 'gain', (was.gain ?? 0) + Math.round(d.by * 10) / 10);
      this.tellGain(d.items.map(x => x.clip), d.lead.clip);
      this.soon();
    }
    soon() { clearTimeout(this.later); this.later = setTimeout(() => this.project.changed(), 180); } // so that it is heard while dragging
    /* The gain that a point of a line gets when it is dragged from `v`. In low rows it moves slower than the pointer. */
    pulled(d, e, v) {
      const high = Math.max(70, this.row - 7);
      d.by += (e.clientY - d.last) * (e.shiftKey ? .15 : 1); d.last = e.clientY;
      return Math.round(gainAt(gainY(v, high) + d.by, high) * 10) / 10;
    }
    /* Drags the whole gain line, that of all selected blocks by as much. */
    slide(d, e) {
      const {lead, items, t} = d, at = clamp(t - lead.was.start, 0, lead.was.length), v = Blocks.db(lead.was, at), by = this.pulled(d, e, v) - v;
      this.riding = {id: d.id, t: at + lead.was.offset};
      this.liftLines(items, by, lead.clip);
    }
    /* Moves the gain lines of some blocks by as much, until one can go no further. */
    liftLines(items, by, lead) {
      const all = items.flatMap(x => Blocks.corners(x.was).map(p => p.v));
      by = clamp(by, LOW - Math.min(...all), TOP - Math.max(...all));
      for (const {clip, was} of items) Blocks.set(clip, 'gain', (was.gain ?? 0) + by);
      this.tellGain(items.map(x => x.clip), lead);
      this.soon();
    }
    /* Drags one point of a gain line. Those at the edges only go up and down. */
    shape(d, e) {
      const {clip, was} = d.lead, {t, edge, v} = d.side, {list, i} = Blocks.withPoint(was, t), a = was.offset, gap = .005;
      let to = list[i][0];
      if (!edge && (d.sideways ||= Math.abs(e.clientX - d.x) > 4)) to = clamp(this.snap(was.start + t - a + (e.clientX - d.x) / this.pps, e) - was.start + a, Math.max(a, list[i - 1]?.[0] ?? a) + gap, Math.min(a + was.length, list[i + 1]?.[0] ?? Infinity) - gap);
      list[i] = [to, this.pulled(d, e, v)];
      Blocks.line(clip, list);
      this.riding = {id: d.id, t: to};
      this.on.say(`Gain at ${this.project.meter.say(was.start + to - a)}: ${Blocks.sayDb(list[i][1])} dB`);
      this.soon();
    }
    /* Adds a point to a gain line, or takes one out. */
    dot(clip, channel, t, out) {
      if (channel.frozen) { this.on.cold(channel); return; }
      const {list, i} = Blocks.withPoint(clip, t);
      if (out && !Blocks.points(clip).some(p => p[0] === list[i][0])) return; // the end of a line that has no point there
      this.project.edit(() => Blocks.line(clip, out ? list.toSpliced(i, 1) : list));
      this.on.say(out ? 'Removed the gain point.' : 'Added a gain point. Drag it up, down or sideways, and double-click it to remove it.');
    }
    /* Changes the gain of the selected blocks by some dB, or puts it back to 0 when `by` is -Infinity. */
    louder(by) {
      const {project} = this, all = project.blocks(this.chosen).filter(x => x.clip.kind === 'audio'), list = all.filter(x => !x.channel.frozen).map(x => x.clip);
      if (!list.length) { if (all.length) this.on.cold(all[0].channel); return; }
      if (by === -Infinity && !list.some(k => k.gain || k.curve)) return;
      project.edit(() => { for (const k of list) { if (by === -Infinity) delete k.curve; Blocks.set(k, 'gain', by === -Infinity ? 0 : (k.gain ?? 0) + by); } });
      this.tellGain(list, list.find(k => k.id === this.selected) ?? list[0]);
    }
    tellGain(list, k) { this.on.say(`Gain of ${k.name}: ${Blocks.sayGain(k)} dB${list.length > 1 ? `, and ${list.length - 1} more changed with it` : ''}`); }
    moveElement(lane, el, pointerId) { lane.append(el); try { el.setPointerCapture(pointerId); } catch { /* pointer already up */ } el.focus({preventScroll: true}); }
    rowAt(clientY) {
      for (const r of this.rows.values()) { const b = r.el.getBoundingClientRect(); if (clientY >= b.top && clientY < b.bottom) return r.channel; }
      return this.lanes?.open ? this.lanes.at(clientY) : null;
    }

    // ---------- drawing
    frame() {
      const {transport: tr, scroller} = this, t = tr.heard, x = t * this.pps - scroller.scrollLeft;
      if (tr.playing) {
        if (this.wasIn && x > this.view) scroller.scrollLeft += this.view * .9; // turn the page
        else if (this.wasIn && x < 0) scroller.scrollLeft = t * this.pps - 24; // the loop went round
        if (this.gutter + (t + 5) * this.pps > this.width) this.layout();
      }
      this.wasIn = x >= 0 && x <= this.view;
      this.head.style.transform = `translateX(${t * this.pps}px)`;
      this.head.classList.toggle('under', x < 0);
      this.lanes?.frame(this.dirty);
      if (this.dirty) { this.dirty = false; this.placeEnds(); this.drawRuler(); for (const r of this.rows.values()) this.drawRow(r); this.drawDrums(); }
      else if (tr.recording) this.drawRow(this.rows.get(tr.recording.channel.id));
    }
    canvas(c) {
      const k = devicePixelRatio, w = Math.round(this.view * k), hh = Math.round(c.clientHeight * k);
      if (c.width !== w || c.height !== hh) { c.width = w; c.height = hh; c.style.width = this.view + 'px'; }
      const g = c.getContext('2d');
      g.setTransform(k, 0, 0, k, 0, 0);
      g.clearRect(0, 0, this.view, c.clientHeight);
      return g;
    }
    drawRuler() {
      const g = this.canvas(this.rulerCanvas), css = getComputedStyle(document.body), from = this.scroller.scrollLeft / this.pps, to = from + this.view / this.pps;
      const X = t => t * this.pps - this.scroller.scrollLeft;
      g.font = `500 11px ${DAW.FONT}`;
      g.fillStyle = css.getPropertyValue('--text');
      const every = [.01, .02, .05, .1, .2, .5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800].find(s => s * this.pps >= 74) ?? 3600;
      for (let i = Math.floor(from / every); i * every <= to; i++) {
        const t = i * every, x = X(t);
        g.fillRect(Math.round(x), 0, 1, 15);
        g.fillText(`${Math.floor(t / 60)}:${every < 1 ? (t % 60).toFixed(every < .1 ? 2 : 1).padStart(every < .1 ? 5 : 4, '0') : String(Math.round(t % 60)).padStart(2, '0')}`, x + 4, 11);
      }
      g.fillStyle = css.getPropertyValue('--soft');
      const lines = this.project.meter.lines(from, to, 40 / this.pps).filter(l => l.level);
      lines.forEach((l, i) => {
        const x = X(l.t), whole = l.level === 2;
        g.fillRect(Math.round(x), whole ? 19 : 25, 1, 14);
        if (lines[i + 1] && X(lines[i + 1].t) - x < 30) return; // a new signature starts close by
        g.fillText(whole ? `${l.bar + 1}` : `${l.bar + 1}.${l.beat + 1}`, x + 4, 30);
      });
    }
    drawRow(r) {
      if (!r) return;
      const g = this.canvas(r.canvas), H = r.canvas.clientHeight, W = this.view, off = this.scroller.scrollLeft, c = r.channel, tr = this.transport;
      const css = getComputedStyle(document.body);
      const strong = css.getPropertyValue('--bar'), weak = css.getPropertyValue('--beat');
      for (const l of this.project.meter.lines(off / this.pps, (off + W) / this.pps, 14 / this.pps)) {
        g.fillStyle = l.level === 2 ? strong : weak;
        g.fillRect(Math.round(l.t * this.pps - off), 0, 1, H);
      }
      const l = this.project.loop;
      if (l.on && l.end > l.start) {
        const a = l.start * this.pps - off, b = l.end * this.pps - off;
        g.fillStyle = css.getPropertyValue('--loop');
        g.globalAlpha = .16; g.fillRect(a, 0, b - a, H);
      }
      g.globalAlpha = c.audible ? 1 : .45;
      const paint = c.frozen ? frost(DAW.paint(c)) : DAW.paint(c), sounds = c.clips.filter(k => k.kind === 'audio').sort((a, b) => a.start - b.start), full = g.globalAlpha;
      for (const k of c.clips) { if (k.mute) g.globalAlpha = full * .35; this.drawClip(g, k, off, W, H, paint, c.strip.stereo, c); g.globalAlpha = full; }
      for (const [i, a] of sounds.entries()) for (const b of sounds.slice(i + 1)) { if (b.start >= end(a)) break; this.drawOverlap(g, a, b, off, W, H, paint, c); }
      const rec = tr.recording;
      if (rec?.channel === c) {
        const {start, far} = tr.grow(), now = tr.heard;
        this.drawClip(g, {kind: 'notes', start, offset: 0, length: Math.max(far - start, .001), notes: rec.notes.map(n => ({...n, t: n.t - start, d: n.d || Math.max(now - n.t, .02)}))}, off, W, H, '#ff6b6b');
      }
      g.globalAlpha = 1;
    }
    /* The rows of single drums: a tick for each hit, as tall as it is loud. Blocks in which a drum does not play are pale. */
    drawDrums() {
      if (!this.drums.size) return;
      const off = this.scroller.scrollLeft, W = this.view, css = getComputedStyle(document.body), strong = css.getPropertyValue('--bar'), weak = css.getPropertyValue('--beat'), box = this.scroller.getBoundingClientRect();
      const lines = this.project.meter.lines(off / this.pps, (off + W) / this.pps, 14 / this.pps), sorted = new Map(); // channel -> [[block, note -> its hits], ...], what is in view
      for (const {strip: d, canvas, el} of this.drums.values()) {
        const {host} = d, at = el.getBoundingClientRect();
        if (at.bottom < box.top || at.top > box.bottom) continue;
        if (!sorted.has(host)) sorted.set(host, host.clips.filter(k => k.kind === 'notes' && end(k) * this.pps > off && k.start * this.pps < off + W).map(k => {
          const by = new Map();
          for (const n of k.notes) if (n.t >= k.offset - 1e-6 && n.t < k.offset + k.length - 1e-6) { if (!by.has(n.note)) by.set(n.note, []); by.get(n.note).push(n); }
          return [k, by];
        }));
        const g = this.canvas(canvas), H = canvas.clientHeight, high = H - 4, paint = host.frozen ? frost(DAW.paint(d)) : DAW.paint(d), ink = host.frozen ? INK : DAW.inkOn(d), full = d.audible ? 1 : .45;
        for (const l of lines) { g.fillStyle = l.level === 2 ? strong : weak; g.fillRect(Math.round(l.t * this.pps - off), 0, 1, H); }
        for (const [k, by] of sorted.get(host)) {
          const x = k.start * this.pps - off, w = Math.max(3, k.length * this.pps - 1), hits = by.get(d.pad.note) ?? [];
          g.globalAlpha = full * (k.mute ? .35 : 1) * (hits.length ? 1 : .22);
          g.fillStyle = paint; g.beginPath(); g.roundRect(x, 2, w, high, 4); g.fill();
          g.fillStyle = ink;
          for (const n of hits) { const tall = 3 + (high - 7) * n.vel / 127, wide = Math.min(2.5, Math.max(1, n.d * this.pps - 1)); g.fillRect(x + (n.t - k.offset) * this.pps + 1, 2 + high - 2 - tall, wide, tall); }
        }
        g.globalAlpha = 1;
      }
    }
    drawClip(g, k, off, W, H, paint, stereo, c) {
      const x0 = k.start * this.pps - off, w = Math.max(4, k.length * this.pps), a = Math.max(0, x0), b = Math.min(W, x0 + w);
      if (b <= a) return;
      const top = 3, high = H - 6;
      g.save();
      g.beginPath();
      g.roundRect(x0, top, w, high, 6);
      g.clip();
      g.fillStyle = paint;
      g.fillRect(a, top, b - a, high);
      g.fillStyle = c && !c.frozen ? DAW.inkOn(c) : INK;
      if (k.kind === 'audio') { this.drawWave(g, k, x0, a, b, top + LABEL, high - LABEL - 2, stereo); this.drawFades(g, k, x0, top, high); this.drawGain(g, k, x0, a, b, top, high); }
      else this.drawNotes(g, k, x0, a, b, top + LABEL + 2, high - LABEL - 7, c?.type === 'midi' && c.source.parts.length > 1 ? c : null);
      g.restore();
    }
    /* The gain line of a block with its points. White with a dark rim, so that it can be seen on any color and over any wave. */
    drawGain(g, k, x0, a, b, top, high) {
      const wide = k.length * this.pps;
      if (wide < 12 || this.lanes?.open) return; // with automation on show it has a lane of its own
      const {fillStyle, globalAlpha} = g, all = Blocks.corners(k), line = k.curve ? new Path2D() : null, dots = new Path2D(), Y = db => top + gainY(db, high), flat = Y(all[0].v);
      if (line) for (const p of all) line.lineTo(x0 + (p.t - k.offset) * this.pps, Y(p.v));
      if (wide >= 48) for (const p of all) { const x = this.cornerX(k, p), y = line ? Y(Blocks.db(k, x / this.pps)) : flat; if (x0 + x > a - 6 && x0 + x < b + 6) { dots.moveTo(x0 + x + 3.2, y); dots.arc(x0 + x, y, 3.2, 0, 7); } }
      if (!k.gain && !k.curve) g.globalAlpha = globalAlpha * .75;
      g.lineJoin = 'round';
      g.strokeStyle = g.fillStyle = '#17161c'; g.lineWidth = 3.5; if (line) g.stroke(line); else g.fillRect(a, flat - 1.75, b - a, 3.5); // most lines are flat, and a rectangle is quicker
      g.lineWidth = 3; g.stroke(dots);
      g.strokeStyle = g.fillStyle = '#fff'; g.lineWidth = 1.5; if (line) g.stroke(line); else g.fillRect(a, flat - .75, b - a, 1.5);
      g.fill(dots);
      g.globalAlpha = globalAlpha;
      if (this.riding?.id === k.id) { // what it is set to, beside the pointer
        const t = this.riding.t - k.offset, text = Blocks.sayDb(Blocks.db(k, t)) + ' dB', y = clamp(Y(Blocks.db(k, t)) - 8, top + 1, top + high - 17);
        g.font = `600 11px ${DAW.FONT}`;
        const w = g.measureText(text).width + 10, x = x0 + t * this.pps + (x0 + t * this.pps + w + 14 > b ? -w - 10 : 10);
        g.fillStyle = '#17161c'; g.beginPath(); g.roundRect(x, y, w, 16, 3); g.fill();
        g.fillStyle = '#fff'; g.fillText(text, x + 5, y + 12);
      }
      g.fillStyle = fillStyle;
    }
    /* The curves of a block's fades, with what they take away shaded. */
    drawFades(g, k, x0, top, high, shade = true) {
      const paint = g.fillStyle;
      for (const [long, bend, up] of [[k.fadeIn, k.bendIn, true], [k.fadeOut, k.bendOut, false]]) {
        if (!long) continue;
        const wide = long * this.pps, from = up ? x0 : x0 + k.length * this.pps - wide, n = clamp(Math.ceil(wide / 3), 2, 80), line = new Path2D();
        for (let i = 0; i <= n; i++) line.lineTo(from + wide * i / n, top + high * (1 - Blocks.rise(up ? i / n : 1 - i / n, bend)));
        if (shade) { const area = new Path2D(line); area.lineTo(from + wide, top); area.lineTo(from, top); area.closePath(); g.fillStyle = '#17161c40'; g.fill(area); }
        g.strokeStyle = paint; g.lineWidth = 1.5; g.stroke(line);
        g.fillStyle = paint;
      }
    }
    /* Where two blocks of audio lie over each other, both can be seen. */
    drawOverlap(g, a, b, off, W, H, paint, c) {
      const X = t => t * this.pps - off, from = Math.max(0, X(b.start)), to = Math.min(W, X(Math.min(end(a), end(b)))), top = 3, high = H - 6, full = g.globalAlpha;
      if (to - from < 1) return;
      g.save();
      g.beginPath(); g.rect(from, top, to - from, high); g.clip();
      g.fillStyle = paint; g.fillRect(from, top, to - from, high);
      g.fillStyle = '#17161c24'; g.fillRect(from, top, to - from, high);
      g.fillStyle = c.frozen ? INK : DAW.inkOn(c);
      for (const k of [a, b]) if (!k.mute) { g.globalAlpha = full * .55; this.drawWave(g, k, X(k.start), from, to, top + LABEL, high - LABEL - 2, c.strip.stereo); g.globalAlpha = full; this.drawFades(g, k, X(k.start), top, high, false); }
      for (const k of [a, b]) this.drawGain(g, k, X(k.start), from, to, top, high);
      g.restore();
    }
    /* `mixed` is the channel when it has several instruments. */
    drawNotes(g, k, x0, a, b, top, high, mixed) {
      const inks = new Map(mixed?.source.parts.map((p, i) => [p.id, DAW.partInk(i, mixed.frozen ? null : mixed)]));
      const seen = k.notes.filter(n => n.t < k.offset + k.length && n.t + n.d > k.offset);
      if (!seen.length) return;
      let lo = 127, hi = 0;
      for (const n of seen) { lo = Math.min(lo, n.note); hi = Math.max(hi, n.note); }
      const pad = Math.max(0, 11 - (hi - lo)) / 2; // at least an octave tall, so one note does not fill the clip
      lo -= Math.ceil(pad); hi += Math.floor(pad);
      const each = high / (hi - lo + 1), tall = Math.max(2, Math.min(each - .5, 9));
      for (const n of seen) {
        const x = x0 + (Math.max(n.t, k.offset) - k.offset) * this.pps, w = (Math.min(n.t + n.d, k.offset + k.length) - Math.max(n.t, k.offset)) * this.pps;
        if (x + w < a || x > b) continue;
        if (mixed) g.fillStyle = inks.get(n.v) ?? [...inks.values()][0];
        g.fillRect(x, top + (hi - n.note) * each + (each - tall) / 2, Math.max(2, w - 1), tall);
      }
    }
    /* The samples of some channels of a file, at least from `a` to `b`. Those of a long file are fetched, and until they are here it is drawn from its peaks. */
    samples({buffer, peaks}, ids, a, b) {
      if (!(buffer instanceof DAW.Reel)) return {data: ids.map(c => buffer.getChannelData(c)), first: 0};
      const {SIZE} = DAW.Reel, i = Math.max(0, Math.floor(a / SIZE)), end = Math.min(buffer.count, Math.ceil((b + 2) / SIZE)), pieces = Array.from({length: Math.max(0, end - i)}, (_, n) => buffer.at(i + n));
      if (pieces.includes(null)) { Promise.all(pieces.map((_, n) => buffer.load(i + n))).then(() => { this.dirty = true; }); return {data: ids.map(c => peaks[c]), first: 0}; }
      return {data: ids.map(c => { const all = new Float32Array(pieces.length * SIZE); pieces.forEach((p, n) => p.copyFromChannel(all.subarray(n * SIZE), c)); return all; }), first: i * SIZE};
    }
    drawWave(g, k, x0, a, b, top, high, stereo) {
      const f = this.project.pool.get(k.fileId);
      if (!f?.buffer) {
        g.font = `500 12px ${DAW.FONT}`;
        g.fillText(f?.missing ? 'This file is missing. Import it again.' : 'Loading…', Math.max(x0, 0) + 8, top + high / 2 + 4);
        return;
      }
      // a stereo channel shows left above right; a mono channel shows one wave
      const lanes = stereo && f.peaks.length > 1 ? [[0], [1]] : [f.peaks.map((_, i) => i)];
      const shaped = !Blocks.plain(k), gain = Blocks.gain(k), rate = f.buffer.sampleRate, per = rate / this.pps, B = DAW.PEAK_BLOCK, px = 1 / devicePixelRatio, N = f.buffer.length;
      lanes.forEach((ids, i) => {
        const each = high / lanes.length, mid = top + each * (i + .5), amp = each * .48;
        const {data, first} = per * px >= B ? {data: ids.map(c => f.peaks[c]), first: 0} : this.samples(f, ids, (k.offset + (Math.max(a, x0) - x0) / this.pps) * rate, (k.offset + (b - x0) / this.pps) * rate);
        g.beginPath();
        for (let x = Math.max(a, x0); x < b; x += px) {
          const s0 = (k.offset + (x - x0) / this.pps) * rate, s1 = s0 + per * px;
          if (s0 >= N) break;
          let lo = 1, hi = -1;
          for (const d of data) {
            if (d.lo) for (let j = Math.floor(s0 / B), e = Math.min(d.lo.length, Math.ceil(s1 / B)); j < e; j++) { if (d.lo[j] < lo) lo = d.lo[j]; if (d.hi[j] > hi) hi = d.hi[j]; }
            else for (let j = Math.floor(s0) - first, e = Math.min(N - first, Math.max(j + 2, Math.ceil(s1) - first)); j < e; j++) { if (d[j] < lo) lo = d[j]; if (d[j] > hi) hi = d[j]; }
          }
          if (hi < lo) lo = hi = 0;
          if (shaped) { const t = (x - x0) / this.pps, by = k.curve || t < k.fadeIn || k.length - t < k.fadeOut ? Blocks.level(k, t) : gain; lo *= by; hi *= by; }
          const y = mid - clamp(hi, -1, 1) * amp, tall = (clamp(hi, -1, 1) - clamp(lo, -1, 1)) * amp;
          g.rect(x, y - .4, px, Math.max(.8, tall + .8));
        }
        g.fill();
      });
    }
  };
  DAW.clock = (t, places = 3) => { t = Math.max(0, t); const s = Math.floor(t * 10 ** places) / 10 ** places; return `${Math.floor(s / 60)}:${(s % 60).toFixed(places).padStart(places ? 3 + places : 2, '0')}`; };
}
