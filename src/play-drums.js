'use strict';
/* Drums in the Play view: the drums of a group on the left, each beside its steps, with the song's patterns above. The steps themselves are
   DAW.drums, see drum-view.js. A group is a track whose sound source is the drum machine, and each of its drums is a strip, see DrumStrip in core.js. */
{
  const {h, clamp} = DAW, MOST = 8; // patterns with a button of their own

  class DrumsModule {
    constructor(on) {
      Object.assign(this, {on, wide: true, rows: [], left: 0, dirty: true});
      const view = this.view = DAW.drums, button = (text, fn, props) => h('button', {type: 'button', onclick: fn, ...props}, text), can = fn => () => { if (!view.on.busy()) fn(); };
      this.title = h('div', {className: 'beat-title'});
      this.top = h('div', {className: 'beat-top'}); // the group's own mute, solo, effects and freeze
      this.add = button('Add a drum', () => view.addDrum(), {className: 'plus'}); this.add.prepend(DAW.icon('add'));
      this.song = h('canvas', {className: 'beat-song', role: 'img', 'aria-label': 'Where the patterns play in the song'});
      this.line = h('i', {className: 'song-line', ariaHidden: 'true'}); // the playhead
      this.letters = h('div', {className: 'pages letters', role: 'group', 'aria-label': 'Pattern'});
      this.whom = h('select', {'aria-label': 'A change to the steps goes to', onchange: () => { view.alone = this.whom.value === 'one'; this.whom.blur(); }}, h('option', {value: 'all'}), h('option', {value: 'one'}, 'Only this block'));
      this.kits = h('div', {className: 'kits'});
      this.double = button('Double', can(() => view.doubleUp())); this.clear = button('Clear', can(() => view.wipe()));
      this.follow = button('Follow', () => { view.chase = !view.chase; this.follow.setAttribute('aria-pressed', view.chase); }, {className: 'follow', 'aria-pressed': view.chase});
      const label = (text, ...els) => h('label', {}, h('span', {}, text), ...els);
      this.bar = h('div', {className: 'beat-bar'}, h('div', {className: 'pair'}, h('span', {}, 'Pattern'), this.letters), this.whom, view.pages, label('Grid', view.steps), label('Swing', view.swing, view.swung), label('A click makes', view.rolls, view.bend), h('span', {className: 'acts'}, this.follow, this.double, this.clear));
      this.none = h('div', {className: 'beat-none'});
      this.full = h('div', {className: 'beat-full'}, h('div', {className: 'beat-side'}, this.title, this.top, this.kits, this.add), h('div', {className: 'beat-head'}, h('div', {className: 'song-box'}, this.song, this.line), this.bar, view.bars), view.field);
      this.el = h('div', {className: 'beat-stage'}, h('h2', {}, 'Tracks'), this.full, this.none);
      this.song.addEventListener('pointerdown', e => {
        if (e.button || DAW.forMenu(e)) return;
        const t = this.timeAt(e), k = this.at(t);
        if (k) this.open(k, t);
        on.transport.seek(k ? Math.max(k.start, t) : t);
      });
      this.song.addEventListener('contextmenu', e => { const k = this.at(this.timeAt(e)); if (k) this.menu(e, k); });
      this.song.addEventListener('wheel', e => { e.preventDefault(); this.left += (Math.abs(e.deltaX) > Math.abs(e.deltaY) ? e.deltaX : e.deltaY) / this.pps; this.held = performance.now(); this.dirty = true; }, {passive: false});
      view.field.addEventListener('pointerover', e => { this.under = e.target.closest('.cell'); });
      view.field.addEventListener('pointerleave', () => { this.under = null; });
      new ResizeObserver(() => { this.dirty = true; if (view.heads && this.group && this.song.clientWidth) view.draw(); }).observe(this.song); // more or fewer bars may fit
    }
    get groups() { return this.on.project.channels.filter(c => c.type === 'drums'); }
    /* `what` is a block to open. */
    show(what) {
      const f = what && this.on.project.find(what.id), s = this.on.selected();
      if (f) { this.view.go(f.channel, f.clip); this.view.rest(4000); if ((s?.host ?? s) !== f.channel) this.on.select(f.channel); this.seen(); }
      else if ((s?.host ?? s)?.type !== 'drums' && this.groups.length) this.on.select(this.groups[0]);
    }
    /* Shows another block. */
    open(k, t) { this.view.go(this.group, k, t); this.view.rest(4000); this.seen(); this.sync(); }
    seen() { this.reveal = true; this.dirty = true; }
    sync() {
      const {view, on, groups} = this, s = on.selected(), mine = s?.host ?? s, g = this.group = groups.includes(mine) ? mine : groups.includes(this.group) ? this.group : groups[0];
      this.full.hidden = !g; this.none.hidden = !!g;
      if (!g) {
        this.none.replaceChildren(h('p', {}, 'This song has no drums yet.'), h('button', {type: 'button', className: 'main', onclick: () => { let c; on.edit(() => { c = on.project.addChannel('drums', 'Drums'); c.unfolded = true; }); on.select(c); }}, 'Add drums'));
        return;
      }
      const clip = g.clips.includes(view.clip) ? view.clip : on.block(g);
      view.take(g, clip);
      view.heads = () => this.heads(); view.turned = () => this.sync();
      const kits = JSON.stringify([g.id, g.source.preset, DAW.kits.names]);
      if (kits !== this.kitted) { this.kitted = kits; this.kits.replaceChildren(...view.kits().filter(Boolean)); }
      this.drawTop(); this.drawLetters();
      this.double.disabled = this.clear.disabled = view.draft;
      this.el.classList.toggle('cold', !!g.frozen);
      view.draw();
      const now = on.selected();
      for (const r of this.rows) r.sync(now);
      this.dirty = true;
    }
    /* The rows of the drums, made anew when there are others. */
    heads() {
      const {view, on} = this;
      this.rows = view.source.pads.map(p => {
        const d = view.source.strip(p), r = DAW.Play.row(d, on);
        r.name.addEventListener('click', () => { if (r.name.readOnly) view.on.hit(p.note); });
        DAW.carry(r.el, {me: d, scroller: () => view.field, list: () => this.rows.map(x => [x.strip, [x.el.parentNode]]), move: (s, to) => { on.place(s, to); on.select(s); return this.rows.find(x => x.strip === s)?.name; }});
        return r;
      });
      return this.rows.map(r => r.el);
    }
    drawTop() {
      const {on, group: g, groups, view} = this, key = groups.map(c => c.id + c.name).join() + g.id;
      if (key !== this.topped) {
        this.topped = key;
        const pick = groups.length > 1 ? h('select', {'aria-label': 'Group of drums', onchange: () => { pick.blur(); on.select(on.project.strip(pick.value)); }}, groups.map(c => h('option', {value: c.id}, c.name))) : DAW.Play.name(g, on);
        if (groups.length > 1) pick.value = g.id;
        this.count = h('span');
        this.title.replaceChildren(h('i', {className: 'dab'}), pick, this.count);
        const r = this.head = DAW.Play.row(g, on);
        this.fx = h('button', {type: 'button', className: 'fx', onclick: () => view.on.fx(this.group)}, 'FX');
        this.ice = h('button', {type: 'button', className: 'ice', onclick: () => view.on.freeze(this.group)}, DAW.icon('ice'));
        this.top.replaceChildren(r.mute, r.solo, this.fx, this.ice, r.level.parentNode);
      }
      const lit = g.effects.some(e => e.active), n = g.source.pads.length, now = on.selected();
      this.head.sync(now);
      this.title.firstChild.style.background = DAW.paint(g);
      this.title.classList.toggle('on', g === now);
      this.count.textContent = `${n} ${n === 1 ? 'track' : 'tracks'}`;
      this.fx.classList.toggle('lit', lit); this.fx.setAttribute('aria-label', `Effects on ${g.name}${lit ? ', in use' : ''}`);
      this.ice.disabled = !g.frozen && !on.project.canFreeze(g);
      this.ice.setAttribute('aria-pressed', !!g.frozen); this.ice.setAttribute('aria-label', g.frozen ? `Unfreeze ${g.name}` : `Freeze ${g.name}`);
    }
    drawLetters() {
      const {view} = this, all = view.patterns, now = view.letter, names = [...new Set(all.map(x => x.letter))].sort((a, b) => a.length - b.length || (a < b ? -1 : 1)), key = names + now, n = all.filter(x => x.letter === now).length;
      this.whom.hidden = n < 2; this.whom.firstChild.textContent = n === 2 ? `Both ${now} blocks` : `All ${n} ${now} blocks`; this.whom.value = view.alone ? 'one' : 'all';
      if (key === this.lettered) return;
      this.lettered = key;
      const go = letter => { const {heard} = this.on.transport; this.open((all.find(x => x.letter === letter && x.clip.start + x.clip.length > heard) ?? all.find(x => x.letter === letter)).clip); };
      const add = h('button', {type: 'button', 'aria-label': 'New pattern', onclick: () => { if (!view.on.busy()) { const k = view.create(); this.open(k); } }}, '+');
      if (names.length > MOST) { const pick = h('select', {'aria-label': 'Pattern', onchange: () => { pick.blur(); go(pick.value); }}, names.map(l => h('option', {}, l))); pick.value = now; this.letters.replaceChildren(pick, add); }
      else this.letters.replaceChildren(...names.map(l => h('button', {type: 'button', 'aria-pressed': l === now, onclick: () => go(l)}, l)), add);
    }
    menu(e, k) {
      const {on, view} = this, g = this.group, cold = !!g.frozen;
      this.open(k);
      const end = k.start + k.length, room = !g.clips.some(x => x !== k && x.start < end + k.length - .001 && x.start + x.length > end + .001);
      DAW.menu(e, [{text: 'Repeat it after this block', off: cold || !room, run: () => { let c; on.edit(() => { c = {...structuredClone(k), id: DAW.uid(), start: end}; g.clips.push(c); }); this.open(c); }},
        {text: 'Show in Arrange', run: () => { on.tracks(k); }}, '-',
        {text: 'Delete block', off: cold, run: () => { on.edit(() => { g.clips = g.clips.filter(x => x !== k); }); on.say(`Deleted a block of ${g.name}. Undo brings it back.`); }}], `Pattern ${view.letter}`);
    }

    // ---------- the song
    at(t) { return this.group.clips.findLast(k => k.kind === 'notes' && t >= k.start && t < k.start + k.length); }
    timeAt(e) { return Math.max(0, this.left + (e.clientX - this.song.getBoundingClientRect().left) / this.pps); }
    /* Draws the blocks of the group with their letters. Where the song is too long for the window, it shows the part around the one on show. */
    drawSong() {
      const {song, view, on} = this, W = song.clientWidth, H = song.clientHeight, k = devicePixelRatio, {project, transport} = on, list = view.patterns, {clip} = view;
      if (!W || !H) return;
      if (song.width !== Math.round(W * k) || song.height !== Math.round(H * k)) { song.width = Math.round(W * k); song.height = Math.round(H * k); }
      const long = Math.max(project.end, 8 * project.beat), short = Math.min(...list.map(x => x.clip.length), long), pps = this.pps = Math.max(W / long, Math.min(74 / short, 160)), span = W / pps;
      const target = transport.playing && performance.now() - (this.held ?? -1e4) > 4000 ? transport.heard : this.reveal && clip ? clip.start + clip.length / 2 : null;
      this.reveal = false;
      if (target !== null && (target < this.left + span * .08 || target > this.left + span * .92)) this.left = target - span * .3;
      this.left = clamp(this.left, 0, Math.max(0, long - span));
      const g = song.getContext('2d'), X = t => (t - this.left) * pps, paint = DAW.paint(this.group), ink = DAW.inkOn(this.group), TOP = 17;
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);
      g.font = `500 11px ${DAW.FONT}`; g.fillStyle = '#a7a4b5';
      for (const l of project.meter.lines(this.left, this.left + span, 44 / pps)) if (l.level === 2) { g.fillText(`${l.bar + 1}`, X(l.t) + 1, 12); g.fillRect(Math.round(X(l.t)), TOP - 3, 1, 3); }
      for (const {clip: c, letter} of list) {
        const x = X(c.start) + 1, w = Math.max(4, c.length * pps - 2), high = H - TOP - 4, on = c === clip;
        if (x > W || x + w < 0) continue;
        g.globalAlpha = c.mute ? .4 : 1;
        g.fillStyle = on ? '#fff' : paint; g.beginPath(); g.roundRect(x, TOP, w, high, 5); g.fill();
        g.save(); g.clip();
        g.fillStyle = on ? '#17161c' : ink; g.font = `700 14px ${DAW.FONT}`; if (w > 16) g.fillText(letter, x + 7, TOP + high / 2 + 5);
        const from = x + 26, wide = w - 33, {pads} = view.source, each = (high - 8) / pads.length;
        if (wide > 20) for (const n of c.notes) { const r = pads.findIndex(p => p.note === n.note), t = n.t - c.offset; if (r >= 0 && t >= 0 && t < c.length) g.fillRect(from + t / c.length * wide, TOP + 4 + r * each, Math.max(1.5, wide / 90), Math.max(1.5, Math.min(3, each - .5))); }
        g.restore();
      }
      g.globalAlpha = 1;
      if (view.shown) { g.fillStyle = '#fff'; g.fillRect(X(view.shown.t0) + 1, H - 2, (view.shown.t1 - view.shown.t0) * pps - 2, 2); } // the bars on show below
    }
    place() { const x = (this.on.transport.heard - this.left) * this.pps; this.line.hidden = !(x >= 0 && x <= this.song.clientWidth); this.line.style.transform = `translateX(${x - 1}px)`; }
    frame() {
      const {view, on} = this, {transport, project} = on;
      if (!this.group) return;
      const {heard} = transport;
      if (transport.playing && !this.ran) view.until = 0; // Play was pressed: nobody edits any more
      this.ran = transport.playing;
      if (transport.playing && view.chase && !view.drag && performance.now() > view.until) {
        const k = this.at(heard);
        if (k && (k !== view.clip || !view.sees(heard)) && !document.querySelector('.menu:popover-open')) { view.go(this.group, k, heard); this.sync(); }
      }
      if (heard !== this.last) { // the song itself is drawn again only where it scrolls
        this.last = heard;
        const x = (heard - this.left) * this.pps, W = this.song.clientWidth;
        if (transport.playing && performance.now() - (this.held ?? -1e4) > 4000 && (x < 0 || x > W * .92) && this.left + W / this.pps < project.end) this.dirty = true;
        this.place();
      }
      if (this.dirty) { this.dirty = false; this.drawSong(); this.place(); }
      this.head.meter();
      for (const r of this.rows) r.meter();
      view.frame();
    }
    /* Up and down choose a drum. A number puts so many hits into the step under the pointer. */
    key(e, down) {
      const {view} = this;
      if (!this.group || e.altKey || e.shiftKey) return false;
      const by = {ArrowUp: -1, ArrowDown: 1}[e.key], {pads} = view.source;
      if (by && (!document.activeElement?.closest('.cell,select,[role=tab],.knob,.fader,#mixer'))) { if (down) { const s = this.on.selected(), at = s?.host === this.group ? pads.indexOf(s.pad) : by > 0 ? -1 : pads.length; view.pick(clamp(at + by, 0, pads.length - 1), !on(this)); } return true; }
      const many = [1, 2, 3, 4, 6, 8].find(n => String(n) === e.key), c = this.under;
      if (many && c?.isConnected) { if (down && !e.repeat && !view.on.busy()) { view.stamp(c, many); } return true; }
      return false;
    }
  }
  const on = m => m.on.transport.playing; // no sound of its own while the song plays
  DAW.Play.register({id: 'drums', label: 'Drums', color: '#ff8a80', make: host => new DrumsModule(host)});
}
