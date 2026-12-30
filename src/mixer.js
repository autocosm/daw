'use strict';
/* The Mixer: a console with a strip for every channel, and at the right end the buses, then the effects buses, then the master.
   From the top, a strip has its effects, its sends, where it plays, pan, a fader beside its meter, mute and solo, and its name.
   The knobs and faders are the same settings as on the track headers. A stereo strip can be split, which gives each side
   a fader and a pan of its own. */
{
  const {h, clamp, VOLUME, PAN} = DAW, NEW = '+';
  const db = x => 20 * Math.log10(x + 1e-9);
  const FALL = 24; // decibels a second that a meter sinks
  const MARKS = [6, 0, -6, -12, -24, -40]; // beside the fader, which the meter shares its scale with

  /* Reads the left and right level of a node. A mono strip has one level: that of its sound before the pan, which only
     shares it out over the two sides (see DAW.matrix), so turning the pan does not move the meter. */
  class Meter {
    constructor(node) {
      const {context: ctx} = node;
      this.node = node; this.split = ctx.createChannelSplitter(2);
      this.sides = [0, 1].map(i => { const a = ctx.createAnalyser(); a.fftSize = 1024; this.split.connect(a, i); return a; });
      this.split.channelCount = 2; this.split.channelCountMode = 'explicit';
      node.connect(this.split);
      this.now = [-99, -99]; this.top = -99;
    }
    read(dt, mono) {
      const peaks = this.sides.map(a => {
        a.getFloatTimeDomainData(Meter.buf);
        let m = 0;
        for (const x of Meter.buf) { if (x > m) m = x; else if (-x > m) m = -x; }
        return m;
      });
      if (mono) peaks.fill(Math.hypot(...peaks) / Math.SQRT2);
      peaks.forEach((m, i) => {
        const v = db(m);
        this.now[i] = Math.max(v, this.now[i] - FALL * dt, -99);
        this.top = Math.max(this.top, v);
      });
    }
    dispose() { this.split.disconnect(); } // its strip is gone, and let go of everything it was joined to
    static buf = new Float32Array(1024);
  }

  /* on: {select(strip), selected(), mark(strip, range), marked(), open(strip, effect), add(strip, effect's type), move(strip, from, to) for an
          effect in its chain, effectMenu(event, strip, effect), changed(), lamps(), touch(),
          fold(channel) shows or hides its drums, place(strip, to) puts it elsewhere among its kind, bus(strips) for a new one, effects(event) for a new effects bus, close(bus), send(strip, a bus's id or 'new effect's type'),
          sendMenu(strip, send, event), unsend(strip, send), menu(strip, event, row), master: {get(), set(decibels)}} */
  DAW.Mixer = class {
    constructor(el, project, on) {
      Object.assign(this, {el, project, on, strips: new Map(), frames: new WeakMap(), at: 0, dirty: true});
      this.row = h('div', {className: 'console'});
      this.end = h('div', {className: 'console last'});
      this.sums = h('div', {className: 'console sums'});
      this.words = [h('span'), h('span')];
      const ghost = (word, onclick) => h('button', {type: 'button', className: 'ghost', onclick}, DAW.icon('add'), word);
      this.ghosts = h('div', {className: 'ghosts'}, ghost(this.words[0], () => on.bus()), ghost(this.words[1], e => on.effects(e))); // stands where the next bus will
      el.append(this.row, this.sums, this.end);
      // a wheel that only turns one way still moves along the console
      for (const row of [this.row, this.sums]) row.addEventListener('wheel', e => { if (e.shiftKey || Math.abs(e.deltaX) >= Math.abs(e.deltaY) || e.target.closest('.slots')) return; e.preventDefault(); row.scrollLeft += e.deltaY; }, {passive: false});
    }
    /* Call after strips, effects or routing change. */
    build() {
      const {engine} = this.project, want = [...engine.strips, ...engine.channels.flatMap(c => c.unfolded ? c.kit : []), engine.main], keep = this.strips;
      this.strips = new Map(want.map(s => [s, keep.get(s) ?? this.make(s)]));
      for (const [s, r] of keep) if (!this.strips.has(s)) r.meter.dispose();
      for (const [row, strips, first] of [[this.row, engine.channels, []], [this.sums, engine.buses, [this.ghosts]]]) {
        const list = [...first, ...strips.map(s => s.type === 'drums' && s.unfolded ? this.frameOf(s) : this.strips.get(s).el)];
        if (list.length !== row.children.length || list.some((x, i) => x !== row.children[i])) row.replaceChildren(...list); // moving an element would drop the focus in it
      }
      const last = this.strips.get(engine.main).el;
      if (this.end.firstChild !== last) this.end.replaceChildren(last);
      for (const [s, r] of this.strips) this.fill(s, r);
      this.el.style.setProperty('--slots', clamp(Math.max(...want.map(s => s.effects.length)) + 1, 2, 4)); // the same on every strip, so that the faders line up
      this.el.style.setProperty('--sends', clamp(Math.max(...want.map(s => s.sends.length)) + 1, 1, 3));
      this.sync();
    }
    /* An open group of drums: a strip for each, and at the end that of all together, in a frame of the group's color. */
    frameOf(c) {
      let el = this.frames.get(c);
      if (!el) this.frames.set(c, el = h('div', {className: 'kit-frame', role: 'group'}));
      el.setAttribute('aria-label', c.name); DAW.tint(el, c);
      DAW.arrange(el, [...c.kit, c].map(s => this.strips.get(s).el));
      return el;
    }
    make(s) {
      const {project, on} = this, master = s === project.engine.main, drum = s.type === 'drum', bus = s.type === 'bus', r = {};
      const set = v => { s.setStrip(v); on.changed(); };
      const volume = master ? [on.master.get, on.master.set] : [() => s.strip.volume, v => set({volume: v})];
      const spec = {...VOLUME, group: 'Mixer'}, figure = {...spec, unit: 'level'};
      r.fader = DAW.fader(spec, ...volume);
      r.value = DAW.readout(figure, ...volume);
      r.apart = master ? [] : ['left', 'right'].map(side => { // the controls of a split strip
        const Side = side === 'left' ? 'Left' : 'Right', level = [() => Math.max(VOLUME.min, s.level(side)), v => { s.setLevel(side, v); on.changed(); }];
        const pan = DAW.knob({...PAN, group: 'Mixer', label: `${Side} pan`, def: side === 'left' ? -1 : 1}, () => s.strip[side], v => set({[side]: v}));
        pan.classList.add('side-pan'); pan.firstChild.dataset.side = Side[0];
        return {pan, fader: DAW.fader({...spec, label: `${Side} volume`}, ...level), value: DAW.readout({...figure, label: `${Side} volume`}, ...level)};
      });
      const each = key => r.apart.map(x => x[key]);
      r.meter = new Meter(master ? project.engine.master : s.output);
      r.lamps = h('canvas', {className: 'meter', ariaHidden: 'true'});
      r.peak = h('button', {type: 'button', className: 'peak', onclick: () => { r.meter.top = -99; }});
      r.slots = h('div', {className: 'slots', role: 'group', 'aria-label': 'Effects'});
      r.sends = h('div', {className: 'sends', role: 'group', 'aria-label': 'Sends'}); // empty on the master
      r.taps = [];
      r.kind = h('span', {className: 'kind'});
      const marks = MARKS.map(v => { const m = h('span', {}, v > 0 ? '+' + v : `${v}`.replace('-', '−')); m.style.setProperty('--at', DAW.toPos(VOLUME, v)); return m; });
      const deck = h('div', {className: 'throw'}, r.fader, each('fader'), h('div', {className: 'marks', ariaHidden: 'true'}, marks), r.lamps);
      const parts = [h('div', {className: 'cap-row'}, r.kind), r.slots, r.sends];
      if (master) {
        r.name = h('div', {className: 'tape'}, s.name);
        parts.push(h('div', {className: 'filler'}), deck, h('div', {className: 'levels'}, r.value, r.peak), h('div', {className: 'flags'}), r.name);
      } else {
        r.out = h('select', {className: 'out-to', onchange: () => {
          const to = r.out.value;
          r.out.blur();
          if (to === NEW) { r.out.value = s.to; on.bus([s]); } else project.edit(() => project.engine.send([s], to));
        }});
        r.pan = DAW.knob({...PAN, group: 'Mixer'}, () => s.strip.pan, v => set({pan: v}));
        r.sides = DAW.stereoPan(() => s.strip, set);
        const flip = (key, text, label) => h('button', {type: 'button', className: key, 'aria-label': label, onclick: () => set({[key]: !s.strip[key]})}, text);
        r.mute = flip('mute', 'M', 'Mute'); r.solo = flip('solo', 'S', 'Solo');
        r.mode = h('button', {type: 'button', className: 'mode', onclick: () => project.edit(() => s.setMode(s.nextMode))});
        r.name = DAW.nameField('tape', bus ? 'Bus name' : drum ? 'Drum name' : 'Channel name', () => s.name, v => project.edit(() => { s.name = v; }));
        r.fold = h('button', {type: 'button', className: 'unfold', onclick: () => on.fold(s)}, DAW.icon('fold'));
        parts[0].prepend(r.fold);
        if (drum) r.mode.hidden = true;
        if (bus) { r.close = h('button', {type: 'button', className: 'close', onclick: () => on.close(s)}, DAW.icon('close')); parts[0].prepend(r.close); }
        parts.push(r.out, h('div', {className: 'pans'}, r.pan, r.sides, each('pan')), deck, h('div', {className: 'levels'}, r.value, each('value'), r.peak), h('div', {className: 'flags'}, r.mute, r.solo, r.mode), r.name);
      }
      r.el = h('div', {className: 'desk-strip', role: 'group'}, parts);
      r.el.addEventListener('pointerdown', e => {
        if (master) return;
        const own = !e.target.closest('button,select,input:not([readonly]),.knob,.fader,.typed'), many = DAW.adds(e) || e.shiftKey;
        if (DAW.forMenu(e)) { e.preventDefault(); on.select(s); if (!on.marked().has(s.id)) on.mark(s); return; }
        if (many && (own || e.target === r.name)) { e.preventDefault(); on.mark(s, e.shiftKey); return; } // several, to put on a bus together
        on.select(s);
        if (own) on.mark(s);
      });
      r.el.addEventListener('contextmenu', e => { if (e.target === r.name && !r.name.readOnly && !e.ctrlKey) return; on.menu(s, e, r); });
      r.el.addEventListener('focusin', () => { if (!master) on.select(s); });
      const whole = x => x.type === 'drums' && x.unfolded ? this.frames.get(x) : this.strips.get(x).el; // an open group goes with its drums
      if (!master) DAW.carry(r.el, {me: s, across: true, scroller: () => bus ? this.sums : this.row, list: () => project.engine.peers(s).map(x => [x, [whole(x)]]), move: (x, to) => { on.place(x, to); }});
      return r;
    }
    /* The effects, and what a strip can play into. */
    fill(s, r) {
      const {project, on} = this, {engine} = project;
      const key = JSON.stringify(s.effects.map(e => e.id));
      if (key !== r.had) {
        r.had = key;
        const fixed = s.effects.filter(e => e.constructor.mix), shift = (from, to) => { on.move(s, from, to); r.lights[to].name.focus({preventScroll: true}); };
        r.lights = s.effects.map(e => {
          const label = e.constructor.label;
          const power = h('button', {type: 'button', className: 'power', 'aria-label': `${label} on`, onclick: () => { on.touch(); e.setOn(!e.on); on.lamps(); this.sync(); }});
          const name = h('button', {type: 'button', 'aria-label': `Open ${label}`, onclick: () => on.open(s, e), onkeydown: ev => { // the same as dragging, by keyboard: Option and an arrow
            const by = ev.altKey && {ArrowUp: -1, ArrowDown: 1}[ev.key], at = s.effects.indexOf(e) + by;
            if (!by) return;
            ev.preventDefault();
            if (at >= 0 && at < s.effects.length) shift(at - by, at);
          }}, e.constructor.short ?? label);
          if (e.constructor.mix) name.setAttribute('aria-label', `Open ${label} in Mix`);
          return {e, power, name, el: h('div', {className: 'slot', oncontextmenu: ev => on.effectMenu(ev, s, e)}, e.constructor.mix ? null : power, name)};
        });
        const add = h('select', {className: 'slot add', 'aria-label': 'Add an effect', onchange: () => { const type = add.value; add.blur(); on.add(s, type); }},
          h('option', {value: ''}, '+ Effect'), DAW.offered().map(E => h('option', {value: E.type}, E.label)));
        const at = r.slots.scrollTop;
        r.slots.replaceChildren(...r.lights.map(l => l.el), ...s.mix ? [] : [add]);
        r.slots.scrollTop = at;
        if (!fixed.length) DAW.reorder(r.lights.map(l => l.el), r.lights.map(l => l.name), r.slots, shift);
      }
      if (!r.out) return;
      const options = [['', s.host?.name ?? 'Master'], ...project.buses.filter(b => (!b.mix || b.id === s.to) && engine.canSend(s, b.id)).map(b => [b.id, b.name]), [NEW, 'New bus…']], now = JSON.stringify(options);
      if (now !== r.options) { r.options = now; r.out.replaceChildren(...options.map(([value, text]) => h('option', {value}, text))); }
      r.out.value = s.to;
      const sent = JSON.stringify(s.sends.map(x => [x.to, x.bus.name, x.pre]));
      if (sent !== r.sent) { r.sent = sent; r.taps = s.sends.map(x => this.tap(s, x)); r.sends.replaceChildren(...r.taps.map(t => t.el), r.send ??= h('select', {className: 'slot add', 'aria-label': 'Add a send', onchange: () => { const {value} = r.send; r.send.value = ''; r.send.blur(); on.send(s, value); }})); }
      DAW.Mixer.offer(r.send, project.buses.filter(b => b.fx && !b.mix && b.id !== s.to && !s.sendTo(b.id) && engine.canSend(s, b.id)));
    }
    /* Fills a "+ Send" list with the effects buses in `free`, and the effects a new effects bus can start with. */
    static offer(select, free) {
      const places = [['Effects buses', free.map(b => [b.id, b.name])], ['New effects bus', DAW.Mixer.adding.map(E => ['new ' + E.type, E.label])]];
      const said = JSON.stringify(places);
      if (said === select.said) return;
      select.said = said;
      select.replaceChildren(h('option', {value: ''}, '+ Send'), ...places.filter(g => g[1].length).map(([label, list]) => h('optgroup', {label}, list.map(([value, text]) => h('option', {value}, text)))));
    }
    /* The effects an effects bus can start with: every one that can be mixed with the plain sound, and first what buses are made for most. */
    static get adding() { const first = ['reverb', 'space', 'delay'], all = DAW.offered().filter(E => E.schema?.some(p => p.id === 'mix')); return [...first.map(t => DAW.effects[t]), ...all.filter(E => !first.includes(E.type))]; }
    /* One send. */
    tap(s, x) {
      const {on} = this;
      return {x, ...DAW.Mixer.tap({group: s.name, bus: x.bus, pre: x.pre, get: () => x.level, set: v => { x.set({level: v}); on.changed(); }, open: on.open, menu: e => on.sendMenu(s, x, e), drop: () => on.unsend(s, x)})};
    }
    /* How much goes to a bus, on a small knob, and the bus's name. While the knob turns, its level stands in place of the name. */
    static tap({group, bus, pre, get, set, open, menu, drop}) {
      const figure = {...DAW.SEND, unit: 'level'};
      let timer;
      const name = h('button', {type: 'button', 'aria-label': `Open ${bus.name}`, onclick: () => open(bus, bus.effects.find(e => e.adds) ?? bus.effects[0])}, bus.name);
      const knob = DAW.knob({...DAW.SEND, group, label: `Send to ${bus.name}${pre ? ', before the fader' : ''}`}, get, v => {
        set(v);
        name.textContent = DAW.format(figure, v);
        clearTimeout(timer);
        timer = setTimeout(() => { name.textContent = bus.name; }, 1200);
      });
      const el = h('div', {className: 'tap', oncontextmenu: menu, onkeydown: e => { if (e.key !== 'Delete' && e.key !== 'Backspace') return; e.preventDefault(); e.stopPropagation(); drop(); }}, knob, name);
      el.classList.toggle('pre', pre); // marked with a P
      return {el, knob};
    }
    sync() {
      this.dirty = false;
      const now = this.on.selected(), marked = this.on.marked(), many = marked.size > 1 ? marked.size : 0;
      ['Bus', 'Effects bus'].forEach((what, i) => {
        this.words[i].textContent = many ? `${what} for ${many}` : what;
        this.ghosts.children[i].setAttribute('aria-label', `New ${what.toLowerCase()}${many ? ` for ${many} strips` : ''}`);
      });
      for (const [s, r] of this.strips) {
        const master = s === this.project.engine.main;
        r.el.dataset.type = master ? 'master' : s.type;
        DAW.tint(r.el, s);
        r.el.setAttribute('aria-label', `${s.name} strip`);
        r.kind.textContent = master ? 'Output' : s.type === 'bus' ? s.mix ? 'Mix' : s.fx ? 'Effects' : 'Bus' : s.type === 'drum' ? 'Drum' : s.unfolded && s.type === 'drums' ? 'All drums' : DAW.types[s.type].short ?? DAW.types[s.type].label;
        if (!!s.frozen !== !!r.cold) { r.cold?.remove(); r.cold = s.frozen ? DAW.icon('ice') : null; if (r.cold) r.kind.after(r.cold); }
        for (const {e, power, el} of r.lights) { power.setAttribute('aria-pressed', e.on); el.classList.toggle('off', !e.on); }
        r.fader.sync(); r.value.sync();
        if (master) continue;
        r.el.classList.toggle('on', s === now);
        r.el.classList.toggle('picked', marked.size > 1 && marked.has(s.id));
        r.el.classList.toggle('silent', !s.audible || (!!s.shut && !s.feeds.length && !s.drums.some(x => x.main)));
        for (const {x, el, knob} of r.taps) { knob.sync(); el.classList.toggle('now', x.bus === now); el.classList.toggle('off', x.bus?.shut || !x.bus?.audible); }
        r.name.sync();
        r.fold.hidden = s.type !== 'drums'; r.fold.setAttribute('aria-expanded', !!s.unfolded); r.fold.setAttribute('aria-label', `${s.unfolded ? 'Hide' : 'Show'} the drums of ${s.name}`);
        r.out.setAttribute('aria-label', `${s.name} plays into`);
        r.close?.setAttribute('aria-label', `Delete ${s.name}`);
        const {stereo, mute, solo} = s.strip;
        const {mode} = s, split = mode === 'split';
        r.mute.setAttribute('aria-pressed', mute); r.solo.setAttribute('aria-pressed', solo);
        r.el.dataset.mode = mode;
        r.pan.hidden = stereo; r.sides.hidden = !stereo || split; r.fader.hidden = r.value.hidden = split;
        for (const x of r.apart) for (const k of Object.values(x)) { k.hidden = !split; if (split) k.sync(); }
        if (!split) (stereo ? r.sides : r.pan).sync();
        if (s.type !== 'drum') DAW.showMode(r.mode, s);
      }
    }
    /* Only what automation moves, on the strips in `moved`. */
    follow(moved) {
      for (const [s, r] of this.strips) if (moved.has(s.host ?? s)) {
        for (const {e, power, el} of r.lights) { power.setAttribute('aria-pressed', e.on); el.classList.toggle('off', !e.on); }
        for (const k of [...r.taps.map(t => t.knob), r.fader, r.value, r.pan, r.sides, ...r.apart.flatMap(x => Object.values(x))]) if (k && !k.hidden) k.sync();
      }
    }
    frame() {
      const clock = performance.now() / 1000, dt = clamp(clock - this.at, 0, .2);
      this.at = clock;
      if (this.dirty) this.sync();
      this.tall = this.end.querySelector('.meter')?.clientHeight; // they are all as tall as the master's
      for (const [s, r] of this.strips) {
        const {meter} = r, mono = s.single;
        meter.read(dt, mono);
        this.light(r, mono);
        const text = meter.top <= VOLUME.min ? '−∞' : meter.top.toFixed(1).replace('-', '−');
        if (text !== r.said) { r.said = text; r.peak.textContent = text; r.peak.setAttribute('aria-label', `Highest level ${text} dB. Press to start again.`); r.peak.classList.toggle('hot', meter.top > 0); }
      }
    }
    /* Draws the lamps of a meter, one column for mono and two for stereo, only when another one lights up or goes out. */
    light(r, mono) {
      const {lamps, meter} = r, count = Math.floor((this.tall - 3) / 4);
      if (!(count > 0)) return;
      const lit = (mono ? meter.now.slice(0, 1) : meter.now).map(v => Math.round(DAW.toPos(VOLUME, clamp(v, VOLUME.min, VOLUME.max)) * count)), key = lit + ' ' + count;
      if (key === r.lit) return;
      r.lit = key;
      const k = devicePixelRatio, W = 15, H = this.tall;
      if (lamps.height !== Math.round(H * k)) { lamps.width = W * k; lamps.height = Math.round(H * k); }
      const g = lamps.getContext('2d');
      g.setTransform(k, 0, 0, k, 0, 0);
      g.clearRect(0, 0, W, H);
      for (let i = 0; i < count; i++) {
        const v = DAW.toVal(VOLUME, (i + .5) / count);
        g.fillStyle = v > 0 ? '#ff5a5f' : v > -12 ? '#ffd23f' : '#7be08a';
        lit.forEach((n, side) => { if (i < n) g.fillRect(2 + side * 6, H - 5 - i * 4, mono ? 11 : 5, 3); });
      }
    }
    /* Brings a strip into view. */
    reveal(s) { this.strips.get(s)?.el.scrollIntoView({block: 'nearest', inline: 'nearest'}); }
  };
}
