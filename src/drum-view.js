'use strict';
/* Working with the drums of a group (a track whose sound source is the drum machine): the steps, which are the Drums module of the Play view, and
   the Sound panel below, for a single drum or for the whole group. What is around the steps in Play is in play-drums.js.
   The steps are another view of a notes block on the timeline, so patterns are arranged like any other blocks. Blocks that play the same are
   one pattern, called A, B, C and so on, and what is done to the steps of one is done to all of them, unless `alone` is set.
   A step can hold a roll: 2 to 8 notes that fill it. They are ordinary notes too; the later ones carry `roll`, their place in it.
   `on` is what it needs from the app: {edit, touch, changed, save, say, hit, sure, busy, bank, select(strip), selected(), fx(strip, effect), freeze(group),
   show(bus, effect), bus(drum) for a new one, send(drum, a bus's id or 'new effect's type'), unsend(drum, bus), split(drum, as audio), keep() to save the kit, forget(kit)}. */
{
  const {h, clamp} = DAW, LEAST = 18, NEW = '+', FOLLOW = 'daw-drums-follow'; // the narrowest step, in pixels, that still is easy to hit
  let copied = null; // the steps of one drum: [{t, d, vel}], from the start of the block
  const GRIDS = [[2, '1/8'], [4, '1/16'], [8, '1/32'], [3, '1/8 triplets'], [6, '1/16 triplets']]; // steps in a quarter note
  const ROLLS = [2, 3, 4, 6, 8], SHAPES = [['even', 'Even'], ['up', 'Louder'], ['down', 'Softer']], SOFT = .3; // SOFT: where a roll that grows begins
  const VOLUME = {id: 'volume', group: 'Drum', label: 'Volume', def: 0, min: -60, max: 6, curve: 'fader', unit: 'vol'};
  const KNOBS = [VOLUME, {id: 'pan', group: 'Drum', label: 'Pan', def: 0, min: -1, max: 1, unit: 'pan', bipolar: true},
    {id: 'tune', group: 'Drum', label: 'Pitch', def: 0, min: -24, max: 24, step: 1, unit: 'st', bipolar: true},
    {id: 'decay', group: 'Drum', label: 'Decay', def: 4, min: .02, max: 4, curve: 'log', unit: 's', top: 'Full'}];
  const DROP = [{id: 'drop', group: 'Drum', label: 'Pitch drop', short: 'Drop', def: 0, min: 0, max: 60, step: 1, unit: 'st'}, {id: 'dropTime', group: 'Drum', label: 'Drop time', short: 'Time', def: .05, min: .005, max: .5, curve: 'log', unit: 's'}];
  /* A small knob with its value beside it. */
  DAW.slimKnob = (def, group, get, set) => {
    const put = v => { set(v); el.sync(); }, read = DAW.readout({...def, unit: def.id === 'volume' ? 'level' : def.id === 'pan' ? 'side' : def.unit}, get, put), knob = DAW.knob({...def, group}, get, put);
    const el = h('div', {className: 'tap value'}, knob, read);
    el.sync = () => { knob.sync(); read.sync(); };
    return el;
  };
  DAW.drumKnobs = {pad: KNOBS, drop: DROP, get span() { return SPAN; }};
  const SPAN = [{id: 'start', group: 'Drum', label: 'Start', def: 0, min: 0, max: 1, unit: '%'}, {id: 'end', group: 'Drum', label: 'End', def: 1, min: 0, max: 1, unit: '%'}];

  /* A swung sixteenth comes late: at 100% by a third of a sixteenth's length, which is a triplet feel. */
  const lateness = (swing, beat) => swing * beat / 12;
  const straighten = (rel, swing, beat) => { const s = beat / 4, k = Math.round(rel / s), late = lateness(swing, beat); return k & 1 && rel - k * s > late / 2 ? rel - late : rel; };

  DAW.DrumView = class {
    constructor(project, transport, on) {
      Object.assign(this, {project, transport, on, grid: 4, first: null, many: 0, spot: null, until: 0, alone: false, clip: null, channel: null});
      this.brush = 0; this.swell = 'even'; // what a click on a step makes: 0 for a hit, or the notes of a roll
      this.rolls = h('select', {'aria-label': 'What a click makes', onchange: () => { this.rolls.blur(); this.brush = +this.rolls.value; this.bend.hidden = !this.brush; }}, h('option', {value: 0}, 'One hit'), ROLLS.map(n => h('option', {value: n}, `Roll of ${n}`)));
      this.bend = h('select', {'aria-label': 'Loudness of the roll', hidden: true, onchange: () => { this.bend.blur(); this.swell = this.bend.value; }}, SHAPES.map(([v, t]) => h('option', {value: v}, t)));
      this.steps = h('select', {'aria-label': 'Step length', onchange: () => { this.steps.blur(); this.grid = +this.steps.value; this.first = null; this.draw(); }}, GRIDS.map(([v, t]) => h('option', {value: v}, t)));
      this.swing = h('input', {type: 'range', min: 0, max: 1, step: .01, 'aria-label': 'Swing', oninput: () => this.setSwing(+this.swing.value), onchange: () => { this.was = false; this.on.changed(); }});
      this.swung = h('output');
      this.pages = h('div', {className: 'pages', role: 'group', 'aria-label': 'Bars on show'});
      this.needle = h('i', {className: 'needle'});
      this.bars = h('div', {className: 'bar-line', ariaHidden: 'true'});
      this.rows = h('div', {className: 'pads', role: 'grid', 'aria-label': 'Drum steps'});
      this.field = h('div', {className: 'field'}, this.rows, this.needle);
      this.panel = h('div', {className: 'drum-panel'});
      this.rows.addEventListener('pointerdown', e => this.down(e));
      this.rows.addEventListener('pointermove', e => this.move(e));
      this.rows.addEventListener('pointermove', () => this.rest(1200)); // about to click, so the steps don't turn away
      for (const n of ['pointerup', 'pointercancel']) this.rows.addEventListener(n, () => this.up());
      this.rows.addEventListener('click', e => { const c = e.target.closest('.cell'); if (c && !e.detail && !on.busy()) { const {r, i, p} = this.grab(c), {col} = c.dataset; this.edit(() => this.put(p, i, !this.at(p, i).length)); this.focus(r, col); } }); // Enter
      this.rows.addEventListener('keydown', e => this.arrows(e));
      this.rows.addEventListener('contextmenu', e => { const c = e.target.closest('.cell'); if (c) this.stepMenu(e, c); });
      for (const [el, drum] of [[this.field, e => this.source.pads[e.target.closest?.('.pad')?.dataset.row] ?? this.source.current], [this.panel, () => this.source.current]]) { // a sound file dropped on a drum
        el.addEventListener('dragover', e => { e.preventDefault(); e.stopPropagation(); });
        el.addEventListener('drop', e => { e.preventDefault(); e.stopPropagation(); const f = e.dataTransfer.files[0]; if (f && !on.busy()) this.loadFile(drum(e), f); });
      }
    }
    get source() { return this.channel.sources.drums; }
    /* Takes a group, and the block `clip` of its notes. A group with none gets a draft, which comes into the song with its first hit. */
    take(channel, clip) {
      if (this.pending && this.pending === this.clip && channel === this.channel) return;
      clip ??= this.sketch(channel);
      if (channel !== this.channel) this.first = null;
      if (channel !== this.channel || clip.id !== this.clip?.id) this.spot = clip.start;
      this.channel = channel; this.clip = clip;
      this.source.onfile = () => { if (this.panel.isConnected && this.channel === channel) this.drawSide(); };
    }
    /* Goes to a block, and to the bars at the time `t` in it. */
    go(channel, clip, t = clip?.start) { this.pending = null; this.take(channel, clip); this.spot = t ?? this.clip.start; }
    /* Nothing turns by itself for so many milliseconds. */
    rest(ms) { this.until = Math.max(this.until, performance.now() + ms); }
    /* Whether the steps go along with the song. */
    get chase() { try { return localStorage.getItem(FOLLOW) !== 'off'; } catch { return this.along ?? true; } }
    set chase(on) { this.along = on; this.until = 0; try { localStorage.setItem(FOLLOW, on ? 'on' : 'off'); } catch { /* storage blocked: it lasts until the window closes */ } }
    /* Shows a group in the Sound panel, or with `drum` one drum of it. */
    show(channel, clip, drum = null) {
      this.take(channel, this.channel === channel && this.clip && channel.clips.includes(this.clip) ? this.clip : clip);
      this.drum = drum;
      this.drawSide();
    }

    get draft() { return !this.channel.clips.includes(this.clip); }
    sketch(channel) {
      const start = this.project.meter.where(this.transport.heard).start, had = this.sketched;
      if (had?.channel === channel && (this.drag || had.clip.start === start)) return had.clip;
      this.sketched = {channel, clip: this.fresh(channel, start)};
      return this.sketched.clip;
    }
    /* Puts the draft into the song. Call within an edit. */
    land() { if (this.draft) { this.channel.clips.push(this.clip); this.sketched = this.pending = null; } }

    // ---------- patterns
    /* Every notes block of the group with the letter of its pattern, in order: [{clip, letter}]. A pattern has the C when most of the blocks called "Drums C" play it, so a variation gets another letter. */
    get patterns() {
      const {revision} = this.project, {channel} = this, had = this.lettered;
      if (had?.revision === revision && had.channel === channel) return had.list;
      const seen = new Map(), near = v => Math.round(v * 1e4) / 1e4;
      const letters = [], own = k => /(?:^|\s)([A-Z])$/.exec(k.name ?? '')?.[1], free = () => { for (let n = 0; ; n++) { const l = String.fromCharCode(65 + n % 26) + (n > 25 ? Math.floor(n / 26) + 1 : ''); if (!letters.includes(l)) return l; } };
      const votes = new Map(); // letter -> how many of the blocks called by it play which pattern
      const blocks = channel.clips.filter(k => k.kind === 'notes').sort((a, b) => a.start - b.start).map(clip => {
        const key = JSON.stringify([near(clip.length), clip.notes.filter(n => n.t >= clip.offset - 1e-6 && n.t < clip.offset + clip.length - 1e-6).map(n => [near(n.t - clip.offset), n.note, n.vel, n.roll ?? 0]).sort((a, b) => a[0] - b[0] || a[1] - b[1])]);
        const l = own(clip);
        seen.set(key, null);
        if (l) { if (!votes.has(l)) votes.set(l, new Map()); const v = votes.get(l); v.set(key, (v.get(key) ?? 0) + 1); }
        return {clip, key};
      });
      for (const [l, v] of votes) { const [key] = [...v].reduce((a, b) => b[1] > a[1] ? b : a); if (!seen.get(key)) { seen.set(key, l); letters.push(l); } }
      const list = blocks.map(({clip, key}) => {
        if (!seen.get(key)) { const l = free(); letters.push(l); seen.set(key, l); }
        return {clip, letter: seen.get(key)};
      });
      this.lettered = {revision, channel, list};
      return list;
    }
    get letter() { return this.patterns.find(x => x.clip === this.clip)?.letter ?? ''; }
    /* The other blocks with the same pattern as the one on show. */
    get twins() { const {letter} = this; return this.patterns.filter(x => x.letter === letter && x.clip !== this.clip).map(x => x.clip); }
    /* Changes the steps, here and in the twins. */
    edit(fn) { this.rest(4000); const twins = this.alone ? [] : this.twins; this.on.edit(() => { this.land(); fn(); this.spread(twins); }); }
    spread(twins) {
      const {clip} = this, mine = clip.notes.filter(n => n.t >= clip.offset - 1e-6 && n.t < clip.offset + clip.length - 1e-6);
      for (const k of twins) k.notes = [...k.notes.filter(n => n.t < k.offset - 1e-6 || n.t >= k.offset + k.length - 1e-6), ...mine.map(n => ({...structuredClone(n), t: n.t - clip.offset + k.offset}))].sort((a, b) => a.t - b.t);
    }

    // ---------- steps and notes
    get beat() { return this.project.beat; }
    get length() { return this.beat / this.grid; }
    get count() { return this.clip ? Math.max(1, Math.round(this.clip.length / this.length)) : 0; }
    timeOf(i) { const rel = i * this.length, k = rel / (this.beat / 4); return this.clip.offset + rel + (this.grid === 4 || this.grid === 8 ? Math.floor(k + 1e-6) & 1 && Math.abs(k - Math.round(k)) < 1e-6 ? lateness(this.source.get('swing'), this.beat) : 0 : 0); }
    stepOf(n, clip = this.clip) { return Math.round(straighten(n.t - clip.offset, this.source.get('swing'), this.beat) / this.length); }
    /* Where a step ends. */
    spanOf(i) { return this.timeOf(i + 1) - this.timeOf(i); }
    /* The notes of a block, or of one drum in it, in groups: a roll is one group, any other hit is one by itself. */
    strikes(note, clip = this.clip, all = false) {
      const out = [], last = new Map(), {beat} = this;
      for (const n of clip.notes.filter(n => (note === undefined || n.note === note) && (all || (n.t >= clip.offset - 1e-6 && n.t < clip.offset + clip.length - 1e-6))).sort((a, b) => a.t - b.t)) {
        const g = last.get(n.note);
        if (n.roll && g && n.roll > (g.at(-1).roll ?? 0) && n.t - g.at(-1).t < beat) g.push(n);
        else { const g = [n]; last.set(n.note, g); out.push(g); }
      }
      return out;
    }
    at(p, i) { return this.strikes(p.note).filter(g => this.stepOf(g[0]) === i).flat(); }
    /* Puts a hit on a step, or takes what is there away. */
    put(p, i, yes, vel = 100) {
      const had = this.at(p, i);
      if (!yes) this.clip.notes = this.clip.notes.filter(n => !had.includes(n));
      else if (!had.length) { this.clip.notes.push({t: this.timeOf(i), d: this.length * .9, note: p.note, vel}); this.clip.notes.sort((a, b) => a.t - b.t); }
    }
    /* Fills the steps from `a` to `b` with `count` notes each, in place of what is there. With `shape` 'up' or 'down' they get louder or softer all the way. */
    roll(p, a, b, count, shape = 'even', vel = 100) {
      const had = new Set(), last = (b - a + 1) * count - 1, fresh = [];
      for (let i = a; i <= b; i++) {
        for (const n of this.at(p, i)) had.add(n);
        const t = this.timeOf(i), gap = this.spanOf(i) / count;
        for (let k = 0; k < count; k++) {
          const x = last ? ((i - a) * count + k) / last : 1, part = shape === 'even' ? 1 : SOFT + (1 - SOFT) * (shape === 'up' ? x : 1 - x);
          fresh.push({t: t + k * gap, d: gap * .9, note: p.note, vel: clamp(Math.round(vel * part), 1, 127), ...k ? {roll: k} : {}});
        }
      }
      this.clip.notes = [...this.clip.notes.filter(n => !had.has(n)), ...fresh].sort((x, y) => x.t - y.t);
    }
    /* Moves a group so that it starts at `from` and, if it is a roll, fills the time until `to`. */
    fit(g, from, to) {
      const by = from - g[0].t, gap = (to - from) / g.length;
      if (g.length > 1) for (const [k, n] of g.entries()) { n.t = from + k * gap; n.d = gap * .9; }
      else g[0].t += by;
    }
    /* Moves every swung hit on the track, so that the notes on the timeline are always what is heard. */
    setSwing(v) {
      const s = this.source, was = s.get('swing'), {beat} = this;
      if (!this.was) { this.project.mark(); this.was = true; }
      const move = t => { const rel = straighten(t, was, beat), i = Math.round(rel / (beat / 4)); return rel + (i & 1 && Math.abs(rel - i * beat / 4) < beat / 48 ? lateness(v, beat) : 0); };
      for (const k of this.channel.clips) if (k.kind === 'notes') for (const g of this.strikes(undefined, k, true)) {
        const at = g[0].t - k.offset, end = at + (g.at(-1).t - g[0].t) * g.length / Math.max(1, g.length - 1);
        this.fit(g, k.offset + move(at), k.offset + move(end));
      }
      s.set('swing', v);
      this.swung.textContent = `${Math.round(v * 100)}%`;
    }
    /* A new empty pattern of two bars: at the playhead, or after the last block if there is one already. Returns its block. */
    create() {
      const {meter} = this.project, {clips} = this.channel, bar = meter.where(this.transport.heard).start, after = t => this.twoBars(t);
      const taken = clips.some(k => k.start < after(bar) - .001 && k.start + k.length > bar + .001), last = Math.max(0, ...clips.map(k => k.start + k.length)), at = meter.where(last + .001).start;
      const start = !taken ? bar : last - at < .002 ? at : meter.barAfter(last);
      const clip = this.fresh(this.channel, start);
      this.on.edit(() => { clips.push(clip); });
      return clip;
    }
    twoBars(t) { const {meter} = this.project; return meter.barAfter(meter.barAfter(t + .001) + .001); }
    fresh(channel, start) { return {id: DAW.uid(), kind: 'notes', name: channel.name, start, offset: 0, length: this.twoBars(start) - start, notes: []}; }
    /* Makes the block twice as long, and plays it again in the new half. */
    doubleUp() {
      const {clip} = this, {offset, length} = clip, next = this.channel.clips.some(k => k !== clip && k.start >= clip.start + length - .001 && k.start < clip.start + 2 * length - .001);
      if (next) { this.on.say('There is no room: another block follows this one.'); return; }
      this.on.edit(() => {
        const mine = clip.notes.filter(n => n.t >= offset - 1e-6 && n.t < offset + length - 1e-6);
        clip.notes = [...clip.notes.filter(n => n.t < offset + length - 1e-6), ...mine.map(n => ({...structuredClone(n), t: n.t + length}))].sort((a, b) => a.t - b.t);
        clip.length = length * 2;
      });
    }
    // ---------- the steps of one drum
    hits(p) { const {clip} = this; return clip ? clip.notes.filter(n => n.note === p.note && n.t >= clip.offset - 1e-6 && n.t < clip.offset + clip.length - 1e-6) : []; }
    /* Puts `notes` in place of what a drum plays in this block. Their times count from its start. */
    lay(p, notes) { const {clip} = this, had = new Set(this.hits(p)); clip.notes = [...clip.notes.filter(n => !had.has(n)), ...notes.filter(n => n.t < clip.length - 1e-6).map(n => ({...n, t: n.t + clip.offset, note: p.note}))].sort((a, b) => a.t - b.t); }
    lift(p) { return this.hits(p).map(({note, ...n}) => ({...structuredClone(n), t: n.t - this.clip.offset})); }
    /* Moves them round by some steps: what goes out at one end comes in at the other. */
    shift(p, by) {
      const {count, clip} = this;
      this.edit(() => {
        for (const g of this.strikes(p.note)) {
          const i = this.stepOf(g[0]), to = (i + by + count) % count, t = clamp(g[0].t + this.timeOf(to) - this.timeOf(i), clip.offset, clip.offset + clip.length - .001);
          this.fit(g, t, t + this.spanOf(to));
        }
        clip.notes.sort((a, b) => a.t - b.t);
      });
    }
    fill(p, every) { this.edit(() => this.lay(p, Array.from({length: Math.ceil(this.count / every)}, (_, i) => ({t: this.timeOf(i * every) - this.clip.offset, d: this.length * .9, vel: 100})))); }
    /* Another drum with the same sound and the same steps in every block, on a note of its own. */
    twin(p) {
      const s = this.source;
      if (s.pads.length >= s.constructor.MOST) { this.on.say('A drum machine has up to 16 drums.'); return; }
      this.on.edit(() => {
        const {id, note, name, ...d} = structuredClone(p), all = new Set(s.pads.map(x => x.name)), stem = name.replace(/ \d+$/, '').slice(0, 36);
        let n = 2;
        while (all.has(`${stem} ${n}`)) n++;
        const q = s.addPad({...d, name: `${stem} ${n}`});
        for (const k of this.channel.clips) if (k.kind === 'notes') k.notes = [...k.notes, ...k.notes.filter(n => n.note === note).map(n => ({...structuredClone(n), note: q.note}))].sort((a, b) => a.t - b.t);
        s.setPads([...s.pads.filter(x => x !== q).flatMap(x => x === p ? [p, q] : [x])]); // right below
      });
    }
    wipe() { this.edit(() => { this.clip.notes = []; }); this.on.say(`Cleared the pattern. Undo brings it back.`); }
    async chooseKit(name) {
      const s = this.source, c = this.channel, mine = DAW.kits.find(name), {pool} = this.project;
      const pads = mine && await DAW.kits.open(name); // its sound files first
      if (!this.project.channels.includes(c) || c.source !== s) return;
      this.on.edit(() => { s.loadKit(name, pads || undefined); s.fetch(id => pool.load(id)); });
      const lost = new Set(c.clips.flatMap(k => k.notes ?? []).map(n => n.note).filter(n => !s.pad(n)));
      this.on.say(`${name}.${lost.size ? ' Some hits have no drum in this kit and are silent.' : ''} Undo brings the last kit back.`);
    }

    // ---------- the grid
    /* What is on show: 1, 2, 4 or 8 bars of the song, as many as fill the width with steps that are easy to hit, but no more than twice what the
       group plays. {first, many, t0, t1, cols, bars}: `cols` has the {clip, i} of every column, `i` a step of that block, or nothing between blocks. */
    layout() {
      const {clip, project: {meter}, length} = this, bar = t => meter.where(t + 1e-4).bar, last = k => bar(Math.max(k.start, k.start + k.length - .003));
      const list = [clip, ...this.channel.clips.filter(k => k.kind === 'notes' && k !== clip).sort((a, b) => a.start - b.start)], lead = Math.min(...list.map(k => bar(k.start))), most = Math.max(...list.map(last)) - lead + 1;
      const from = bar(clip.start), to = last(clip), spot = bar(clamp(this.spot ?? clip.start, clip.start, clip.start + clip.length - .003)), wide = (this.field.clientWidth || 1200) - 214;
      const span = (b, n) => Math.max(1, Math.round((meter.timeOf(b + n) - meter.timeOf(b)) / length));
      let many = 8;
      while (many > 1 && (wide / span(spot, many) < LEAST || many > 2 && many / 2 >= most)) many /= 2;
      if (many !== this.many) { this.many = many; this.first = null; }
      const long = to - from + 1 > many, seen = b => spot >= b && spot < b + many && (long || from >= b && to < b + many);
      if (this.first === null || !seen(this.first)) { // pages count from the first block, so that a song turns evenly
        const page = lead + Math.floor((from - lead) / many) * many;
        this.first = long ? from + Math.floor((spot - from) / many) * many : seen(page) ? page : from;
      }
      const {first} = this, t0 = meter.timeOf(first), t1 = meter.timeOf(first + many), cols = Array(span(first, many)).fill(null);
      for (const k of list) {
        const count = Math.max(1, Math.round(k.length / length)), off = Math.round((k.start - t0) / length);
        for (let i = Math.max(0, -off); i < count && i + off < cols.length; i++) cols[i + off] ??= {clip: k, i};
      }
      return {first, many, t0, t1, cols, bars: Array.from({length: many}, (_, i) => Math.round((meter.timeOf(first + i) - t0) / length)), from, long, pages: long ? Math.ceil((to - from + 1) / many) : 1};
    }
    sees(t) { return !!this.shown && t >= this.shown.t0 - 1e-6 && t < this.shown.t1 - 1e-6; }
    /* Makes the block that a step belongs to the one to edit. Between blocks that is a new one of up to two bars, which comes into the song with its first hit. */
    grab(c) {
      const {cols, t0} = this.shown, col = +c.dataset.col, r = +c.dataset.row, p = this.source.pads[r];
      let {clip, i} = cols[col] ?? {};
      if (!clip) {
        const t = t0 + col * this.length, all = this.channel.clips, start = Math.max(this.project.meter.where(t + 1e-4).start, ...all.map(k => k.start + k.length).filter(x => x <= t + this.length / 2)), next = Math.min(...all.map(k => k.start).filter(x => x > t));
        clip = this.fresh(this.channel, start); clip.length = Math.min(clip.length, next - start);
        i = clamp(Math.round((t - start) / this.length), 0, Math.max(0, Math.round(clip.length / this.length) - 1));
        this.pending = clip;
      }
      else this.pending = null;
      if (clip !== this.clip) { this.clip = clip; this.spot = clip.start + (i + .5) * this.length; this.turned?.(); }
      return {r, i, p, col};
    }
    /* Draws the steps. `heads` makes the row of a drum beside its steps, see play-drums.js. */
    draw() {
      if (!this.channel || !this.heads) return;
      const s = this.source, {clip} = this, {first, many, cols, bars, from, long, pages} = this.shown = this.layout(), total = cols.length, name = b => `${b + 1}`;
      this.steps.value = this.grid;
      this.swing.value = s.get('swing'); this.swung.textContent = `${Math.round(s.get('swing') * 100)}%`;
      this.swing.disabled = this.draft;
      this.pages.replaceChildren(...!long ? [] : Array.from({length: pages}, (_, i) => { // the parts of a block that is longer than what fits
        const a = from + i * many, b = Math.min(a + many - 1, this.project.meter.where(clip.start + clip.length - .003).bar);
        return h('button', {type: 'button', 'aria-pressed': first === a, 'aria-label': a === b ? `Bar ${name(a)}` : `Bars ${name(a)} to ${name(b)}`, onclick: () => { this.first = a; this.spot = Math.max(clip.start, this.project.meter.timeOf(a)); this.rest(4000); this.draw(); this.turned?.(); }}, a === b ? name(a) : `${name(a)}–${name(b)}`);
      }));
      const hits = new Map(), letters = new Map(this.patterns.map(x => [x.clip, x.letter])), parts = []; // the blocks on show: {clip, a, b}
      for (const [col, x] of cols.entries()) if (x) { if (parts.at(-1)?.clip === x.clip && parts.at(-1).b === col) parts.at(-1).b++; else parts.push({clip: x.clip, a: col, b: col + 1}); }
      for (const k of new Set(parts.map(x => x.clip))) for (const g of this.strikes(undefined, k)) { const key = `${g[0].note} ${k.id} ${this.stepOf(g[0], k)}`; hits.set(key, [...hits.get(key) ?? [], ...g.map(n => n.vel)]); }
      const bar = col => bars.findLastIndex(b => b <= col), beats = ((this.field.clientWidth || 1200) - 214) / total * this.grid >= 70;
      const marks = JSON.stringify([first, bars, total, this.grid, beats, parts.map(x => [x.a, x.b, letters.get(x.clip), x.clip === clip])]);
      if (marks !== this.marks) { // the blocks, the bars and the beats above the steps
        this.marks = marks;
        const list = parts.map(({clip: k, a, b}) => { const el = h('i', {className: k === clip ? 'part now' : 'part'}); el.style.left = a / total * 100 + '%'; el.style.width = `calc(${(b - a) / total * 100}% - 3px)`; return el; });
        for (let i = 0; i < total; i++) {
          const n = bar(i), x = (i - bars[n]) / this.grid, part = parts.find(x => x.a === i), letter = part && letters.get(part.clip);
          if (x !== Math.floor(x) || x && !beats && !letter) continue;
          const el = h('span', {className: x ? '' : 'whole'}, letter ? h('b', {className: part.clip === clip ? 'now' : ''}, letter) : null, x ? `${x + 1}` : `Bar ${name(first + n)}`);
          el.style.left = i / total * 100 + '%'; list.push(el);
        }
        this.bars.replaceChildren(...list);
      }
      const shape = JSON.stringify([this.channel.id, s.pads.map(p => p.id), total, this.grid, bars]);
      if (shape !== this.shape) {
        this.shape = shape;
        this.cells = new Map();
        const heads = this.heads();
        this.rows.replaceChildren(...s.pads.map((p, r) => {
          const line = h('div', {className: 'line'}), cells = [];
          for (let i = 0; i < total; i++) {
            const c = h('button', {type: 'button', className: `cell${Math.floor((i - bars[bar(i)]) / this.grid) % 2 ? ' odd' : ''}${i && bars.includes(i) ? ' bar' : ''}`, tabIndex: r || i ? -1 : 0, 'data-row': r, 'data-col': i});
            cells.push(c); this.cells.set(r + ' ' + i, c);
          }
          line.append(...cells);
          line.style.setProperty('--n', total);
          return h('div', {className: 'pad', role: 'row', 'data-row': r}, heads[r], line);
        }));
        this.owned = '';
      }
      const owned = parts.map(x => [x.a, x.b, x.clip === clip]).join(';');
      if (owned !== this.owned) { // which steps belong to the block that is being edited, to another one, or to none
        this.owned = owned;
        for (const c of this.cells.values()) { const x = cols[c.dataset.col]; c.classList.toggle('void', !x); c.classList.toggle('else', !!x && x.clip !== clip); }
      }
      s.pads.forEach((p, r) => {
        const el = this.rows.children[r];
        el.style.setProperty('--hit', DAW.paint(s.strip(p)));
        el.classList.toggle('quiet', !s.open(p)); el.classList.toggle('now', p === s.current);
        for (const [i, x] of cols.entries()) this.mark(r, i, x ? hits.get(`${p.note} ${x.clip.id} ${x.i}`) : undefined);
      });
    }
    /* What can be done to a drum. `rename`, `colors` and `open(view)` come from where it was asked for. */
    menu(e, p, {rename, colors, open}) {
      const {on, clip} = this, own = this.hits(p).length > 0, only = this.source.pads.length < 2, {buses} = this.project, d = this.source.strip(p), cold = !!this.channel.frozen, put = change => () => { d.setStrip(change); on.look(); };
      DAW.menu(e, [rename && {text: 'Rename', run: rename}, colors, '-', {text: 'Mute', on: p.mute, run: put({mute: !p.mute})}, {text: 'Solo', on: p.solo, run: put({solo: !p.solo})}, '-',
        {text: 'Show sound', run: () => open('sound')}, {text: 'Show piano roll', run: () => open('notes')}, {text: 'Show effects', run: () => open('effects')}, '-',
        {text: 'New bus for this drum', run: () => on.bus(p)}, p.out && {text: `Play in ${this.channel.name} again`, run: () => this.route(p, '')},
        ...buses.filter(b => b.fx && b.id !== p.out && (!b.mix || p.sends.some(d => d.to === b.id))).map(b => { const sends = p.sends.some(d => d.to === b.id); return {text: `Send to ${b.name}`, on: sends, run: () => sends ? on.unsend(p, b) : on.send(p, b.id)}; }), '-',
        {text: 'Split out as a MIDI track', off: only || cold, run: () => on.split(p, false)}, {text: 'Split out as an audio track', off: only || cold, run: () => on.split(p, true)}, '-',
        {text: 'Copy its steps', off: !own, run: () => { copied = this.lift(p); on.say(`Copied the steps of ${p.name}. Paste them on any drum.`); }},
        {text: 'Paste steps', off: !copied || !clip || cold, run: () => this.edit(() => this.lay(p, copied))},
        {text: 'Shift steps left', off: !own || cold, run: () => this.shift(p, -1)}, {text: 'Shift steps right', off: !own || cold, run: () => this.shift(p, 1)},
        ...[1, 2, 4].map(n => ({text: `Fill ${n === 1 ? 'every step' : `every ${n} steps`}`, off: !clip || cold, run: () => this.fill(p, n)})),
        {text: 'Clear its steps', off: !own || cold, run: () => this.edit(() => this.lay(p, []))}, '-',
        {text: 'Duplicate the drum', off: cold || this.source.pads.length >= this.source.constructor.MOST, run: () => this.twin(p)}, {text: 'Delete the drum…', off: only || cold, run: () => this.remove(p)}].filter(Boolean), p.name);
    }

    // ---------- where drums play
    /* Has a drum play into a bus by itself, or with '' in the machine. */
    route(p, to) { this.on.edit(() => { p.out = to; p.sends = p.sends.filter(d => d.to !== to); this.source.reroute(); }); }
    /* The controls for that: {out, taps: [{el, knob}], add}. */
    ways(p) {
      const {project, on} = this, s = this.source, {buses} = project;
      const out = h('select', {'aria-label': `${p.name} plays into`, onchange: () => { const to = out.value; out.blur(); if (to === NEW) { out.value = p.out; on.bus(p); } else this.route(p, to); }},
        [['', this.channel.name], ...buses.filter(b => !b.mix || b.id === p.out).map(b => [b.id, b.name]), [NEW, 'New bus…']].map(([value, text]) => h('option', {value}, text)));
      out.value = p.out;
      const add = h('select', {className: 'add', 'aria-label': `Add a send to ${p.name}`, onchange: () => { const {value} = add; add.value = ''; add.blur(); on.send(p, value); }});
      DAW.Mixer.offer(add, buses.filter(b => b.fx && !b.mix && b.id !== p.out && !p.sends.some(d => d.to === b.id)));
      const taps = p.sends.map(d => ({to: d.to, ...this.tap(p, d, project.strip(d.to))}));
      return {out, taps, add};
    }
    tap(p, d, bus) {
      const {on} = this, s = this.source, menu = e => DAW.menu(e, [
        {text: `Show the effects of ${bus.name}`, run: () => on.show(bus, bus.effects[0])}, '-',
        {text: 'Before the volume', on: d.pre, run: () => on.edit(() => { d.pre = !d.pre; s.reroute(); })}, '-',
        {text: 'Delete send', run: () => on.unsend(p, bus)}], `Send to ${bus.name}`);
      const level = () => p.sends.find(x => x.to === bus.id) ?? d;
      return DAW.Mixer.tap({group: p.name, bus, pre: d.pre, get: () => level().level, set: v => { const x = level(), was = x.level; x.level = v; s.applyPad(p); on.save(); DAW.turned(s, [[`${p.id}.send.${bus.id}`, was]]); }, open: on.show, menu, drop: () => on.unsend(p, bus)});
    }
    /* Shows the velocities of the step in a column: none, one, or those of a roll, which stand beside each other. */
    mark(r, i, vels = []) {
      const c = this.cells.get(r + ' ' + i), text = vels.join(' ');
      if (!c || c.vels === text) return;
      const many = vels.length > 1, most = Math.max(0, ...vels);
      c.vels = text;
      c.setAttribute('aria-pressed', !!vels.length);
      c.setAttribute('aria-label', `${this.source.pads[r].name}, bar ${this.shown.first + this.shown.bars.findLastIndex(b => b <= i) + 1}, step ${i - this.shown.bars.findLast(b => b <= i) + 1}${many ? `, roll of ${vels.length}` : ''}${most ? `, velocity ${most}` : ''}`);
      c.style.setProperty('--v', many ? 0 : most / 127);
      c.replaceChildren(...many ? vels.map(v => { const x = h('i'); x.style.setProperty('--v', v / 127); return x; }) : []);
    }
    /* Shows a step as it is now. */
    remark(r, i) { this.mark(r, this.shown.cols.findIndex(x => x?.clip === this.clip && x.i === i), this.at(this.source.pads[r], i).map(n => n.vel)); }
    stepMenu(e, c) {
      const {r, i, p} = this.grab(c), had = this.at(p, i), vel = Math.max(0, ...had.map(n => n.vel)) || 100, n = had.length, busy = !!this.channel.frozen;
      const set = (count, shape) => () => { this.edit(() => this.roll(p, i, i, count, shape, vel)); this.sample(p, i); };
      this.pick(r);
      DAW.menu(e, [{text: 'One hit', letter: '1', on: n === 1, off: busy, run: set(1)}, ...ROLLS.map(k => ({text: `Roll of ${k}`, letter: String(k), on: n === k, off: busy, run: set(k)})), '-',
        ...SHAPES.map(([v, t]) => ({text: v === 'even' ? 'Evenly loud' : `Getting ${t.toLowerCase()}`, off: n < 2 || busy, run: set(n, v)})), '-',
        {text: 'Clear the step', off: !n || busy, run: () => this.edit(() => this.put(p, i, false))}], `${p.name}, step ${i + 1}`);
    }
    /* Plays what is on a step, unless the song plays. */
    sample(p, i) { if (this.transport.playing) return; const g = this.at(p, i), run = [...g]; for (const n of run) setTimeout(() => this.on.hit(p.note, n.vel), (n.t - g[0].t) * 1000); }
    pick(r, play) {
      const p = this.source.pads[r];
      if (!p) return;
      this.on.select(this.source.strip(p));
      if (play) this.on.hit(p.note);
    }

    // ---------- the pointer: a click turns a step on or off, sideways paints the same on others, up and down sets how hard it hits
    down(e) {
      const c = e.target.closest('.cell');
      if (!c || e.button || DAW.forMenu(e) || this.on.busy()) return;
      const {r, i, p, col} = this.grab(c), had = this.at(p, i), brush = this.brush;
      this.rows.setPointerCapture(e.pointerId);
      e.preventDefault(); this.cells.get(r + ' ' + col)?.focus({preventScroll: true});
      this.rest(4000);
      // a press on what it would make takes that away again
      const wipe = had.length > 0 && (!brush || had.length === brush);
      this.drag = {r, i, p, y: e.clientY, x: e.clientX, wipe, brush, vel: Math.max(0, ...had.map(n => n.vel)) || 100, mode: '', seen: new Set([i])};
      this.pick(r);
      this.drag.twins = this.alone ? [] : this.twins;
      this.project.mark();
      if (this.draft) { this.land(); this.draw(); }
      if (wipe) return;
      if (brush) this.roll(p, i, i, brush, this.swell, this.drag.vel); else this.put(p, i, true);
      this.remark(r, i); this.sample(p, i);
    }
    move(e) {
      const d = this.drag;
      if (!d) return;
      const x = e.clientX - d.x, y = d.y - e.clientY;
      if (!d.mode && Math.hypot(x, y) > 5) d.mode = Math.abs(y) > Math.abs(x) ? 'level' : 'paint';
      if (d.mode === 'level') {
        d.was ??= this.at(d.p, d.i).map(n => [n, n.vel]);
        const vel = clamp(Math.round(d.vel + y * 1.2), 1, 127);
        for (const [n, was] of d.was) n.vel = clamp(Math.round(was * vel / d.vel), 1, 127); // a roll keeps its shape
        this.remark(d.r, d.i);
        this.on.say(`${d.p.name}, step ${d.i + 1}: velocity ${vel}`);
      } else if (d.mode === 'paint') {
        const box = this.rows.querySelector('.line').getBoundingClientRect(), {cols} = this.shown, mine = x => x?.clip === this.clip, i = cols[clamp(Math.floor((e.clientX - box.left) / box.width * cols.length), cols.findIndex(mine), cols.findLastIndex(mine))].i; // painting stays in the block
        if (d.wipe && !d.wiped) { d.wiped = true; this.put(d.p, d.i, false); this.remark(d.r, d.i); }
        const [a, b] = [d.at ?? d.i, i], grown = d.seen.size;
        for (let k = Math.min(a, b); k <= Math.max(a, b); k++) if (!d.seen.has(k)) { d.seen.add(k); if (d.wipe || !d.brush) { this.put(d.p, k, !d.wipe); this.remark(d.r, k); } }
        if (d.brush && !d.wipe && d.seen.size > grown) { // the shape goes over all of it
          const all = [...d.seen], lo = Math.min(...all), hi = Math.max(...all);
          this.roll(d.p, lo, hi, d.brush, this.swell, d.vel);
          for (let k = lo; k <= hi; k++) this.remark(d.r, k);
        }
        d.at = b;
      }
    }
    up() {
      const d = this.drag;
      if (!d) return;
      this.drag = null; this.rest(4000);
      if (!d.mode && d.wipe) { this.put(d.p, d.i, false); this.remark(d.r, d.i); }
      this.spread(d.twins);
      this.on.changed();
    }
    focus(r, i) { const c = this.cells.get(r + ' ' + i); if (c) { this.pick(r); this.cells.get(r + ' ' + i).focus(); } }
    /* Puts so many hits into a step. */
    stamp(c, count) {
      const at = this.grab(c), {p, i} = at;
      this.edit(() => this.roll(p, i, i, count, this.swell, Math.max(0, ...this.at(p, i).map(n => n.vel)) || 100));
      this.sample(p, i);
      return at;
    }
    arrows(e) {
      const c = e.target.closest('.cell'), many = !e.metaKey && !e.ctrlKey && !e.altKey && [1, ...ROLLS].find(n => String(n) === e.key);
      if (c && many && !this.on.busy()) { // a number makes a roll of so many
        const {r, col} = this.stamp(c, many);
        e.preventDefault(); e.stopPropagation();
        this.focus(r, col);
        return;
      }
      const d = {ArrowLeft: [0, -1], ArrowRight: [0, 1], ArrowUp: [-1, 0], ArrowDown: [1, 0]}[e.key];
      if (!c || !d || e.metaKey || e.ctrlKey) return;
      e.preventDefault(); e.stopPropagation();
      this.focus(+c.dataset.row + d[0], +c.dataset.col + d[1]);
    }
    /* Called every time the screen is drawn: moves the needle. What turns the bars is `frame` in play-drums.js. */
    frame() {
      const {heard, playing} = this.transport, line = this.rows.querySelector('.line'), on = playing && !!line && this.sees(heard);
      this.needle.hidden = !on;
      if (on) this.needle.style.transform = `translateX(${line.offsetLeft + line.parentNode.offsetLeft + (heard - this.shown.t0) / (this.shown.t1 - this.shown.t0) * line.offsetWidth}px)`;
    }

    // ---------- the chosen drum
    async loadFile(p, file) {
      this.on.say(`Reading ${file.name}…`);
      try {
        const {item} = await this.project.pool.add(await file.arrayBuffer(), file.name);
        if (!this.source.pads.includes(p)) return;
        this.on.edit(() => { this.source.setFile(p, item); this.source.now = p.id; });
        this.on.say(`${p.name} now plays ${file.name}`);
      } catch (e) { this.on.say(e.message); }
    }
    async remove(p) {
      const s = this.source, c = this.channel, hits = c.clips.flatMap(k => k.notes ?? []).filter(n => n.note === p.note).length;
      if (s.pads.length < 2) { this.on.say('A drum machine needs at least one drum.'); return; }
      if (!await this.on.sure(p.name, hits ? `Its ${hits === 1 ? 'hit goes' : `${hits} hits go`} too.` : 'It has no hits yet.') || !s.pads.includes(p)) return;
      this.on.edit(() => { for (const k of c.clips) if (k.kind === 'notes') k.notes = k.notes.filter(n => n.note !== p.note); s.setPads(s.pads.filter(x => x !== p)); });
    }
    /* The knobs follow what automation does. */
    follow() { for (const k of this.moving ?? []) k.sync(); }
    /* The kit of the group: [the list of kits, Save, and an X for one of your own]. */
    kits() {
      const s = this.source, own = s.constructor.kits, mine = DAW.kits.names.filter(k => !own.includes(k)), some = (label, names) => names.length ? [h('optgroup', {label}, names.map(k => h('option', {value: k}, k)))] : [];
      const kit = h('select', {'aria-label': 'Kit', onchange: () => { const k = kit.value; kit.blur(); this.chooseKit(k); }}, own.includes(s.preset) || mine.includes(s.preset) ? [] : [h('option', {value: s.preset}, s.preset || 'Not saved')], ...some('Built in', own), ...some('Yours', mine));
      kit.value = s.preset;
      return [kit, h('button', {type: 'button', 'aria-label': 'Save this kit', onclick: () => this.on.keep()}, 'Save…'), mine.includes(s.preset) ? h('button', {type: 'button', className: 'forget', 'aria-label': `Delete the kit ${s.preset}`, onclick: () => this.on.forget(s.preset)}, DAW.icon('close')) : null];
    }
    addDrum() {
      const s = this.source;
      if (this.on.busy()) return;
      if (s.pads.length >= s.constructor.MOST) { this.on.say('A group of drums has up to 16.'); return; }
      let p;
      this.on.edit(() => { p = s.addPad(); });
      this.on.select(s.strip(p));
    }
    drawSide() {
      const s = this.source, scroll = this.panel.scrollTop, id = this.drum?.id ?? this.channel.id, group = (name, ...kids) => h('section', {className: 'group', role: 'group', 'aria-label': name}, h('div', {className: 'top'}, h('h3', {}, name)), ...kids);
      this.panel.replaceChildren(...this.drum ? this.oneDrum(this.drum.pad, group) : this.allDrums(group));
      this.panel.scrollTop = this.panel.dataset.id === id ? scroll : 0;
      this.panel.dataset.id = id;
    }
    /* The whole group: its kit, and its drums to choose from. */
    allDrums(group) {
      const s = this.source, {on} = this, C = s.constructor, knob = DAW.knob({...C.schema.find(p => p.id === 'level'), group: 'Drums'}, () => s.get('level'), v => { s.set('level', v); on.save(); });
      this.moving = [knob];
      const chips = s.pads.map(p => { const d = s.strip(p), b = h('button', {type: 'button', onclick: () => { on.select(d); on.hit(p.note); }}, h('i'), p.name); b.firstChild.style.background = DAW.paint(d); return b; });
      return [group('Kit', h('div', {className: 'row'}, this.kits()), h('div', {className: 'row'}, h('button', {type: 'button', className: 'main', hidden: !!DAW.play?.on && DAW.play.now === 'drums', onclick: () => DAW.Play.open('drums', this.clip ?? undefined)}, 'Open in Play'))),
        group('All drums', h('div', {className: 'knobs'}, knob)), Object.assign(group(`${s.pads.length} drums`, h('div', {className: 'drum-chips'}, chips, h('button', {type: 'button', className: 'plus', onclick: () => this.addDrum()}, DAW.icon('add'), 'Add a drum'))), {className: 'group many'})];
    }
    /* One drum: what it plays, its knobs, its effects, and where it goes. */
    oneDrum(p, group) {
      const s = this.source, {on} = this, d = s.strip(p), synth = p.kind === 'synth', knobs = [];
      const set = (to, key, after) => v => { // the start and the end of a file push each other
        const was = {...to}, part = to === p ? '' : to === p.synth ? 'synth.' : 'file.';
        to[key] = v; after?.(v); s.apply(); on.look(); on.save();
        DAW.turned(s, Object.keys(was).filter(k => typeof was[k] !== 'object' && was[k] !== to[k]).map(k => [`${p.id}.${part}${k}`, was[k]]));
      };
      const knob = (def, to) => { const k = DAW.knob(def, () => to[def.id], set(to, def.id, def.id === 'start' ? v => { p.file.end = Math.max(p.file.end, Math.min(1, v + .001)); } : def.id === 'end' ? v => { p.file.start = Math.min(p.file.start, Math.max(0, v - .001)); } : null)); knobs.push(k); return k; };
      const kind = DAW.choice({id: 'kind', label: 'Sound', group: 'Sound', options: [['bank', 'General MIDI'], ['synth', 'Synth'], ['file', 'Sound file']]}, () => p.kind, v => { if (v !== p.kind) on.edit(() => { p.kind = v; if (s.plain(p)) p.name = DAW.stem(s.library(this.project.pool).find(x => x.name === s.chosen)?.name ?? '') || p.name; s.apply(); }); });
      const sounds = s.library(this.project.pool), cats = new Map(), chosen = sounds.findIndex(x => x.name === s.chosen);
      sounds.forEach((x, i) => { if (!cats.has(x.cat)) cats.set(x.cat, []); cats.get(x.cat).push(h('option', {value: i}, x.name)); });
      const sound = h('select', {'aria-label': 'Sound', onchange: () => { const x = sounds[sound.value]; sound.blur(); on.edit(() => s.loadPreset(x)); on.hit(p.note); }}, chosen < 0 ? h('option', {value: -1}, s.chosen || (sounds.length ? 'Choose one' : 'No files yet')) : null, [...cats].map(([label, list]) => h('optgroup', {label}, list)));
      sound.value = chosen;
      const cut = h('select', {'aria-label': 'Cut-off group', onchange: () => { const v = +cut.value; cut.blur(); on.edit(() => { p.group = v; }); }}, [[0, 'None'], [1, 'Group 1'], [2, 'Group 2'], [3, 'Group 3']].map(([v, t]) => h('option', {value: v}, t)));
      cut.value = p.group;
      const taken = new Set(s.pads.filter(x => x !== p).map(x => x.note));
      const note = h('select', {'aria-label': 'MIDI note', onchange: () => { const v = +note.value, was = p.note; note.blur(); on.edit(() => { for (const k of this.channel.clips) for (const n of k.notes ?? []) if (n.note === was) n.note = v; p.note = v; }); }},
        Array.from({length: 128}, (_, n) => h('option', {value: n, disabled: taken.has(n)}, DAW.noteName(n))));
      note.value = p.note;
      const ways = this.ways(p);
      const pick = h('input', {type: 'file', id: 'drum-file', className: 'file', accept: '.mp3,.wav,audio/*', onchange: e => { const f = e.target.files[0]; e.target.value = ''; if (f) this.loadFile(p, f); }});
      const lost = p.file.fileId && this.project.pool.get(p.file.fileId)?.missing;
      const file = p.kind === 'file' && h('div', {className: 'row'}, h('label', {className: 'button' + (p.file.fileId ? '' : ' main'), htmlFor: 'drum-file'}, p.file.fileId ? 'Change the file' : 'Choose a sound file'), pick, h('span', {className: 'which'}, lost ? `${p.file.name} is missing.` : p.file.fileId ? '' : 'or drop one here'));
      const add = h('select', {className: 'add', 'aria-label': `Add an effect to ${p.name}`, onchange: () => { let e; const {value} = add; add.blur(); on.edit(() => { e = d.addEffect(value); }); on.fx(d, e); }}, h('option', {value: ''}, '+ Effect'), DAW.offered().map(E => h('option', {value: E.type}, E.label)));
      const line = (text, ...els) => h('div', {className: 'pair'}, h('span', {}, text), ...els);
      const parts = [Object.assign(group(p.name, kind, line('Sound', sound), file || null, line('Cuts off', cut), line('MIDI note', note)), {className: 'group what'}),
        group('This drum', h('div', {className: 'knobs'}, KNOBS.map(x => knob(x, p)), synth ? DROP.map(x => knob(x, p.synth)) : p.kind === 'file' ? SPAN.map(x => knob(x, p.file)) : null)),
        Object.assign(group('Effects on this drum only', h('div', {className: 'drum-chips'}, d.effects.map(e => { const b = h('button', {type: 'button', 'aria-label': `Open ${e.constructor.label}`, onclick: () => on.fx(d, e)}, e.constructor.label); b.classList.toggle('off', !e.on); return b; }), add), h('p', {}, `All drums together have effects too, on ${this.channel.name}.`)), {className: 'group fx-list'}),
        Object.assign(group('Where it goes', line('Plays into', ways.out), h('div', {className: 'taps'}, ways.taps.map(t => t.el), ways.add)), {className: 'group goes'})];
      let all = [];
      if (synth) {
        const groups = new Map(), when = [], sync = () => { for (const c of all) c.sync(); for (const [el, test] of when) el.hidden = !test(p.synth.params); };
        for (const x of DAW.types.synth.schema) {
          if (x.group === 'Playing' && x.id !== 'level' || x.late) continue; // no cables or second LFO in a drum
          const el = (x.options ? DAW.choice : DAW.knob)(x, () => p.synth.params[x.id], v => { const was = p.synth.params[x.id]; p.synth.params[x.id] = v; s.apply(); sync(); on.save(); if (was !== v) DAW.turned(s, [[`${p.id}.synth.${x.id}`, was]]); });
          all.push(el); if (x.when) when.push([el, x.when]);
          const name = {'Envelope 2': 'Filter envelope', 'LFO 1': 'LFO', Playing: 'Loudness'}[x.group] ?? x.group;
          if (!groups.has(name)) groups.set(name, []);
          groups.get(name).push(el);
        }
        parts.push(...[...groups].map(([title, els]) => h('section', {className: 'group', role: 'group', 'aria-label': title}, h('div', {className: 'top'}, h('h3', {}, title), els.filter(e => e.classList.contains('choice'))), h('div', {className: 'knobs'}, els.filter(e => e.classList.contains('knob'))))));
        sync();
      }
      if (p.kind === 'bank' && !DAW.midiBank.current) parts.push(on.bank());
      this.moving = [...knobs, ...ways.taps.map(t => t.knob), ...all];
      return parts;
    }
  };
}
