'use strict';
/* The Stunts lane in Tracks, under the time signature: a block for every stunt (see stunts.js). It is there once a song has one.
   The tools work here as on the tracks, see tools.js, and blocks of both can be selected and moved together. A double-click opens a stunt in Play. */
{
  const {h} = DAW, {KINDS} = DAW.Stunts;
  DAW.StuntLane = class {
    constructor(el, timeline, on) {
      const {project} = timeline;
      Object.assign(this, {el, timeline, project, on, blocks: new Map(), chosen: new Set(), open: true});
      this.fold = h('button', {type: 'button', className: 'fold', onclick: () => { this.open = !this.open; this.place(); timeline.layout(); }}, DAW.icon('fold'), 'Stunts');
      this.brief = h('span', {className: 'brief'});
      this.lane = h('div', {className: 'stunt-lane', role: 'group', 'aria-label': 'Stunts'});
      el.append(h('div', {className: 'gutter'}, this.fold, this.brief), this.lane);
      this.lane.addEventListener('pointerdown', e => {
        if (!DAW.forMenu(e)) { timeline.tools.press(e, null, this); return; }
        if (!e.target.closest('.stunt') && !timeline.tools.covers(null, timeline.timeAt(e.clientX))) timeline.choose(null);
      }, true);
      for (const n of ['pointermove', 'pointerleave']) this.lane.addEventListener(n, e => timeline.tools.hover(e, this));
      this.lane.addEventListener('contextmenu', e => {
        const id = e.target.closest('.stunt')?.dataset.stunt, t = timeline.timeAt(e.clientX);
        if (e.clientX && timeline.tools.covers(null, t)) on.menu('area', null, e); else if (id) { if (!this.chosen.has(id)) this.choose([id]); on.menu('stunt', id, e); } else on.menu('stunts', timeline.snap(t, e), e);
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
      if ([...this.chosen].some(id => !want.has(id))) this.show(new Set([...this.chosen].filter(id => want.has(id))));
      for (const k of list) {
        let b = this.blocks.get(k.id);
        if (!b) this.blocks.set(k.id, b = this.make(k.id));
        const who = this.project.stunts.whom(k.to), text = this.project.stunts.say(k) + (who ? `, ${who}` : '');
        b.style.left = k.start * pps + 'px'; b.style.width = Math.max(5, k.length * pps) + 'px';
        b.style.setProperty('--stunt', KINDS[k.kind].color);
        b.classList.toggle('some', !!who); b.classList.toggle('hushed', !!k.mute);
        b.firstChild.textContent = text;
        b.setAttribute('aria-pressed', this.chosen.has(k.id));
        b.setAttribute('aria-label', `${text}${k.mute ? ', muted' : ''}, ${this.project.meter.say(k.start)}`);
      }
      // in the order of the song, also for the Tab key. Only moved where they must be, or a block would let go of the pointer
      list.forEach((k, i) => { const b = this.blocks.get(k.id); if (this.lane.children[i] !== b && !b.matches('.held')) this.lane.insertBefore(b, this.lane.children[i] ?? null); });
    }
    /* Selects blocks of the lane. What is selected on the tracks stays so only with `keep`. */
    choose(ids, keep) {
      const {timeline} = this;
      if (!keep) timeline.choose(null);
      const next = new Set(ids);
      if (next.size && timeline.marked.size) timeline.pick(null);
      if (next.size && timeline.tools.area) timeline.tools.setArea(null);
      this.show(next);
    }
    clear() { if (this.chosen.size) this.show(new Set()); }
    show(next) {
      if (next.size === this.chosen.size && [...next].every(id => this.chosen.has(id))) return;
      this.chosen = next;
      for (const [k, b] of this.blocks) b.setAttribute('aria-pressed', next.has(k));
      this.timeline.on.clip();
    }
    alsoChoose(id) { const ids = new Set(this.chosen); if (!ids.delete(id)) ids.add(id); this.choose(ids, true); }
    /* Focuses a block without selecting only that one. */
    focus(id) { this.taking = true; this.blocks.get(id)?.focus({preventScroll: true}); this.taking = false; }
    play(id) { DAW.Play.open('stunts', id); }
    add(kind, t) {
      const {project} = this, {stunts} = project, k = project.edit(() => stunts.add({kind, set: DAW.Stunts.fresh(kind), to: stunts.to, start: t, length: project.beat}));
      this.choose([k.id]); this.focus(k.id);
    }
    make(id) {
      const {project, timeline} = this, {tools} = timeline, get = () => project.stunts.get(id), edge = side => h('i', {className: 'edge ' + side});
      const el = h('button', {type: 'button', className: 'stunt', 'data-stunt': id}, h('span'), edge('l'), edge('r'));
      let d = null;
      el.addEventListener('pointerdown', e => { // only while the tool is the pointer, see Tools.press
        const t = timeline.timeAt(e.clientX), area = tools.covers(null, t);
        if (DAW.forMenu(e)) { if (!area && !this.chosen.has(id)) this.choose([id]); return; }
        if (e.button) return;
        e.preventDefault(); this.focus(id);
        if (e.shiftKey) { this.alsoChoose(id); return; }
        el.setPointerCapture(e.pointerId);
        d = {x: e.clientX, t, area, copy: e.altKey, side: area ? '' : e.target.closest('.edge')?.classList[1] ?? '', moved: false};
        if (!area && !this.chosen.has(id)) this.choose([id]);
      });
      el.addEventListener('pointermove', e => {
        if (!d || !d.moved && Math.abs(e.clientX - d.x) < 4) return;
        if (!d.moved) { d.moved = true; this.lift(d, id); el.classList.add('held'); }
        timeline.nudge(e.clientX);
        this.carry(d, e);
      });
      for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => {
        if (!d) return;
        const {moved, x} = d;
        d = null;
        el.classList.remove('held');
        if (moved) { project.stunts.sort(); project.changed(); return; }
        if (n === 'pointercancel') return;
        tools.setArea(null); this.choose([id]);
        timeline.transport.seek(timeline.timeAt(x)); this.on.save(); // as with other blocks
      });
      el.addEventListener('focus', () => { if (!this.taking && !this.chosen.has(id)) this.choose([id]); });
      el.addEventListener('dblclick', () => { if (tools.now === 'pointer') this.play(id); });
      el.addEventListener('keydown', e => {
        const by = {ArrowLeft: -1, ArrowRight: 1}[e.key], cmd = e.metaKey || e.ctrlKey;
        if (e.key === 'Enter' && !cmd) { e.preventDefault(); e.stopPropagation(); if (!e.repeat) this.play(id); return; }
        if (!by || cmd) return;
        e.preventDefault(); e.stopPropagation();
        const {meter} = project, {tricks} = tools, clips = e.altKey ? [] : project.blocks(timeline.chosen).filter(x => !x.channel.frozen).map(x => x.clip), step = by * (e.shiftKey ? .01 : meter.step(meter.spanAt(get().start), 10 / timeline.pps)); // with Option, the end
        project.edit(() => {
          if (e.altKey) for (const k of tricks) k.length = Math.max(.03, k.length + step);
          else { const all = [...tricks, ...clips], much = Math.max(-Math.min(...all.map(k => k.start)), step); for (const k of all) k.start += much; }
          project.stunts.sort();
        });
      });
      return el;
    }
    /* Starts a drag of what is selected, or of the part inside the marquee. Blocks on tracks go along, unless an end is dragged. */
    lift(d, id) {
      const {project, timeline} = this, {tools} = timeline, {area} = tools;
      project.mark();
      const clips = d.side ? [] : d.area ? project.isolate(tools.tracks(), area.from, area.to) : project.blocks(timeline.chosen).filter(x => !x.channel.frozen);
      d.tricks = tools.lifted(d);
      d.lead = d.tricks.find(x => d.area ? x.was.start <= d.t && x.was.start + x.was.length >= d.t : x.k.id === id) ?? d.tricks[0];
      d.pairs = timeline.crossings(clips);
      d.clips = clips.map(({channel, clip}) => ({channel, k: clip, was: {...clip}}));
      if (d.copy && d.clips.length) { for (const {channel, was} of d.clips) channel.clips.push({...structuredClone(was), id: DAW.uid()}); d.pairs = []; }
      if (d.area) tools.setArea(null);
      if (d.area || d.copy) { timeline.sync(); tools.select(d.clips.map(x => x.k.id), d.tricks.map(x => x.k.id)); }
    }
    carry({side, t, lead, tricks, clips, pairs}, e) {
      const {project, timeline} = this, least = Math.min(.1, project.beat / 8), moved = timeline.timeAt(e.clientX) - t, end = x => x.start + x.length;
      if (side === 'r') { const by = timeline.snap(end(lead.was) + moved, e) - end(lead.was); for (const {k, was} of tricks) k.length = Math.max(least, was.length + by); }
      else if (side === 'l') { const by = timeline.snap(Math.max(0, lead.was.start + moved), e) - lead.was.start; for (const {k, was} of tricks) { k.start = Math.min(end(was) - least, Math.max(0, was.start + by)); k.length = end(was) - k.start; } }
      else {
        const all = [...tricks, ...clips], by = Math.max(-Math.min(...all.map(x => x.was.start)), timeline.snap(Math.max(0, lead.was.start + moved), e) - lead.was.start);
        for (const {k, was} of all) k.start = was.start + by;
        if (clips.length) { project.recross(pairs); for (const c of new Set(clips.map(x => x.channel))) timeline.placeClips(timeline.rows.get(c.id)); timeline.dirty = true; }
      }
      this.place(); timeline.layout();
    }
  };
}
