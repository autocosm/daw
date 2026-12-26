'use strict';
/* The drum machine's panel: a grid with a row for each drum and a column for each step, and the settings of the chosen drum.
   The grid is another view of a notes block on the timeline, the selected one, so patterns are arranged like any other blocks.
   A step can hold a roll: 2 to 8 notes that fill it. They are ordinary notes too; the later ones carry `roll`, their place in it.
   In place of the steps it can show a small mixer with a row for each drum: volume, pan, where it plays, and its sends.
   `on` is what it needs from the app: {edit, touch, changed, save, say, hit, library, sure, open, busy, bank,
   show(bus, effect), bus(drum) for a new one, send(drum, a bus's id or 'new effect's type'), unsend(drum, bus), split(drum, as audio), keep() to save the kit, forget(kit)}. */
{
  const {h, clamp} = DAW, SHOWN = 32, NEW = '+'; // most steps to show at once
  let copied = null; // the steps of one drum: [{t, d, vel}], from the start of the block
  const GRIDS = [[2, '1/8'], [4, '1/16'], [8, '1/32'], [3, '1/8 triplets'], [6, '1/16 triplets']]; // steps in a quarter note
  const ROLLS = [2, 3, 4, 6, 8], SHAPES = [['even', 'Even'], ['up', 'Louder'], ['down', 'Softer']], SOFT = .3; // SOFT: where a roll that grows begins
  const VOLUME = {id: 'volume', group: 'Drum', label: 'Volume', def: 0, min: -60, max: 6, curve: 'fader', unit: 'vol'};
  const KNOBS = [VOLUME, {id: 'pan', group: 'Drum', label: 'Pan', def: 0, min: -1, max: 1, unit: 'pan', bipolar: true},
    {id: 'tune', group: 'Drum', label: 'Pitch', def: 0, min: -24, max: 24, step: 1, unit: 'st', bipolar: true},
    {id: 'decay', group: 'Drum', label: 'Decay', def: 4, min: .02, max: 4, curve: 'log', unit: 's', top: 'Full'}];
  const DROP = [{id: 'drop', group: 'Drum', label: 'Pitch drop', short: 'Drop', def: 0, min: 0, max: 60, step: 1, unit: 'st'}, {id: 'dropTime', group: 'Drum', label: 'Drop time', short: 'Time', def: .05, min: .005, max: .5, curve: 'log', unit: 's'}];
  DAW.drumKnobs = {pad: KNOBS, drop: DROP, get span() { return SPAN; }};
  const SPAN = [{id: 'start', group: 'Drum', label: 'Start', def: 0, min: 0, max: 1, unit: '%'}, {id: 'end', group: 'Drum', label: 'End', def: 1, min: 0, max: 1, unit: '%'}];

  /* A swung sixteenth comes late: at 100% by a third of a sixteenth's length, which is a triplet feel. */
  const lateness = (swing, beat) => swing * beat / 12;
  const straighten = (rel, swing, beat) => { const s = beat / 4, k = Math.round(rel / s), late = lateness(swing, beat); return k & 1 && rel - k * s > late / 2 ? rel - late : rel; };

  DAW.DrumView = class {
    constructor(project, transport, on) {
      Object.assign(this, {project, transport, on, grid: 4, page: 0, mixing: false, faders: []});
      this.name = h('b');
      this.kit = h('select', {'aria-label': 'Kit', onchange: () => { const k = this.kit.value; this.kit.blur(); this.chooseKit(k); }});
      this.keep = h('button', {type: 'button', 'aria-label': 'Save this kit', onclick: () => on.keep()}, 'Save…');
      this.forget = h('button', {type: 'button', className: 'forget', onclick: () => on.forget(this.source.preset)}, DAW.icon('close'));
      this.brush = 0; this.swell = 'even'; // what a click on a step makes: 0 for a hit, or the notes of a roll
      this.rolls = h('select', {'aria-label': 'What a click makes', onchange: () => { this.rolls.blur(); this.brush = +this.rolls.value; this.bend.hidden = !this.brush; }}, h('option', {value: 0}, 'Off'), ROLLS.map(n => h('option', {value: n}, `${n} hits`)));
      this.bend = h('select', {'aria-label': 'Loudness of the roll', hidden: true, onchange: () => { this.bend.blur(); this.swell = this.bend.value; }}, SHAPES.map(([v, t]) => h('option', {value: v}, t)));
      this.steps = h('select', {'aria-label': 'Step length', onchange: () => { this.steps.blur(); this.grid = +this.steps.value; this.page = 0; this.draw(); }}, GRIDS.map(([v, t]) => h('option', {value: v}, t)));
      this.swing = h('input', {type: 'range', min: 0, max: 1, step: .01, 'aria-label': 'Swing', oninput: () => this.setSwing(+this.swing.value), onchange: () => { this.was = false; this.on.changed(); }});
      this.swung = h('output');
      this.pages = h('div', {className: 'pages', role: 'group', 'aria-label': 'Bars on show'});
      const button = (text, fn) => h('button', {type: 'button', onclick: fn}, text);
      this.double = button('Double', () => this.doubleUp());
      this.clear = button('Clear', () => this.wipe());
      this.make = button('New pattern', () => this.create());
      this.views = [['Steps', false], ['Mix', true]].map(([text, v]) => { const b = button(text, () => { this.mixing = v; this.draw(); }); b.mixing = v; return b; });
      this.timing = [h('label', {}, 'Grid', this.steps), h('label', {}, 'Swing', this.swing, this.swung), h('label', {}, 'Roll', this.rolls, this.bend)];
      this.tools = h('div', {className: 'tools'}, h('div', {className: 'pages', role: 'group', 'aria-label': 'Rows show'}, this.views), h('span', {className: 'kits'}, h('label', {}, 'Kit', this.kit), this.forget, this.keep), ...this.timing, this.name, this.pages, h('span', {className: 'acts'}, this.double, this.clear, this.make));
      this.needle = h('i', {className: 'needle'});
      this.rows = h('div', {className: 'pads', role: 'grid', 'aria-label': 'Drum steps'});
      this.add = button('Add a drum', () => { const s = this.source; if (s.pads.length >= DAW.types.drums.MOST) { on.say('A drum machine has up to 16 drums.'); return; } on.edit(() => s.addPad()); });
      this.add.className = 'more';
      this.side = h('div', {className: 'drum'});
      this.el = h('div', {className: 'machine'}, h('div', {className: 'beat'}, this.tools, h('div', {className: 'field'}, this.rows, this.needle), this.add), this.side);
      this.rows.addEventListener('pointerdown', e => this.down(e));
      this.rows.addEventListener('pointermove', e => this.move(e));
      for (const n of ['pointerup', 'pointercancel']) this.rows.addEventListener(n, () => this.up());
      this.rows.addEventListener('click', e => { const c = e.target.closest('.cell'); if (c && !e.detail) { const p = this.source.pads[c.dataset.row]; on.edit(() => this.put(p, +c.dataset.step, !this.at(p, +c.dataset.step).length)); this.focus(c.dataset.row, c.dataset.step); } }); // Enter
      this.rows.addEventListener('keydown', e => this.arrows(e));
      this.rows.addEventListener('contextmenu', e => { const c = e.target.closest('.cell'); if (c) this.stepMenu(e, +c.dataset.row, +c.dataset.step); });
      const row = e => this.source.pads[e.target.closest?.('.pad')?.dataset.row] ?? this.source.current;
      this.el.addEventListener('dragover', e => { e.preventDefault(); e.stopPropagation(); });
      this.el.addEventListener('drop', e => { e.preventDefault(); e.stopPropagation(); const f = e.dataTransfer.files[0]; if (f) this.loadFile(row(e), f); });
    }
    get source() { return this.channel.source; }
    /* Shows a channel's drums, and the block `clip` of its notes, or null when it has none. */
    show(channel, clip) {
      if (channel !== this.channel || clip?.id !== this.clip?.id) this.page = 0;
      this.channel = channel; this.clip = clip;
      this.source.onfile = () => { if (this.el.isConnected && this.channel === channel) this.drawSide(); };
      this.draw(); this.drawSide();
    }

    // ---------- steps and notes
    get beat() { return this.project.beat; }
    get length() { return this.beat / this.grid; }
    get count() { return this.clip ? Math.max(1, Math.round(this.clip.length / this.length)) : 0; }
    timeOf(i) { const rel = i * this.length, k = rel / (this.beat / 4); return this.clip.offset + rel + (this.grid === 4 || this.grid === 8 ? Math.floor(k + 1e-6) & 1 && Math.abs(k - Math.round(k)) < 1e-6 ? lateness(this.source.get('swing'), this.beat) : 0 : 0); }
    stepOf(n) { return Math.round(straighten(n.t - this.clip.offset, this.source.get('swing'), this.beat) / this.length); }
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
    create() {
      const {meter} = this.project, {start} = meter.where(this.transport.heard), end = meter.barAfter(meter.barAfter(start + .001) + .001);
      const clip = {id: DAW.uid(), kind: 'notes', name: this.channel.name, start, offset: 0, length: end - start, notes: []};
      this.on.edit(() => { this.channel.clips.push(clip); });
      this.on.open(clip);
    }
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
      this.on.edit(() => {
        for (const g of this.strikes(p.note)) {
          const i = this.stepOf(g[0]), to = (i + by + count) % count, t = clamp(g[0].t + this.timeOf(to) - this.timeOf(i), clip.offset, clip.offset + clip.length - .001);
          this.fit(g, t, t + this.spanOf(to));
        }
        clip.notes.sort((a, b) => a.t - b.t);
      });
    }
    fill(p, every) { this.on.edit(() => this.lay(p, Array.from({length: Math.ceil(this.count / every)}, (_, i) => ({t: this.timeOf(i * every) - this.clip.offset, d: this.length * .9, vel: 100})))); }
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
    wipe() { this.on.edit(() => { this.clip.notes = []; }); this.on.say(`Cleared ${this.clip.name}. Undo brings it back.`); }
    async chooseKit(name) {
      const s = this.source, c = this.channel, mine = DAW.kits.find(name), {pool} = this.project;
      const pads = mine && await DAW.kits.open(name); // its sound files first
      if (!this.project.channels.includes(c) || c.source !== s) return;
      this.on.edit(() => { s.loadKit(name, pads || undefined); s.fetch(id => pool.load(id)); });
      const lost = new Set(c.clips.flatMap(k => k.notes ?? []).map(n => n.note).filter(n => !s.pad(n)));
      this.on.say(`${name}.${lost.size ? ' Some hits have no drum in this kit and are silent.' : ''} Undo brings the last kit back.`);
    }

    // ---------- the grid
    /* The steps on show: [first, last + 1]. A page is as many whole bars as fit. */
    get view() {
      const {clip, count} = this;
      if (!clip) return {from: 0, to: 0, bars: [], pages: []};
      const bars = this.project.meter.lines(clip.start, clip.start + clip.length, 0).filter(l => l.level === 2).map(l => Math.round((l.t - clip.start) / this.length)).filter(i => i < count);
      if (bars[0] !== 0) bars.unshift(0);
      const pages = [0];
      for (const [i, b] of bars.entries()) if ((bars[i + 1] ?? count) - pages.at(-1) > SHOWN && b > pages.at(-1)) pages.push(b);
      this.page = clamp(this.page, 0, pages.length - 1);
      return {from: pages[this.page], to: pages[this.page + 1] ?? count, bars, pages};
    }
    draw() {
      const s = this.source, {clip} = this, {from, to, bars, pages} = this.shown = this.mixing ? {from: 0, to: 0, bars: [], pages: []} : this.view, own = s.constructor.kits, mine = DAW.kits.names.filter(k => !own.includes(k)), some = (label, names) => names.length ? [h('optgroup', {label}, names.map(k => h('option', {value: k}, k)))] : [];
      this.name.textContent = clip ? clip.name : 'No pattern here yet';
      this.kit.replaceChildren(...own.includes(s.preset) || mine.includes(s.preset) ? [] : [h('option', {value: s.preset}, s.preset || 'Not saved')], ...some('Built in', own), ...some('Yours', mine));
      this.forget.hidden = !mine.includes(s.preset); this.forget.setAttribute('aria-label', `Delete the kit ${s.preset}`);
      this.kit.value = s.preset; this.steps.value = this.grid;
      this.swing.value = s.get('swing'); this.swung.textContent = `${Math.round(s.get('swing') * 100)}%`;
      this.swing.disabled = !clip;
      for (const b of this.views) b.setAttribute('aria-pressed', b.mixing === this.mixing);
      for (const el of [...this.timing, this.name, this.make]) el.hidden = this.mixing;
      this.double.hidden = this.clear.hidden = !clip || this.mixing;
      this.make.className = clip ? '' : 'main';
      this.rows.setAttribute('aria-label', this.mixing ? 'Drum mixer' : 'Drum steps');
      this.add.disabled = s.pads.length >= s.constructor.MOST;
      const bar = i => bars.findLastIndex(b => b <= i) + 1;
      this.pages.replaceChildren(...pages.length < 2 ? [] : pages.map((p, i) => { const a = bar(p), b = bar((pages[i + 1] ?? this.count) - 1); return h('button', {type: 'button', 'aria-pressed': i === this.page, 'aria-label': a === b ? `Bar ${a}` : `Bars ${a} to ${b}`, onclick: () => { this.page = i; this.held = performance.now(); this.draw(); }}, a === b ? `${a}` : `${a}–${b}`); }));
      const hits = new Map();
      if (clip && !this.mixing) for (const g of this.strikes()) { const key = g[0].note + ' ' + this.stepOf(g[0]); hits.set(key, [...hits.get(key) ?? [], ...g.map(n => n.vel)]); }
      const sent = this.mixing ? this.project.buses.filter(b => s.pads.some(p => p.sends.some(d => d.to === b.id))) : []; // a column for each bus that any drum sends to
      const shape = JSON.stringify([this.channel.id, s.pads.map(p => p.id), from, to, this.grid, bars, this.mixing && [s.pads.map(p => [p.out, p.sends.map(d => [d.to, d.pre])]), this.project.buses.map(b => [b.id, b.name, b.fx])]]);
      if (shape !== this.shape) {
        this.shape = shape;
        this.cells = new Map();
        this.heads = []; this.faders = [];
        this.rows.replaceChildren(...s.pads.map((p, r) => {
          const flag = (key, text, label) => h('button', {type: 'button', className: 'flag', 'aria-label': label, onclick: () => { const p = this.source.pads[r]; p[key] = !p[key]; this.draw(); this.on.save(); }}, text);
          const who = h('button', {type: 'button', className: 'who-pad'}), mute = flag('mute', 'M', 'Mute'), solo = flag('solo', 'S', 'Solo');
          who.addEventListener('pointerdown', e => { if (!e.button) this.pick(r, true); });
          who.addEventListener('click', e => { if (!e.detail) this.pick(r, true); });
          who.addEventListener('contextmenu', e => {
            e.stopPropagation(); this.pick(r);
            this.menu(e, this.source.pads[r], mute, solo);
          });
          this.heads.push({who, mute, solo});
          if (this.mixing) return h('div', {className: 'pad', role: 'row', 'data-row': r}, who, mute, solo, this.desk(p, sent));
          const line = h('div', {className: 'line'}), cells = [];
          for (let i = from; i < to; i++) {
            const c = h('button', {type: 'button', className: `cell${Math.floor(i / this.grid) % 2 ? ' odd' : ''}${i > from && bars.includes(i) ? ' bar' : ''}`, tabIndex: r || i > from ? -1 : 0, 'data-row': r, 'data-step': i});
            cells.push(c); this.cells.set(r + ' ' + i, c);
          }
          line.append(...cells);
          line.style.setProperty('--n', to - from || 1);
          return h('div', {className: 'pad', role: 'row', 'data-row': r}, who, mute, solo, line);
        }));
      }
      for (const k of this.faders) k.sync();
      s.pads.forEach((p, r) => {
        const head = this.heads[r], on = p === s.current;
        head.who.textContent = p.name; head.who.setAttribute('aria-pressed', on);
        head.mute.setAttribute('aria-pressed', p.mute); head.solo.setAttribute('aria-pressed', p.solo);
        this.rows.children[r].classList.toggle('quiet', !s.open(p));
        head.who.classList.toggle('away', !!p.out);
        for (let i = from; i < to; i++) this.mark(r, i, hits.get(p.note + ' ' + i));
      });
    }
    menu(e, p, mute, solo) {
      const {on, clip} = this, own = this.hits(p).length > 0, only = this.source.pads.length < 2, {buses} = this.project;
      DAW.menu(e, [{text: 'Mute', on: p.mute, run: () => mute.click()}, {text: 'Solo', on: p.solo, run: () => solo.click()}, '-',
        {text: 'New bus for this drum', run: () => on.bus(p)}, p.out && {text: `Play in ${this.channel.name} again`, run: () => this.route(p, '')},
        ...buses.filter(b => b.fx && b.id !== p.out).map(b => { const sends = p.sends.some(d => d.to === b.id); return {text: `Send to ${b.name}`, on: sends, run: () => sends ? on.unsend(p, b) : on.send(p, b.id)}; }), '-',
        {text: 'Split out as a MIDI track', off: only, run: () => on.split(p, false)}, {text: 'Split out as an audio track', off: only, run: () => on.split(p, true)}, '-',
        {text: 'Copy its steps', off: !own, run: () => { copied = this.lift(p); on.say(`Copied the steps of ${p.name}. Paste them on any drum.`); }},
        {text: 'Paste steps', off: !copied || !clip, run: () => on.edit(() => this.lay(p, copied))},
        {text: 'Shift steps left', off: !own, run: () => this.shift(p, -1)}, {text: 'Shift steps right', off: !own, run: () => this.shift(p, 1)},
        ...[1, 2, 4].map(n => ({text: `Fill ${n === 1 ? 'every step' : `every ${n} steps`}`, off: !clip, run: () => this.fill(p, n)})),
        {text: 'Clear its steps', off: !own, run: () => on.edit(() => this.lay(p, []))}, '-',
        {text: 'Duplicate the drum', off: this.source.pads.length >= this.source.constructor.MOST, run: () => this.twin(p)}, {text: 'Delete the drum…', run: () => this.remove(p)}], p.name);
    }

    // ---------- where drums play
    /* Has a drum play into a bus by itself, or with '' in the machine. */
    route(p, to) { this.on.edit(() => { p.out = to; p.sends = p.sends.filter(d => d.to !== to); this.source.reroute(); }); }
    /* The controls for that: {out, taps: [{el, knob}], add}. */
    ways(p) {
      const {project, on} = this, s = this.source, {buses} = project;
      const out = h('select', {className: 'out-to', 'aria-label': `${p.name} plays into`, onchange: () => { const to = out.value; out.blur(); if (to === NEW) { out.value = p.out; on.bus(p); } else this.route(p, to); }},
        [['', this.channel.name], ...buses.map(b => [b.id, b.name]), [NEW, 'New bus…']].map(([value, text]) => h('option', {value}, text)));
      out.value = p.out;
      const add = h('select', {className: 'add', 'aria-label': `Add a send to ${p.name}`, onchange: () => { const {value} = add; add.value = ''; add.blur(); on.send(p, value); }});
      DAW.Mixer.offer(add, buses.filter(b => b.id !== p.out && !p.sends.some(d => d.to === b.id)));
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
    /* A small knob with its value beside it. */
    small(p, def) {
      const s = this.source, get = () => p[def.id], set = v => { const was = p[def.id]; p[def.id] = v; s.applyPad(p); read.sync(); this.on.save(); DAW.turned(s, [[`${p.id}.${def.id}`, was]]); if (p === s.current) this.follow(); };
      const read = DAW.readout({...def, unit: def.id === 'volume' ? 'level' : def.unit}, get, v => { set(v); knob.sync(); }), knob = DAW.knob({...def, group: p.name}, get, set);
      this.faders.push(knob, read);
      return h('div', {className: 'tap value'}, knob, read);
    }
    /* A drum's row in the mixer. `buses` has a column each. */
    desk(p, buses) {
      const {out, taps, add} = this.ways(p), el = h('div', {className: 'desk-row'}, this.small(p, VOLUME), this.small(p, KNOBS[1]), out,
        buses.map(b => { const t = taps.find(t => t.to === b.id); if (t) { this.faders.push(t.knob); return t.el; } return h('button', {type: 'button', className: 'none', disabled: p.out === b.id, 'aria-label': `Send ${p.name} to ${b.name}`, onclick: () => this.on.send(p, b.id)}, DAW.icon('add'), b.name); }), add);
      if (buses.length) el.style.setProperty('--sent', `repeat(${buses.length}, minmax(44px, 120px))`);
      return el;
    }
    /* Shows the velocities of a step: none, one, or those of a roll, which stand beside each other. */
    mark(r, i, vels = []) {
      const c = this.cells.get(r + ' ' + i), text = vels.join(' ');
      if (!c || c.vels === text) return;
      const many = vels.length > 1, most = Math.max(0, ...vels);
      c.vels = text;
      c.setAttribute('aria-pressed', !!vels.length);
      c.setAttribute('aria-label', `${this.source.pads[r].name}, step ${i + 1}${many ? `, roll of ${vels.length}` : ''}${most ? `, velocity ${most}` : ''}`);
      c.style.setProperty('--v', many ? 0 : most / 127);
      c.replaceChildren(...many ? vels.map(v => { const x = h('i'); x.style.setProperty('--v', v / 127); return x; }) : []);
    }
    /* Shows a step as it is now. */
    remark(r, i) { this.mark(r, i, this.at(this.source.pads[r], i).map(n => n.vel)); }
    stepMenu(e, r, i) {
      const p = this.source.pads[r], had = this.at(p, i), vel = Math.max(0, ...had.map(n => n.vel)) || 100, n = had.length, busy = this.on.busy();
      const set = (count, shape) => () => { this.on.edit(() => this.roll(p, i, i, count, shape, vel)); this.sample(p, i); };
      this.pick(r);
      DAW.menu(e, [{text: 'One hit', letter: '1', on: n === 1, off: busy, run: set(1)}, ...ROLLS.map(k => ({text: `Roll of ${k}`, letter: String(k), on: n === k, off: busy, run: set(k)})), '-',
        ...SHAPES.map(([v, t]) => ({text: v === 'even' ? 'Evenly loud' : `Getting ${t.toLowerCase()}`, off: n < 2 || busy, run: set(n, v)})), '-',
        {text: 'Clear the step', off: !n || busy, run: () => this.on.edit(() => this.put(p, i, false))}], `${p.name}, step ${i + 1}`);
    }
    /* Plays what is on a step, unless the song plays. */
    sample(p, i) { if (this.transport.playing) return; const g = this.at(p, i), run = [...g]; for (const n of run) setTimeout(() => this.on.hit(p.note, n.vel), (n.t - g[0].t) * 1000); }
    pick(r, play) {
      const s = this.source, p = s.pads[r];
      const moved = s.current !== p;
      s.now = p.id;
      if (play) this.on.hit(p.note);
      if (moved) { this.draw(); this.drawSide(); this.on.library(); this.on.save(); }
    }

    // ---------- the pointer: a click turns a step on or off, sideways paints the same on others, up and down sets how hard it hits
    down(e) {
      const c = e.target.closest('.cell');
      if (!c || e.button || DAW.forMenu(e) || this.on.busy()) return;
      const r = +c.dataset.row, i = +c.dataset.step, p = this.source.pads[r], had = this.at(p, i), brush = this.brush;
      this.rows.setPointerCapture(e.pointerId);
      e.preventDefault(); c.focus({preventScroll: true});
      // a press on what it would make takes that away again
      const wipe = had.length > 0 && (!brush || had.length === brush);
      this.drag = {r, i, p, y: e.clientY, x: e.clientX, wipe, brush, vel: Math.max(0, ...had.map(n => n.vel)) || 100, mode: '', seen: new Set([i])};
      if (this.source.current !== p) this.pick(r);
      this.project.mark();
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
        const box = this.rows.querySelector('.line').getBoundingClientRect(), {from, to} = this.shown, i = from + Math.floor((e.clientX - box.left) / box.width * (to - from));
        if (d.wipe && !d.wiped) { d.wiped = true; this.put(d.p, d.i, false); this.remark(d.r, d.i); }
        const [a, b] = [d.at ?? d.i, clamp(i, from, to - 1)], grown = d.seen.size;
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
      this.drag = null;
      if (!d.mode && d.wipe) { this.put(d.p, d.i, false); this.remark(d.r, d.i); }
      this.on.changed();
    }
    focus(r, i) { this.cells.get(r + ' ' + i)?.focus(); }
    arrows(e) {
      const c = e.target.closest('.cell'), many = !e.metaKey && !e.ctrlKey && !e.altKey && [1, ...ROLLS].find(n => String(n) === e.key);
      if (c && many && !this.on.busy()) { // a number makes a roll of so many
        const p = this.source.pads[c.dataset.row], i = +c.dataset.step;
        e.preventDefault(); e.stopPropagation();
        this.on.edit(() => this.roll(p, i, i, many, this.swell, Math.max(0, ...this.at(p, i).map(n => n.vel)) || 100));
        this.sample(p, i); this.focus(c.dataset.row, i);
        return;
      }
      const d = {ArrowLeft: [0, -1], ArrowRight: [0, 1], ArrowUp: [-1, 0], ArrowDown: [1, 0]}[e.key];
      if (!c || !d || e.metaKey || e.ctrlKey) return;
      e.preventDefault(); e.stopPropagation();
      this.focus(+c.dataset.row + d[0], +c.dataset.step + d[1]);
    }
    /* Called every time the screen is drawn: moves the needle, and turns to the page that plays. */
    frame() {
      const {clip} = this, t = clip && this.transport.playing ? (this.transport.heard - clip.start) / this.length : -1, on = t >= 0 && t < this.count;
      this.needle.hidden = true;
      if (!on || !this.shown) return;
      if (!this.drag && (t < this.shown.from || t >= this.shown.to) && performance.now() - (this.held ?? -1e4) > 4000) { const {pages} = this.shown; this.page = Math.max(0, pages.findLastIndex(p => p <= t)); this.draw(); }
      const line = this.rows.querySelector('.line');
      if (t < this.shown.from || t >= this.shown.to || !line) return;
      this.needle.hidden = false;
      this.needle.style.transform = `translateX(${line.offsetLeft + (t - this.shown.from) / (this.shown.to - this.shown.from) * line.offsetWidth}px)`;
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
    follow() { for (const k of [...this.moving ?? [], ...this.faders]) k.sync(); }
    drawSide() {
      const s = this.source, p = s.current, synth = p.kind === 'synth', knobs = [];
      const set = (to, key, after) => v => { // the start and the end of a file push each other
        const was = {...to}, part = to === p ? '' : to === p.synth ? 'synth.' : 'file.';
        to[key] = v; after?.(v); s.apply(); this.on.save(); for (const k of this.faders) k.sync();
        DAW.turned(s, Object.keys(was).filter(k => typeof was[k] !== 'object' && was[k] !== to[k]).map(k => [`${p.id}.${part}${k}`, was[k]]));
      };
      const knob = (def, to) => { const k = DAW.knob(def, () => to[def.id], set(to, def.id, def.id === 'start' ? v => { p.file.end = Math.max(p.file.end, Math.min(1, v + .001)); } : def.id === 'end' ? v => { p.file.start = Math.min(p.file.start, Math.max(0, v - .001)); } : null)); knobs.push(k); return k; };
      const name = h('input', {value: p.name, maxLength: 40, spellcheck: false, 'aria-label': 'Drum name', onchange: () => { this.on.edit(() => { p.name = name.value.trim() || p.name; }); }});
      name.addEventListener('keydown', e => { if (e.key === 'Enter') name.blur(); });
      const kind = DAW.choice({id: 'kind', label: 'Sound', group: 'Sound', options: [['bank', 'General MIDI'], ['synth', 'Synth'], ['file', 'Sound file']]}, () => p.kind, v => { if (v !== p.kind) this.on.edit(() => { p.kind = v; if (s.plain(p)) p.name = DAW.stem(s.library(this.project.pool).find(x => x.name === s.chosen)?.name ?? '') || p.name; s.apply(); }); });
      const group = h('select', {'aria-label': 'Cut-off group', onchange: () => { const v = +group.value; group.blur(); this.on.edit(() => { p.group = v; }); }}, [[0, 'None'], [1, 'Group 1'], [2, 'Group 2'], [3, 'Group 3']].map(([v, t]) => h('option', {value: v}, t)));
      group.value = p.group;
      const taken = new Set(s.pads.filter(x => x !== p).map(x => x.note));
      const note = h('select', {'aria-label': 'MIDI note', onchange: () => { const v = +note.value, was = p.note; note.blur(); this.on.edit(() => { for (const k of this.channel.clips) for (const n of k.notes ?? []) if (n.note === was) n.note = v; p.note = v; }); }},
        Array.from({length: 128}, (_, n) => h('option', {value: n, disabled: taken.has(n)}, DAW.noteName(n))));
      note.value = p.note;
      const ways = this.ways(p);
      const pick = h('input', {type: 'file', id: 'drum-file', className: 'file', accept: '.mp3,.wav,audio/*', onchange: e => { const f = e.target.files[0]; e.target.value = ''; if (f) this.loadFile(p, f); }});
      const lost = p.file.fileId && this.project.pool.get(p.file.fileId)?.missing;
      const file = p.kind === 'file' && h('div', {className: 'row'}, h('label', {className: 'button' + (p.file.fileId ? '' : ' main'), htmlFor: 'drum-file'}, p.file.fileId ? 'Change the file' : 'Choose a sound file'), pick, h('span', {className: 'which'}, lost ? `${p.file.name} is missing.` : p.file.name || 'or drop one here'));
      const parts = [h('div', {className: 'row'}, name, h('button', {type: 'button', className: 'drop', 'aria-label': `Delete ${p.name}`, onclick: () => this.remove(p)}, DAW.icon('trash'))), kind, file || null,
        h('div', {className: 'knobs'}, KNOBS.map(d => knob(d, p)), synth ? DROP.map(d => knob(d, p.synth)) : p.kind === 'file' ? SPAN.map(d => knob(d, p.file)) : null),
        h('div', {className: 'row small'}, h('label', {}, 'Cuts off', group), h('label', {}, 'MIDI note', note)),
        h('div', {className: 'row small'}, h('label', {}, 'Plays into', ways.out), ways.add), ways.taps.length ? h('div', {className: 'row taps'}, ways.taps.map(t => t.el)) : null,
        h('div', {className: 'row small'}, 'Split out as', ...[['MIDI track', false], ['Audio track', true]].map(([text, audio]) => h('button', {type: 'button', disabled: s.pads.length < 2, onclick: () => this.on.split(p, audio)}, text)))];
      if (p.kind === 'bank' && !DAW.midiBank.current) parts.push(this.on.bank());
      if (synth) {
        const groups = new Map(), all = [], when = [], sync = () => { for (const c of all) c.sync(); for (const [el, test] of when) el.hidden = !test(p.synth.params); };
        for (const d of DAW.types.synth.schema) {
          if (d.group === 'Playing' && d.id !== 'level' || d.late) continue; // no cables or second LFO in a drum
          const el = (d.options ? DAW.choice : DAW.knob)(d, () => p.synth.params[d.id], v => { const was = p.synth.params[d.id]; p.synth.params[d.id] = v; s.apply(); sync(); this.on.save(); if (was !== v) DAW.turned(s, [[`${p.id}.synth.${d.id}`, was]]); });
          all.push(el); if (d.when) when.push([el, d.when]);
          const group = {'Envelope 2': 'Filter envelope', 'LFO 1': 'LFO'}[d.group] ?? d.group;
          if (!groups.has(group)) groups.set(group, []);
          groups.get(group).push(el);
        }
        parts.push(...[...groups].map(([title, els]) => h('section', {className: 'group', role: 'group', 'aria-label': title}, h('div', {className: 'top'}, h('h3', {}, title), els.filter(e => e.classList.contains('choice'))), h('div', {className: 'knobs'}, els.filter(e => e.classList.contains('knob'))))));
        sync();
        this.sounds = all;
      }
      this.moving = [...knobs, ...ways.taps.map(t => t.knob), ...synth ? this.sounds : []];
      const scroll = this.side.dataset.id === p.id ? this.side.scrollTop : 0;
      this.side.dataset.id = p.id;
      this.side.replaceChildren(...parts.filter(Boolean));
      this.side.scrollTop = scroll;
    }
  };
}
