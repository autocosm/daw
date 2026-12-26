'use strict';
/* The cue lanes, below the time signature: one each for lights, sign, pages and MIDI. Folded, they are one line with every cue in it.
   A block runs from its cue to the next one in its lane, and the lights lane shows the colors. */
{
  const {h} = DAW, {KINDS} = DAW.Cues, ORDER = Object.keys(KINDS);
  DAW.CueLane = class {
    /* onselect(id, open) is set by the stage panel. `on` is the timeline's. */
    constructor(el, timeline, on) {
      const {project} = timeline;
      Object.assign(this, {el, timeline, project, on, blocks: new Map(), selected: null, open: null, held: null, onselect: null});
      this.fold = h('button', {type: 'button', className: 'fold', onclick: () => this.show(!this.isOpen)}, DAW.icon('fold'), 'Stage');
      this.brief = h('span', {className: 'brief'});
      this.more = h('button', {type: 'button', 'aria-label': 'Add a cue at the playhead', 'aria-haspopup': 'menu', onclick: e => DAW.menu(e, ORDER.map(k => ({text: {light: 'Light cue', sign: 'Sign message', page: 'Page turn', midi: 'MIDI message'}[k], run: () => this.add(k, timeline.transport.heard)})), 'Add a cue')}, DAW.icon('add'));
      this.names = ORDER.map(k => h('div', {className: 'cue-name'}, KINDS[k], h('button', {type: 'button', 'aria-label': `Add to ${KINDS[k]} at the playhead`, onclick: () => this.add(k, timeline.transport.heard)}, DAW.icon('add'))));
      this.lanes = Object.fromEntries(ORDER.map(k => [k, h('div', {className: 'cue-lane', role: 'group', 'aria-label': `${KINDS[k]} cues`, 'data-kind': k})]));
      this.ticks = h('div', {className: 'cue-ticks', 'aria-hidden': 'true'});
      const field = h('div', {className: 'cue-field'}, this.ticks, Object.values(this.lanes));
      el.append(h('div', {className: 'gutter'}, h('div', {className: 'cue-head'}, this.fold, this.brief, this.more), h('div', {className: 'cue-names'}, this.names)), field);
      timeline.placing(field);
      const at = e => timeline.snap(timeline.timeAt(e.clientX), e);
      field.addEventListener('dblclick', e => { // pressing captures the pointer, so the lane is told by its place
        if (e.target.closest('button')) return;
        const k = ORDER.find(k => { const r = this.lanes[k].getBoundingClientRect(); return e.clientY >= r.top && e.clientY < r.bottom; });
        if (k) this.add(k, at(e));
      });
      for (const [k, lane] of Object.entries(this.lanes)) {
        lane.addEventListener('contextmenu', e => {
          const id = e.target.closest('button')?.dataset.cue, t = at(e);
          if (id) this.select(id);
          DAW.menu(e, [...id ? [{text: 'Duplicate', key: '⌘D', run: () => this.duplicate(id)}, {text: 'Copy', key: '⌘C', run: () => this.copy(id)}] : [{text: `Add to ${KINDS[k]}`, run: () => this.add(k, t)}],
            {text: 'Paste cue', off: !this.held, run: () => this.paste(t)}, ...id ? ['-', {text: 'Delete', key: '⌫', run: () => this.remove(id)}] : []], `${KINDS[k]} cues`);
        });
      }
    }
    /* Until somebody folds or unfolds it, it is open when the song has cues. */
    get isOpen() { return this.open ?? !!this.project.cues.list.length; }
    show(open) { this.open = open; this.place(); this.on.cues?.(open); }
    place() {
      const {cues} = this.project, {pps} = this.timeline, {isOpen} = this, n = cues.list.length;
      if (isOpen !== this.was) { this.was = isOpen; this.el.classList.toggle('folded', !isOpen); this.fold.setAttribute('aria-expanded', isOpen); this.timeline.layout(); }
      this.brief.textContent = n ? `${n} ${n === 1 ? 'cue' : 'cues'}` : 'Lights, sign, pages, MIDI';
      const want = new Set(cues.list.map(c => c.id));
      for (const [id, b] of this.blocks) if (!want.has(id)) { b.remove(); this.blocks.delete(id); }
      if (this.selected && !want.has(this.selected)) this.select(null);
      this.ticks.replaceChildren(...(isOpen ? [] : cues.list.map(c => { const i = h('i', {'data-kind': c.kind}); i.style.left = c.t * pps + 'px'; if (c.kind === 'light') i.style.background = this.paint(c); return i; })));
      if (!isOpen) return;
      for (const k of ORDER) {
        const all = cues.of(k);
        let same = 0;
        all.forEach((c, i) => {
          let b = this.blocks.get(c.id);
          if (!b) { this.blocks.set(c.id, b = this.makeBlock(c.id)); this.lanes[k].append(b); }
          same = i && c.t - all[i - 1].t < .001 ? same + 1 : 0; // cues at one time stand side by side
          const after = all.find(x => x.t > c.t + .001)?.t ?? Infinity, end = c.kind === 'sign' && c.hold ? Math.min(after, c.t + c.hold) : after, left = c.t * pps + same * 58, text = cues.say(c), button = b.firstElementChild;
          b.style.left = left + 'px';
          if (end < Infinity) { b.style.width = Math.max(8, end * pps - left) + 'px'; b.style.right = ''; } else { b.style.width = ''; b.style.right = 0; }
          b.style.setProperty('--cue', k === 'light' ? this.paint(c) : '');
          b.classList.toggle('lit', k === 'light');
          b.classList.toggle('on', c.id === this.selected);
          button.textContent = text;
          button.setAttribute('aria-pressed', c.id === this.selected);
          button.setAttribute('aria-label', `${KINDS[k]}: ${text}, ${this.project.meter.say(c.t)}`);
        });
      }
    }
    /* The color a light cue leaves the stage in. */
    paint(c) {
      const on = c.do === 'look' || c.do === 'chase' || c.do === 'strobe';
      if (!on) return c.do === 'off' ? '#22232c' : '#8b8d99';
      return `color-mix(in srgb,${c.color} ${Math.round(25 + c.level * 75)}%,#22232c)`;
    }
    select(id, open) {
      this.selected = id;
      if (id && !this.isOpen) this.show(true);
      for (const [k, b] of this.blocks) { b.classList.toggle('on', k === id); b.firstElementChild.setAttribute('aria-pressed', k === id); }
      this.onselect?.(id, open);
    }
    /* A new cue starts like the last one of its kind before it, so that a song's looks stay related. */
    add(kind, t) {
      const {project} = this, {cues} = project, before = cues.of(kind).findLast(c => c.t <= t), {COLORS} = DAW.Cues;
      const set = kind === 'light' && before ? {...before, do: 'look', color: COLORS[(COLORS.indexOf(before.color) + 1) % COLORS.length]} : kind === 'midi' && before ? before : kind === 'sign' ? {...before ?? {}, text: before ? before.text : project.name} : {};
      const c = project.edit(() => cues.add(kind, t, set));
      this.done(c, `Added to ${KINDS[kind]} at ${project.meter.say(c.t).toLowerCase()}.`);
      return c;
    }
    done(c, text) {
      const {transport} = this.timeline;
      if (!transport.playing) transport.seek(c.t); // so that the picture shows it
      this.select(c.id, true);
      this.blocks.get(c.id)?.firstElementChild.focus({preventScroll: true});
      this.on.say(text);
    }
    remove(id) {
      const c = this.project.cues.get(id);
      if (!c) return;
      this.project.edit(() => this.project.cues.remove(id));
      this.on.say(`Deleted the cue “${this.project.cues.say(c)}”. Undo brings it back.`);
    }
    copy(id) { this.held = structuredClone(this.project.cues.get(id)); this.on.say(DAW.keys('Copied the cue. Right-click a stage lane to paste it, or press ⌘V with a cue selected.')); }
    paste(t) { if (this.held) this.done(this.project.edit(() => this.project.cues.add(this.held.kind, t, this.held)), 'Pasted the cue.'); }
    /* The copy goes a bar later. */
    duplicate(id) { const {project} = this, c = project.cues.get(id); this.done(project.edit(() => project.cues.add(c.kind, c.t + project.meter.spanAt(c.t).len, c)), 'Duplicated the cue, one bar later.'); }

    makeBlock(id) {
      const {project, timeline} = this, el = h('button', {type: 'button', 'data-cue': id}), get = () => project.cues.get(id);
      let d = null, moved = false;
      el.addEventListener('pointerdown', e => {
        e.stopPropagation(); // or the lane takes it for placing the playhead
        if (e.button || DAW.forMenu(e)) return;
        el.setPointerCapture(e.pointerId);
        moved = false;
        d = {x: e.clientX, grab: timeline.timeAt(e.clientX) - get().t};
      });
      el.addEventListener('pointermove', e => {
        if (!d || (!moved && Math.abs(e.clientX - d.x) < 4)) return;
        if (!moved) { moved = true; project.mark(); }
        timeline.nudge(e.clientX);
        get().t = timeline.snap(timeline.timeAt(e.clientX) - d.grab, e);
        project.cues.sort();
        this.place();
      });
      for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => {
        if (!d) return;
        d = null;
        if (moved) project.changed();
      });
      el.addEventListener('click', () => { if (!moved && !timeline.transport.playing) { timeline.transport.seek(get().t); this.on.save(); } this.select(id, true); moved = false; });
      el.addEventListener('keydown', e => {
        const by = {ArrowLeft: -1, ArrowRight: 1}[e.key], cmd = e.metaKey || e.ctrlKey, act = cmd ? {d: () => this.duplicate(id), c: () => this.copy(id), x: () => { this.copy(id); this.remove(id); }, v: this.held && (() => this.paste(timeline.transport.heard))}[e.key.toLowerCase()] : e.key === 'Delete' || e.key === 'Backspace' ? () => this.remove(id) : null;
        if (act) { e.preventDefault(); e.stopPropagation(); if (!e.repeat) act(); return; }
        if (!by || cmd || e.altKey) return;
        e.preventDefault(); e.stopPropagation();
        const {meter} = project, c = get(), step = meter.step(meter.spanAt(c.t), 10 / timeline.pps);
        project.edit(() => { c.t = Math.max(0, e.shiftKey ? c.t + by * .01 : meter.snap(c.t + by * step, 10 / timeline.pps)); project.cues.sort(); });
        if (!timeline.transport.playing) timeline.transport.seek(c.t);
      });
      return h('div', {className: 'cue'}, el);
    }
  };
}
