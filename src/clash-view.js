'use strict';
/* Clash, a module of Mix: a spectrum row for every track, and a yellow mark wherever one hides another. Dragging a mark toward one of the two gives
   that one more room. What is compared and changed is in clash.js. */
{
  const {h, clamp, Placement} = DAW, {ROWS, RANGE, freqOf, rowOf} = Placement, {TOP} = DAW.Clash;
  const YELLOW = '#ffd84d', DARK = '#1c1a26', LEFT = 112, BOTTOM = 22, LOW = 26; // the fewest pixels a row is high
  const MARKS = [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000];
  const hz = f => DAW.format({unit: 'Hz'}, f), font = (size, weight = 600) => `${weight} ${size}px ${DAW.FONT}`;
  const WAYS = [['duck', 'Duck'], ['carve', 'Carve'], ['apart', 'Move apart'], ['shift', 'Shift']];

  class ClashView {
    constructor(on) {
      Object.assign(this, {on, pick: null, way: 'duck', drag: null, scroll: 0, spots: [], pills: [], notes: new WeakMap(), before: null, alone: null, W: 0, H: 0});
      this.clash = new DAW.Clash(on);
      this.canvas = h('canvas', {tabIndex: 0, role: 'application', 'aria-label': 'Spectrum of every track, with marks where one hides another'});
      this.none = h('p', {className: 'map-empty big', hidden: true});
      this.plot = h('div', {className: 'clash-plot'}, this.canvas, this.none);
      this.list = h('div', {className: 'clash-list'});
      this.head = h('h3', {}, 'Hidden right now');
      this.share = h('p', {className: 'clash-share'});
      this.bar = h('i'); this.clear = h('b');
      this.el = h('div', {className: 'clash mix-fill'}, this.plot, h('aside', {className: 'mix-aside'}, this.head, this.list, this.share, h('div', {className: 'clash-clear'}, h('span', {}, 'Whole mix'), this.clear, h('span', {className: 'mix-bar good'}, this.bar))));
      this.panel = h('div', {className: 'mix-panel'});
      this.build();
      this.edits();
    }
    get hears() { return true; }
    get pair() { return this.pick && this.clash.pair(this.pick); }
    get color() { const p = this.pair; return p ? DAW.paint(p.under) : '#c3c6d1'; }
    get ink() { const p = this.pair; return p ? DAW.inkOn(p.under) : '#17161c'; }
    show() { this.look(); }
    hide() { this.after(); this.hear(false); this.drag = null; }
    sync() { this.look(); }

    // ---------- choosing a mark
    choose(m) {
      if (m === this.pick) return;
      this.after(); this.hear(false);
      this.pick = m; this.stale = true;
      const p = this.pair;
      if (p) this.on.select(p.under);
      this.look();
    }
    /* Marks an undo step and changes something. `key` joins quick changes to one step. */
    change(key, fn) {
      const p = this.pair;
      if (!p) return;
      this.after();
      const strips = [p.under, p.over], had = strips.map(c => c.effects.length).join();
      this.on.begin(key && `clash ${key} ${p.under.id} ${p.over.id}`, strips.map(c => c.id));
      if (!this.notes.has(this.pick)) this.notes.set(this.pick, this.clash.note(this.pick));
      const why = fn(this.pick);
      this.clash.hurry = true;
      this.on.changed();
      if (strips.map(c => c.effects.length).join() !== had) this.on.map.rebuilt();
      if (why) this.on.say(why);
      this.look();
      return !why;
    }
    give(v, key) { return this.change(key, m => this.clash.give(m, this.steady, v)); }
    /* Dragging and the slider work with a duck or a cut. */
    get steady() { return this.way === 'carve' ? 'carve' : 'duck'; }

    // ---------- comparing: before and after, and the two alone
    after() { const b = this.before; if (!b) return; this.before = null; this.clash.recall(b.now); this.clash.hurry = true; this.on.changed(); }
    compare(before) {
      if (!before) { this.after(); this.look(); return; }
      const was = this.notes.get(this.pick);
      if (!was || this.before) return;
      this.before = {now: this.clash.note(this.pick)};
      this.clash.recall(was); this.clash.hurry = true;
      this.on.changed(); this.look();
    }
    hear(on) {
      const {engine} = this.on;
      if (!on) { if (this.alone) { for (const [c, solo] of this.alone) if (c.strip.solo !== solo) c.setStrip({solo}); this.alone = null; this.on.changed(); } return; }
      const p = this.pair;
      if (!p) return;
      this.alone = new Map(engine.strips.map(c => [c, c.strip.solo]));
      for (const c of engine.strips) { const solo = c === p.under || c === p.over; if (c.strip.solo !== solo) c.setStrip({solo}); }
      this.on.changed();
    }
    fix() {
      const {clash, on} = this, list = clash.marks.slice(0, 3), names = [], missed = [];
      if (!list.length) return;
      this.after();
      const ids = [...new Set(list.flatMap(m => [m.under, m.over]))], count = () => ids.map(id => on.project.channel(id)?.effects.length).join(), had = count();
      on.begin('', ids);
      for (const m of list) {
        const p = clash.pair(m);
        if (!p) continue;
        if (!this.notes.has(m)) this.notes.set(m, clash.note(m));
        const why = clash.give(m, 'duck', Math.max(clash.room(m), clamp(Math.ceil(m.db) + 1, 3, 8)));
        if (why) missed.push(why); else names.push(`${p.over.name} for ${p.under.name} at ${hz(freqOf(m.row))}`);
      }
      clash.hurry = true;
      on.changed();
      if (count() !== had) on.map.rebuilt();
      on.say(names.length ? `Now dips: ${names.join(', ')}.${missed.length ? ` ${missed[0]}` : ''}` : missed[0] ?? '');
      this.way = 'duck'; this.stale = true;
      this.choose(list[0]);
      this.look();
    }

    // ---------- the panel
    build() {
      const {clash} = this, knob = (p, get, set) => DAW.knob({group: 'Clash', ...p}, get, set), m = () => this.pick;
      const setting = (way, key, off) => { const b = this.pick && clash.band(this.pick, way); return b ? b[0].bands[b[1]][key] : off; };
      const turn = (way, key) => v => { this.way = way; this.change(key, () => { const b = clash.band(this.pick, way); if (!b) return 'Turn the first knob up, then this one.'; b[0].setBand(b[1], {[key]: v}); return ''; }); };
      const amount = way => ({get: () => this.pick ? -Math.abs(clash.room(this.pick, way)) : 0, set: v => { this.way = way; const now = clash.room(m(), way); this.change(way, x => clash.give(x, way, (now < 0 ? -1 : 1) * Math.abs(v))); }});
      const dip = amount('duck'), cut = amount('carve'), decibels = {def: 0, min: -TOP, max: 0, unit: 'dB'};
      this.controls = [
        knob({...decibels, id: 'dip', label: 'Dip'}, dip.get, dip.set),
        knob({id: 'release', label: 'Release', def: .12, min: .02, max: 1, curve: 'log', unit: 's'}, () => setting('duck', 'release', .12), turn('duck', 'release')),
        knob({...decibels, id: 'cut', label: 'Cut'}, cut.get, cut.set),
        knob({id: 'q', label: 'Q', def: 1, min: .3, max: 8, curve: 'log', unit: 'q'}, () => setting('carve', 'q', 1), turn('carve', 'q')),
        knob({id: 'apart', label: 'Apart', def: 0, min: 0, max: 1, unit: '%'}, () => this.pick ? clash.apart(this.pick) : 0, v => { this.way = 'apart'; this.change('apart', x => { clash.part(x, v); }); }),
        knob({id: 'shift', label: 'Shift', def: 0, min: -30, max: 30, unit: 'ms', bipolar: true}, () => this.pick ? clash.shift(this.pick) : 0, v => { this.way = 'shift'; this.change('shift', x => { clash.move(x, v); }); })
      ];
      const [k1, k2, k3, k4, k5, k6] = this.controls;
      this.title = h('h3');
      this.ends = [h('span'), h('span')];
      this.who = h('input', {type: 'range', min: -TOP, max: TOP, step: .5, 'aria-label': 'Who gets the room', oninput: () => this.give(+this.who.value, 'who')});
      this.who.addEventListener('dblclick', () => this.give(0));
      this.wins = h('div', {className: 'clash-who'}, h('div', {}, ...this.ends), this.who);
      this.listen = h('button', {type: 'button', 'aria-pressed': false, onclick: () => { this.hear(!this.alone); this.look(); }}, 'Listen to the two');
      this.ab = DAW.choice({id: 'ab', label: 'Compare', group: 'Compare', options: [[true, 'Before'], [false, 'After']]}, () => !!this.before, v => this.compare(v));
      this.cards = WAYS.map(([way, label], i) => {
        const text = h('p'), card = h('section', {className: 'way', 'data-way': way}, h('button', {type: 'button', className: 'way-name', onclick: () => { this.way = way; this.look(); }}, label), text, h('div', {className: 'way-knobs'}, [[k1, k2], [k3, k4], [k5], [k6]][i]));
        card.text = text;
        return card;
      });
      this.span = DAW.choice({id: 'range', label: 'Compare over', group: 'Compare over', options: [['now', 'Now'], ['loop', 'Loop'], ['song', 'Whole song']]}, () => clash.range, v => { clash.range = v; clash.key = ''; clash.job = null; clash.marks = []; this.look(); });
      this.least = h('select', {'aria-label': 'Show what is hidden by more than', onchange: () => { clash.least = +this.least.value; clash.key = ''; this.least.blur(); }}, [1, 2, 3, 5, 8].map(v => h('option', {value: v}, `${v} dB hidden`)));
      this.least.value = clash.least;
      this.leave = h('button', {type: 'button', 'aria-haspopup': 'menu', onclick: e => DAW.menu(e, this.on.project.channels.map(c => ({text: c.name, on: clash.out.has(c.id), run: () => { if (!clash.out.delete(c.id)) clash.out.add(c.id); clash.key = ''; if (this.pick && [this.pick.under, this.pick.over].includes(c.id) && clash.out.has(c.id)) this.choose(null); this.look(); }})), 'Leave out')});
      this.top = h('button', {type: 'button', onclick: () => this.fix()}, 'Fix the top three');
      this.hint = h('p', {className: 'mix-hint'}, 'Pick a mark in the picture, or in the list beside it. Then drag it toward the track that should get more room.');
      this.mine = h('section', {className: 'clash-mine'}, this.title, this.hint, this.wins, h('div', {className: 'mix-row'}, this.listen, this.ab));
      this.ways = h('section', {className: 'clash-ways'}, h('h3', {}, 'Ways to make room'), h('div', {className: 'way-list'}, this.cards));
      this.panel.append(this.mine, this.ways, h('section', {}, h('h3', {}, 'Look for'), this.span, h('label', {className: 'mix-line'}, h('span', {}, 'More than'), this.least), h('div', {className: 'mix-line'}, h('span', {}, 'Leave out'), this.leave), this.top));
    }
    /* Puts the panel right. */
    look() {
      const {clash} = this;
      if (this.pick && !this.pair) this.pick = null;
      const p = this.pair, m = this.pick;
      this.stale = true;
      if (this.tone !== this.color) { this.tone = this.color; DAW.Mix.view?.tint(); }
      DAW.tint(this.panel, p ? p.under : null);
      this.title.textContent = p ? `${p.under.name} and ${p.over.name}, ${hz(freqOf(m.row))}` : 'No mark picked';
      this.hint.hidden = !!p; this.wins.hidden = !p; this.listen.hidden = this.ab.hidden = !p; this.ways.classList.toggle('idle', !p); this.ways.inert = !p;
      if (p) {
        const [low, high] = [p.over.name, p.under.name], v = clash.room(m, this.steady);
        this.ends[0].textContent = `More room for ${low}`; this.ends[1].textContent = `More room for ${high}`;
        this.who.value = v; this.who.setAttribute('aria-valuetext', v ? `${Math.abs(v).toFixed(1)} dB for ${v > 0 ? high : low}` : 'Even');
        const yields = way => { const b = clash.band(m, way); return b ? [b[2], b[3]] : [p.over, p.under]; }, [a, b] = yields('duck'), [c] = yields('carve'), at = hz(freqOf(m.row));
        const say = {duck: `${a.name} dips around ${at}, only while ${b.name} plays.`, carve: `A steady cut in ${c.name}’s EQ.`, apart: freqOf(m.row) < 150 ? 'Pans the two away from each other. It does little for a clash this low.' : 'Pans the two away from each other.', shift: `Plays ${p.under.name} a little later or earlier, so that their peaks miss.`};
        for (const card of this.cards) { card.text.textContent = say[card.dataset.way]; card.classList.toggle('now', card.dataset.way === this.way); card.querySelector('.way-name').setAttribute('aria-pressed', card.dataset.way === this.way); }
      }
      this.listen.setAttribute('aria-pressed', !!this.alone);
      this.ab.querySelectorAll('button')[0].disabled = !(m && this.notes.has(m));
      const out = this.on.project.channels.filter(c => clash.out.has(c.id));
      this.leave.textContent = !out.length ? 'Nothing' : out.length === 1 ? out[0].name : `${out.length} tracks`;
      for (const c of [...this.controls, this.ab, this.span]) c.sync();
    }

    // ---------- the picture
    get left() { return LEFT; }
    x(row) { return LEFT + (row + .5) / ROWS * (this.W - LEFT - 14); }
    frame() {
      const {clash, canvas} = this;
      clash.frame();
      const W = this.plot.clientWidth, H = this.plot.clientHeight, k = devicePixelRatio;
      if (W < 60 || H < 40) return;
      this.W = W; this.H = H;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); }
      const g = canvas.getContext('2d');
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);
      const tracks = this.on.project.channels.filter(c => clash.levels.has(c.id) && clash.pair({under: c.id, over: c.id})), n = tracks.length;
      this.side();
      this.none.hidden = n > 0;
      if (!n) {
        this.none.textContent = !this.on.project.clips.length ? 'There is nothing to compare yet. Add some sounds in Arrange first.' : clash.range === 'now' ? 'Press Play to see where tracks hide each other.' : `Play ${clash.range === 'loop' ? 'the loop' : 'the song'} once with this picture open, so that it can be compared.`;
        this.spots = []; this.pills = [];
        return;
      }
      const room = H - BOTTOM - 6, high = Math.max(LOW, room / n);
      this.scroll = clamp(this.scroll, 0, Math.max(0, high * n - room)); this.long = high * n > room;
      const base = i => 6 + (i + 1) * high - this.scroll - 3, tall = high * .92 - 3;
      this.base = base; this.tracks = tracks;
      g.save(); g.beginPath(); g.rect(0, 0, W, H - BOTTOM); g.clip();
      const peak = Math.max(...tracks.map(c => clash.levels.get(c.id).peak));
      this.top_ = this.top_ === undefined || peak > this.top_ ? peak : this.top_ + (peak - this.top_) * .02;
      const floor = this.top_ - RANGE + 1, up = v => clamp((v - floor) / RANGE, 0, 1) * tall;
      for (const f of MARKS) { g.fillStyle = '#ffffff16'; g.fillRect(Math.round(this.x(rowOf(f))), 0, 1, H); }
      const p = this.pair, dim = c => !p || c === p.under || c === p.over ? 1 : .45;
      const shape = (c, i, a = 0, b = ROWS - 1) => { const path = new Path2D(), l = clash.levels.get(c.id).level; path.moveTo(this.x(a), base(i)); for (let r = a; r <= b; r++) path.lineTo(this.x(r), base(i) - up(l[r])); path.lineTo(this.x(b), base(i)); path.closePath(); return path; };
      tracks.forEach((c, i) => {
        const color = DAW.glow(c);
        g.globalAlpha = .42 * dim(c); g.fillStyle = color; g.fill(shape(c, i));
        g.globalAlpha = dim(c); g.strokeStyle = color; g.lineWidth = 1.5; g.beginPath();
        const l = clash.levels.get(c.id).level;
        for (let r = 0; r < ROWS; r++) g.lineTo(this.x(r), base(i) - up(l[r]));
        g.stroke(); g.globalAlpha = 1;
      });
      // the marks: yellow where a track is hidden, and a band of light over to what hides it
      const all = [...clash.marks, ...this.pick && !clash.marks.includes(this.pick) ? [this.pick] : []], spots = [];
      const index = id => tracks.findIndex(c => c.id === id);
      for (const m of all) {
        const u = index(m.under), o = index(m.over);
        if (u < 0 || o < 0) continue;
        const now = m === this.pick, a = Math.floor(m.from), b = Math.ceil(m.to), x0 = this.x(a), x1 = this.x(b), faint = p && !now ? .4 : 1, from = Math.min(base(u) - tall, base(o) - tall), to = Math.max(base(u), base(o));
        const light = g.createLinearGradient(x0 - 6, 0, x1 + 6, 0);
        light.addColorStop(0, YELLOW + '00'); light.addColorStop(.3, YELLOW + '59'); light.addColorStop(.7, YELLOW + '59'); light.addColorStop(1, YELLOW + '00');
        g.globalAlpha = faint; g.fillStyle = light; g.fillRect(x0 - 6, from, x1 - x0 + 12, to - from);
        g.fillStyle = YELLOW; g.globalAlpha = faint * clamp(.35 + clash.dbAt(m) / 6, .35, 1); g.fill(shape(tracks[u], u, Math.max(0, a), Math.min(ROWS - 1, b)));
        g.globalAlpha = 1;
        const s = {m, x: this.x(m.row), y: o < u ? base(o) + 1 : base(u) + 1, above: o < u ? tracks[o] : tracks[u], below: o < u ? tracks[u] : tracks[o]};
        if (Math.abs(o - u) > 1) s.y = (base(o) + base(u)) / 2 - high * .4;
        spots.push(s);
      }
      spots.sort((a, b) => (b.m === this.pick) - (a.m === this.pick));
      spots.forEach((s, i) => { for (let t = 0; t < 6; t++) { const hit = spots.slice(0, i).find(q => Math.hypot(q.x - s.x, q.y - s.y) < 30); if (!hit) break; s.x = hit.x + (s.x >= hit.x ? 31 : -31); } s.x = clamp(s.x, LEFT + 14, W - 28); });
      this.spots = spots;
      for (const s of [...spots].reverse()) this.dot(g, s);
      // names
      this.pills = tracks.map((c, i) => {
        g.font = font(12);
        let name = c.name;
        while (name.length > 1 && g.measureText(name).width > LEFT - 32) name = name.slice(0, -2) + '…';
        const w = g.measureText(name).width + 16, y = base(i) - Math.min(high * .5, 26);
        g.globalAlpha = dim(c); g.fillStyle = DAW.glow(c); g.beginPath(); g.roundRect(8, y - 10, w, 20, 10); g.fill();
        if (c === this.on.selected()) { g.globalAlpha = 1; g.strokeStyle = '#fff'; g.lineWidth = 2; g.stroke(); }
        g.fillStyle = '#17161c'; g.textAlign = 'left'; g.fillText(name, 16, y + 4); g.globalAlpha = 1;
        return {c, x: 8, y: y - 10, w, h: 20};
      });
      g.restore();
      g.font = font(11, 500); g.fillStyle = '#b5b3c2';
      MARKS.forEach((f, i) => { if (W < 520 && i % 2) return; g.textAlign = i ? i === MARKS.length - 1 ? 'right' : 'center' : 'left'; g.fillText(f >= 1000 ? f / 1000 + ' kHz' : f + ' Hz', this.x(rowOf(f)) + (i === MARKS.length - 1 ? 8 : 0), H - 7); });
      g.textAlign = 'left';
    }
    dot(g, {m, x, y, above, below}) {
      const now = m === this.pick, r = now ? 15 : 12, db = this.clash.dbAt(m), v = now ? this.clash.room(m, this.steady) : 0;
      if (now) {
        const word = (text, at) => { g.font = font(12); const w = g.measureText(text).width; let left = x + 24; if (left + w + 10 > this.W) left = x - 34 - w; g.fillStyle = '#1c1a26d9'; g.beginPath(); g.roundRect(left - 6, at - 13, w + 12, 18, 6); g.fill(); g.fillStyle = '#fff'; g.textAlign = 'left'; g.fillText(text, left, at); };
        g.strokeStyle = '#fff'; g.lineWidth = 2; g.lineCap = 'round'; g.lineJoin = 'round';
        for (const s of [-1, 1]) { g.beginPath(); g.moveTo(x - 5, y + s * 21); g.lineTo(x, y + s * 26); g.lineTo(x + 5, y + s * 21); g.stroke(); }
        const gets = v ? this.pair[v > 0 ? 'under' : 'over'] : null, how = this.steady === 'carve' ? 'cut' : 'dip', text = c => gets === c ? `${how} of ${Math.abs(v).toFixed(1).replace('.0', '')} dB makes room for ${c.name}` : `More room for ${c.name}`;
        const big = t => t[0].toUpperCase() + t.slice(1);
        word(big(text(above)), y - 21); word(big(text(below)), y + 31);
      }
      g.fillStyle = DARK; g.beginPath(); g.arc(x, y, r, 0, 7); g.fill();
      g.strokeStyle = now ? '#fff' : YELLOW; g.lineWidth = now ? 2.5 : 1.8; g.stroke();
      g.fillStyle = now ? '#fff' : YELLOW; g.font = font(now ? 14 : 12, 700); g.textAlign = 'center'; g.fillText(String(Math.round(db)), x, y + (now ? 5 : 4)); g.textAlign = 'left';
    }
    /* The list at the right. It is only drawn anew a few times a second. */
    side() {
      const {clash} = this, clock = performance.now();
      if (!this.stale && clock - (this.drawn ?? 0) < 300) return;
      this.drawn = clock; this.stale = false;
      const list = clash.marks.slice(0, 6), key = list.map(m => clash.marks.indexOf(m) + m.under + m.over).join() + (this.pick ? list.indexOf(this.pick) : 'x');
      if (key !== this.had || list.some((m, i) => this.items[i].m !== m)) {
        this.had = key;
        const held = this.list.contains(document.activeElement);
        this.items = list.map(m => { const p = clash.pair(m), hz = h('span'), bar = h('i'); return p ? {m, p, hz, bar, el: h('button', {type: 'button', 'aria-pressed': m === this.pick, onclick: () => this.choose(m === this.pick ? null : m)}, h('b', {}, p.under.name), hz, h('small', {}, `under ${p.over.name}`), h('span', {className: 'mix-bar'}, bar))} : null; }).filter(Boolean);
        for (const x of this.items) { x.el.style.setProperty('--a', DAW.glow(x.p.under)); x.el.style.setProperty('--b', DAW.glow(x.p.over)); }
        this.list.replaceChildren(...this.items.map(x => x.el));
        if (held) this.list.querySelector('[aria-pressed=true]')?.focus({preventScroll: true});
      }
      for (const x of this.items) { x.hz.textContent = hz(freqOf(x.m.row)); x.bar.style.width = clamp(clash.dbAt(x.m) / 15, 0, 1) * 100 + '%'; }
      this.head.textContent = clash.range === 'now' ? 'Hidden right now' : clash.range === 'loop' ? 'Hidden in the loop' : 'Hidden in the song';
      const share = clash.range === 'now' ? 1 : clash.share, loop = clash.range === 'loop';
      this.share.hidden = share > .98 && !!list.length;
      this.share.textContent = share < .98 ? `Heard ${Math.round(share * 100)}% of the ${loop ? 'loop' : 'song'} so far. Play the rest with this open to compare all of it.` : clash.clear === null ? '' : 'Nothing worth a mark.';
      this.clear.textContent = clash.clear === null ? '–' : `${Math.round(clash.clear * 100)}% clear`;
      this.bar.style.width = (clash.clear ?? 0) * 100 + '%';
      this.top.disabled = !list.length;
    }

    // ---------- with the pointer and the keys
    edits() {
      const {canvas} = this, at = e => { const r = canvas.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; };
      const spot = (x, y) => this.spots.find(s => Math.hypot(s.x - x, s.y - y) < 18), pill = (x, y) => this.pills.find(p => x >= p.x && x <= p.x + p.w && y >= p.y && y <= p.y + p.h);
      canvas.addEventListener('pointerdown', e => {
        if (e.button || DAW.forMenu(e)) return;
        const [x, y] = at(e), s = spot(x, y);
        if (!s) { const n = pill(x, y); if (n) this.on.select(n.c); else this.choose(null); return; }
        canvas.setPointerCapture(e.pointerId);
        this.choose(s.m); this.after(); this.look();
        if (this.way !== 'carve') this.way = 'duck';
        this.drag = {y: e.clientY, by: 0, up: s.above.id === s.m.under ? -1 : 1, from: this.clash.room(s.m, this.steady), moved: false};
      });
      canvas.addEventListener('pointermove', e => {
        const d = this.drag;
        if (!d) { const [x, y] = at(e); canvas.style.cursor = spot(x, y) ? 'ns-resize' : pill(x, y) ? 'pointer' : ''; return; }
        d.by += (e.clientY - d.y) * (e.shiftKey ? .2 : 1); d.y = e.clientY;
        if (!d.moved && Math.abs(d.by) < 3) return;
        let v = clamp(d.from + d.up * d.by / 6, -TOP, TOP);
        if (Math.abs(v) < .4) v = 0;
        if (v === d.at) return;
        d.at = v;
        // the whole drag is one undo step
        if (!d.moved) { d.moved = true; if (!this.give(v)) this.drag = null; }
        else { const m = this.pick, why = this.clash.give(m, this.steady, v); this.clash.hurry = true; this.on.changed(); if (why) { this.on.say(why); this.drag = null; } this.look(); }
      });
      for (const n of ['pointerup', 'pointercancel']) canvas.addEventListener(n, () => { this.drag = null; });
      canvas.addEventListener('dblclick', e => { const s = spot(...at(e)); if (s) this.give(0); });
      canvas.addEventListener('contextmenu', e => { const n = pill(...at(e)); if (n) { e.preventDefault(); this.on.map.menu(n.c, e); } });
      canvas.addEventListener('wheel', e => { if (this.long) { e.preventDefault(); this.scroll += e.deltaY; } }, {passive: false});
      canvas.addEventListener('keydown', e => {
        const {marks} = this.clash, up = {ArrowUp: -1, ArrowDown: 1}[e.key], side = {ArrowRight: 1, ArrowLeft: -1}[e.key];
        if (e.metaKey || e.ctrlKey || e.altKey || (!up && !side) || !marks.length) { if (e.key === 'Escape' && this.pick) { this.choose(null); e.stopPropagation(); } return; }
        e.preventDefault(); e.stopPropagation();
        if (side) { const i = marks.indexOf(this.pick); this.choose(marks[i < 0 ? 0 : (i + side + marks.length) % marks.length]); return; }
        const s = this.spots.find(s => s.m === this.pick);
        if (s) this.give(clamp(this.clash.room(s.m, this.steady) + up * (s.above.id === s.m.under ? -1 : 1) * (e.shiftKey ? .1 : .5), -TOP, TOP), 'key');
      });
    }
  }
  DAW.ClashView = ClashView;
  DAW.Mix.register({id: 'clash', label: 'Clash', make: on => new ClashView(on)});
}
