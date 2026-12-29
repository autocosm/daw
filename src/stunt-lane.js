'use strict';
/* The Stunts lane in Tracks, under the time signature: a block for every stunt (see stunts.js). It is there once a song has one.
   Drag a block to move it, or an end to make it longer or shorter. A double-click opens it in Play. */
{
  const {h} = DAW, {KINDS} = DAW.Stunts;
  DAW.StuntLane = class {
    constructor(el, timeline, on) {
      const {project} = timeline;
      Object.assign(this, {el, timeline, project, on, blocks: new Map(), selected: null, open: true});
      this.fold = h('button', {type: 'button', className: 'fold', onclick: () => { this.open = !this.open; this.place(); timeline.layout(); }}, DAW.icon('fold'), 'Stunts');
      this.brief = h('span', {className: 'brief'});
      this.lane = h('div', {className: 'stunt-lane', role: 'group', 'aria-label': 'Stunts'});
      el.append(h('div', {className: 'gutter'}, this.fold, this.brief), this.lane);
      timeline.placing(this.lane);
      this.lane.addEventListener('contextmenu', e => {
        const id = e.target.closest('button')?.dataset.stunt, t = timeline.snap(timeline.timeAt(e.clientX), e), {KINDS: K, ORDER} = DAW.Stunts;
        if (id) this.select(id);
        DAW.menu(e, id ? [{text: 'Open in Play', run: () => this.play(id)}, {text: 'Duplicate', key: '⌘D', run: () => this.duplicate(id)}, '-', {text: 'Delete', key: '⌫', run: () => this.remove(id)}]
          : ORDER.map(kind => ({text: `Add ${K[kind].label}`, run: () => this.add(kind, t)})), 'Stunts');
      });
    }
    place() {
      const {list} = this.project.stunts, {pps} = this.timeline, was = this.el.hidden;
      this.el.hidden = !list.length;
      this.el.classList.toggle('folded', !this.open);
      this.fold.setAttribute('aria-expanded', this.open);
      this.brief.textContent = `${list.length} ${list.length === 1 ? 'block' : 'blocks'}`;
      if (was !== this.el.hidden) this.timeline.layout();
      const want = new Set(list.map(k => k.id));
      for (const [id, b] of this.blocks) if (!want.has(id)) { b.remove(); this.blocks.delete(id); }
      if (!want.has(this.selected)) this.selected = null;
      for (const k of list) {
        let b = this.blocks.get(k.id);
        if (!b) this.blocks.set(k.id, b = this.make(k.id));
        const who = this.project.stunts.whom(k.to), text = this.project.stunts.say(k) + (who ? `, ${who}` : '');
        b.style.left = k.start * pps + 'px'; b.style.width = Math.max(5, k.length * pps) + 'px';
        b.style.setProperty('--stunt', KINDS[k.kind].color);
        b.classList.toggle('some', !!who);
        b.firstChild.textContent = text;
        b.setAttribute('aria-pressed', k.id === this.selected);
        b.setAttribute('aria-label', `${text}, ${this.project.meter.say(k.start)}`);
      }
      // in the order of the song, also for the Tab key. Only moved where they must be, or a block would let go of the pointer
      list.forEach((k, i) => { const b = this.blocks.get(k.id); if (this.lane.children[i] !== b && !b.matches('.held')) this.lane.insertBefore(b, this.lane.children[i] ?? null); });
    }
    select(id) { this.selected = id; for (const [k, b] of this.blocks) b.setAttribute('aria-pressed', k === id); }
    play(id) { DAW.Play.open('stunts', id); }
    add(kind, t) {
      const {project} = this, {stunts} = project, k = project.edit(() => stunts.add({kind, set: DAW.Stunts.fresh(kind), to: stunts.to, start: t, length: project.beat}));
      this.select(k.id); this.blocks.get(k.id)?.focus({preventScroll: true});
    }
    remove(id) {
      const k = this.project.stunts.get(id);
      if (!k) return;
      this.project.edit(() => this.project.stunts.remove(id));
      this.on.say(`Deleted the ${KINDS[k.kind].label} stunt. Undo brings it back.`);
    }
    duplicate(id) { const {project} = this, k = project.stunts.get(id), made = project.edit(() => project.stunts.add({...k, start: k.start + k.length})); this.select(made.id); this.blocks.get(made.id)?.focus({preventScroll: true}); }
    make(id) {
      const {project, timeline} = this, get = () => project.stunts.get(id), edge = side => h('i', {className: 'edge ' + side});
      const el = h('button', {type: 'button', className: 'stunt', 'data-stunt': id}, h('span'), edge('l'), edge('r'));
      let d = null, moved = false;
      el.addEventListener('pointerdown', e => {
        e.stopPropagation(); // or the lane takes it for placing the playhead
        if (e.button || DAW.forMenu(e)) return;
        el.setPointerCapture(e.pointerId);
        moved = false; this.select(id);
        const k = get();
        d = {x: e.clientX, at: timeline.timeAt(e.clientX), side: e.target.closest('.edge')?.classList[1] ?? '', start: k.start, end: k.start + k.length};
      });
      el.addEventListener('pointermove', e => {
        if (!d || !moved && Math.abs(e.clientX - d.x) < 4) return;
        if (!moved) { moved = true; project.mark(); el.classList.add('held'); }
        timeline.nudge(e.clientX);
        const k = get(), by = timeline.timeAt(e.clientX) - d.at, least = Math.min(.1, project.beat / 8);
        if (d.side === 'r') k.length = Math.max(least, timeline.snap(d.end + by, e) - k.start);
        else if (d.side === 'l') { k.start = Math.min(d.end - least, timeline.snap(Math.max(0, d.start + by), e)); k.length = d.end - k.start; }
        else k.start = timeline.snap(Math.max(0, d.start + by), e);
        this.place();
      });
      for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => { if (d && moved) { el.classList.remove('held'); project.stunts.sort(); project.changed(); } d = null; });
      el.addEventListener('dblclick', () => this.play(id));
      el.addEventListener('keydown', e => {
        const by = {ArrowLeft: -1, ArrowRight: 1}[e.key], cmd = e.metaKey || e.ctrlKey, act = e.key === 'Delete' || e.key === 'Backspace' ? () => this.remove(id) : e.key === 'Enter' && !cmd ? () => this.play(id) : cmd && e.key.toLowerCase() === 'd' ? () => this.duplicate(id) : null;
        if (act) { e.preventDefault(); e.stopPropagation(); if (!e.repeat) act(); return; }
        if (!by || cmd) return;
        e.preventDefault(); e.stopPropagation();
        const {meter} = project, k = get(), step = e.shiftKey ? .01 : meter.step(meter.spanAt(k.start), 10 / timeline.pps); // with Option, the end
        project.edit(() => { if (e.altKey) k.length = Math.max(.03, k.length + by * step); else k.start = Math.max(0, k.start + by * step); project.stunts.sort(); });
      });
      return el;
    }
  };
}
