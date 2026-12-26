'use strict';
/* The Stage panel: a picture of the lights, the sign and the open page, and beside it the selected cue, the lights, the set list and the connections. */
{
  const {h, clamp} = DAW, C = DAW.Cues, {ROLES, MODELS, COLORS, KINDS, DESK} = C;
  const ADDRESS = 'https://claude.ai/artifact/RPTMgXkunWzHsqVZaqqsRH#stage';
  const TABS = [['cue', 'Cue'], ['rig', 'Lights'], ['pages', 'Set list'], ['out', 'Connections']];
  const K = (id, label, min, max, unit, more) => ({id, group: 'Cue', label, min, max, def: min, unit, ...more});
  const KNOBS = {
    level: K('level', 'Level', 0, 1, '%', {def: 1}), fade: K('fade', 'Fade', 0, 20, 's', {def: 1, step: .1}), pan: K('pan', 'Aim', -1, 1, 'pan', {def: 0, bipolar: true}), tilt: K('tilt', 'Height', 0, 1, '%', {def: .3}),
    rate: K('rate', 'Speed', 1, 20, 'Hz', {def: 8, step: .5}), hold: K('hold', 'Length', .5, 60, 's', {def: 4, step: .5}), note: K('hold', 'Length', .05, 20, 's', {def: .5, step: .05})
  };
  const calm = matchMedia('(prefers-reduced-motion:reduce)');

  DAW.StageView = class {
    /* on: {open(), save(), say(text)} */
    constructor(el, project, transport, out, lane, on) {
      Object.assign(this, {el, project, transport, out, lane, on, tab: 'cue', light: null, page: null, key: '', syncs: [], hits: [], dirty: true});
      this.canvas = h('canvas', {role: 'img', 'aria-label': 'Picture of the stage'});
      this.news = h('p', {className: 'stage-news', 'aria-hidden': 'true'});
      this.tabs = DAW.choice({id: 'tab', group: 'Stage', label: 'Stage', options: TABS}, () => this.tab, v => { this.tab = v; this.build(); });
      this.body = h('div', {className: 'stage-body'});
      el.append(h('div', {className: 'stage-pic'}, this.canvas, this.news), h('div', {className: 'stage-side'}, this.tabs, this.body));
      this.canvas.addEventListener('click', e => this.press(e));
      this.canvas.addEventListener('pointermove', e => { this.canvas.style.cursor = this.hit(e) ? 'pointer' : ''; });
      new ResizeObserver(() => { this.dirty = true; }).observe(this.canvas);
      lane.onselect = (id, open) => { if (open) { this.tab = 'cue'; on.open(); } this.build(); };
      out.onchange = () => { if (this.tab === 'out' && this.shown) this.build(); };
      for (const n of ['keydown', 'keyup']) this.body.addEventListener(n, e => { if (e.target.matches('input:not([type=range]):not([type=color]),textarea,select') && !((e.metaKey || e.ctrlKey) && /^[so]$/i.test(e.key))) e.stopPropagation(); });
    }
    get shown() { return !this.el.hidden; }
    get cue() { return this.project.cues.get(this.lane.selected) ?? null; }
    /* A change by a control that sends many: one undo step for as long as the same control keeps moving. */
    tweak(key, fn) {
      if (this.key !== key) { this.settle(); this.project.mark(); this.key = key; }
      fn();
      this.lane.place(); this.dirty = true; this.on.save();
      clearTimeout(this.timer);
      this.timer = setTimeout(() => this.settle(), 600);
    }
    settle() { clearTimeout(this.timer); if (!this.key) return; this.key = ''; this.project.changed(); }
    edit(fn) { this.settle(); return this.project.edit(fn); }

    /* Draws the side again, unless only values changed. */
    build() {
      this.dirty = true;
      if (!this.shown) return;
      this.tabs.sync();
      const {cue: c, tab} = this, {cues, meter} = this.project;
      const form = JSON.stringify(tab === 'cue' ? c ? [c.id, c.do, c.send, c.go, c.cmd, cues.rig.map(f => [f.id, f.name]), cues.pages.map(p => [p.id, p.title]), !!this.out.port] : [cues.list.map(x => [x.id, x.t, cues.say(x)]), meter.list, this.project.bpm]
        : tab === 'rig' ? [cues.rig.map(f => [f.id, f.name]), this.light] : tab === 'pages' ? [cues.pages.map(p => p.id), this.page] : [Math.random()]);
      if (form === this.form) { for (const s of this.syncs) s(); return; }
      this.form = form; this.syncs = [];
      const top = this.body.scrollTop, focus = this.body.contains(document.activeElement) ? document.activeElement.getAttribute('aria-label') : null;
      this.body.replaceChildren(...[{cue: () => c ? this.cueForm(c.id) : this.cueList(), rig: () => this.rigForm(), pages: () => this.pageForm(), out: () => this.outForm()}[tab]()].flat());
      this.body.scrollTop = top;
      if (focus) [...this.body.querySelectorAll('[aria-label]')].find(x => x.getAttribute('aria-label') === focus)?.focus({preventScroll: true});
    }

    // ---------- pieces of a form
    row(label, ...kids) { return h('div', {className: 'stage-row'}, h('span', {}, label), h('div', {}, kids.flat())); }
    knob(p, get, put, key) { const k = DAW.knob(p, () => get()[p.id] ?? p.def, v => this.tweak(key + p.id, () => put({[p.id]: v}))); this.syncs.push(k.sync); return k; }
    text(label, get, put, more = {}) {
      const el = h(more.rows ? 'textarea' : 'input', {'aria-label': label, value: get(), spellcheck: false, ...more, oninput: () => this.tweak(label + (this.cue?.id ?? this.page ?? ''), () => put(el.value)), onblur: () => { this.settle(); el.value = get(); }});
      this.syncs.push(() => { if (document.activeElement !== el) el.value = get(); });
      return el;
    }
    number(label, min, max, get, put, step = 1) {
      const el = h('input', {type: 'number', min, max, step, 'aria-label': label, value: get(), onchange: () => { const v = +el.value; if (el.value !== '' && Number.isFinite(v)) this.edit(() => put(clamp(step === 1 ? Math.round(v) : v, min, max))); el.value = get(); }});
      this.syncs.push(() => { if (document.activeElement !== el) el.value = get(); });
      return el;
    }
    choice(label, options, get, put) { const el = DAW.choice({id: label, group: label, label, options}, get, v => { if (v !== get()) this.edit(() => put(v)); }); this.syncs.push(el.sync); return el; }
    select(label, options, get, put) {
      const el = h('select', {'aria-label': label, onchange: () => put(el.value)}, options.map(([v, t]) => h('option', {value: v}, t)));
      el.value = get();
      this.syncs.push(() => { el.value = get(); });
      return el;
    }
    colors(get, put) {
      const own = h('input', {type: 'color', 'aria-label': 'Another color', value: get(), oninput: () => this.tweak('color', () => put(own.value))});
      const all = COLORS.map(x => { const b = h('button', {type: 'button', 'aria-label': C.colorName(x), onclick: () => this.edit(() => put(x))}); b.style.background = x; return b; });
      const sync = () => { own.value = get(); all.forEach((b, i) => b.setAttribute('aria-pressed', COLORS[i] === get())); };
      sync(); this.syncs.push(sync);
      return h('div', {className: 'stage-colors', role: 'group', 'aria-label': 'Color'}, all, own);
    }
    button(text, run, main) { return h('button', {type: 'button', className: main ? 'main' : '', onclick: run}, text); }

    // ---------- the selected cue, or the list of all
    cueList() {
      const {cues, meter} = this.project;
      if (!cues.list.length) return [h('p', {}, 'A cue is a message at a point in the song. Double-click one of the Stage lanes above the tracks, or add one at the playhead:'),
        h('div', {className: 'stage-row flat'}, Object.entries({light: 'Light cue', sign: 'Sign message', page: 'Page turn', midi: 'MIDI message'}).map(([k, t]) => this.button(t, () => this.lane.add(k, this.transport.heard))))];
      return [h('ol', {className: 'cue-list'}, cues.list.map(c => h('li', {}, h('button', {type: 'button', onclick: () => { if (!this.transport.playing) this.transport.seek(c.t); this.lane.select(c.id, true); }},
        h('span', {}, meter.say(c.t)), h('b', {}, KINDS[c.kind]), h('span', {}, cues.say(c))))))];
    }
    cueForm(id) {
      const {project} = this, {cues, meter} = project, get = () => cues.get(id) ?? {}, put = x => Object.assign(get(), x), c = get();
      const knob = (...names) => h('div', {className: 'stage-knobs'}, names.map(n => this.knob(KNOBS[n], get, put, id)));
      const at = v => { const {bar, beat, part} = meter.where(get().t ?? 0); return v === 'bar' ? bar + 1 : +(beat + 1 + part).toFixed(2); };
      const move = (bar, beat) => { const t = meter.timeOf(bar - 1), s = meter.spanAt(t); get().t = t + Math.min(s.len - .001, (beat - 1) * s.beat); cues.sort(); if (!this.transport.playing) this.transport.seek(get().t); };
      const head = h('div', {className: 'stage-row flat'}, h('h2', {}, {light: 'Light cue', sign: 'Sign message', page: 'Page turn', midi: 'MIDI message'}[c.kind]),
        h('label', {}, 'Bar', this.number('Bar', 1, 9999, () => at('bar'), v => move(v, at('beat')))), h('label', {}, 'Beat', this.number('Beat', 1, 32.99, () => at('beat'), v => move(at('bar'), v), .01)),
        h('span', {className: 'gap'}), this.button('Delete cue', () => this.lane.remove(id)), this.button('All cues', () => this.lane.select(null)));
      return [head, ...{light: () => this.lightCue(id, get, put, knob), sign: () => [
        this.row('Message', this.text('Message', () => get().text ?? '', v => put({text: v}), {maxLength: 200})),
        this.row('Color', this.colors(() => get().color, v => put({color: v}))),
        this.row('Movement', this.choice('Movement', [['still', 'Still'], ['scroll', 'Scroll'], ['flash', 'Flash']], () => get().how, v => put({how: v}))),
        this.row('Seconds', this.number('Seconds', 0, 600, () => get().hold, v => put({hold: v}), .5), h('small', {}, '0 keeps it up until the next message. An empty message clears the sign.'))],
      page: () => [this.row('Turn', this.choice('Turn', [['next', 'Next page'], ['back', 'Previous page'], ['to', 'Go to a page']], () => get().go, v => put({go: v, page: v === 'to' ? get().page || cues.pages[0]?.id || '' : get().page}))),
        c.go !== 'to' ? null : cues.pages.length ? this.row('Page', this.select('Page', cues.pages.map((p, i) => [p.id, `${i + 1}. ${p.title || 'Untitled'}`]), () => get().page, v => this.edit(() => put({page: v})))) : h('p', {}, 'The set list has no pages yet.'),
        this.button(cues.pages.length ? 'Edit the set list' : 'Write the set list', () => { this.tab = 'pages'; this.build(); })],
      midi: () => this.midiCue(id, get, put)}[c.kind]()].filter(Boolean);
    }
    lightCue(id, get, put, knob) {
      const {cues} = this.project, c = get();
      const chips = [h('button', {type: 'button', onclick: () => this.edit(() => put({to: []}))}, 'All'), ...cues.rig.map(f => h('button', {type: 'button', onclick: () => this.aim(f.id)}, f.name))];
      const sync = () => { const {to = []} = get(); chips.forEach((b, i) => b.setAttribute('aria-pressed', i ? to.includes(cues.rig[i - 1]?.id) : !to.length)); };
      sync(); this.syncs.push(sync);
      const moving = ['Pan', 'Tilt'].some(r => cues.lights(c).some(f => f.roles.includes(r))), foggy = cues.lights(c).some(f => f.roles.includes('Fog'));
      return [this.row('Command', this.choice('Command', [['look', 'Color'], ['move', 'Move'], ['chase', 'Chase'], ['strobe', 'Strobe'], ['fog', 'Fog'], ['off', 'Blackout']], () => get().do, v => put({do: v}))),
        this.row('Lights', h('div', {className: 'chips', role: 'group', 'aria-label': 'Which lights'}, chips)),
        c.do === 'look' || c.do === 'chase' || c.do === 'strobe' ? this.row('Color', this.colors(() => get().color, v => put({color: v}))) : null,
        c.do === 'chase' ? this.row('Steps', this.choice('A step every', [[.25, '1/16'], [.5, '1/8'], [1, '1/4'], [2, '1/2'], [4, 'Whole']], () => get().every, v => put({every: v}))) : null,
        {look: knob('level', 'fade'), move: knob('pan', 'tilt', 'fade'), chase: knob('level'), strobe: knob('level', 'rate'), fog: knob('level', 'hold'), off: knob('fade')}[c.do],
        c.do === 'move' && !moving ? h('p', {}, 'None of these lights can move.') : c.do === 'fog' && !foggy ? h('p', {}, 'None of these is a fog machine.') : null,
        c.do === 'strobe' ? h('p', {}, 'Strobe light can trigger seizures. Warn your audience, and keep flashes slow where you can.') : null];
    }
    /* Adds a light to the selected cue, or takes it out. With none left, the cue is for all. */
    aim(id) { const c = this.cue; this.edit(() => { c.to = c.to.includes(id) ? c.to.filter(x => x !== id) : [...c.to, id]; }); }
    midiCue(id, get, put) {
      const c = get(), num = (label, k, min, max, off = 0) => h('label', {}, label, this.number(label, min, max, () => get()[k] + off, v => put({[k]: v - off})));
      const field = (label, k, more) => h('label', {}, label, this.text(label, () => get()[k] ?? '', v => put({[k]: v}), more));
      const test = this.button('Send now', () => this.on.say(this.out.send(get()) ? `Sent ${this.project.cues.say(get())}.` : 'There is nothing to send. Check the cue.'));
      test.disabled = !this.out.port;
      const hex = h('output', {}), show = () => { hex.textContent = this.project.cues.messages(get(), this.out.set.turns).map(m => m.bytes.map(b => b.toString(16).padStart(2, '0').toUpperCase()).join(' ')).join(', then ') || (get().send === 'bytes' ? 'Not one whole MIDI message yet' : 'Nothing: this command needs a cue number'); };
      show(); this.syncs.push(show);
      return [this.row('Message', this.choice('Message', [['program', 'Program'], ['control', 'Control'], ['note', 'Note'], ['desk', 'Lighting desk'], ['bytes', 'Custom']], () => get().send, v => put({send: v}))),
        c.send === 'desk' ? this.row('Command', this.select('Command', Object.entries(DESK), () => get().cmd, v => this.edit(() => put({cmd: v})))) : null,
        h('div', {className: 'stage-row flat'}, ...{program: () => [num('Channel', 'ch', 1, 16), num('Program', 'a', 1, 128, 1)], control: () => [num('Channel', 'ch', 1, 16), num('Controller', 'a', 0, 127), num('Value', 'b', 0, 127)],
          note: () => [num('Channel', 'ch', 1, 16), num('Note', 'a', 0, 127), num('Velocity', 'b', 1, 127), h('label', {}, 'Seconds', this.number('Seconds', .05, 600, () => get().hold, v => put({hold: v}), .05))],
          desk: () => [/all|res/.test(c.cmd) && c.cmd !== 'resume' ? null : field(c.cmd === 'fire' ? 'Macro' : 'Cue', 'cue', {maxLength: 12, size: 6}), /^(go|stop|resume|load)$/.test(c.cmd) ? field('Cue list', 'list', {maxLength: 12, size: 6}) : null, num('Device', 'device', 0, 127)],
          bytes: () => [field('Bytes', 'bytes', {maxLength: 1500, size: 34, placeholder: 'B0 14 7F'})]}[c.send]().filter(Boolean)),
        c.send === 'desk' ? h('p', {}, 'Sent as MIDI Show Control, which most lighting desks understand. Device 127 reaches every desk.') : null,
        this.row('Sends', hex, test)];
    }

    // ---------- the lights there are
    rigForm() {
      const {cues} = this.project, f = cues.rig.find(x => x.id === this.light), get = () => cues.rig.find(x => x.id === this.light) ?? {}, put = x => Object.assign(get(), x);
      const add = h('select', {'aria-label': 'Add a light', onchange: () => {
        const [label, roles] = MODELS[add.value], n = cues.rig.filter(x => x.name.startsWith(label)).length;
        const made = {id: DAW.uid(), name: n ? `${label} ${n + 1}` : label, at: cues.free(roles.length), roles: [...roles], place: add.value === 'fog' ? 'floor' : 'top'};
        this.light = made.id;
        this.edit(() => cues.rig.push(made));
      }}, h('option', {value: ''}, 'Add a light'), Object.entries(MODELS).map(([k, [label]]) => h('option', {value: k}, label)));
      const warn = h('p', {className: 'warn'}), check = () => { const all = cues.clashes(); warn.textContent = all.slice(0, 3).join(' '); warn.hidden = !all.length; };
      check(); this.syncs.push(check);
      const list = h('div', {className: 'chips', role: 'group', 'aria-label': 'Lights'}, cues.rig.map(x => h('button', {type: 'button', 'aria-pressed': x.id === this.light, onclick: () => { this.light = x.id === this.light ? null : x.id; this.build(); }}, x.name)), add);
      if (!f) return [h('p', {}, 'Match this to the lights on your stage. Select one to set its DMX address and channels.'), list, warn];
      const roles = this.text('Channels, in order', () => get().roles?.join(' ') ?? '', v => { const all = Object.keys(ROLES), got = v.split(/[\s,]+/).map(x => all.find(r => r.toLowerCase() === x.toLowerCase())).filter(Boolean); if (got.length) put({roles: got.slice(0, 40)}); }, {maxLength: 200});
      const span = h('output'), say = () => { const {at, roles = []} = get(); span.textContent = `DMX ${at} to ${at + roles.length - 1}`; };
      say(); this.syncs.push(say);
      roles.addEventListener('input', say);
      return [list, warn, h('div', {className: 'stage-row flat'}, h('label', {}, 'Name', this.text('Name', () => get().name ?? '', v => put({name: v.slice(0, 40)}), {maxLength: 40, size: 14})), h('label', {}, 'First DMX channel', this.number('First DMX channel', 1, 512, () => get().at, v => put({at: v}))), span),
        this.row('Channels', roles), h('p', {}, `In the order of the light’s manual, from: ${Object.keys(ROLES).join(', ')}.`),
        this.row('Place', this.choice('Place', [['top', 'Above'], ['floor', 'On the floor']], () => get().place, v => put({place: v}))),
        this.button('Delete light', () => { this.edit(() => { cues.rig = cues.rig.filter(x => x !== get()); for (const c of cues.list) if (c.kind === 'light' && c.to.includes(f.id)) { c.to = c.to.filter(x => x !== f.id); if (!c.to.length) cues.remove(c.id); } }); this.on.say(`Deleted ${f.name}, and cues that were only for it. Undo brings them back.`); })];
    }

    // ---------- the set list
    pageForm() {
      const {cues} = this.project, get = () => cues.pages.find(p => p.id === this.page) ?? {}, put = x => Object.assign(get(), x);
      if (!cues.pages.some(p => p.id === this.page)) this.page = cues.pages[cues.pageAt(this.transport.heard)]?.id ?? null;
      const add = this.button('Add a page', () => { const p = {id: DAW.uid(), title: '', text: ''}, at = cues.pages.findIndex(x => x.id === this.page) + 1 || cues.pages.length; this.page = p.id; this.edit(() => cues.pages.splice(at, 0, p)); this.body.querySelector('[aria-label="Title"]')?.focus(); });
      if (!cues.pages.length) return [h('p', {}, 'Pages show lyrics, chords or notes on a second screen, and page cues turn them. The song starts on page 1.'), add];
      const names = cues.pages.map((p, i) => { const b = h('button', {type: 'button', 'aria-pressed': p.id === this.page, onclick: () => { this.settle(); this.page = p.id; this.build(); }}); const sync = () => { b.textContent = `${i + 1}. ${cues.pages[i]?.title || 'Untitled'}`; }; sync(); this.syncs.push(sync); return b; });
      const shift = by => { const i = cues.pages.findIndex(p => p.id === this.page), j = i + by; if (j >= 0 && j < cues.pages.length) this.edit(() => cues.pages.splice(j, 0, ...cues.pages.splice(i, 1))); };
      return [h('div', {className: 'chips', role: 'group', 'aria-label': 'Pages'}, names, add), this.row('Title', this.text('Title', () => get().title ?? '', v => { put({title: v}); for (const s of this.syncs.slice(0, names.length)) s(); }, {maxLength: 80})),
        this.row('Text', this.text('Text', () => get().text ?? '', v => put({text: v}), {rows: 5, maxLength: 2000})),
        h('div', {className: 'stage-row flat'}, this.button('Move earlier', () => shift(-1)), this.button('Move later', () => shift(1)), this.button('Delete page', () => this.edit(() => { cues.pages = cues.pages.filter(p => p.id !== this.page); })))];
    }

    // ---------- connections
    outForm() {
      const {out, project} = this, {set} = out, keep = () => { out.keep(); this.build(); }, midi = out.midiState, dmx = out.dmxState;
      const num = (label, k, min, max) => { const el = h('input', {type: 'number', min, max, value: set.turns[k], 'aria-label': label, onchange: () => { set.turns[k] = clamp(Math.round(+el.value) || min, min, max); keep(); }}); return h('label', {}, label, el); };
      const blocked = midi === 'blocked' || dmx === 'blocked', turns = h('input', {type: 'checkbox', checked: set.turns.on, onchange: () => { set.turns.on = turns.checked; keep(); }});
      const note = h('p', {role: 'status'}), link = h('code', {}, ADDRESS);
      const copy = this.button('Copy link', async () => { try { await navigator.clipboard.writeText(ADDRESS); copy.textContent = 'Copied'; } catch { getSelection().selectAllChildren(link); copy.textContent = DAW.keys('Selected: press ⌘C'); } });
      const save = this.button('Save cues as a MIDI file', async () => {
        try { note.textContent = (await DAW.desktop.save(`${DAW.fileName(project.name, 'Song')} cues.mid`, project.cues.writeMidi(set.turns), await DAW.desktop.canSave())).text; } catch (e) { note.textContent = e.message; }
      });
      save.disabled = !project.cues.list.length;
      return [out.trouble ? h('p', {className: 'warn', role: 'alert'}, out.trouble) : null,
        blocked ? h('p', {}, h('b', {}, 'This window can’t reach your gear directly. '), 'Claude’s page does not let the DAW use MIDI ports or USB. The second screen and the MIDI file below still work.') : null,
        midi === 'blocked' ? null : this.row('MIDI', midi === 'none' ? 'This browser has no MIDI. Chrome does.' : midi === 'ready' ? this.button('Connect MIDI', () => out.openMidi())
          : out.ports.length ? this.select('MIDI output', [['', 'Not connected'], ...out.ports.map(p => [p.name, p.name])], () => out.port?.name ?? '', v => out.pick(v)) : 'Plug in a MIDI interface or turn on a virtual port.'),
        dmx === 'blocked' ? null : this.row('Lights', dmx === 'none' ? 'This browser can’t use USB interfaces. Chrome can.' : dmx === 'ready' ? [this.button('Connect a DMX interface', () => out.openDmx()), h('small', {}, 'ENTTEC DMX USB Pro, or one that works like it')]
          : [h('b', {}, 'DMX is being sent'), this.button('Turn off and disconnect', () => out.closeDmx())]),
        this.row('Second screen', h('div', {className: 'stage-link'}, link, copy), h('small', {}, out.screens ? `${out.screens} ${out.screens === 1 ? 'screen is' : 'screens are'} connected.` : 'Open this on a tablet, phone or projector, signed in to the same Claude account. It shows the sign or the set list, and follows the song.')),
        this.row('MIDI file', save, h('small', {}, 'For lighting software or another player. Lights and sign messages are in it as text markers only.')),
        this.row('Page turns', h('label', {}, turns, 'Also send as MIDI'), set.turns.on ? [num('Channel', 'ch', 1, 16), num('Next: controller', 'next', 0, 127), num('Previous: controller', 'back', 0, 127)] : null),
        set.turns.on ? h('p', {}, 'For set list apps that learn MIDI. Going to a page sends its number as a program change.') : null, note].filter(Boolean);
    }

    // ---------- the picture
    hit(e) { const r = this.canvas.getBoundingClientRect(), x = e.clientX - r.left, y = e.clientY - r.top; return this.hits.find(q => Math.hypot(q.x - x, q.y - y) < 17); }
    /* Pressing a light aims the selected light cue at it, or selects the light. */
    press(e) {
      const q = this.hit(e);
      if (!q) return;
      if (this.tab === 'cue' && this.cue?.kind === 'light') this.aim(q.id); else { this.tab = 'rig'; this.light = q.id; this.build(); }
    }
    frame() {
      const {transport, project, canvas} = this, t = transport.heard, now = performance.now();
      if (!transport.playing && !this.dirty && t === this.last) return;
      if (transport.playing && now - (this.drawn ?? 0) < 30) return; // 30 pictures a second are enough
      this.dirty = false; this.last = t; this.drawn = now;
      const k = Math.min(2, devicePixelRatio), W = canvas.clientWidth, H = canvas.clientHeight, g = canvas.getContext('2d');
      if (!W || !H) return;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); }
      g.setTransform(k, 0, 0, k, 0, 0);
      const {cues} = project, look = cues.look(t, !transport.playing), back = H * .7, fog = Math.max(0, ...look.map(l => l.fog)), css = (rgb, a) => `rgba(${rgb.map(v => Math.round(v * 255)).join()},${a})`;
      g.globalCompositeOperation = 'source-over';
      g.fillStyle = '#0c0d13'; g.fillRect(0, 0, W, back);
      const floor = g.createLinearGradient(0, back, 0, H); floor.addColorStop(0, '#191a22'); floor.addColorStop(1, '#2a2b35');
      g.fillStyle = floor; g.fillRect(0, back, W, H - back);
      // the sign, on the back wall
      const sw = W * .46, sh = H * .24, sx = (W - sw) / 2, sy = H * .22;
      g.fillStyle = '#050507'; g.fillRect(sx, sy, sw, sh); g.strokeStyle = '#4a4c58'; g.lineWidth = 1.5; g.strokeRect(sx, sy, sw, sh);
      this.drawSign(g, cues.sign(t), t, sx, sy, sw, sh);
      // lights
      const top = look.filter(l => l.light.place === 'top'), low = look.filter(l => l.light.place === 'floor'), bar = H * .07;
      g.strokeStyle = '#5b5e6b'; g.lineWidth = 2; g.beginPath(); g.moveTo(W * .04, bar); g.lineTo(W * .96, bar); g.moveTo(W * .04, bar + 6); g.lineTo(W * .96, bar + 6); g.stroke();
      const spots = [...top.map((l, i) => ({l, x: W * (.08 + .84 * (i + .5) / top.length), y: bar + 9, up: false})), ...low.map((l, i) => ({l, x: W * (.08 + .84 * (i + .5) / low.length), y: H * .93, up: true}))];
      g.globalCompositeOperation = 'lighter';
      for (const {l, x, y, up} of spots) {
        // flicker here never passes 3 flashes a second, whatever the lamp does
        const {roles} = l.light, flash = l.strobe ? calm.matches || !transport.playing ? .6 : t * Math.min(3, l.strobe) % 1 < .5 ? 1 : 0 : 1, dim = l.dim * flash, rgb = roles.some(r => /^[RGBW]$/.test(r)) ? l.rgb : [1, .86, .66];
        if (dim < .004 || !roles.some(r => /^(Dim|R|G|B|W)$/.test(r))) continue;
        const moves = roles.includes('Pan'), tx = x + (moves ? l.pan * W * .42 : (W / 2 - x) * .25), ty = up ? H * .08 : moves ? H * .92 - l.tilt * H * .72 : H * .86, r = W * (moves ? .035 : .06);
        const beam = g.createLinearGradient(x, y, tx, ty); beam.addColorStop(0, css(rgb, (.62 + fog * .3) * dim)); beam.addColorStop(1, css(rgb, (.07 + fog * .22) * dim));
        const a = Math.atan2(ty - y, tx - x) + Math.PI / 2, cx = Math.cos(a), cy = Math.sin(a);
        g.fillStyle = beam; g.beginPath(); g.moveTo(x - cx * 4, y - cy * 4); g.lineTo(tx - cx * r, ty - cy * r); g.lineTo(tx + cx * r, ty + cy * r); g.lineTo(x + cx * 4, y + cy * 4); g.fill();
        g.save(); g.translate(tx, ty); g.scale(1, ty > back ? .32 : 1);
        const pool = g.createRadialGradient(0, 0, 0, 0, 0, r * 1.7); pool.addColorStop(0, css(rgb, .7 * dim)); pool.addColorStop(1, css(rgb, 0));
        g.fillStyle = pool; g.beginPath(); g.arc(0, 0, r * 1.7, 0, 7); g.fill(); g.restore();
      }
      g.globalCompositeOperation = 'source-over';
      if (fog) { const haze = g.createLinearGradient(0, H * .5, 0, H); haze.addColorStop(0, 'rgba(210,214,226,0)'); haze.addColorStop(1, `rgba(210,214,226,${.4 * fog})`); g.fillStyle = haze; g.fillRect(0, H * .5, W, H * .5); }
      // the lamps themselves, over their beams
      const chosen = this.tab === 'cue' && this.cue?.kind === 'light' ? new Set(this.cue.to) : new Set(this.tab === 'rig' && this.light ? [this.light] : []);
      this.hits = spots.map(({l, x, y}) => ({x, y, id: l.light.id}));
      for (const {l, x, y} of spots) {
        const box = l.light.roles.includes('Fog');
        g.fillStyle = box ? l.fog ? '#d2d6e2' : '#3a3c48' : l.dim > .02 ? css(l.rgb, 1) : '#3a3c48'; g.strokeStyle = chosen.has(l.light.id) ? '#fff' : '#8b8d99'; g.lineWidth = chosen.has(l.light.id) ? 3 : 1.5;
        g.beginPath(); if (box) g.rect(x - 11, y - 6, 22, 12); else g.arc(x, y, 7, 0, 7); g.fill(); g.stroke();
      }
      this.drawPage(g, cues, cues.pageAt(t), W, H);
      const last = cues.list.findLast(c => c.kind === 'midi' && c.t <= t + 1e-4), text = last && t - last.t < 1.5 ? `MIDI: ${cues.say(last)}` : '';
      if (this.news.textContent !== text) this.news.textContent = text;
    }
    drawSign(g, sign, t, x, y, w, high) {
      if (!sign) return;
      if (sign.how === 'flash' && this.transport.playing && !calm.matches && (t - sign.t) * 1.5 % 1 > .6) return;
      g.save(); g.beginPath(); g.rect(x + 4, y + 4, w - 8, high - 8); g.clip();
      g.fillStyle = sign.color; g.textBaseline = 'middle';
      const font = s => { g.font = `700 ${s}px ${DAW.FONT}`; }, most = high * .62;
      font(most);
      const wide = g.measureText(sign.text).width;
      if (sign.how === 'scroll' && !calm.matches) {
        const run = wide + w, by = this.transport.playing ? (t - sign.t) * w * .35 % run : w * .9;
        g.fillText(sign.text, x + w - by, y + high / 2 + 1);
      } else { const s = Math.max(9, Math.min(most, most * (w - 20) / wide)); font(s); g.textAlign = 'center'; g.fillText(sign.text, x + w / 2, y + high / 2 + 1, w - 16); }
      g.fillStyle = 'rgba(5,5,7,.55)'; // rows and columns of lamps
      for (let i = x + 3; i < x + w; i += 3) g.fillRect(i, y, 1, high);
      for (let i = y + 3; i < y + high; i += 3) g.fillRect(x, i, w, 1);
      g.restore();
    }
    /* A tablet on a stand, with the open page. */
    drawPage(g, cues, n, W, H) {
      if (!cues.pages.length && !cues.of('page').length) return;
      const page = cues.pages[n], w = Math.min(150, W * .27), high = Math.min(w * .78, H * .42), x = W - w - 12, y = H - high - 12;
      g.fillStyle = '#17181f'; g.strokeStyle = '#8b8d99'; g.lineWidth = 1.5; g.beginPath(); g.roundRect(x, y, w, high, 7); g.fill(); g.stroke();
      g.fillStyle = '#f4f4f0'; g.beginPath(); g.roundRect(x + 6, y + 6, w - 12, high - 12, 3); g.fill();
      g.save(); g.clip();
      g.fillStyle = '#17161c'; g.textBaseline = 'alphabetic'; g.font = `700 13px ${DAW.FONT}`; g.fillText(page ? page.title || 'Untitled' : `Page ${n + 1}`, x + 12, y + 22);
      g.font = `500 11px ${DAW.FONT}`;
      (page?.text ?? '').split('\n').slice(0, Math.max(0, Math.floor((high - 50) / 14))).forEach((line, i) => g.fillText(line, x + 12, y + 38 + i * 14));
      if (page) { g.textAlign = 'right'; g.fillStyle = '#5c5e6a'; g.fillText(`${n + 1} of ${cues.pages.length}`, x + w - 12, y + high - 12); }
      g.restore();
    }
  };
}
