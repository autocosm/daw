'use strict';
/* The project track: settings that belong to the whole song, above the channels. It holds the time
   signature, with a block for each change, and folds away to one line. The cue lanes are below it, see cue-lane.js. */
{
  const {h, clamp} = DAW, name = m => `${m.beats}/${m.unit}`;
  const COMMON = ['4/4', '3/4', '2/4', '5/4', '6/8', '7/8', '12/8'];

  DAW.ProjectTrack = class {
    /* on: {say(text), fold(open)} */
    constructor(el, timeline, on) {
      const {project} = timeline;
      Object.assign(this, {el, timeline, project, on, blocks: new Map(), open: true});
      this.fold = h('button', {type: 'button', className: 'fold', 'aria-controls': 'signatures', onclick: () => { this.show(!this.open); on.fold(this.open); }}, DAW.icon('fold'), 'Project');
      this.brief = h('span', {className: 'brief'});
      this.more = h('button', {type: 'button', 'aria-label': 'Change the time signature at the playhead', onclick: () => this.addAt(project.meter.where(timeline.transport.heard).bar)}, DAW.icon('add'));
      this.lane = h('div', {id: 'signatures', role: 'group', 'aria-label': 'Time signature'});
      this.line = h('div', {className: 'track-line'}, h('div', {className: 'gutter'}, this.fold, this.brief, this.more), this.lane);
      const stage = h('div', {id: 'cues'}), stunts = h('div', {id: 'stunts', className: 'track-line', hidden: true});
      el.append(this.line, stage, stunts);
      this.cues = new DAW.CueLane(stage, timeline, on);
      this.stunts = new DAW.StuntLane(stunts, timeline, on);
      timeline.placing(this.lane);
      this.lane.addEventListener('dblclick', e => { if (!e.target.closest('button')) this.addAt(project.meter.where(timeline.timeAt(e.clientX)).bar); });
      this.makeEditor();
    }
    show(open) {
      this.open = open;
      this.line.classList.toggle('folded', !open);
      this.fold.setAttribute('aria-expanded', open);
      this.lane.hidden = this.more.hidden = !open;
      this.place();
      this.timeline.layout();
    }
    place() {
      this.cues.place();
      this.stunts.place();
      const {meter} = this.project, {pps} = this.timeline, {spans} = meter, want = new Set(spans.map(s => s.id));
      const n = spans.length - 1;
      this.brief.textContent = this.open ? 'Time signature' : n ? `${name(spans[0])}, then ${n} ${n === 1 ? 'change' : 'changes'}` : `${name(spans[0])} throughout`;
      for (const [id, b] of this.blocks) if (!want.has(id)) { b.remove(); this.blocks.delete(id); }
      for (const s of spans) {
        let b = this.blocks.get(s.id);
        if (!b) { this.blocks.set(s.id, b = this.makeBlock(s.id)); this.lane.append(b); }
        b.style.left = s.t * pps + 'px';
        if (s.end === Infinity) { b.style.width = ''; b.style.right = 0; } else { b.style.right = ''; b.style.width = (s.end - s.t) * pps + 'px'; }
        const button = b.firstElementChild;
        button.textContent = name(s);
        button.classList.toggle('first', !s.bar);
        button.setAttribute('aria-label', `${name(s)} from bar ${s.bar + 1}`);
      }
    }
    get(id) { return this.project.meter.list.find(m => m.id === id); }
    /* The stretch a signature covers, with a button that stays in view. Double-clicks beside the button reach the lane. */
    makeBlock(id) {
      const {project, timeline} = this, el = h('button', {type: 'button'});
      let d = null, moved = false;
      el.addEventListener('pointerdown', e => {
        if (e.button) return;
        el.setPointerCapture(e.pointerId);
        moved = false;
        d = {x: e.clientX, grab: timeline.timeAt(e.clientX) - project.meter.timeOf(this.get(id).bar)};
      });
      el.addEventListener('pointermove', e => {
        const m = this.get(id);
        if (!d || !m?.bar || (!moved && Math.abs(e.clientX - d.x) < 4)) return; // the song's first signature stays at bar 1
        if (!moved) { moved = true; project.mark(); }
        timeline.nudge(e.clientX);
        // where the bar lines are without this change
        const {meter} = project, all = meter.list;
        meter.list = all.filter(x => x !== m);
        const bar = Math.max(1, meter.barNear(timeline.timeAt(e.clientX) - d.grab)), free = !meter.at(bar);
        meter.list = all;
        if (!free || bar === m.bar) return;
        m.bar = bar; meter.sort();
        this.place(); timeline.dirty = true;
      });
      for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => { if (d && moved) project.changed(); d = null; });
      el.addEventListener('click', () => { if (!moved) this.edit(id); moved = false; });
      el.addEventListener('keydown', e => {
        const by = {ArrowLeft: -1, ArrowRight: 1}[e.key], m = this.get(id);
        if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); e.stopPropagation(); this.remove(id); }
        if (!by || e.metaKey || e.altKey) return;
        e.preventDefault(); e.stopPropagation();
        this.move(id, m.bar + by, by);
      });
      return h('div', {className: 'sign'}, el);
    }
    /* Moves a change to `bar`, past any bars that already have one. */
    move(id, bar, by = 1) {
      const {meter} = this.project, m = this.get(id);
      while (bar !== m.bar && meter.at(bar)) bar += by;
      if (!m.bar || bar < 1 || bar === m.bar) return;
      this.project.edit(() => { m.bar = bar; meter.sort(); });
    }
    remove(id) {
      const {meter} = this.project, m = this.get(id);
      if (!m) return;
      if (!m.bar) { this.on.say('A song always has a signature at bar 1. Click it to choose another.'); return; }
      this.project.edit(() => meter.remove(m));
      this.on.say(`Removed the change at bar ${m.bar + 1}. Undo brings it back.`);
    }
    /* Opens the editor for a change at `bar`. A new one is made once a signature is chosen. */
    addAt(bar) {
      if (!this.open) { this.show(true); this.on.fold(true); }
      const {meter} = this.project, {scroller: s, pps, view} = this.timeline, had = meter.at(bar), x = meter.timeOf(bar) * pps;
      if (x < s.scrollLeft || x > s.scrollLeft + view - 40) s.scrollLeft = x - 40;
      this.edit(had ? had.id : null, null, bar);
    }

    // ---------- the small window that edits one signature
    makeEditor() {
      const {project} = this, M = DAW.Meter;
      const set = (beats, unit) => {
        const m = this.now;
        if (m.beats === beats && m.unit === unit) return;
        project.edit(() => { const x = this.get(this.editing) ?? project.meter.add(this.newBar); x.beats = beats; x.unit = unit; this.editing = x.id; });
        this.fill();
      };
      const number = (label, max, put) => h('input', {type: 'number', min: 1, max, step: 1, 'aria-label': label, onchange: e => { const v = Math.round(+e.target.value); if (v >= 1) put(clamp(v, 1, max)); this.fill(); }});
      this.title = h('h2', {id: 'signature-title'});
      this.common = COMMON.map(c => h('button', {type: 'button', onclick: () => set(...c.split('/').map(Number))}, c));
      this.beats = number('Beats in a bar', M.MOST, v => set(v, this.now.unit));
      this.unit = h('select', {'aria-label': 'Length of a beat', onchange: () => set(this.now.beats, +this.unit.value)}, M.UNITS.map(u => h('option', {value: u}, u)));
      this.bar = number('From bar', 9999, v => { if (this.editing) this.move(this.editing, v - 1); else if (!project.meter.at(v - 1)) this.newBar = v - 1; this.reach(); });
      this.barBox = h('label', {}, 'From bar', this.bar);
      this.until = h('p');
      this.drop = h('button', {type: 'button', onclick: () => { const id = this.editing; this.editor.hidePopover(); this.remove(id); }}, 'Remove this change');
      this.editor = h('div', {id: 'signature-editor', popover: 'auto', role: 'dialog', 'aria-labelledby': 'signature-title'}, this.title,
        h('div', {className: 'common', role: 'group', 'aria-label': 'Common time signatures'}, this.common),
        h('div', {className: 'own'}, h('div', {}, this.beats, h('b', {}, '/'), this.unit), this.barBox), this.until, this.drop);
      document.body.append(this.editor);
      for (const n of ['keydown', 'keyup']) this.editor.addEventListener(n, e => e.stopPropagation()); // its keys do not play, delete or stop anything
    }
    /* The signature being edited, or the one in force where a new change would go. */
    get now() { return this.get(this.editing) ?? this.project.meter.list.findLast(m => m.bar <= this.newBar); }
    /* `anchor` is what the window opens under: by default the bar it is about. */
    edit(id, anchor, newBar = 0) {
      Object.assign(this, {editing: id, anchor, newBar});
      this.fill();
      this.editor.showPopover();
      this.reach();
      this.beats.focus({preventScroll: true}); this.beats.select();
    }
    reach() {
      const {editor: e, timeline: t} = this, r = this.anchor?.getBoundingClientRect(), lane = t.scroller.getBoundingClientRect(), left = lane.left + t.gutter;
      const x = r ? r.left : Math.max(left, left + this.project.meter.timeOf(this.get(this.editing)?.bar ?? this.newBar) * t.pps - t.scroller.scrollLeft);
      e.style.left = clamp(x, 8, innerWidth - e.offsetWidth - 8) + 'px';
      e.style.top = clamp((r ?? this.line.getBoundingClientRect()).bottom + 6, 8, innerHeight - e.offsetHeight - 8) + 'px';
    }
    fill() {
      const {list} = this.project.meter, m = this.now, had = !!this.get(this.editing), bar = had ? m.bar : this.newBar, next = list.find(x => x.bar > bar);
      this.title.textContent = had ? 'Time signature' : 'New time signature';
      for (const b of this.common) b.setAttribute('aria-pressed', had && b.textContent === name(m));
      this.beats.value = m.beats; this.unit.value = m.unit; this.bar.value = bar + 1;
      this.barBox.hidden = !bar; this.drop.hidden = !bar || !had;
      this.until.textContent = bar ? (next ? `Until bar ${next.bar + 1}.` : 'To the end of the song.') : next ? `From the start until bar ${next.bar + 1}.` : 'For the whole song.';
    }
    /* The signature under the playhead, for the display at the top. */
    editHere(anchor) { this.edit(this.project.meter.spanAt(this.timeline.transport.heard).id, anchor); }
  };
}
