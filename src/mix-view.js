'use strict';
/* Mix: the view for hearing and placing all tracks together. It lies over the blocks and leaves the track headers beside it. It has a tab for each
   module; the first is the Field.

   A module says what it is with DAW.Mix.register({id, label, make(on)}), in a file loaded after this one. `make` is called when it is opened for
   the first time and returns
     el              what fills the dark stage under the tabs
     panel           optional: what fills the frame below, under a tab named like the module
     hears           optional: true if it needs to know where every sound sits, see placement.js
     show(), hide()  it comes on show, and another module or view takes its place
     sync()          the project, or what is selected, changed
     frame()         called every time the window is drawn, while it is on show
     color, ink      optional: the color of its panel and of the text on it, which may change, see `tint`
     key(e, down)    a key goes down or up while it is on show. True if the module made use of it
   `on` is what the app offers it:
     {project, transport, engine, timeline, placement, say(text), save(), select(strip), selected(), edit(fn), begin(key, placed), changed(), openEffect(strip, effect), drop(strip) which asks before it deletes}
   `begin` goes before a change to effects or pan and makes it an undo step; with the same `key` in quick succession they are one. `placed` lists the ids
   of tracks whose pan changes. `changed` goes after it.

   DAW.Mix.open(id) goes to Mix and opens a module there, from anywhere in the app. */
{
  const {h} = DAW, modules = [];
  const Mix = DAW.Mix = {
    modules,
    register(m) { if (!modules.some(x => x.id === m.id)) modules.push(m); Mix.view?.drawTabs(); },
    open(id, what) { Mix.view?.open(id, what); }
  };
  const GRAY = '#c3c6d1';

  DAW.MixView = class {
    constructor(el, panel, host) {
      Object.assign(this, {el, panel, host, on: false, now: null, made: new Map(), was: ''});
      this.tabs = h('div', {className: 'play-tabs', role: 'tablist', 'aria-label': 'Mix'});
      this.stage = h('div', {className: 'mix-stage', id: 'mix-stage', role: 'tabpanel'});
      el.append(this.tabs, this.stage);
      this.tabs.addEventListener('keydown', e => {
        const by = {ArrowRight: 1, ArrowLeft: -1}[e.key], n = modules.length;
        if (!by) return;
        e.preventDefault(); e.stopPropagation();
        const at = [...this.tabs.children].indexOf(document.activeElement);
        this.open(modules[(at + by + n) % n].id);
        this.tabs.querySelector('[aria-selected=true]').focus();
      });
      Mix.view = this;
      this.drawTabs();
    }
    get module() { return this.made.get(this.now); }
    get label() { return modules.find(m => m.id === this.now)?.label ?? ''; }
    get color() { return this.module?.color ?? GRAY; }
    get hears() { return this.on && !!this.module?.hears; }
    /* A module whose `color` changes calls this after it has. */
    tint() { if (this.on) for (const id of ['tab-play', 'play-panel']) { const {style} = document.getElementById(id); style.setProperty('--paint', this.color); style.setProperty('--play-on', this.ink); } }
    get ink() { return this.module?.ink ?? '#17161c'; } // for text on that color
    drawTabs() {
      this.tabs.replaceChildren(...modules.map(m => {
        const on = m.id === this.now;
        return h('button', {type: 'button', role: 'tab', id: 'mix-' + m.id, 'aria-selected': on, tabIndex: on ? 0 : -1, 'aria-controls': 'mix-stage', onclick: () => this.open(m.id)}, m.label);
      }));
    }
    /* Opens a module, and the view with it. Without `id`, the one that was open last. */
    open(id = this.now ?? this.host.last?.(), what) {
      const m = modules.find(m => m.id === id) ?? modules[0], was = this.on && this.now;
      if (was && was !== m.id) this.module?.hide?.();
      this.now = m.id;
      if (!this.made.has(m.id)) this.made.set(m.id, m.make(this.host));
      const x = this.module;
      if (!this.on) { this.on = true; this.el.hidden = false; this.el.parentElement.classList.add('mixing'); this.host.enter(); }
      if (this.stage.firstChild !== x.el) this.stage.replaceChildren(x.el);
      this.stage.setAttribute('aria-labelledby', 'mix-' + m.id);
      this.drawTabs();
      this.panel.replaceChildren(...x.panel ? [x.panel] : []);
      x.show?.(what);
      this.host.panel(x.panel ? m : null, was !== m.id); // this draws everything, see `sync`
    }
    close() {
      if (!this.on) return;
      this.module?.hide?.();
      this.on = false; this.el.hidden = true;
      this.el.parentElement.classList.remove('mixing');
      this.host.panel(null, true);
    }
    /* Call after the project, or what is selected, changed. */
    sync() { if (this.on) this.module?.sync?.(); }
    frame() {
      if (!this.on) return;
      const t = this.host.timeline, s = t.scroller, top = [t.ruler, document.getElementById('global')].reduce((sum, x) => sum + (x?.offsetHeight ?? 0), 0);
      const box = [t.gutter, top, s.offsetWidth - s.clientWidth, s.offsetHeight - s.clientHeight].join();
      if (box !== this.was) { this.was = box; const [a, b, c, d] = box.split(','); Object.assign(this.el.style, {left: a + 'px', top: b + 'px', right: c + 'px', bottom: d + 'px'}); }
      this.module?.frame?.();
    }
    key(e, down) { return this.on && !!this.module?.key?.(e, down); }
  };

  /* The Field: the whole mix by frequency, pan and loudness, see visualizer.js. */
  Mix.register({id: 'field', label: 'Field', make: on => {
    const el = h('div', {className: 'map mix-fill'}), {timeline} = on, map = new DAW.SoundMap(el, on.placement, {project: on.project, transport: on.transport, on: on.map});
    let seen = null, shown = false;
    map.onwheel = e => { timeline.scroller.scrollTop += e.deltaY; };
    timeline.rowsEl.addEventListener('pointerdown', e => {
      const row = shown && e.target.closest('.strip')?.parentElement;
      if (row) for (const r of timeline.rows.values()) if (r.el === row) map.setFocus(r.channel);
    });
    return {
      el, hears: true, map,
      show() { shown = true; seen = on.selected(); },
      hide() { shown = false; map.setFocus(null); map.drag = null; map.placement.frozen = false; },
      frame() {
        const now = on.selected();
        if (now !== seen) { seen = now; map.setFocus(now); } // chosen somewhere else
        map.frame();
      }
    };
  }});
}
