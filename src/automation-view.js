'use strict';
/* The automation lanes in Tracks: a row for every setting that moves, below its track, and at the end those of the buses and the master.
   The pedal and the wheels of the keyboard have lanes too. What is in those belongs to the blocks of notes, so it is drawn inside them.
   The gain of audio blocks has a lane as well, `GainLine`, which takes the place of the lines on the blocks (see timeline.js).
   A press puts a point where the pointer is and drags it, a double-click takes one away, and Shift draws a frame around several. */
{
  const {h, clamp} = DAW, {Lanes, Ctl, Blocks} = DAW, GAIN = 'block.gain', GAP = .005, NEAR = 8, HAND = 'ctl.'; // NEAR: pixels around a point that count as the point
  const RED = '#ff5a5f';

  /* One lane on show. A `part` of it is a stretch with points of its own, [seconds in the song, value]: all of the song, or a block. */
  class Line {
    constructor(view, chain, id) {
      Object.assign(this, {view, chain, id, kind: id.startsWith(HAND) ? id.slice(HAND.length) : '', picked: new Set(), part: null, dirty: true, drag: null});
      this.name = h('span'); this.now = h('output');
      this.close = h('button', {type: 'button', className: 'close', onclick: () => view.drop(this)}, DAW.icon('close'));
      this.canvas = h('canvas', {tabIndex: 0});
      this.lane = h('div', {className: 'auto-lane'}, this.canvas);
      this.el = h('div', {className: 'auto-row'}, h('div', {className: 'auto-head'}, this.close, this.name, this.now), this.lane);
      this.edits();
    }
    get spec() {
      if (!this.kind) return Lanes.spec(this.chain, this.id);
      const p = Ctl.KINDS[this.kind], most = this.kind === 'bend' ? Math.ceil(Math.max(this.view.on.bend(), ...this.clips.flatMap(k => (k.ctl?.bend ?? []).map(q => Math.abs(q[1]))))) : 0;
      return {...p, id: this.id, text: p.label, ...most && {min: -most, max: most}};
    }
    get clips() { return this.chain.clips.filter(k => k.kind === 'notes'); }
    get parts() {
      if (!this.kind) return [{key: '', from: 0, to: Infinity, points: this.chain.lanes.find(l => l.id === this.id)?.points ?? []}];
      return this.clips.map(k => ({key: k.id, from: k.start, to: k.start + k.length, first: Ctl.value(this.kind, k.ctl?.[this.kind] ?? [], k.offset),
        points: (k.ctl?.[this.kind] ?? []).filter(([t]) => t >= k.offset - 1e-6 && t <= k.offset + k.length).map(([t, v]) => [t + k.start - k.offset, v])}));
    }
    /* Where a point is drawn. */
    dot(part, i) { return this.x(part.points[i][0]); }
    find(key) { return this.parts.find(p => p.key === key); }
    /* What the setting is at a time in the song. Null where there is no block. */
    at(t, part = this.parts.findLast(p => t >= p.from && t < p.to)) {
      if (!part) return null;
      if (!this.kind) return part.points.length ? Lanes.at(this.spec, part.points, t) : null;
      return Ctl.value(this.kind, [[part.from, part.first], ...part.points], t);
    }
    /* Gives a part other points. The undo step was made before, by `begin`. */
    put(key, points) {
      const {chain, view} = this, {project, auto} = view;
      if (!this.kind) { auto.change(chain, this.id, points); auto.renew(chain); }
      else {
        chain.clips = chain.clips.map(k => {
          if (k.id !== key) return k;
          const had = k.ctl?.[this.kind] ?? [], shift = k.offset - k.start, {[this.kind]: _, ...ctl} = k.ctl ?? {}, {ctl: __, ...rest} = k;
          const list = [...had.filter(([t]) => t < k.offset - 1e-6), ...points.map(([t, v]) => [Math.max(k.offset, t + shift), v]), ...had.filter(([t]) => t > k.offset + k.length)];
          if (list.length) ctl[this.kind] = list;
          return Object.keys(ctl).length ? {...rest, ctl} : rest;
        });
        project.revision++;
      }
      this.dirty = true;
    }
    begin() { const {auto} = this.view; auto.step = null; auto.mark(); }
    done() { this.view.auto.step = null; this.view.on.changed(this.chain, !!this.kind); }
    /* One whole edit: `fn` gets the points of the part that is worked on and returns others, or nothing. */
    edit(fn, part = this.find(this.part)) {
      const points = part && fn(part.points.map(p => [...p]), part);
      if (!points || !this.free()) return;
      this.begin(); this.put(part.key, points); this.done();
    }
    /* Whether it may be changed. The notes of a frozen track may not. */
    free() { return !this.kind || !this.view.on.cold(this.chain); }
    pick(key, list) { this.part = key; this.picked = new Set(list); this.dirty = true; if (list.length) this.view.alone(this); }

    // ---------- geometry
    get high() { return this.canvas.clientHeight; }
    x(t) { const {pps, scroller} = this.view.timeline; return t * pps - scroller.scrollLeft; }
    y(p, v) { return 5 + (1 - Lanes.posOf(p, v)) * (this.high - 10); }
    /* The value at a height. What the setting is by itself, such as the center of a pan, holds on to the pointer a little. */
    v(p, y) {
      const pos = 1 - (y - 5) / (this.high - 10), at = p.options || !(p.bipolar || p.unit === 'vol') ? NaN : Lanes.posOf(p, 0);
      return Math.abs(pos - at) * (this.high - 10) < 2.5 ? 0 : Lanes.valueAt(p, pos);
    }
    hit(e) {
      const r = this.canvas.getBoundingClientRect(), x = e.clientX - r.left, y = e.clientY - r.top, p = this.spec;
      let best = null, least = NEAR;
      for (const part of this.parts) part.points.forEach(([, v], i) => { const d = Math.hypot(this.dot(part, i) - x, this.y(p, v) - y); if (d <= least) { least = d; best = {part, i}; } });
      return {x, y, best};
    }

    // ---------- working on it
    edits() {
      const {canvas, view} = this, {timeline} = view;
      canvas.addEventListener('pointerdown', e => {
        if (view.on.selected() !== this.chain) view.on.select(this.chain);
        if (DAW.forMenu(e) || e.button) return;
        e.preventDefault();
        canvas.focus({preventScroll: true});
        const {x, y, best} = this.hit(e), t = timeline.timeAt(e.clientX), p = this.spec, {options} = p;
        if (e.shiftKey) {
          if (best) { const own = best.part.key === this.part, now = new Set(own ? this.picked : []); if (!now.delete(best.i)) now.add(best.i); this.pick(best.part.key, [...now]); return; }
          canvas.setPointerCapture(e.pointerId);
          this.drag = {frame: [x, y, x, y], key: this.parts.findLast(q => t >= q.from && t < q.to)?.key};
          return;
        }
        if (!best && this.grab?.(e, y, t)) return;
        const part = best?.part ?? this.parts.findLast(q => t >= q.from && t < q.to);
        if (!part) { view.on.say(`Draw this inside a block of notes: the pedal and the wheels are kept with the notes.`); return; }
        if (!this.free()) return;
        canvas.setPointerCapture(e.pointerId);
        let i = best?.i ?? -1, {points} = part;
        const fresh = !best;
        if (fresh) {
          const at = clamp(timeline.snap(t, e), part.from, part.to - .001), v = this.v(p, y);
          points = points.filter(q => Math.abs(q[0] - at) > 1e-4); // one that is there already moves up or down
          i = points.filter(q => q[0] < at).length;
          points = points.toSpliced(i, 0, [at, v]);
          this.begin(); this.put(part.key, points);
          this.pick(part.key, [i]);
        } else if (part.key !== this.part || !this.picked.has(i)) this.pick(part.key, [i]);
        this.drag = {key: part.key, from: part.from, to: part.to, i, points, x: e.clientX, y: e.clientY, t: points[i][0], pos: options ? null : Lanes.posOf(p, points[i][1]), v: points[i][1], begun: fresh, fresh};
        this.made = fresh ? performance.now() : this.made;
      });
      canvas.addEventListener('pointermove', e => {
        const d = this.drag;
        if (!d) return;
        if (d.whole) { this.pull(d, e); return; }
        const r = canvas.getBoundingClientRect(), p = this.spec;
        if (d.frame) {
          d.frame[2] = e.clientX - r.left; d.frame[3] = e.clientY - r.top;
          const [a, b] = [d.frame[0], d.frame[2]].sort((m, n) => m - n), [c, f] = [d.frame[1], d.frame[3]].sort((m, n) => m - n), part = this.find(d.key);
          this.pick(d.key, part ? part.points.flatMap(([t, v], i) => { const x = this.x(t), y = this.y(p, v); return x >= a && x <= b && y >= c && y <= f ? [i] : []; }) : []);
          return;
        }
        if (!d.moved && Math.hypot(e.clientX - d.x, e.clientY - d.y) < 3) return;
        d.moved = true;
        if (!d.begun) { d.begun = true; this.begin(); }
        timeline.nudge(e.clientX);
        // mostly sideways or mostly up and down stays in line with where it was
        const t = timeline.snap(d.t + timeline.timeAt(e.clientX) - timeline.timeAt(d.x), e), v = this.v(p, this.y(p, d.v) + e.clientY - d.y);
        this.shift(d, Math.abs(e.clientX - d.x) < 4 && !d.sideways ? 0 : (d.sideways = true, t - d.t), v, p);
        d.shown = true;
      });
      const up = e => {
        const d = this.drag;
        this.drag = null; this.dirty = true;
        if (d?.begun) this.done();
      };
      canvas.addEventListener('pointerup', up);
      canvas.addEventListener('pointercancel', up);
      canvas.addEventListener('dblclick', e => {
        const {best, y} = this.hit(e);
        if (!best && this.extra?.(e, y)) return;
        if (!best || performance.now() - (this.made ?? 0) < 900) return; // that was the press that made it
        this.pick(best.part.key, [best.i]);
        this.remove();
      });
      canvas.addEventListener('contextmenu', e => {
        const {best} = this.hit(e), t = timeline.timeAt(e.clientX);
        if (best && !(best.part.key === this.part && this.picked.has(best.i))) this.pick(best.part.key, [best.i]);
        const n = this.picked.size, some = n > 1 ? `${n} points` : 'point', held = view.held;
        DAW.menu(e, [{text: `Copy ${some}`, key: '⌘C', off: !n, run: () => this.copy()}, {text: 'Paste at the playhead', key: '⌘V', off: !held, run: () => this.paste()}, held && {text: 'Paste here', run: () => this.paste(timeline.snap(t, e))}, '-',
          {text: 'Select all points', key: '⌘A', run: () => this.all(t)}, {text: `Delete ${some}`, key: '⌫', off: !n, run: () => this.remove()}, ...this.id === GAIN ? [] : ['-', {text: 'Delete the lane', run: () => view.drop(this)}]], this.spec.text);
      });
      canvas.addEventListener('blur', () => { this.dirty = true; });
      canvas.addEventListener('focus', () => { this.dirty = true; });
      canvas.addEventListener('keydown', e => {
        const cmd = e.metaKey || e.ctrlKey, act = cmd ? {a: () => this.all(), c: () => this.copy(), x: () => { if (this.copy()) this.remove(); }, v: () => this.paste()}[e.key.toLowerCase()]
          : {Delete: () => this.remove(), Backspace: () => this.remove(), Enter: () => this.add(), Escape: this.picked.size && (() => this.pick(null, []))}[e.key];
        const x = {ArrowLeft: -1, ArrowRight: 1}[e.key], y = {ArrowUp: 1, ArrowDown: -1}[e.key];
        if (!act && (cmd || (!x && !y))) return;
        e.preventDefault(); e.stopPropagation();
        if (act) { if (!e.repeat || e.key === 'Delete') act(); return; }
        if (x && (e.altKey || !this.picked.size)) { this.step(x); return; }
        const part = this.find(this.part);
        if (!part || !this.picked.size || !this.free()) return;
        const p = this.spec, i = Math.min(...this.picked), [t, v] = part.points[i], {meter} = view.project, snap = 10 / timeline.pps;
        const to = x ? e.shiftKey ? t + x * .01 : timeline.on.snapping() ? meter.snap(t + x * meter.step(meter.spanAt(t), snap), snap) : t + x * meter.step(meter.spanAt(t), snap) : t;
        const next = !y ? v : p.options ? p.options[clamp(p.options.findIndex(o => o[0] === v) + y, 0, p.options.length - 1)][0] : p.step ? clamp(v + y * p.step, p.min, p.max) : Lanes.valueAt(p, Lanes.posOf(p, v) + y * (e.shiftKey ? .004 : .02));
        this.begin();
        this.shift({key: part.key, from: part.from, to: part.to, i, points: part.points, t, v}, to - t, next, p);
        this.done();
      });
    }
    /* Moves the picked points by `by` seconds, as far as their neighbors let them, and up or down with the one at `d.i`, which goes to `v`. */
    shift(d, by, v, p) {
      const {points} = d, mine = [...this.picked].filter(i => i < points.length).sort((a, b) => a - b), rise = p.options ? 0 : Lanes.posOf(p, v) - Lanes.posOf(p, d.v);
      let low = d.from - points[mine[0]][0], top = d.to - .001 - points[mine.at(-1)][0];
      for (const i of mine) {
        if (i && !this.picked.has(i - 1)) low = Math.max(low, points[i - 1][0] - points[i][0]);
        if (points[i + 1] && !this.picked.has(i + 1)) top = Math.min(top, points[i + 1][0] - points[i][0]);
      }
      if (this.id === GAIN) { low += GAP; top -= GAP; if (mine[0] === 0 || mine.at(-1) === points.length - 1) by = 0; } // points on one spot would be a jump, and those at the edges stay there
      by = clamp(by, Math.min(low, 0), Math.max(top, 0));
      this.put(d.key, points.map(([t, x], i) => !this.picked.has(i) ? [t, x] : [t + by, i === d.i ? v : p.options ? mine.length > 1 ? x : v : Lanes.valueAt(p, Lanes.posOf(p, x) + rise)]));
    }
    all(t = this.view.transport.heard) { const part = this.find(this.part) ?? this.parts.findLast(q => t >= q.from && t < q.to); if (part) this.pick(part.key, part.points.map((_, i) => i)); }
    remove() {
      const n = this.picked.size, gone = this.picked, part = this.find(this.part);
      if (!n || !part) return;
      if (!this.kind && n >= part.points.length) { this.view.drop(this); return; }
      this.edit(points => points.filter((_, i) => !gone.has(i)));
      this.pick(null, []);
    }
    /* A point at the playhead, on the curve. */
    add() {
      const t = this.view.transport.heard, part = this.parts.findLast(q => t >= q.from && t < q.to), v = part && (this.at(t, part) ?? Lanes.read(this.chain, this.id));
      if (!part) return;
      let i = 0;
      this.edit(points => { const rest = points.filter(q => Math.abs(q[0] - t) > 1e-4); i = rest.filter(q => q[0] < t).length; return rest.toSpliced(i, 0, [t, v]); }, part);
      this.pick(part.key, [i]);
    }
    /* Goes to the next point, or the one before. */
    step(by) {
      const now = this.find(this.part), t = now && this.picked.size ? now.points[by > 0 ? Math.max(...this.picked) : Math.min(...this.picked)]?.[0] ?? 0 : this.view.transport.heard;
      const all = this.parts.flatMap(q => q.points.map((x, i) => ({key: q.key, i, t: x[0]}))).sort((a, b) => a.t - b.t), to = by > 0 ? all.find(x => x.t > t + 1e-6) : all.findLast(x => x.t < t - 1e-6);
      if (to) { this.pick(to.key, [to.i]); this.view.show(to.t); }
    }
    copy() {
      const part = this.find(this.part), p = this.spec, list = part?.points.filter((_, i) => this.picked.has(i));
      if (!list?.length) return false;
      this.view.held = {options: !!p.options, points: list.map(([t, v]) => [t - list[0][0], v, Lanes.posOf(p, v)])};
      this.view.on.say(`Copied ${list.length === 1 ? 'a point' : `${list.length} points`}. Paste puts ${list.length === 1 ? 'it' : 'them'} at the playhead.`);
      return true;
    }
    /* Into this lane, which may be of another setting: then the points keep their height. */
    paste(at = this.view.transport.heard) {
      const {held} = this.view, p = this.spec, part = this.parts.findLast(q => at >= q.from && at < q.to);
      if (!held || !part) return;
      const mine = held.points.map(([t, v, pos]) => [at + t, p.options ? p.options.some(o => o[0] === v) ? v : Lanes.valueAt(p, pos) : Number.isFinite(v) && v >= p.min && v <= p.max && !held.options && Math.abs(Lanes.posOf(p, v) - pos) < 1e-6 ? v : Lanes.valueAt(p, pos)]).filter(q => q[0] < part.to);
      const end = mine.at(-1)[0], points = [...part.points.filter(q => q[0] < at), ...mine, ...part.points.filter(q => q[0] > end)], first = part.points.filter(q => q[0] < at).length;
      this.edit(() => points, part);
      this.pick(part.key, mine.map((_, i) => first + i));
    }

    // ---------- drawing
    sync() {
      const p = this.spec, {name} = this.chain;
      if (!p) return;
      this.name.textContent = p.text;
      this.close.setAttribute('aria-label', `Delete the ${p.text} lane of ${name}`);
      this.canvas.setAttribute('role', 'group');
      this.canvas.setAttribute('aria-label', `${p.text} on ${name}: automation. Alt or Option with the arrows goes from point to point, Enter adds one at the playhead.`);
      this.dirty = true;
    }
    /* Its value where the playhead is, or that of the point in hand. */
    tell(t) {
      const p = this.spec, part = this.picked.size === 1 && this.find(this.part), v = part ? part.points[[...this.picked][0]]?.[1] ?? null : this.at(t);
      const text = v === null ? '' : p.options ? p.options.find(o => o[0] === v)?.[1] ?? '' : DAW.format(p, v);
      if (this.now.textContent !== text) this.now.textContent = text;
    }
    draw(css) {
      this.dirty = false;
      const {timeline, auto, transport} = this.view, p = this.spec;
      if (!p) return;
      const g = timeline.canvas(this.canvas), H = this.high, W = timeline.view, off = timeline.scroller.scrollLeft, {pps, project} = timeline, focus = document.activeElement === this.canvas;
      for (const l of project.meter.lines(off / pps, (off + W) / pps, 14 / pps)) { g.fillStyle = l.level === 2 ? css.bar : css.beat; g.fillRect(Math.round(l.t * pps - off), 0, 1, H); }
      const l = project.loop;
      if (l.on && l.end > l.start) { g.fillStyle = css.loop; g.globalAlpha = .16; g.fillRect(l.start * pps - off, 0, (l.end - l.start) * pps, H); g.globalAlpha = 1; }
      const mid = p.bipolar || p.unit === 'vol' ? this.y(p, 0) : null, paint = this.chain === this.view.project.engine.main ? '#8b8d99' : DAW.paint(this.chain);
      if (mid !== null) { g.fillStyle = css.soft; g.globalAlpha = .55; for (let x = -((off) % 8); x < W; x += 8) g.fillRect(x, Math.round(mid), 4, 1); g.globalAlpha = 1; }
      for (const part of this.parts) {
        const a = Math.max(0, this.x(part.from)), b = Math.min(W, part.to === Infinity ? W : this.x(part.to));
        if (b <= a || (!part.points.length && !this.kind)) continue;
        if (this.kind) { g.fillStyle = paint; g.globalAlpha = .3; g.beginPath(); g.roundRect(this.x(part.from), 1, (part.to - part.from) * pps, H - 2, 5); g.fill(); g.globalAlpha = 1; }
        g.save();
        g.beginPath(); g.rect(a, 0, b - a, H); g.clip();
        const all = this.kind ? [[part.from, part.first], ...part.points] : part.points, base = p.bipolar && mid !== null ? mid : H - 1;
        const way = () => { // the curve, from edge to edge
          let y = this.y(p, all[0][1]);
          g.moveTo(a, y);
          for (const [t, v] of all) { const x = this.x(t), to = this.y(p, v); if (p.hold) g.lineTo(x, y); g.lineTo(x, to); y = to; }
          g.lineTo(b, y);
        };
        g.beginPath(); way(); g.lineTo(b, base); g.lineTo(a, base); g.closePath();
        g.fillStyle = paint; g.globalAlpha = .38; g.fill(); g.globalAlpha = 1;
        g.beginPath(); way(); g.strokeStyle = css.ink; g.lineWidth = 1.75; g.lineJoin = 'round'; g.stroke();
        let last = -99;
        part.points.forEach(([, v], i) => {
          const x = this.dot(part, i), on = part.key === this.part && this.picked.has(i);
          if (x < -8 || x > W + 8) return;
          const small = !on && x - last < 7; // where they crowd, a dot will do
          last = x;
          g.beginPath(); g.arc(x, this.y(p, v), on ? 5 : small ? 1.5 : 3.5, 0, 7);
          g.fillStyle = on || small ? css.ink : css.case; g.fill();
          if (!small) { g.lineWidth = 1.75; g.strokeStyle = css.ink; g.stroke(); }
        });
        this.label?.(g, part, a, b, css);
        g.restore();
      }
      const take = !this.kind && auto.takes.get(`${this.chain.id} ${this.id}`); // what is being recorded
      if (take?.write) {
        g.beginPath();
        let y = null;
        for (const [t, v] of [...take.points, [Math.max(transport.heard, take.points.at(-1)[0]), take.points.at(-1)[1]]]) { const x = this.x(t), to = this.y(p, v); if (y === null) g.moveTo(x, to); else { if (p.hold) g.lineTo(x, y); g.lineTo(x, to); } y = to; }
        g.strokeStyle = RED; g.lineWidth = 2.5; g.stroke();
      }
      const s = this.kind && [transport.recording?.steer, transport.steering].find(s => s?.channel === this.chain), mine = s?.rounds?.at(-1)?.played[this.kind];
      if (mine) {
        g.beginPath();
        let y = this.y(p, 0);
        g.moveTo(this.x(mine[0][0]), y);
        for (const [t, v] of [...mine, [transport.heard, mine.at(-1)[1]]]) { const x = this.x(t), to = this.y(p, v); g.lineTo(x, p.hold ? y : to); g.lineTo(x, to); y = to; }
        g.strokeStyle = RED; g.lineWidth = 2.5; g.stroke();
      }
      const d = this.drag;
      if (d?.frame) { const [a, b, c, e] = d.frame; g.strokeStyle = css.ink; g.lineWidth = 1; g.setLineDash([4, 3]); g.strokeRect(Math.min(a, c) + .5, Math.min(b, e) + .5, Math.abs(c - a), Math.abs(e - b)); g.setLineDash([]); }
      else if (d?.shown) { // what the point in hand says
        const part = this.find(d.key), q = d.whole ? part && [d.t, this.at(d.t, part)] : part?.points[d.i];
        if (q) {
          const text = `${p.options ? p.options.find(o => o[0] === q[1])?.[1] : DAW.format(p, q[1])}, ${project.meter.say(q[0]).toLowerCase()}`;
          g.font = `500 11.5px ${DAW.FONT}`;
          const w = g.measureText(text).width + 12, x = this.x(q[0]), left = x + 12 + w > W ? x - 12 - w : x + 12, y = clamp(this.y(p, q[1]) - 9, 1, H - 19);
          g.fillStyle = css.ink; g.beginPath(); g.roundRect(left, y, w, 18, 4); g.fill();
          g.fillStyle = css.case; g.fillText(text, left + 6, y + 13);
        }
      }
      if (focus) { g.strokeStyle = css.ink; g.lineWidth = 1.5; g.strokeRect(1, 1, W - 2, H - 2); }
    }
  }

  /* The gain of the audio blocks of a track. Its points are those of the blocks, `Blocks.corners`, with one at each edge that only goes up and
     down. Dragging the line itself moves the whole of it, on all selected blocks, and a double-click on it adds a point. */
  class GainLine extends Line {
    constructor(view, chain) {
      super(view, chain, GAIN);
      this.kind = 'gain';
      this.close.style.visibility = 'hidden'; // it is there as long as there are blocks
      this.canvas.addEventListener('pointermove', e => {
        if (this.drag || e.buttons) return;
        const {best, y} = this.hit(e), edge = best && (best.i === 0 || best.i === best.part.points.length - 1);
        this.canvas.style.cursor = best && !edge ? 'move' : best || this.over(e, y) ? 'ns-resize' : '';
      });
    }
    get spec() { return SPEC; }
    get clips() { return this.chain.clips.filter(k => k.kind === 'audio').sort((a, b) => a.start - b.start); }
    get parts() { return this.clips.map(k => { const points = Blocks.corners(k).map(p => [p.t - k.offset + k.start, p.v]); return {key: k.id, clip: k, from: k.start, to: k.start + k.length, first: points[0][1], points}; }); }
    at(t, part = this.parts.findLast(p => t >= p.from && t < p.to)) { return part ? Blocks.db(part.clip, t - part.from) : null; }
    dot(part, i) { const x = this.x(part.points[i][0]), room = (part.to - part.from) * this.view.timeline.pps / 2; return i === 0 ? x + Math.min(8, room) : i === part.points.length - 1 ? x - Math.min(8, room) : x; } // or those of two blocks that meet would hide each other
    free() { return !this.view.on.cold(this.chain); }
    begin() { this.view.project.mark(); }
    done() { clearTimeout(this.view.timeline.later); this.view.project.changed(); }
    put(key, points) {
      const {clip: k, from, to} = this.find(key), {timeline} = this.view, shift = k.offset - k.start, near = .003;
      const rest = Blocks.points(k).filter(([t]) => t < k.offset - near || t > k.offset + k.length + near); // what lies outside the block stays for when it is made longer
      let last = -Infinity;
      const mine = points.map(([t, v], i) => { t = i && i < points.length - 1 ? clamp(t, Math.max(from, last) + GAP, to - GAP) : t; last = t; return [t + shift, v]; });
      if (!points.length && !rest.length) { delete k.curve; Blocks.set(k, 'gain', 0); } else Blocks.line(k, [...rest, ...mine]);
      this.changed();
      timeline.soon();
    }
    changed() { const {timeline, project} = this.view, r = timeline.rows.get(this.chain.id); project.revision++; if (r) timeline.placeClips(r); this.dirty = true; }
    /* The part whose line is at a height, away from its points. */
    over(e, y) { const t = this.view.timeline.timeAt(e.clientX), part = this.parts.findLast(p => t >= p.from && t < p.to); return part && Math.abs(this.y(SPEC, this.at(t, part)) - y) <= 5 ? part : null; }
    /* A press on the line: takes hold of all of it. */
    grab(e, y, t) {
      const {timeline} = this.view, part = this.over(e, y);
      if (!timeline.chosen.has((part ?? this.parts.findLast(p => t >= p.from && t < p.to))?.key)) timeline.choose((part ?? this.parts.findLast(p => t >= p.from && t < p.to))?.key ?? null);
      if (!part) return false;
      if (!this.free()) return true;
      this.canvas.setPointerCapture(e.pointerId);
      this.pick(part.key, []);
      this.drag = {whole: true, key: part.key, t, v: this.at(t, part), y: e.clientY, last: e.clientY, by: 0};
      return true;
    }
    pull(d, e) {
      const {timeline, project} = this.view;
      if (!d.begun) {
        if (Math.abs(e.clientY - d.y) < 3) return;
        d.begun = d.shown = true;
        this.begin();
        d.items = project.blocks(timeline.chosen).filter(x => x.clip.kind === 'audio' && !x.channel.frozen).map(({clip}) => ({clip, was: {...clip}}));
      }
      d.by += (d.last - e.clientY) * (e.shiftKey ? .15 : 1); d.last = e.clientY;
      const v = Lanes.valueAt(SPEC, Lanes.posOf(SPEC, d.v) + d.by / (this.high - 10)), to = Math.abs(Lanes.posOf(SPEC, v) - Lanes.posOf(SPEC, 0)) * (this.high - 10) < 1 ? 0 : Math.round(v * 10) / 10;
      timeline.liftLines(d.items, to - d.v, this.find(d.key).clip);
      for (const r of timeline.rows.values()) timeline.placeClips(r);
      this.dirty = true;
    }
    extra(e, y) {
      const part = this.over(e, y), t = this.view.timeline.timeAt(e.clientX);
      if (!part || !this.free()) return false;
      const i = part.points.filter(q => q[0] < t).length;
      this.edit(points => points.toSpliced(i, 0, [t, this.at(t, part)]), part);
      this.pick(part.key, [i]);
      return true;
    }
    /* The gain of a selected block, in its lower left corner, or above when the line runs there. */
    label(g, part, a, b, css) {
      if (!this.view.timeline.chosen.has(part.key) || b - a < 84) return;
      const text = `${Blocks.sayGain(part.clip)} dB`;
      g.font = `500 11px ${DAW.FONT}`;
      const w = g.measureText(text).width + 10, {pps} = this.view.timeline, low = [18, 18 + w].some(x => this.y(SPEC, Blocks.db(part.clip, a / pps + (this.view.timeline.scroller.scrollLeft + x) / pps - part.from)) > this.high - 22), top = low ? 3 : this.high - 17;
      g.fillStyle = css.ink; g.beginPath(); g.roundRect(a + 18, top, w, 14, 3); g.fill();
      g.fillStyle = css.case; g.fillText(text, a + 23, top + 11);
    }
  }
  const SPEC = {...Blocks.GAIN, text: 'Gain', place: Blocks.place, from: Blocks.from};

  /* on: {select(strip), selected(), say(text), cold(channel) -> whether it is frozen, changed(chain, inBlocks), bend() -> how far the wheel reaches} */
  DAW.LanesView = class {
    constructor(timeline, auto, on) {
      Object.assign(this, {timeline, auto, on, project: timeline.project, transport: timeline.transport, open: false, slots: new Map(), hands: new Map(), held: null, told: 0});
      this.tail = h('div', {className: 'auto-tail'}); // the buses and the master, below the last track
      timeline.lanes = this;
    }
    /* Shows them all, or none. */
    toggle(open) { this.open = open; this.timeline.build(); }
    /* The rows below a track. */
    slot(chain) { return this.make(chain).el; }
    make(chain) {
      let s = this.slots.get(chain);
      if (s) return s;
      const own = chain.type && chain.type !== 'bus', add = h('select', {className: 'auto-add', 'aria-label': `Add automation to ${chain.name}`}), {name} = chain;
      add.append(h('option', {value: ''}, 'Add automation'));
      add.addEventListener('pointerdown', () => this.offer(chain, add));
      add.addEventListener('focus', () => this.offer(chain, add));
      add.addEventListener('change', () => { const id = add.value; add.value = ''; add.blur(); if (id) this.add(chain, id); });
      const title = h('b'), foot = h('div', {className: 'auto-row more'}, h('div', {className: 'auto-head'}, own ? null : title, add), h('div', {className: 'auto-lane'}));
      const el = h('div', {className: 'autos', role: 'group'});
      this.slots.set(chain, s = {chain, el, foot, add, title, own, lines: new Map()});
      return s;
    }
    /* Fills the list of what could move. */
    offer(chain, select) {
      const {last} = this.auto, own = chain.type && chain.type !== 'bus', has = id => id.startsWith(HAND) ? this.shown(chain).includes(id) : chain.lanes.some(l => l.id === id);
      const groups = Lanes.choices(chain), recent = last?.chain === chain && !has(last.id) && Lanes.spec(chain, last.id);
      const one = p => has(p.id) ? null : h('option', {value: p.id}, p.label);
      select.replaceChildren(h('option', {value: ''}, 'Add automation'), ...[
        recent && ['Turned last', [h('option', {value: recent.id}, recent.text)]],
        own && chain.type !== 'audio' && ['Pedal and wheels', Object.entries(Ctl.KINDS).map(([k, p]) => one({id: HAND + k, label: p.label}))],
        ...groups.map(g => [g.group, g.items.map(one)])
      ].filter(Boolean).map(([label, list]) => [label, list.filter(Boolean)]).filter(g => g[1].length).map(([label, list]) => h('optgroup', {label}, list)));
      select.value = '';
    }
    add(chain, id) {
      if (id.startsWith(HAND)) { this.hands.set(chain.id, new Set([...this.hands.get(chain.id) ?? [], id])); this.timeline.build(); }
      else {
        const v = Lanes.read(chain, id);
        this.auto.step = null;
        this.auto.change(chain, id, [[0, v]]);
        this.auto.step = null;
        this.on.changed(chain);
      }
      const line = this.slots.get(chain)?.lines.get(id);
      line?.el.scrollIntoView({block: 'nearest', inline: 'nearest'});
      line?.canvas.focus({preventScroll: true});
      if (line) this.on.say(`${line.spec.text} on ${chain.name}: press in the lane to add points and drag them. Double-click one to delete it.`);
    }
    drop(line) {
      const {chain, id, kind, spec} = line;
      if (!line.free()) return;
      if (!kind) { this.auto.step = null; this.auto.change(chain, id, []); this.auto.step = null; this.on.changed(chain); }
      else {
        const had = line.clips.some(k => k.ctl?.[kind]);
        this.hands.get(chain.id)?.delete(id);
        if (had) { line.begin(); for (const k of line.clips) if (k.ctl?.[kind]) { const {[kind]: _, ...ctl} = k.ctl, {ctl: __, ...rest} = k; chain.clips = chain.clips.map(x => x === k ? Object.keys(ctl).length ? {...rest, ctl} : rest : x); } this.project.revision++; line.done(); }
        else { this.timeline.build(); return; }
      }
      this.on.say(`Deleted the ${spec.text} lane of ${chain.name}. Undo brings it back.`);
    }
    /* Points are picked in one lane at a time. */
    alone(line) { for (const s of this.slots.values()) for (const x of s.lines.values()) if (x !== line && x.picked.size) { x.picked.clear(); x.dirty = true; } }
    /* The ids of the lanes a chain has: what moves, or is being recorded, and the pedal and wheels where they were used or asked for. */
    shown(chain) {
      const {steer} = this, used = k => this.hands.get(chain.id)?.has(HAND + k) || chain.clips.some(c => c.ctl?.[k]?.length) || steer?.channel === chain && steer.rounds.some(r => r.played[k]);
      const hands = !chain.clips ? [] : Object.keys(Ctl.KINDS).filter(k => chain.type !== 'audio' && used(k)).map(k => HAND + k);
      const ids = new Set(chain.lanes.map(l => l.id));
      for (const take of this.auto.takes.values()) if (take.chain === chain && take.write) ids.add(take.id);
      return [...chain.clips?.some(k => k.kind === 'audio') ? [GAIN] : [], ...hands, ...[...ids].filter(id => Lanes.spec(chain, id) && !this.elsewhere(chain, id))];
    }
    /* The pedal and wheels being recorded now. */
    get steer() { const {recording, steering} = this.transport; return recording?.steer ?? steering; }
    /* A lane for a sound source that the track does not use now is kept, but not shown. */
    elsewhere(chain, id) { const [kind, who] = id.split('.'); return kind === 'snd' && who !== chain.type; }
    /* Brings the rows up to date. Returns what goes below each track. The timeline calls it from `build`. */
    build() {
      const {engine} = this.project, all = [...engine.channels, ...engine.buses, engine.main];
      for (const c of this.slots.keys()) if (!all.includes(c)) this.slots.delete(c);
      if (!this.open) return null;
      for (const c of all) this.fill(this.make(c));
      DAW.arrange(this.tail, [...engine.buses, engine.main].map(c => this.slots.get(c).el));
      return this.tail;
    }
    fill(s) {
      const {chain, el, foot, own} = s, ids = this.shown(chain);
      for (const id of s.lines.keys()) if (!ids.includes(id)) s.lines.delete(id);
      for (const id of ids) { if (!s.lines.has(id)) s.lines.set(id, id === GAIN ? new GainLine(this, chain) : new Line(this, chain, id)); s.lines.get(id).sync(); }
      const rows = ids.map(id => s.lines.get(id).el), want = own ? [...rows, foot] : [foot, ...rows];
      DAW.arrange(el, want);
      s.title.textContent = chain.name;
      el.dataset.type = own ? chain.type : 'bus';
      el.setAttribute('aria-label', `Automation of ${chain.name}`);
      if (chain !== this.project.engine.main) DAW.tint(el, chain);
    }
    /* After points were changed elsewhere, such as by a recording. */
    refresh(chain) {
      if (!this.open) return;
      const s = this.slots.get(chain);
      if (!s || [...s.lines.keys()].join() !== this.shown(chain).join()) { this.timeline.build(); return; }
      for (const x of s.lines.values()) { if (!x.drag) x.picked = new Set([...x.picked].filter(i => i < (x.find(x.part)?.points.length ?? 0))); x.dirty = true; }
    }
    show(t) { const {scroller, pps, view} = this.timeline, x = t * pps - scroller.scrollLeft; if (x < 10 || x > view - 10) scroller.scrollLeft = t * pps - view / 2; }
    /* Which track's lanes are at a height, for dropping blocks. */
    at(clientY) { for (const s of this.slots.values()) if (s.own && s.el.isConnected) { const b = s.el.getBoundingClientRect(); if (clientY >= b.top && clientY < b.bottom) return s.chain; } return null; }
    frame(dirty) {
      if (!this.open) return;
      const {transport, auto, steer} = this;
      if (steer && Object.keys(Ctl.KINDS).some(k => steer.rounds.at(-1)?.played[k] && !this.slots.get(steer.channel)?.lines.has(HAND + k) && this.shown(steer.channel).includes(HAND + k))) this.refresh(steer.channel);
      const now = performance.now(), tell = now - this.told > 60, t = transport.heard, {top, bottom} = this.timeline.scroller.getBoundingClientRect();
      if (tell) this.told = now;
      let css = null;
      for (const s of this.slots.values()) for (const x of s.lines.values()) {
        const live = transport.playing && (x.id === GAIN ? false : x.kind ? !!(transport.recording ?? transport.steering) : auto.takes.has(`${x.chain.id} ${x.id}`));
        if (live !== !!x.live) { x.live = live; x.dirty = true; }
        if (dirty) x.dirty = true;
        if (!x.dirty && !live && !tell) continue;
        const b = x.el.getBoundingClientRect();
        if (b.bottom < top || b.top > bottom) continue; // out of sight. It stays dirty until it is not
        if (tell || x.dirty) x.tell(t);
        if (!x.dirty && !live) continue;
        if (!css) { const c = getComputedStyle(document.body), of = k => c.getPropertyValue(k); css = {bar: of('--bar'), beat: of('--beat'), loop: of('--loop'), soft: of('--soft'), ink: of('--text'), case: of('--case-now')}; }
        x.draw(css);
      }
    }
  };
}
