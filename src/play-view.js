'use strict';
/* Play: a third view beside Tracks and the Field, for making parts of a song by playing with them. It has a tab for each module, such as
   Drums, and what a module makes always ends up in Tracks, as blocks, notes or automation.

   A module says what it is with DAW.Play.register({id, label, color, make(on)}), in a file loaded after this one. `make` is called when it
   is opened for the first time and returns
     el              what fills the stage under the tabs
     panel           optional: what fills the frame below, under a tab named like the module
     wide            optional: true if it lists tracks itself, so that `el` also takes the place of the list on the left
     show(what)      it comes on show, and with `what` it was asked for something, see DAW.Play.open
     hide()          another module, or another view, takes its place
     sync()          the project changed: tracks, blocks, names or colors
     frame()         called every time the window is drawn, while it is on show
     color           optional: a color of its own that may change, see `tint`
     key(e, down)    a key goes down or up while it is on show. True if the module made use of it. Then the rest of the app leaves it alone
   All of these but `el` may be missing. `on` is what the app offers it:
     {project, transport, engine, timeline, say(text), save(), select(strip), selected(), edit(fn), place(strip, to)}

   DAW.Play.open(id, what) goes to the Play view and opens a module there, from anywhere in the app. */
{
  const {h, clamp} = DAW, modules = [];
  const Play = DAW.Play = {
    modules,
    register(m) { if (!modules.some(x => x.id === m.id)) modules.push(m); Play.view?.drawTabs(); },
    open(id, what) { Play.view?.open(id, what); }
  };

  /* The name of a track: a click selects it, a double-click edits it. */
  Play.name = (s, on) => {
    const el = DAW.nameField('slim-name', s.type === 'drum' ? 'Drum name' : 'Track name', () => s.name, v => on.edit(() => { s.name = v; }));
    el.addEventListener('click', () => { if (el.readOnly) on.select(s); });
    return el;
  };
  /* A track as a slim row: its color, name, mute, solo and level. `more` goes between the name and the buttons. */
  Play.row = (s, on, {more = [], className = ''} = {}) => {
    const flip = (key, text, label) => h('button', {type: 'button', className: key, 'aria-label': label, onclick: () => { s.setStrip({[key]: !s.strip[key]}); on.changed(); }}, text);
    const r = {strip: s, mute: flip('mute', 'M', 'Mute'), solo: flip('solo', 'S', 'Solo'), level: h('i')};
    r.name = Play.name(s, on);
    r.el = h('div', {className: `slim-row ${className}`}, h('i', {className: 'dab'}), r.name, ...more, r.mute, r.solo, h('span', {className: 'slim-level', ariaHidden: 'true'}, r.level));
    r.el.addEventListener('contextmenu', e => on.menu(s, e, r));
    r.sync = now => {
      const {mute, solo} = s.strip;
      r.el.firstChild.style.background = DAW.paint(s);
      r.el.classList.toggle('on', s === now); r.el.classList.toggle('silent', !s.audible);
      if (s === now) r.el.setAttribute('aria-current', 'true'); else r.el.removeAttribute('aria-current');
      r.name.sync();
      r.mute.setAttribute('aria-pressed', mute); r.solo.setAttribute('aria-pressed', solo);
    };
    const buf = new Float32Array(1024);
    let peak = 0, shown = -1;
    r.meter = () => {
      s.analyser.getFloatTimeDomainData(buf);
      let m = 0;
      for (const x of buf) m = Math.max(m, Math.abs(x));
      peak = Math.max(m, peak * .9);
      const v = Math.round(clamp((20 * Math.log10(peak + 1e-5) + 48) / 48, 0, 1) * 40);
      if (v !== shown) { shown = v; r.level.style.transform = `scaleY(${v / 40})`; }
    };
    return r;
  };

  /* `host` is what modules get as `on`, and also {changed(), menu(strip, event, row), enter(), panel(module)} for the view itself: a mute was turned,
     a right-click on a track, the view is asked for, and another module's panel belongs below. */
  DAW.PlayView = class {
    constructor(el, panel, host) {
      Object.assign(this, {el, panel, host, on: false, now: null, made: new Map(), rows: []});
      this.tabs = h('div', {className: 'play-tabs', role: 'tablist', 'aria-label': 'Play'});
      this.list = h('div', {className: 'play-list'});
      this.stage = h('div', {className: 'play-stage', id: 'play-stage', role: 'tabpanel'});
      this.side = h('div', {className: 'play-side'}, h('h2', {}, 'Tracks'), this.list);
      el.append(this.side, this.tabs, this.stage);
      this.tabs.addEventListener('keydown', e => {
        const by = {ArrowRight: 1, ArrowLeft: -1}[e.key], all = [...this.tabs.children];
        if (!by) return;
        e.preventDefault(); e.stopPropagation();
        const b = all[(all.indexOf(document.activeElement) + by + all.length) % all.length];
        b.click(); b.focus();
      });
      Play.view = this;
      this.drawTabs();
    }
    get module() { return this.made.get(this.now); }
    get label() { return modules.find(m => m.id === this.now)?.label ?? ''; }
    get color() { return this.module?.color ?? modules.find(m => m.id === this.now)?.color ?? '#c3c6d1'; }
    /* A module whose `color` changes calls this after it has. */
    tint() { if (!this.on) return; document.getElementById('play-' + this.now)?.style.setProperty('--tab', this.color); for (const id of ['tab-play', 'play-panel']) document.getElementById(id).style.setProperty('--paint', this.color); }
    drawTabs() {
      this.tabs.replaceChildren(...modules.map(m => {
        const on = m.id === this.now, b = h('button', {type: 'button', role: 'tab', id: 'play-' + m.id, 'aria-selected': on, tabIndex: on ? 0 : -1, 'aria-controls': 'play-stage', onclick: () => this.open(m.id)}, m.label);
        if (m.color) b.style.setProperty('--tab', on ? this.color : m.color);
        return b;
      }));
    }
    /* Opens a module, and the view with it. Without `id`, the one that was open last. */
    open(id = this.now ?? this.host.last?.(), what) {
      const m = modules.find(m => m.id === id) ?? modules[0];
      if (!m) return;
      const was = this.on && this.now;
      if (was && was !== m.id) this.module?.hide?.();
      this.now = m.id;
      if (!this.made.has(m.id)) this.made.set(m.id, m.make(this.host));
      const x = this.module;
      if (!this.on) { this.on = true; this.el.hidden = false; this.host.enter(); }
      this.el.classList.toggle('wide', !!x.wide);
      this.side.hidden = !!x.wide;
      if (this.stage.firstChild !== x.el) this.stage.replaceChildren(x.el);
      this.stage.setAttribute('aria-labelledby', 'play-' + m.id);
      this.drawTabs();
      this.panel.replaceChildren(...x.panel ? [x.panel] : []);
      x.show?.(what);
      this.host.panel(x.panel ? m : null, was !== m.id); // this draws everything, see `sync`
    }
    close() {
      if (!this.on) return;
      this.on = false; this.el.hidden = true;
      this.module?.hide?.();
      this.host.panel(null, true);
    }
    /* Call after the project, or what is selected, changed. */
    sync() {
      if (!this.on) return;
      if (!this.side.hidden) {
        const {engine} = this.host, key = JSON.stringify(engine.strips.map(s => [s.id, s.name]));
        if (key !== this.had) { this.had = key; this.rows = engine.strips.map(s => Play.row(s, this.host)); this.list.replaceChildren(...this.rows.map(r => r.el)); }
        this.look();
      }
      this.module?.sync?.();
    }
    look() { const now = this.host.selected(); for (const r of this.rows) r.sync(now); }
    frame() {
      if (!this.on) return;
      if (!this.side.hidden) for (const r of this.rows) r.meter();
      this.module?.frame?.();
    }
    key(e, down) { return this.on && !!this.module?.key?.(e, down); }
  };
}
