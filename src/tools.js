'use strict';
/* The tools for the blocks in Tracks, and the commands on them. One tool is in use, and a second one while Command (elsewhere Control)
   is held, as in Logic. The pointer works on the blocks themselves, see Timeline.makeClip. The others take a press anywhere on
   a row before the blocks hear of it: `press` starts what the tool does, which returns {move, up}.
   The marquee is a stretch of time on some tracks, `area`: {from, to, ids}. While there is one, the commands are about what is
   inside, and blocks are cut at its edges when that is needed. Otherwise they are about the selected blocks.
   The Stunts lane (stunt-lane.js) takes part in all of it: its blocks are called tricks here, `area.stunts` says that the marquee is over them,
   and where a channel is asked for, null means that lane. */
{
  const {h, clamp, Blocks} = DAW, {end} = Blocks, {uid} = DAW;
  const MAC = DAW.system === 'mac', OTHER = MAC ? 'Meta' : 'Control', ALT = MAC ? 'Option' : 'Alt';
  const TOOLS = {
    pointer: {text: 'Pointer', letter: 'T', icon: 'pointer', about: `Drag blocks to move them, their edges to trim, their top corners to fade, and the gain line of an audio block up or down. Double-click the line to add a point. ${ALT} copies, Shift selects several, and dragging over empty space frames blocks.`},
    pencil: {text: 'Pencil', letter: 'P', icon: 'pencil', spot: [5, 19], about: 'Drag on a track that plays notes to make an empty block.'},
    eraser: {text: 'Eraser', letter: 'E', icon: 'eraser', spot: [7, 18], about: 'Click a block to erase it, or drag across several.'},
    scissors: {text: 'Scissors', letter: 'I', icon: 'cut', spot: [19, 12], about: `Click a block to cut it there. With ${ALT} it is cut into equal pieces.`},
    glue: {text: 'Glue', letter: 'G', icon: 'glue', spot: [12, 4], about: 'Click a block to join it to the next one on its track, or to the others selected there.'},
    mute: {text: 'Mute', letter: 'M', icon: 'hush', spot: [10, 12], about: 'Click a block to silence it, and again to hear it.'},
    fade: {text: 'Fade', letter: 'A', icon: 'fade', spot: [12, 12], about: 'Drag across the start or the end of an audio block for a fade, or across two blocks that meet for a crossfade.'},
    slip: {text: 'Slip', letter: 'L', icon: 'slip', about: 'Drag a block to move what it plays, while the block itself stays where it is.'},
    marquee: {text: 'Marquee', letter: 'R', icon: 'marquee', about: 'Drag over one or more tracks to select a part of them, even in the middle of blocks.'}
  };
  const cursor = ({icon, spot: [x, y]}) => {
    const line = (color, width) => `<path d="${DAW.iconText(icon)}" stroke="${color}" stroke-width="${width}"/>`;
    return `url("data:image/svg+xml,${encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" stroke-linecap="round" stroke-linejoin="round">${line('#fff', 5)}${line('#17161c', 1.9)}</svg>`)}") ${x} ${y}, crosshair`;
  };
  const list = names => new Intl.ListFormat('en').format(names), count = (n, what = 'block') => `${n} ${what}${n === 1 ? '' : 's'}`;
  const seconds = v => DAW.format({unit: 's'}, v);

  DAW.Tools = class {
    /* on: {say, cold(channel), select(channel), save(), keep(tool, too)}. `was` has the tools of last time. */
    constructor(timeline, project, transport, on, was = {}) {
      Object.assign(this, {timeline, project, transport, on, tool: TOOLS[was.tool] ? was.tool : 'pointer', too: TOOLS[was.too] ? was.too : 'marquee', area: null, held: false});
      timeline.tools = this;
      const $ = id => document.getElementById(id);
      this.buttons = {tool: $('tool'), too: $('tool-too')};
      for (const which of ['tool', 'too']) this.buttons[which].onclick = e => this.menu(e, which);
      this.frame = h('i', {className: 'lasso', hidden: true}); this.line = h('i', {className: 'cut-line', hidden: true});
      timeline.sheet.append(this.frame);
      const hold = e => { const on = e.type === 'keydown' && e.key === OTHER || (e.type !== 'blur' && e.key !== OTHER && this.held && (MAC ? e.metaKey : e.ctrlKey)); if (on !== this.held) { this.held = on; this.show(); } };
      for (const n of ['keydown', 'keyup', 'blur']) addEventListener(n, hold);
      this.show();
    }
    /* The tool in use now. */
    get now() { return this.held ? this.too : this.tool; }
    pick(id, which = 'tool') {
      if (!TOOLS[id]) return;
      this[which] = id;
      this.line.hidden = true;
      this.show();
      this.on.say(which === 'too' ? `${TOOLS[id].text} works while you hold ${DAW.keys('⌘').replace('+', '')}.` : TOOLS[id].about);
      this.on.keep(this.tool, this.too);
    }
    show() {
      const {timeline: {rowsEl}, buttons, now} = this, key = DAW.keys('⌘').replace('+', '');
      const look = TOOLS[now].spot ? cursor(TOOLS[now]) : now === 'slip' ? 'ew-resize' : 'crosshair';
      for (const el of [rowsEl, this.lane.lane]) { el.dataset.tool = now; el.style.setProperty('--cursor', look); }
      if (now !== 'scissors') this.line.hidden = true;
      buttons.tool.replaceChildren(DAW.icon(TOOLS[this.tool].icon)); buttons.too.replaceChildren(h('small', {}, key), DAW.icon(TOOLS[this.too].icon));
      buttons.tool.setAttribute('aria-label', `Tool: ${TOOLS[this.tool].text}`); buttons.too.setAttribute('aria-label', `Tool while ${MAC ? 'Command' : 'Control'} is held: ${TOOLS[this.too].text}`);
      buttons.tool.classList.toggle('lit', this.tool !== 'pointer');
    }
    menu(e, which = 'tool') {
      const b = this.buttons[which], r = b.getBoundingClientRect();
      DAW.menu({preventDefault() {}, stopPropagation() {}, target: b, clientX: r.left - 2, clientY: r.bottom + 2}, Object.entries(TOOLS).map(([id, t]) => ({text: t.text, icon: t.icon, letter: t.letter, on: this[which] === id, run: () => this.pick(id, which)})), which === 'tool' ? 'Tools' : 'Tool for clicks with a key held');
    }
    /* Escape puts the marquee and the tool away. False if there was neither. */
    escape() {
      if (this.area) { this.setArea(null); return true; }
      if (this.tool === 'pointer') return false;
      this.pick('pointer');
      return true;
    }

    // ---------- the marquee
    tracks(area = this.area) { return area ? this.project.channels.filter(c => area.ids.includes(c.id)) : []; }
    setArea(area) {
      if (!area && !this.area) return;
      if (area) this.timeline.chooseAll([]);
      this.area = area;
      this.paint();
      this.timeline.on.clip();
    }
    /* The time that is selected: {from, to}, or null. */
    get span() {
      const all = [...this.project.blocks(this.timeline.chosen).map(x => x.clip), ...this.tricks];
      return this.area ?? (all.length ? {from: Math.min(...all.map(k => k.start)), to: Math.max(...all.map(end))} : null);
    }
    /* After any change: forgets tracks that are gone. */
    tidy() {
      const {area, box, project} = this, ids = area?.ids.filter(id => project.channel(id));
      if (area && ids.length < area.ids.length) this.setArea(ids.length || area.stunts ? {...area, ids} : null);
      if (box?.matches(':popover-open') && !project.find(box.dataset.of)) box.hidePopover();
    }
    covers(c, t) { const a = this.area; return !!a && t >= a.from && t <= a.to && (c ? a.ids.includes(c.id) && !c.frozen : a.stunts); }
    paint() {
      const {area, timeline} = this;
      for (const r of [this.lane, ...timeline.rows.values()]) {
        const on = r.channel ? area?.ids.includes(r.channel.id) : area?.stunts;
        if (!on) { r.area?.remove(); r.area = null; continue; }
        if (!r.area) r.lane.append(r.area = h('i', {className: 'area'}));
        r.area.style.left = area.from * timeline.pps + 'px'; r.area.style.width = Math.max(1, (area.to - area.from) * timeline.pps) + 'px';
      }
    }

    // ---------- stunts
    get lane() { return this.timeline.globals.stunts; }
    /* The stunts a command is about, as they are. */
    get tricks() {
      const {area, lane, project: {stunts}} = this;
      return area ? area.stunts ? stunts.list.filter(k => k.start < area.to - .001 && end(k) > area.from + .001) : [] : stunts.list.filter(k => lane.chosen.has(k.id));
    }
    /* The same, cut out at the edges of the marquee. Call this inside `edit`. */
    takeTricks() { const {area} = this; return area?.stunts ? this.project.stunts.isolate(area.from, area.to) : this.tricks; }
    /* The stunts that a drag takes along: [{k, was}]. With `copy`, others stay where they were. */
    lifted({copy, side}) {
      const {stunts} = this.project, all = this.takeTricks().map(k => ({k, was: {...k}}));
      if (copy && !side) for (const {was} of all) stunts.add(was);
      return all;
    }
    /* Selects blocks and stunts together. */
    select(ids, tricks) { this.timeline.chooseAll(ids); this.lane.choose(tricks, true); }
    trick(x, y) { const id = document.elementFromPoint(x, y)?.closest('.stunt')?.dataset.stunt; return id ? this.project.stunts.get(id) : null; }
    named(k) { return `the ${this.project.stunts.say(k)} stunt`; }

    // ---------- presses
    /* The block at a place on screen: {channel, clip}, or null. */
    under(x, y) { const id = document.elementFromPoint(x, y)?.closest('.clip')?.dataset.id; return id ? this.project.find(id) : null; }
    snap(t, e) { return this.timeline.snap(t, this.by === 'too' ? null : e); } // Command picked the tool then, and does not mean "without the grid"
    /* A press on the row of channel `c`. The pointer leaves presses on blocks to them. */
    press(e, c, r) {
      if (e.button || DAW.forMenu(e) || e.target.closest('input')) return;
      this.by = DAW.adds(e) ? 'too' : 'tool';
      const id = this[this.by], hit = c ? this.under(e.clientX, e.clientY) : this.trick(e.clientX, e.clientY);
      if (id === 'pointer' && hit) return;
      e.stopPropagation(); e.preventDefault();
      document.activeElement?.blur?.();
      if (c) this.on.select(c);
      if (c?.frozen && !['pointer', 'marquee'].includes(id)) { this.on.cold(c); return; }
      const {lane} = r, x0 = e.clientX, y0 = e.clientY, act = this[c || ['pointer', 'marquee', 'eraser'].includes(id) ? id : id + 'Trick']({e, c, r, hit, t: this.timeline.timeAt(x0)});
      if (!act) return;
      lane.setPointerCapture(e.pointerId);
      let moved = false;
      const move = e => {
        if (!moved && Math.abs(e.clientX - x0) < 4 && Math.abs(e.clientY - y0) < 6) return;
        moved = true;
        if (act.move) { this.timeline.nudge(e.clientX); act.move(e, this.timeline.timeAt(e.clientX)); }
      };
      const up = e => {
        for (const n of ['pointermove', 'pointerup', 'pointercancel']) lane.removeEventListener(n, n === 'pointermove' ? move : up);
        act.up?.(e, this.timeline.timeAt(e.clientX), moved);
        this.by = null;
      };
      lane.addEventListener('pointermove', move); lane.addEventListener('pointerup', up); lane.addEventListener('pointercancel', up);
    }
    /* The scissors show where they would cut. */
    hover(e, r) {
      const id = e.type === 'pointerleave' || e.buttons ? '' : DAW.adds(e) ? this.too : this.tool, hit = id === 'scissors' && (r.channel ? this.under(e.clientX, e.clientY) : this.trick(e.clientX, e.clientY));
      this.by = DAW.adds(e) ? 'too' : 'tool';
      if (hit && !hit.channel?.frozen) this.mark(r, this.snap(this.timeline.timeAt(e.clientX), e), hit.clip ?? hit); else if (!e.buttons) this.line.hidden = true;
    }
    mark(r, t, k) { this.line.hidden = t <= k.start || t >= end(k); if (this.line.parentNode !== r.lane) r.lane.append(this.line); this.line.style.left = t * this.timeline.pps + 'px'; }

    /* A click on empty space places the playhead. A drag selects the blocks that its frame touches. */
    pointer({e, t: t0}) {
      const {timeline: tl, project, transport, frame} = this, box = tl.sheet.getBoundingClientRect(), y0 = e.clientY - box.top, had = e.shiftKey ? [...tl.chosen] : [], too = e.shiftKey ? [...this.lane.chosen] : [];
      if (!e.shiftKey) { tl.choose(null); this.setArea(null); }
      return {
        move: (e, t) => {
          const y = e.clientY - tl.sheet.getBoundingClientRect().top, [a, b] = t < t0 ? [t, t0] : [t0, t], [top, low] = y < y0 ? [y, y0] : [y0, y], ids = [...had], tricks = [...too];
          frame.hidden = false;
          Object.assign(frame.style, {left: tl.gutter + a * tl.pps + 'px', width: (b - a) * tl.pps + 'px', top: top + 'px', height: low - top + 'px'});
          const at = tl.sheet.getBoundingClientRect().top, head = tl.globals.el.getBoundingClientRect().bottom - at, own = this.lane.lane.getBoundingClientRect(); // rows go on behind the head
          for (const r of tl.rows.values()) { const q = r.el.getBoundingClientRect(); if (Math.max(q.top - at, head) < low && q.bottom - at > Math.max(top, head)) for (const k of r.channel.clips) if (k.start < b && end(k) > a && !ids.includes(k.id)) ids.push(k.id); }
          const over = own.height && own.top - at < low && own.bottom - at > top;
          frame.style.zIndex = over ? 5 : ''; // in front of the head, where the Stunts lane is
          if (over) for (const k of project.stunts.list) if (k.start < b && end(k) > a && !tricks.includes(k.id)) tricks.push(k.id);
          this.select(ids, tricks);
        },
        up: (e, t, moved) => {
          frame.hidden = true;
          if (!moved) { transport.seek(t0); this.on.save(); }
          else if (this.any) { const f = project.find(tl.selected); if (f) this.on.select(f.channel); this.on.say(`Selected ${count(tl.chosen.size + this.lane.chosen.size)}.`); }
        }
      };
    }
    marquee({c, e, t}) {
      const {timeline: tl, project, transport} = this, from = this.snap(t, e), row = c ? project.channels.indexOf(c) : -1;
      this.setArea(null); tl.choose(null);
      return {
        move: (e, t) => {
          const to = this.snap(t, e), own = this.lane.lane.getBoundingClientRect(), at = own.height && e.clientY >= own.top && e.clientY < own.bottom ? null : tl.rowAt(e.clientY) ?? undefined, last = at === null ? -1 : at ? project.channels.indexOf(at) : this.area ? this.lastRow : row;
          this.lastRow = last;
          if (Math.abs(to - from) > 1e-3) this.setArea({from: Math.min(from, to), to: Math.max(from, to), ids: project.channels.slice(Math.max(0, Math.min(row, last)), Math.max(row, last) + 1).map(x => x.id), stunts: Math.min(row, last) < 0}); else this.setArea(null);
        },
        up: (e, t, moved) => {
          if (!transport.playing) transport.seek(this.area ? this.area.from : from);
          this.on.save();
          if (this.area) this.on.say(`Selected ${seconds(this.area.to - this.area.from)} on ${[this.area.stunts && 'the Stunts lane', this.area.ids.length && count(this.area.ids.length, 'track')].filter(Boolean).join(' and ')}. Copy, cut, delete, split or drag that part.`);
        }
      };
    }
    eraser({e}) {
      const {project, timeline: tl} = this, gone = [];
      const rub = (x, y) => {
        const f = this.under(x, y), k = f ? null : this.trick(x, y);
        if (k) {
          const all = this.lane.chosen.has(k.id) ? this.tricks : [k];
          if (!gone.length) project.mark();
          gone.push(...all.map(k => ({clip: {name: this.named(k)}})));
          for (const x of all) project.stunts.remove(x.id);
          this.lane.place();
        }
        if (!f || f.channel.frozen) return;
        const all = tl.chosen.has(f.clip.id) ? project.blocks(tl.chosen).filter(x => !x.channel.frozen) : [f];
        if (!gone.length) project.mark();
        gone.push(...all); project.removeBlocks(all);
        tl.choose(null); tl.sync();
      };
      rub(e.clientX, e.clientY);
      return {move: e => rub(e.clientX, e.clientY), up: () => { if (gone.length) { project.changed(); this.on.say(`Erased ${gone.length > 1 ? count(gone.length) : gone[0].clip.name}. Undo brings ${gone.length > 1 ? 'them' : 'it'} back.`); } }};
    }
    scissors({hit, e, r}) {
      if (!hit) return null;
      const {project, timeline: tl} = this, {clip} = hit, at = e => this.snap(tl.timeAt(e.clientX), e);
      this.mark(r, at(e), clip);
      return {
        move: e => this.mark(r, at(e), clip),
        up: e => {
          const t = at(e), all = tl.chosen.has(clip.id) ? project.blocks(tl.chosen).filter(x => !x.channel.frozen).map(x => x.clip) : [clip], piece = t - clip.start;
          this.line.hidden = true;
          if (e.type !== 'pointerup' || !all.some(k => t > k.start + .01 && t < end(k) - .01)) return;
          if (e.altKey && clip.length / piece > 500) { this.on.say('These pieces would be too short.'); return; }
          const made = project.edit(() => all.flatMap(k => {
            const out = [];
            let right = project.split(k.id, t);
            while (right) { out.push(right.id); right = e.altKey ? project.split(right.id, right.start + piece) : null; }
            return out;
          }));
          tl.chooseAll(made);
          this.on.say(e.altKey ? `Cut ${clip.name} into ${count(made.length + 1, 'piece')}.` : `Cut ${all.length > 1 ? count(all.length) : clip.name} at ${project.meter.say(t)}.`);
        }
      };
    }
    glue({hit}) {
      if (!hit) return null;
      const {project, timeline: tl} = this, {channel, clip} = hit, mine = project.blocks(tl.chosen).filter(x => x.channel === channel);
      const next = channel.clips.filter(k => k !== clip && k.start >= clip.start && k.kind === clip.kind).sort((a, b) => a.start - b.start)[0];
      return {up: e => {
        if (e.type !== 'pointerup') return;
        if (mine.length > 1 && mine.some(x => x.clip === clip)) this.join(mine);
        else if (next) this.join([hit, {channel, clip: next}]);
        else this.on.say(`There is no block after ${clip.name} to join it to.`);
      }};
    }
    mute({hit}) {
      if (!hit) return null;
      const {project, timeline: tl} = this;
      return {up: e => { if (e.type === 'pointerup') this.hush(tl.chosen.has(hit.clip.id) ? project.blocks(tl.chosen) : [hit]); }};
    }
    fade({c, t: t0}) {
      const {project, timeline: tl} = this, sounds = c.clips.filter(k => k.kind === 'audio').sort((a, b) => a.start - b.start), had = JSON.stringify(c.clips);
      if (!sounds.length) { this.on.say(c.type === 'audio' ? `${c.name} has no block to fade.` : 'Fades are for audio blocks. Freeze this track, or draw its volume as automation.'); return null; }
      let said = '', marked = false;
      const put = t => {
        const [from, to] = t < t0 ? [t, t0] : [t0, t], now = JSON.parse(had);
        if (!marked) { project.mark(); marked = true; }
        c.clips = c.clips.map(k => Object.assign(k, now.find(x => x.id === k.id))); // each move of the mouse begins with what was there
        for (const k of c.clips) for (const key of ['fadeIn', 'fadeOut', 'bendIn', 'bendOut']) if (!(key in now.find(x => x.id === k.id))) delete k[key];
        const own = c.clips.filter(k => k.kind === 'audio').sort((a, b) => a.start - b.start), pair = project.meeting(own).find(([a, b]) => from < Math.max(end(a), b.start) && to > Math.min(end(a), b.start));
        said = '';
        if (pair) { const s = project.crossfade(...pair, from, to); said = s ? `Crossfade: ${seconds(s)}` : `Neither file goes on past the cut, so ${pair[0].name} and ${pair[1].name} can’t fade into each other.`; }
        else {
          const k = own.find(k => from < k.start + .01 && to > k.start) ?? own.find(k => from < end(k) && to > end(k) - .01), whole = k ? null : own.find(k => from >= k.start && to <= end(k));
          const into = k ? from < k.start + .01 : whole && (from + to) / 2 < whole.start + whole.length / 2, x = k ?? whole;
          if (x) { Blocks.set(x, into ? 'fadeIn' : 'fadeOut', into ? to - x.start : end(x) - from); said = `Fade ${into ? 'in' : 'out'}: ${seconds((into ? x.fadeIn : x.fadeOut) ?? 0)}`; } // inside a block it reaches from the nearer edge
        }
        tl.placeClips(tl.rows.get(c.id));
        if (said) this.on.say(said);
      };
      return {move: (e, t) => put(t), up: () => { if (!marked) return; if (JSON.stringify(c.clips) === had) { project.past.pop(); return; } project.changed(); if (said) this.on.say(said); }};
    }
    slip({hit, t: t0}) {
      if (!hit) return null;
      const {project, timeline: tl} = this, all = (tl.chosen.has(hit.clip.id) ? project.blocks(tl.chosen).filter(x => !x.channel.frozen) : [hit]).map(x => ({k: x.clip, was: x.clip.offset, room: project.slack(x.clip)}));
      let marked = false;
      if (!tl.chosen.has(hit.clip.id)) tl.choose(hit.clip.id);
      return {
        move: (e, t) => {
          if (!marked) { marked = true; project.mark(); }
          const {clip} = hit, by = clip.kind === 'notes' ? this.snap(clip.start + Math.max(0, t - t0), e) - this.snap(clip.start + Math.max(0, t0 - t), e) : t - t0;
          for (const {k, was, room} of all) k.offset = clamp(was - by, ...room);
          tl.dirty = true;
          const moved = all.find(x => x.k === clip).was - clip.offset;
          this.on.say(moved ? `Slipped ${seconds(Math.abs(moved))} ${moved > 0 ? 'later' : 'earlier'}` : 'There is nothing more on this side of the block.');
        },
        up: () => { if (marked) project.changed(); }
      };
    }
    pencil({c, e, hit, t: t0}) {
      const {project, timeline: tl} = this, {meter} = project;
      if (hit) { tl.choose(hit.clip.id); return null; }
      if (c.type === 'audio') { this.on.say('An audio track gets its blocks from sound files. Import one, or draw on a track that plays notes.'); return null; }
      const before = Math.max(0, ...c.clips.map(end).filter(x => x <= t0 + 1e-6)), after = Math.min(Infinity, ...c.clips.map(k => k.start).filter(x => x > t0));
      let clip = null;
      const put = (from, to) => {
        const start = clamp(from, before, after), length = Math.min(to, after) - start;
        if (length < .05) return;
        if (!clip) { project.mark(); clip = {id: uid(), kind: 'notes', name: c.name, start, offset: 0, length, notes: []}; c.clips.push(clip); tl.sync(); tl.choose(clip.id); }
        Object.assign(clip, {start, length});
        tl.placeClips(tl.rows.get(c.id));
      };
      return {
        move: (e, t) => { const [a, b] = [this.snap(t0, e), this.snap(t, e)]; put(Math.min(a, b), Math.max(a, b)); },
        up: (e, t, moved) => {
          if (!moved) { const {start, span} = meter.where(t0); put(start, start + span.len); }
          if (!clip) return;
          project.changed();
          this.on.say('Made an empty block. Double-click it to write notes, or record into it.');
        }
      };
    }

    // ---------- the tools that do something else in the Stunts lane
    scissorsTrick({hit, e, r}) {
      if (!hit) return null;
      const {project, timeline: tl} = this, at = e => this.snap(tl.timeAt(e.clientX), e);
      this.mark(r, at(e), hit);
      return {
        move: e => this.mark(r, at(e), hit),
        up: e => {
          const t = at(e), all = this.lane.chosen.has(hit.id) ? this.tricks : [hit], piece = t - hit.start;
          this.line.hidden = true;
          if (e.type !== 'pointerup' || !all.some(k => t > k.start + .01 && t < end(k) - .01)) return;
          if (e.altKey && hit.length / piece > 500) { this.on.say('These pieces would be too short.'); return; }
          const made = project.edit(() => all.flatMap(k => {
            const out = [];
            let right = project.stunts.split(k.id, t);
            while (right) { out.push(right.id); right = e.altKey ? project.stunts.split(right.id, right.start + piece) : null; }
            return out;
          }));
          this.select([], made);
          this.on.say(`Cut ${this.named(hit)}. Each part begins its trick anew.`);
        }
      };
    }
    glueTrick({hit}) {
      if (!hit) return null;
      return {up: e => {
        if (e.type !== 'pointerup') return;
        const to = k => [...k.to].sort().join(), next = this.project.stunts.list.find(k => k !== hit && k.start >= hit.start && k.kind === hit.kind && to(k) === to(hit));
        if (this.tricks.length > 1 && this.lane.chosen.has(hit.id)) this.joinTricks(this.tricks);
        else if (next) this.joinTricks([hit, next]);
        else this.on.say(`There is no other ${DAW.Stunts.KINDS[hit.kind].label} after this one to join it to.`);
      }};
    }
    muteTrick({hit}) { return hit && {up: e => { if (e.type === 'pointerup') this.hush([], this.lane.chosen.has(hit.id) ? this.tricks : [hit]); }}; }
    fadeTrick() { this.on.say('Stunts have no fades. Double-click one to set its amount, its filter and its tail.'); return null; }
    slipTrick() { this.on.say('A stunt plays the song from where it stands, so there is nothing to slip. Drag it with the Pointer.'); return null; }
    /* Draws a stunt like the ones before it. What it does is changed in Play. */
    pencilTrick({e, hit, t: t0}) {
      const {project, lane} = this, {stunts} = project;
      if (hit) { lane.choose([hit.id]); return null; }
      const near = stunts.list.findLast(k => k.start <= t0) ?? stunts.list[0], {kind, set, to} = near ?? {...stunts.pads[0], to: stunts.to};
      let k = null;
      const put = (from, length) => {
        if (length < .03) return;
        if (!k) { project.mark(); k = stunts.add({kind, set, to, start: from, length}); }
        Object.assign(k, {start: from, length}); lane.place(); lane.choose([k.id]);
      };
      return {
        move: (e, t) => { const [a, b] = [this.snap(t0, e), this.snap(t, e)]; put(Math.min(a, b), Math.abs(a - b)); },
        up: (e, t, moved) => {
          if (!moved) put(this.snap(t0, e), project.beat);
          if (!k) return;
          stunts.sort(); project.changed();
          this.on.say(`Made ${this.named(k)}. Double-click it to change what it does.`);
        }
      };
    }
    joinTricks(all) {
      const {project} = this, to = k => [...k.to].sort().join(), first = all[0], last = Math.max(...all.map(end));
      if (all.some(k => k.kind !== first.kind || to(k) !== to(first))) { this.on.say('Only stunts of the same kind, on the same tracks, can be joined.'); return; }
      project.edit(() => { first.length = last - first.start; for (const k of all.slice(1)) project.stunts.remove(k.id); });
      this.select([], [first.id]);
      this.on.say(`Joined ${count(all.length, 'stunt')} into one, with the settings of the first.`);
    }

    // ---------- commands
    /* Whether there is anything they could work on. */
    get any() { return !!this.area || this.timeline.chosen.size > 0 || this.lane.chosen.size > 0; }
    /* The blocks a command is about. Inside the marquee they are cut out first, so call this inside `edit`. */
    take() {
      const {project, area, timeline} = this;
      return area ? project.isolate(this.tracks(), area.from, area.to) : project.blocks(timeline.chosen).filter(x => !x.channel.frozen);
    }
    /* Says why when there is nothing to change. */
    ready(want = () => true, why = '', tricks = false) { // `tricks`: the command works on stunts too
      if (tricks && this.tricks.some(want)) return true;
      const {project, area, timeline} = this, all = area ? this.tracks().flatMap(channel => channel.clips.filter(k => k.start < area.to && end(k) > area.from).map(clip => ({channel, clip}))) : project.blocks(timeline.chosen), open = all.filter(x => !x.channel.frozen);
      if (!open.length) { if (this.tricks.length && !tricks) this.on.say('That is for blocks of audio, not for stunts.'); else if (this.tricks.length && why) this.on.say(why); else if (all.length) this.on.cold(all[0].channel); else if (area) this.on.say('There is no block inside the marquee.'); return false; }
      if (open.some(x => want(x.clip))) return true;
      if (why) this.on.say(why);
      return false;
    }
    /* Makes an undoable change to the blocks, and with `also` to the stunts. What stays selected afterwards is what they return, or the same as before. */
    edit(fn, also) {
      const {project} = this, [ids, tricks] = project.edit(() => {
        const got = this.take(), more = also ? this.takeTricks() : this.area ? [] : this.tricks, out = fn(got);
        return [(out ?? got).map(x => x.clip.id), (also?.(more) ?? more).map(k => k.id)];
      });
      this.setArea(null);
      this.select(ids.filter(id => project.find(id)), tricks);
    }
    remove(close) {
      if (!this.ready(undefined, '', true)) return;
      const {project, area} = this, {stunts} = project, tracks = this.tracks().filter(c => !c.frozen);
      this.edit(got => {
        if (!close) project.removeBlocks(got);
        else if (area) { project.removeBlocks(got); for (const c of tracks) project.shift(c, area.to, area.from - area.to); }
        else project.removeAndClose(got);
        return [];
      }, more => {
        for (const k of more) stunts.remove(k.id);
        if (close && area) { if (area.stunts) stunts.shift(area.to, area.from - area.to); }
        else if (close) for (const k of more.toReversed()) stunts.shift(end(k), -k.length);
        return [];
      });
    }
    /* Cuts at the edges of the marquee, or the selected blocks at the playhead. */
    split() {
      if (this.area) { if (this.ready(undefined, '', true)) this.edit(() => null, () => null); return; }
      const {project, transport} = this, at = transport.heard;
      if (!this.ready(k => at > k.start + .01 && at < end(k) - .01, 'Place the playhead inside the selected block to split it.', true)) return;
      const [made, more] = project.edit(() => [this.take().map(x => project.split(x.clip.id, at)), this.tricks.map(k => project.stunts.split(k.id, at))].map(x => x.filter(Boolean).map(k => k.id)));
      this.select(made, more);
    }
    /* Copies of what is selected: {items: [{clip, from}], tricks, start, length}. */
    copied() {
      const {project, area, timeline} = this;
      const items = area ? this.tracks().flatMap(from => from.clips.map(k => Blocks.slice(k, area.from, area.to)).filter(Boolean).map(clip => ({clip, from}))) : project.blocks(timeline.chosen).map(x => ({clip: structuredClone(x.clip), from: x.channel}));
      const tricks = this.tricks.map(k => { const a = Math.max(k.start, area?.from ?? 0), b = Math.min(end(k), area?.to ?? Infinity), {ride} = k; return structuredClone({...k, start: a, length: b - a, ...ride && a > k.start && {ride: DAW.Stunts.later(ride, a - k.start)}}); });
      const all = [...items.map(x => x.clip), ...tricks];
      if (!all.length) return null;
      const start = area?.from ?? Math.min(...all.map(k => k.start));
      return {items, tricks, start, length: (area?.to ?? Math.max(...all.map(end))) - start};
    }
    /* Puts copies right after what is selected. */
    duplicate() {
      if (!this.ready(undefined, '', true)) return;
      const {project} = this, {items, tricks, length} = this.copied();
      const [made, more] = project.edit(() => [items.filter(x => !x.from.frozen).map(({clip, from}) => project.place(clip, from, from, clip.start + length).id), tricks.map(k => project.stunts.add({...k, start: k.start + length}).id)]);
      if (this.area) this.setArea({...this.area, from: this.area.from + length, to: this.area.to + length}); else this.select(made, more);
    }
    /* Puts copied blocks at a time. Those from one track go on channel `c`, those from several on their own again, and stunts on their lane. Returns the time after them. */
    paste({items, tricks = [], start, length}, c, at) {
      const {project} = this, one = items.every(x => x.from === items[0].from), to = x => one ? c : project.channel(x.from.id), fit = items.filter(x => project.takes(to(x), x.clip));
      if (!fit.length && !tricks.length) { if (one && c.frozen) this.on.cold(c); else this.on.say(one ? `${c.name} can’t play audio blocks. Select an Audio track first.` : 'The tracks these blocks came from can’t take them now.'); return null; }
      const [made, more] = project.edit(() => [fit.map(x => project.place(x.clip, x.from, to(x), at + x.clip.start - start).id), tricks.map(k => project.stunts.add({...k, start: at + k.start - start}).id)]);
      this.setArea(null);
      this.select(made, more);
      if (fit.length < items.length) this.on.say(`Pasted ${fit.length} of ${count(items.length)}. The others’ tracks can’t take them now.`);
      return at + length;
    }
    /* Silences blocks, or lets them be heard again when all of them are silent. */
    hush(given, tricks = []) {
      if (!given && !this.ready(undefined, '', true)) return;
      const {project} = this, set = (got, more) => { const n = got.length + more.length, off = got.some(x => !x.clip.mute) || more.some(k => !k.mute); for (const x of got) Blocks.set(x.clip, 'mute', off); for (const k of more) if (off) k.mute = true; else delete k.mute; const one = got[0]?.clip.name ?? (more.length ? 'The' + this.named(more[0]).slice(3) : ''); if (n) this.on.say(`${n > 1 ? count(n) : one} ${n > 1 ? 'are' : 'is'} ${off ? 'muted' : 'heard again'}.`); };
      if (!given) { let had = []; this.edit(got => { had = got; }, more => { set(had, more); }); return; }
      const open = given.filter(x => !x.channel.frozen);
      if (open.length || tricks.length) project.edit(() => set(open, tricks)); else this.on.cold(given[0].channel);
    }
    /* Makes one block of several on each track. */
    async join(given) {
      if (!given && !this.area && this.tricks.length) { if (this.tricks.length > 1) this.joinTricks(this.tricks); else if (!this.timeline.chosen.size) this.on.say('Select two or more stunts of the same kind to join them.'); if (this.timeline.chosen.size < 2) return; }
      const {project, timeline, transport} = this, all = (given ?? project.blocks(timeline.chosen)).filter(x => !x.channel.frozen), groups = [...new Set(all.map(x => x.channel))].map(c => all.filter(x => x.channel === c)).filter(g => g.length > 1);
      const why = groups.length ? groups.map(g => project.apart(g)).find(Boolean) : project.apart(all);
      if (why) { this.on.say(why); return; }
      const was = groups.flat().map(x => JSON.stringify(x.clip));
      if (transport.recording) transport.pause();
      this.on.say('Joining…');
      try {
        const made = await Promise.all(groups.map(g => project.fuse(g)));
        if (groups.flat().some((x, i) => project.find(x.clip.id)?.channel !== x.channel || JSON.stringify(project.find(x.clip.id).clip) !== was[i])) { this.on.say('The blocks changed meanwhile, so they were not joined.'); return; }
        project.edit(() => groups.forEach((g, i) => { project.removeBlocks(g); g[0].channel.clips.push(made[i]); }));
        timeline.chooseAll(made.map(k => k.id));
        this.on.say(`Joined ${count(groups.flat().length)} into ${made.length === 1 ? 'one' : made.length}. Undo takes ${made.length === 1 ? 'it' : 'them'} apart again.`);
      } catch (e) { this.on.say(`The blocks could not be joined. ${e.message}`); }
    }
    /* The pairs of selected blocks that meet, on every track. */
    get pairs() { const {project} = this, all = project.blocks(this.timeline.chosen).filter(x => !x.channel.frozen); return [...new Set(all.map(x => x.channel))].flatMap(c => project.meeting(all.filter(x => x.channel === c).map(x => x.clip))); }
    /* Fades blocks that meet into each other: over their overlap, or if they only touch over a tenth of a second. */
    cross() {
      const {project, pairs} = this;
      if (!pairs.length) { this.on.say('Select two audio blocks that touch or overlap to crossfade them.'); return; }
      let least = Infinity, done = 0;
      project.edit(() => { for (const [a, b] of pairs) { const over = end(a) - b.start, mid = (end(a) + b.start) / 2, s = over > .002 ? project.crossfade(a, b, b.start, end(a)) : project.crossfade(a, b, mid - .05, mid + .05); if (s) { done++; least = Math.min(least, s); } } });
      this.on.say(done ? `Crossfaded over ${seconds(least)}. Drag its handles to make it longer or shorter.` : 'Neither file goes on past the cut, so they can’t fade into each other.');
    }
    unfade() { if (this.ready()) this.edit(got => { for (const {clip} of got) for (const key of ['fadeIn', 'fadeOut']) Blocks.set(clip, key, 0); }); }
    level() { if (this.ready()) this.edit(got => { for (const {clip} of got) delete clip.curve; }); }
    normalize() {
      const {project} = this;
      if (!this.ready(k => k.kind === 'audio', 'Only audio blocks have a gain.')) return;
      this.edit(got => { const done = got.filter(x => x.clip.kind === 'audio' && project.normalize(x.clip)); this.on.say(!done.length ? 'There is no sound in this block.' : done.length > 1 ? `The peaks of ${count(done.length)} are at 0 dB now.` : `The peak of ${done[0].clip.name} is at 0 dB now, with a gain of ${DAW.format(Blocks.GAIN, done[0].clip.gain ?? 0)}.`); });
    }
    async reverse() {
      const {project, timeline} = this;
      if (!this.ready(k => k.kind === 'audio', 'Only audio blocks can be reversed.')) return;
      const all = project.blocks(timeline.chosen).filter(x => x.clip.kind === 'audio' && !x.channel.frozen);
      this.on.say('Reversing…');
      try {
        const made = new Map();
        for (const {clip} of all) if (!made.has(clip.fileId)) made.set(clip.fileId, await project.pool.reverse(clip.fileId, clip.name));
        project.edit(() => { for (const {clip} of all) if (project.find(clip.id)?.clip === clip && made.has(clip.fileId)) project.reverse(clip, made.get(clip.fileId)); });
        this.on.say(`${all.length > 1 ? `${count(all.length)} play` : `${all[0].clip.name} plays`} backward now. Reverse again to turn ${all.length > 1 ? 'them' : 'it'} back.`);
      } catch (e) { this.on.say(`It could not be reversed. ${e.message}`); }
    }
    /* Takes away what is before the playhead (side 'l') or after it. */
    trimTo(side) {
      const {project, transport} = this, at = transport.heard;
      if (!this.ready(k => at > k.start + .01 && at < end(k) - .01, 'Place the playhead inside the selected block first.', true)) return;
      this.edit(got => got.map(x => { const right = project.split(x.clip.id, at); if (!right) return x; const clip = side === 'l' ? right : x.clip; project.removeBlocks([{...x, clip: side === 'l' ? x.clip : right}]); return {...x, clip}; }), more => more.map(k => { const right = project.stunts.split(k.id, at); if (!right) return k; project.stunts.remove(side === 'l' ? k.id : right.id); return side === 'l' ? right : k; }));
    }
    /* Leaves only what is inside the marquee of the blocks it touches. */
    crop() {
      if (!this.ready(undefined, '', true)) return;
      const {project, area} = this, ids = [], {stunts} = project, tricks = [];
      project.edit(() => { for (const c of this.tracks()) if (!c.frozen) c.clips = c.clips.map(k => { const part = Blocks.slice(k, area.from, area.to); if (part) ids.push(k.id); return part ? {...part, id: k.id} : k; });
        if (area.stunts) for (const k of this.tricks) { if (k.start < area.from) k.ride &&= DAW.Stunts.later(k.ride, area.from - k.start); const to = Math.min(end(k), area.to); k.start = Math.max(k.start, area.from); k.length = to - k.start; tricks.push(k.id); }
        stunts.sort(); });
      this.setArea(null); this.select(ids, tricks);
    }
    selectAll() { const {project, timeline} = this; this.setArea(null); this.select(project.clips.map(k => k.id), project.stunts.list.map(k => k.id)); if (this.any) this.on.say(`Selected ${count(timeline.chosen.size + this.lane.chosen.size)}.`); }
    /* A block and all that comes after it on its track. */
    selectAfter(id) { const {channel, clip} = this.project.find(id); this.timeline.chooseAll(channel.clips.filter(k => k.start >= clip.start - 1e-6).sort((a, b) => b.start - a.start).map(k => k.id)); }
    rename(id) {
      const {project, timeline} = this, {channel, clip} = project.find(id), el = timeline.rows.get(channel.id).clips.get(id), span = el.querySelector('span');
      const box = h('input', {className: 'retitle', value: clip.name, maxLength: 80, spellcheck: false, 'aria-label': 'Block name'});
      let open = true;
      const done = keep => { if (!open) return; open = false; const name = box.value.trim(); box.remove(); span.hidden = false; if (keep && name && name !== clip.name) project.edit(() => { project.find(id).clip.name = name; }); };
      for (const n of ['pointerdown', 'dblclick']) box.addEventListener(n, e => e.stopPropagation());
      box.addEventListener('keydown', e => { e.stopPropagation(); if (e.key === 'Enter') done(true); if (e.key === 'Escape') done(false); });
      box.addEventListener('blur', () => done(true));
      span.hidden = true; el.append(box);
      box.focus({preventScroll: true}); box.select();
    }

    // ---------- the window for gain and fades
    settings(id) {
      const {project, timeline} = this, all = () => project.blocks(timeline.chosen).map(x => x.clip).filter(k => k.kind === 'audio'), first = () => project.find(id)?.clip;
      if (!this.box) { this.box = h('div', {id: 'block-box', popover: 'auto', role: 'dialog', 'aria-labelledby': 'block-title'}); document.body.append(this.box); this.box.addEventListener('keydown', e => { if (e.key !== 'Escape') e.stopPropagation(); }); }
      let at = 0, later = null, controls = [];
      const change = fn => { // turning a knob is one undo step
        const now = performance.now();
        if (now - at > 800) project.mark();
        at = now;
        fn();
        project.revision++;
        for (const r of timeline.rows.values()) timeline.placeClips(r);
        for (const c of controls) c.sync();
        clearTimeout(later); later = setTimeout(() => project.changed(), 180);
      };
      const FADE = {group: 'Block', def: .005, min: .005, max: 20, curve: 'log', unit: 's', none: 'None'}, SHAPES = [[0, 'Straight'], [Blocks.EVEN, 'Equal power'], [-Blocks.EVEN, 'Slow start']];
      const crossing = key => this.project.crossed(project.find(id).channel).find(p => p[key === 'fadeIn' ? 1 : 0].id === id);
      const length = key => v => change(() => {
        const pair = all().length === 1 && crossing(key);
        if (pair && v > FADE.min) { const [a, b] = pair; if (key === 'fadeIn') project.crossfade(a, b, b.start, b.start + v); else project.crossfade(a, b, end(a) - v, end(a)); }
        else for (const k of all()) Blocks.set(k, key, v <= FADE.min ? 0 : v);
      });
      const shape = (key, bend, label) => DAW.choice({id: bend, label, group: 'Block', options: SHAPES}, () => first()?.[key] ? first()[bend] ?? 0 : null, v => change(() => { for (const k of all()) if (k[key]) Blocks.set(k, bend, v); }));
      controls = [DAW.knob(Blocks.GAIN, () => first()?.gain ?? 0, v => change(() => { for (const k of all()) Blocks.set(k, 'gain', v); })),
        DAW.knob({...FADE, id: 'fadeIn', label: 'Fade in'}, () => first()?.fadeIn ?? FADE.min, length('fadeIn')), DAW.knob({...FADE, id: 'fadeOut', label: 'Fade out'}, () => first()?.fadeOut ?? FADE.min, length('fadeOut')),
        shape('fadeIn', 'bendIn', 'Fade in'), shape('fadeOut', 'bendOut', 'Fade out')];
      const again = fn => () => { fn(); for (const c of controls) c.sync(); }, n = all().length;
      this.box.replaceChildren(h('h2', {id: 'block-title'}, n > 1 ? `Gain and fades of ${count(n)}` : `Gain and fades of ${first().name}`), h('div', {className: 'knobs'}, controls.slice(0, 3)), ...controls.slice(3),
        h('div', {className: 'row'}, h('button', {type: 'button', onclick: again(() => this.normalize())}, 'Normalize'), h('button', {type: 'button', onclick: again(() => this.unfade())}, 'Remove fades')));
      const r = timeline.rows.get(project.find(id).channel.id).clips.get(id).getBoundingClientRect(), {box} = this;
      box.dataset.of = id;
      box.showPopover();
      box.style.left = clamp(r.left, 8, innerWidth - box.offsetWidth - 8) + 'px';
      box.style.top = (r.bottom + 6 + box.offsetHeight < innerHeight - 8 ? r.bottom + 6 : Math.max(8, r.top - box.offsetHeight - 6)) + 'px';
    }

    // ---------- what the menus offer
    /* For the blocks that are selected, `id` being the one that was clicked. */
    items(id) {
      const {project, timeline, transport} = this, {clip, channel} = project.find(id), all = project.blocks(timeline.chosen), n = all.length, off = all.every(x => x.channel.frozen), at = transport.heard;
      const inside = !off && all.some(({clip: k}) => at > k.start + .01 && at < end(k) - .01), sound = all.some(x => x.clip.kind === 'audio'), same = [...new Set(all.map(x => x.channel))].some(c => all.filter(x => x.channel === c).length > 1), faded = all.some(x => x.clip.fadeIn || x.clip.fadeOut);
      return [
        {text: 'Split at the playhead', key: '⌘E', off: !inside, run: () => this.split()},
        {text: 'Trim the start to the playhead', off: !inside, run: () => this.trimTo('l')}, {text: 'Trim the end to the playhead', off: !inside, run: () => this.trimTo('r')},
        n > 1 && {text: `Join ${count(n)}`, key: '⌘J', off: off || !same, run: () => this.join()},
        {text: n > 1 ? `Mute ${count(n)}` : 'Mute', on: all.every(x => x.clip.mute), off, run: () => this.hush()}, '-',
        sound && {text: 'Gain and fades…', off, run: () => this.settings(id)}, sound && n > 1 && {text: 'Crossfade', off: !this.pairs.length, run: () => this.cross()},
        sound && all.some(x => x.clip.curve) && {text: 'Remove gain points', off, run: () => this.level()}, sound && faded && {text: 'Remove fades', off, run: () => this.unfade()}, sound && {text: 'Normalize', off, run: () => this.normalize()}, sound && {text: 'Reverse', off, run: () => this.reverse()}, '-',
        {text: 'Rename…', off: !!channel.frozen, run: () => this.rename(id)},
        channel.clips.length > 1 && {text: 'Select all from here on', run: () => this.selectAfter(id)},
        {text: n > 1 ? 'Loop these blocks' : 'Loop this block', run: () => this.loop()}
      ];
    }
    /* For the stunts that are selected. */
    trickItems() {
      const {tricks: all, transport} = this, n = all.length + this.timeline.chosen.size, at = transport.heard, inside = all.some(k => at > k.start + .01 && at < end(k) - .01);
      return [
        {text: 'Split at the playhead', key: '⌘E', off: !inside, run: () => this.split()},
        {text: 'Trim the start to the playhead', off: !inside, run: () => this.trimTo('l')}, {text: 'Trim the end to the playhead', off: !inside, run: () => this.trimTo('r')},
        all.length > 1 && {text: `Join ${count(all.length, 'stunt')}`, key: '⌘J', run: () => this.joinTricks(all)},
        {text: n > 1 ? `Mute ${count(n)}` : 'Mute', on: all.every(k => k.mute), run: () => this.hush()}, '-',
        {text: n > 1 ? 'Loop these blocks' : 'Loop this block', run: () => this.loop()}
      ];
    }
    areaItems() {
      return [{text: 'Split at both edges', key: '⌘E', run: () => this.split()}, {text: 'Keep only this part', run: () => this.crop()}, {text: 'Mute this part', run: () => this.hush()}, '-', {text: 'Loop this part', run: () => this.loop()}];
    }
    loop() { const {from, to} = this.span; Object.assign(this.project.loop, {start: from, end: to}); this.timeline.on.loop(true); }
  };
}
