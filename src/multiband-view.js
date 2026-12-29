'use strict';
/* The editor for the multiband compressor.
   - Left, by frequency: the bands over the sound that comes in and goes out. A band's node moves it and sets its own gain, the bar above or below it is how far it
     may go (Range), and on the rail are its edges. Bands that touch share an edge. The white line is what all of them do to the sound right now.
   - Right, by level: the rule of the picked band, with a point for Threshold and one for Range and Ratio, and how loud the band is now.
   A double-click makes a band where there is none, and splits one where there is. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', DARK = '#1c1a26', HUES = ['#ff8f7a', '#ffc24d', '#a5e36a', '#55dcc7', '#8fb8ff', '#e09bff'];
  const {xOf, fOf} = DAW.pictureScale, F = .7, MID = .44, TALL = .36, BASE = .86, RAIL = .93, LOW = 20, HIGH = 20000, LEAST = 1.12; // of the picture; TALL is for the whole range; how narrow a band may get
  const X0 = F + .035, X1 = .975, Y0 = .08, Y1 = .9, SOFT = -80, LISTEN = 5000; // the rule's square, its lowest level, and how long the buttons listen, in milliseconds
  const view = {range: 12}; // kept while the app is open
  const yOf = db => MID - db / view.range * TALL, dbOf = y => { const v = (MID - y) / TALL * view.range; return Math.abs(v) < view.range * .012 ? 0 : v; };
  const inX = db => X0 + (db - SOFT) / -SOFT * (X1 - X0), inY = db => Y1 - (db - SOFT) / -SOFT * (Y1 - Y0), backX = x => SOFT - (x - X0) / (X1 - X0) * SOFT, backY = y => SOFT - (Y1 - y) / (Y1 - Y0) * SOFT;
  const say = v => (Math.abs(v) < .05 ? '0' : (v < 0 ? '−' : '+') + Math.abs(v).toFixed(1)) + ' dB';

  DAW.effectViews.multiband = (effect, host) => {
    const C = effect.constructor, p = () => effect.params, schema = id => C.schema.find(s => s.id === id), label = DAW.pictureLabel, there = () => C.has(p());
    let pick = there()[0] ?? 1, alt = false, finding = null, listening = '';
    const done = () => { host.changed(); sync(); };
    const put = (changes, key) => { host.touch(key); effect.change(changes); done(); };
    const mine = id => id + pick;

    // ---------- the bands beside each other
    const ends = n => C.ends(p(), n), byPlace = () => there().sort((a, b) => ends(a)[0] - ends(b)[0]);
    const near = (a, b) => Math.abs(Math.log(a / b)) < .004;
    /* The bands next to band n: [the one below, the one above], and whether they touch it. */
    const beside = n => { const all = byPlace(), i = all.indexOf(n), [low, high] = ends(n), a = all[i - 1], b = all[i + 1]; return {below: a, above: b, low: !!a && near(ends(a)[1], low), high: !!b && near(ends(b)[0], high)}; };
    /* What moving an edge of band n to a frequency changes. */
    const edge = (n, which, f) => {
      const [low, high] = ends(n), next = beside(n), up = which === 'high', other = up ? next.above : next.below, touching = next[which] && !alt;
      if (up) {
        const most = !other ? HIGH : touching ? ends(other)[1] / LEAST : ends(other)[0];
        f = clamp(f, low * LEAST, most); if (other && !touching && f > most / 1.03) f = most; if (!other && f > 19500) f = HIGH;
      } else {
        const least = !other ? LOW : touching ? ends(other)[0] * LEAST : ends(other)[1];
        f = clamp(f, least, high / LEAST); if (other && !touching && f < least * 1.03) f = least; if (!other && f < 20.6) f = LOW;
      }
      return {['low' + n]: up ? low : f, ['high' + n]: up ? f : high, ...touching && (up ? {['low' + other]: f, ['high' + other]: ends(other)[1]} : {['high' + other]: f, ['low' + other]: ends(other)[0]})};
    };
    /* Moves all of a band by a factor, and the edges it shares with it. */
    const shift = (n, by) => {
      const [low, high] = ends(n), {below, above, low: a, high: b} = beside(n), open = [low <= LOW, high >= HIGH];
      const least = below ? a ? ends(below)[0] * LEAST : ends(below)[1] : LOW, most = above ? b ? ends(above)[1] / LEAST : ends(above)[0] : HIGH;
      by = clamp(by, open[0] ? open[1] ? 1 : LOW * LEAST / high : least / low, open[1] ? open[0] ? 1 : HIGH / LEAST / low : most / high);
      const out = {['low' + n]: open[0] ? LOW : low * by, ['high' + n]: open[1] ? HIGH : high * by};
      if (a) { out['high' + below] = out['low' + n]; out['low' + below] = ends(below)[0]; } if (b) { out['low' + above] = out['high' + n]; out['high' + above] = ends(above)[1]; }
      return out;
    };
    const free = () => C.BANDS.find(n => p()['on' + n] === 'none');
    /* A new band as the schema has it, or as another band is. */
    const fresh = (n, like, low, high) => ({...Object.fromEntries(C.EACH.map(id => [id + n, like ? p()[id + like] : schema(id + n).def])), ['on' + n]: 'on', ['low' + n]: low, ['high' + n]: high});
    function add(f) {
      const n = free();
      if (!n) { host.say('All six bands are in use. Remove one first, or add a second Multiband to the chain.'); return; }
      const in_ = there().find(b => f > ends(b)[0] && f < ends(b)[1]);
      let changes;
      if (in_) {
        const [low, high] = ends(in_);
        if (high / low < LEAST ** 2) { host.say('This band is too narrow to split.'); return; }
        f = clamp(f, low * LEAST, high / LEAST);
        changes = {...fresh(n, in_, f, high), ['low' + in_]: low, ['high' + in_]: f};
      } else {
        const all = byPlace(), below = Math.max(LOW, ...all.map(b => ends(b)[1]).filter(x => x <= f)), above = Math.min(HIGH, ...all.map(b => ends(b)[0]).filter(x => x >= f)), first = !all.length;
        changes = fresh(n, null, first ? f / 2 : f / below < 3 ? below : f / 2, first ? Math.min(HIGH, f * 2) : above / f < 3 ? above : f * 2);
        if (changes['low' + n] < 25) changes['low' + n] = LOW;
      }
      pick = n;
      put(changes, 'add' + performance.now());
    }
    /* Where there is the most room for one more. */
    function spare() {
      const all = byPlace(), gaps = []; let at = LOW;
      for (const n of all) { const [low, high] = ends(n); if (low / at > 1.3) gaps.push([at, low]); at = Math.max(at, high); }
      if (HIGH / at > 1.3) gaps.push([at, HIGH]);
      const wide = list => list.sort((a, b) => b[1] / b[0] - a[1] / a[0])[0], [low, high] = wide(gaps) ?? wide(all.map(ends));
      add(Math.sqrt(low * high));
    }
    function remove(n) {
      const all = byPlace(), i = all.indexOf(n);
      if (i < 0) return;
      if (effect.listening === n) listen('');
      pick = all[i + 1] ?? all[i - 1] ?? 1;
      put({['on' + n]: 'none'}, 'remove' + performance.now());
    }
    function choose(n) { if (n === pick) return; pick = n; if (listening) effect.listen(n, listening === 'key'); sync(); }
    /* 'band' plays the picked band alone, 'key' what it reacts to, '' everything. */
    function listen(what) { listening = what; effect.listen(what ? pick : 0, what === 'key'); sync(); }
    const own_ = () => p()[mine('hears')] === 'band'; // then both are the same

    // ---------- the points
    const middle = n => { const [low, high] = ends(n); return (xOf(low) + xOf(high)) / 2; };
    const list = C.BANDS.flatMap(n => {
      const here = () => p()['on' + n] !== 'none', hue = HUES[n - 1];
      return [
        {n, name: `Band ${n}`, hue, when: here, keys: () => [null, 'gain' + n], at: () => [middle(n) * F, yOf(p()['gain' + n])], to: (x, y) => ({...shift(n, fOf(x / F) / fOf(middle(n))), ['gain' + n]: dbOf(y)})},
        {n, name: `Band ${n} range`, hue, cap: true, when: here, keys: () => [null, 'range' + n], at: () => [middle(n) * F, yOf(p()['gain' + n] + p()['range' + n])], to: (x, y) => ({['range' + n]: dbOf(y) - p()['gain' + n]})},
        {n, name: `Band ${n} low edge`, hue, ring: true, when: () => here() && !beside(n).low, keys: () => ['low' + n, null], at: () => [clamp(xOf(ends(n)[0]) * F, .008, F - .008), RAIL], to: x => edge(n, 'low', x <= .009 ? LOW : fOf(x / F)), both: c => edge(n, 'low', c['low' + n])},
        {n, name: `Band ${n} high edge`, hue, ring: true, when: here, keys: () => ['high' + n, null], at: () => [clamp(xOf(ends(n)[1]) * F, .008, F - .008), RAIL], to: x => edge(n, 'high', x >= F - .009 ? HIGH : fOf(x / F)), both: c => edge(n, 'high', c['high' + n])}
      ];
    });
    const rule = () => C.law({...p(), amount: 1}, pick), some = () => there().includes(pick);
    list.push(
      {name: 'Threshold', hue: '#fff', when: some, keys: () => [mine('threshold'), null], at: () => { const T = p()[mine('threshold')]; return [inX(T), inY(T + (rule()?.out(T) ?? 0) + p()[mine('gain')])]; }, to: x => ({[mine('threshold')]: backX(x)})},
      {name: 'Range and ratio', hue: '#ffd84d', when: some, keys: () => [mine('ratio'), mine('range')],
        at: () => { const [L, R] = corner(); return [clamp(inX(L), X0, X1), clamp(inY(L + R + p()[mine('gain')]), Y0, Y1)]; },
        to: (x, y) => {
          const T = p()[mine('threshold')], L = backX(x), R = clamp(backY(y) - L - p()[mine('gain')], -30, 30), s = Math.abs(R) / Math.max(1, Math.abs(L - T));
          return {[mine('range')]: Math.abs(R) < .3 ? 0 : R, ...Math.abs(R) >= .3 && {[mine('ratio')]: clamp(p()[mine('mode')] === 'compress' ? 1 / (1 - Math.min(.95, s)) : 1 + s, 1, 20)}};
        }},
      {name: 'Reacts from', hue: '#fff', ring: true, when: () => some() && p()[mine('hears')] !== 'band', keys: () => [mine('from'), null], at: () => [clamp(xOf(p()[mine('from')]) * F, .008, F - .008), BASE - .05], to: x => ({[mine('from')]: x <= .009 ? LOW : fOf(x / F)})},
      {name: 'Reacts up to', hue: '#fff', ring: true, when: () => some() && p()[mine('hears')] !== 'band', keys: () => [mine('to'), null], at: () => [clamp(xOf(p()[mine('to')]) * F, .008, F - .008), BASE - .05], to: x => ({[mine('to')]: x >= F - .009 ? HIGH : fOf(x / F)})});
    /* The level where the picked band has gone as far as Range lets it, and that gain. */
    const corner = () => { const R = p()[mine('range')], r = p()[mine('ratio')], down = p()[mine('mode')] === 'compress', s = Math.max(.02, down ? 1 - 1 / r : r - 1), way = down === R < 0 ? 1 : -1; return [p()[mine('threshold')] + way * Math.abs(R) / s, R]; };

    // ---------- pieces
    const canvas = h('canvas', {role: 'img', 'aria-label': 'The bands by frequency with their gain, and the rule of the picked band by level'}), plot = h('div', {className: 'plot'}, canvas);
    const range = DAW.choice({id: 'range', label: 'Range', group: 'Picture', options: [[6, '±6'], [12, '±12'], [24, '±24']]}, () => view.range, v => { view.range = v; marks.place(); solo.place(); });
    const tools = h('div', {className: 'plot-tools'}, h('span', {}), range); tools.style.right = `calc(${(1 - F) * 100}% + 6px)`;
    plot.append(tools);
    const marks = DAW.points(effect, host, plot, done, list), nodes = [...plot.querySelectorAll('.band')];
    list.forEach((t, i) => { if (t.cap) nodes[i].classList.add('cap'); else if (t.n && !t.ring) { nodes[i].classList.remove('dot'); nodes[i].append(h('b', {}, String(t.n))); } });
    for (const n of ['pointerdown', 'pointermove', 'keydown', 'keyup']) plot.addEventListener(n, e => { alt = e.altKey; }, true);
    const solo = DAW.soloMark(plot, {at: () => some() ? nodes[list.findIndex(t => t.n === pick && !t.cap && !t.ring)] : null, others: () => nodes, on: () => listening === 'band', set: on => listen(on ? 'band' : ''), name: () => `band ${pick}`,
      slide: (dx, key) => put(shift(pick, fOf(middle(pick) + dx / plot.clientWidth / F) / fOf(middle(pick))), key)});
    plot.addEventListener('focusin', e => { const t = list[nodes.indexOf(e.target)]; if (t?.n) choose(t.n); });
    const at = e => { const r = plot.getBoundingClientRect(); return [(e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height]; };
    plot.addEventListener('pointerdown', e => { const [x, y] = at(e); if (e.button || e.target !== plot && e.target !== canvas || x > F || y > BASE) return; const f = fOf(x / F), n = there().find(n => f >= ends(n)[0] && f <= ends(n)[1]); if (n) choose(n); });
    plot.addEventListener('dblclick', e => { const [x, y] = at(e); if (e.target.closest('.plot-tools') || document.elementFromPoint(e.clientX, e.clientY)?.closest('.band') || x > F || y > BASE) return; add(fOf(x / F)); });
    plot.addEventListener('keydown', e => { const t = list[nodes.indexOf(e.target)]; if (!t?.n || e.key !== 'Delete' && e.key !== 'Backspace') return; e.preventDefault(); e.stopPropagation(); remove(t.n); });
    plot.addEventListener('wheel', e => { // how wide the band is
      const [x] = at(e); if (x > F || !some()) return;
      e.preventDefault();
      const [low, high] = ends(pick), by = Math.exp((e.deltaY || e.deltaX) * (e.shiftKey ? .0002 : .001)), up = high < HIGH ? edge(pick, 'high', high * by) : {};
      host.touch('wheel'); effect.change(up); if (low > LOW) effect.change(edge(pick, 'low', low / by)); done();
    }, {passive: false});

    const chips = C.BANDS.map(n => { const c = h('button', {type: 'button', className: 'chip', onclick: () => there().includes(n) ? choose(n) : spare()}, h('b', {}, String(n))); c.style.setProperty('--hue', HUES[n - 1]); return c; });
    const preset = DAW.presetChoice(effect, host, () => { pick = there()[0] ?? 1; if (listening) listen(''); sync(); });
    const key = DAW.keyChoice(effect, host, ...C.reacts, () => { if (effect.key && some() && p()[mine('hears')] !== 'track') put({[mine('hears')]: 'track', [mine('from')]: ends(pick)[0], [mine('to')]: ends(pick)[1]}, 'key' + performance.now()); else sync(); }); // so that choosing a track is heard
    const phase = DAW.choice({id: 'phase', label: 'Phase', group: 'Multiband', options: [['natural', 'Natural'], ['linear', 'Linear']]}, () => effect.linear ? 'linear' : 'natural', v => { if ((v === 'linear') !== !!effect.linear) put({phase: v === 'linear' ? quality.value || 'medium' : 'natural'}, 'phase'); });
    const ms = v => Math.round(DAW.Fir.taps(v, effect.ctx.sampleRate) / 2 / effect.ctx.sampleRate * 1000);
    const quality = h('select', {'aria-label': 'Linear phase quality', onchange: () => { quality.blur(); put({phase: quality.value}, 'phase'); }}, [['low', 'Low'], ['medium', 'Medium'], ['high', 'High']].map(([v, t]) => h('option', {value: v}, `${t}, ${ms(v)} ms`)));
    quality.value = 'medium';
    const button = (text, name, kind) => h('button', {type: 'button', className: 'toggle find', 'aria-label': name, onclick: () => find(kind)}, text);
    const learn = button('Set thresholds', 'Listen, and set the threshold of every band to the sound', 'learn'), match = button('Match level', 'Listen, and set Output so that it is as loud as before', 'match');
    /* What the picked band does, in two choices: Range is below 0 to turn down and above 0 to turn up. */
    const mode = DAW.choice({id: 'mode', label: 'Mode', group: 'Band', options: [['compress', 'Compress'], ['expand', 'Expand']]}, () => p()[mine('mode')], v => put({[mine('mode')]: v}, 'mode' + performance.now()));
    const way = DAW.choice({id: 'way', label: 'Direction', group: 'Band', options: [['down', 'Down'], ['up', 'Up']]}, () => p()[mine('range')] > 0 ? 'up' : 'down', v => { const R = p()[mine('range')]; if ((v === 'up') !== R > 0) put({[mine('range')]: R ? -R : v === 'up' ? 6 : -6}, 'way' + performance.now()); });
    const power = h('button', {type: 'button', className: 'toggle', onclick: () => put({[mine('on')]: p()[mine('on')] === 'on' ? 'off' : 'on'}, 'on' + performance.now())}, 'On');
    const hear = h('button', {type: 'button', className: 'toggle', onclick: () => listen(listening && (own_() || listening === 'key') ? '' : own_() ? 'band' : 'key')}, 'Listen'), away = h('button', {type: 'button', className: 'toggle', onclick: () => remove(pick)}, 'Remove');
    const TEXT = {steep: {12: 'Slope 12 dB', 24: 'Slope 24 dB', 48: 'Slope 48 dB'}, sense: {peak: 'Peaks', average: 'Average'}, hears: {band: 'Own band', range: 'A range', track: 'Other track'}, place: {}};
    const menu = id => { const s = schema(id + 1), el = h('select', {'aria-label': s.label.replace('Band 1 ', 'Band '), onchange: () => {
      el.blur(); const v = s.options.find(o => String(o[0]) === el.value)[0], more = id === 'hears' && v !== 'band' && p()[mine('hears')] === 'band' ? {[mine('from')]: ends(pick)[0], [mine('to')]: ends(pick)[1]} : {};
      put({[mine(id)]: v, ...more}, id + performance.now());
      if (id === 'hears' && v === 'track' && !host.track(effect.key)) host.say('Now choose the track under Other track, at the top.');
    }}, s.options.map(([v, t]) => h('option', {value: v}, TEXT[id][v] ?? t))); el.sync = () => { el.value = String(p()[mine(id)]); if (id === 'hears') el.lastChild.disabled = !host.tracks().length; }; return el; };
    const menus = Object.fromEntries(['place', 'steep', 'sense', 'hears'].map(id => [id, menu(id)]));
    const own = ['threshold', 'range', 'ratio', 'knee', 'gain', 'attack', 'release'].map(id => { const s = schema(id + 1), name = s.label.slice(7); return DAW.knob({...s, group: 'Band', label: name[0].toUpperCase() + name.slice(1)}, () => p()[mine(id)], v => put({[mine(id)]: v}, mine(id))); });
    const all = ['amount', 'ahead', 'output'].map(id => DAW.knob({...schema(id), group: 'Multiband'}, () => p()[id], v => put({[id]: v}, id)));
    const strip = h('div', {className: 'multi-knobs'}, own, all);
    const el = h('div', {className: 'eq multi'},
      h('div', {className: 'tools'}, preset, phase, quality, key, learn, match),
      plot,
      h('div', {className: 'side'}, h('div', {className: 'chips', role: 'group', 'aria-label': 'Bands'}, chips), h('div', {className: 'row'}, mode, way), h('div', {className: 'row'}, menus.place, power, hear, away), strip, h('div', {className: 'row'}, menus.hears, menus.sense, menus.steep)));

    // ---------- listening to set something
    function find(kind) {
      const stop = finding?.kind === kind;
      finding = stop ? null : {kind, since: performance.now(), last: performance.now(), heard: 0, bands: {}, power: [0, 0]};
      told();
    }
    const told = () => { for (const [b, kind, text] of [[learn, 'learn', 'Set thresholds'], [match, 'match', 'Match level']]) { const on = finding?.kind === kind; b.setAttribute('aria-pressed', on); b.textContent = on ? `Listening ${Math.min(99, Math.round(finding.heard / LISTEN * 100))}%` : text; } };
    const wave = new Float32Array(4096);
    function listenIn() {
      const f = finding, t = performance.now(), ms = Math.min(100, t - f.last);
      f.last = t;
      const power = effect.ears.map(g => { g.node.getFloatTimeDomainData(wave); let s = 0; for (const v of wave) s += v * v; return s / wave.length; });
      if (f.kind === 'learn') for (const n of there()) { const v = effect.level(n); if (v > -76) (f.bands[n] ??= []).push(v); }
      if (power[0] < 1e-8) { if (t - f.since > 8000 && !f.heard) { finding = null; told(); host.say('Nothing to hear yet. Press Play first.'); } return; }
      f.heard += ms; f.power[0] += power[0]; f.power[1] += power[1];
      told();
      if (f.heard < LISTEN) return;
      finding = null; told();
      if (f.kind === 'match') {
        if (f.power[1] < 1e-8) return;
        const by = 10 * Math.log10(f.power[0] / f.power[1]), v = clamp(Math.round((p().output + by) * 10) / 10, -24, 24);
        put({output: v}, 'match' + performance.now());
        host.say(`Output is now ${say(v)}, so that it is as loud as without the effect.`);
        return;
      }
      const changes = {};
      for (const n of there()) {
        const list = f.bands[n]?.sort((a, b) => a - b), R = Math.abs(p()['range' + n]), r = p()['ratio' + n], down = p()['mode' + n] === 'compress', s = down ? 1 - 1 / r : r - 1;
        if (!list || list.length < 10 || R < .05 || s < .002) continue;
        const loud = list[Math.floor(list.length * .95)], quiet = list[Math.floor(list.length * .25)], half = Math.min(18, R / 2 / s); // at its loud or its quiet moments a band goes half of the way
        changes['threshold' + n] = clamp(Math.round((down === p()['range' + n] < 0 ? loud - half : quiet + half) * 2) / 2, -80, 0);
      }
      const many = Object.keys(changes).length;
      if (many) put(changes, 'learn' + performance.now());
      host.say(many ? `Set the threshold of ${many === 1 ? 'one band' : `${many} bands`} to what was just heard. Undo brings the old ones back.` : 'The bands were too quiet, or have no range to work with.');
    }

    function sync() {
      if (!there().includes(pick) && there().length) pick = there()[0];
      const is = some(), sources = {band: ends(pick)};
      marks.place(); solo.place();
      for (const c of [preset, key, phase, mode, way, ...own, ...all, ...Object.values(menus)]) c.sync();
      quality.hidden = !effect.linear; if (effect.linear) quality.value = effect.linear;
      menus.steep.hidden = !effect.linear && p()[mine('hears')] === 'band' && sources.band[0] <= LOW && sources.band[1] >= HIGH;
      const on = p()[mine('on')] === 'on';
      power.textContent = on ? 'On' : 'Off'; power.setAttribute('aria-pressed', on); power.setAttribute('aria-label', `Band ${pick} is ${on ? 'on' : 'off'}`);
      hear.setAttribute('aria-pressed', listening === (own_() ? 'band' : 'key')); hear.setAttribute('aria-label', own_() ? `Listen to band ${pick}` : `Listen to what band ${pick} reacts to`); away.setAttribute('aria-label', `Remove band ${pick}`);
      for (const x of [mode, way, ...Object.values(menus), power, hear, away, ...own]) x.toggleAttribute('inert', !is);
      chips.forEach((c, i) => { const n = i + 1, has = there().includes(n); c.firstChild.textContent = has ? n : '+'; c.classList.toggle('off', !has || p()['on' + n] !== 'on'); c.classList.toggle('empty', !has); c.classList.toggle('picked', is && n === pick); c.setAttribute('aria-pressed', is && n === pick); c.setAttribute('aria-label', has ? `Band ${n}` : 'Add a band'); });
      list.forEach((t, i) => { if (t.n) { nodes[i].classList.toggle('off', p()['on' + t.n] === 'off'); nodes[i].classList.toggle('picked', t.n === pick && !t.ring && !t.cap); } });
      el.classList.toggle('bypassed', !effect.on);
    }

    // ---------- drawing
    let held = {}, drawn = '', at_ = null, rest = null, only = {};
    function frame() {
      if (finding) listenIn();
      const k = devicePixelRatio, W = plot.clientWidth, H = plot.clientHeight;
      if (!W || !H) return;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); solo.place(); }
      const g = canvas.getContext('2d'), w = Math.round(W * F), base = Math.round(BASE * H), bands = there(), P = p(), bright = effect.on ? 1 : .35;
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);
      const now = [0], still = [0], far = [0];
      for (const n of bands) { const on = P['on' + n] === 'on', m = on ? effect.moving(n) : 0; held[n] = m; now[n] = on ? P['gain' + n] + m : 0; still[n] = on ? P['gain' + n] : 0; far[n] = on ? P['gain' + n] + P['range' + n] * P.amount : 0; }
      g.globalAlpha = bright;
      g.save(); g.beginPath(); g.rect(0, 0, w, H); g.clip();
      // the bands
      for (const n of bands) {
        const [low, high] = ends(n), a = low <= LOW ? 0 : xOf(low) * w, b = high >= HIGH ? w : xOf(high) * w;
        g.fillStyle = HUES[n - 1] + (P['on' + n] === 'on' ? n === pick ? '2b' : '14' : '08'); g.fillRect(a, 0, b - a, base);
      }
      DAW.pictureSpectrum(g, effect.came.node, w, base, '#8f8aa84d'); DAW.pictureSpectrum(g, effect.look.node, w, base, '#ffffff24');
      const lines = [50, 100, 200, 500, 1000, 2000, 5000, 10000];
      for (const f of lines) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(xOf(f) * w), 0, 1, base); }
      for (const x of [-1, -.5, 0, .5, 1]) { const y = Math.round(yOf(x * view.range) * H); g.fillStyle = x ? '#ffffff14' : '#ffffff50'; g.fillRect(0, y, w, 1); if (Math.abs(x) === .5) label(g, `${x > 0 ? '+' : '−'}${view.range / 2}`, 5, y - 4, INK); }
      // how far each may go, and where it is
      const step = 3, path = gains => { const out = []; for (let i = 0; i * step <= w + step; i++) out.push([i * step, yOf(at_(gains, i)) * H]); return out; }, draw = pts => { for (const [x, y] of pts) g.lineTo(x, y); };
      const key = [w, H, view.range, JSON.stringify(P)].join();
      if (key !== drawn) { // only when something was turned
        drawn = key;
        at_ = effect.curve(Array.from({length: Math.floor(w / step) + 2}, (_, i) => fOf(i * step / w))); rest = path(still);
        only = Object.fromEntries(bands.map(n => [n, path(still.map((v, i) => i === n ? far[n] : v))]));
      }
      for (const n of bands) {
        if (P['on' + n] !== 'on') continue;
        g.fillStyle = HUES[n - 1] + (n === pick ? '55' : '2e'); g.beginPath(); draw(only[n]); draw([...rest].reverse()); g.closePath(); g.fill();
      }
      g.strokeStyle = '#ffffff80'; g.lineWidth = 1.2; g.setLineDash([4, 4]); g.beginPath(); draw(rest); g.stroke(); g.setLineDash([]);
      g.strokeStyle = '#fff'; g.lineWidth = 2.5; g.lineJoin = 'round'; g.beginPath(); draw(path(now)); g.stroke();
      for (const n of bands) {
        const x = middle(n) * w, y = yOf(P['gain' + n]) * H, to = yOf(P['gain' + n] + P['range' + n]) * H;
        g.fillStyle = HUES[n - 1] + '80'; g.fillRect(x - 1, Math.min(y, to), 2, Math.abs(to - y));
        if (Math.abs(held[n]) > .05) { const e = yOf(now[n]) * H; g.fillStyle = HUES[n - 1]; g.fillRect(x - 3, Math.min(y, e), 6, Math.abs(e - y)); }
        const [low, high] = ends(n), wide = (xOf(high) - xOf(low)) * w;
        if (wide > 44 && P['on' + n] === 'on') label(g, say(held[n]), x, Math.max(y, to) > base - 36 ? Math.max(34, Math.min(y, to) - 18) : base - 19, n === pick ? '#fff' : HUES[n - 1], 'center');
      }
      // edges
      g.fillStyle = '#ffffff30'; g.fillRect(0, base, w, 1); g.fillStyle = '#ffffff1c'; g.fillRect(0, RAIL * H - 1, w, 2);
      for (const n of bands) {
        const [low, high] = ends(n), a = xOf(low) * w, b = xOf(high) * w, hue = HUES[n - 1];
        g.fillStyle = hue; g.fillRect(a, RAIL * H - 1.5, b - a, 3); g.fillStyle = hue + '90';
        if (low > LOW) g.fillRect(Math.round(a), 0, 1, RAIL * H); if (high < HIGH) g.fillRect(Math.round(b), 0, 1, RAIL * H);
      }
      for (const f of lines) label(g, f >= 1000 ? f / 1000 + 'k' : f, xOf(f) * w + 4, base - 5, INK);
      if (some() && P[mine('hears')] !== 'band') { const [a, b] = [P[mine('from')], P[mine('to')]].sort((x, y) => x - y).map(f => xOf(f) * w), y = (BASE - .05) * H; g.fillStyle = '#ffffffa0'; g.fillRect(a, y - 1, b - a, 2); label(g, 'Reacts to', (a + b) / 2, y - 7, '#fff', 'center'); }
      if (!bands.length) label(g, 'Double-click to make a band', w / 2, H * .3, '#fff', 'center');
      g.restore();
      // ---------- the rule
      g.fillStyle = '#ffffff0b'; g.fillRect(w, 0, W - w, H); g.fillStyle = '#ffffff30'; g.fillRect(w, 0, 1, H);
      if (some()) {
        const n = pick, hue = HUES[n - 1], law = P['on' + n] === 'on' ? C.law(P, n) : null, fixed = P['gain' + n], out = L => L + fixed + (law?.out(L) ?? 0), X = db => inX(db) * W, Y = db => inY(db) * H, L = effect.level(n);
        g.save(); g.beginPath(); g.rect(X(SOFT), Y(0), X(0) - X(SOFT), Y(SOFT) - Y(0)); g.clip();
        for (const db of [-60, -40, -20]) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(X(db)), 0, 1, H); g.fillRect(w, Math.round(Y(db)), W, 1); }
        g.strokeStyle = '#ffffff50'; g.lineWidth = 1; g.beginPath(); g.moveTo(X(SOFT), Y(SOFT)); g.lineTo(X(0), Y(0)); g.stroke();
        if (L > SOFT) { g.fillStyle = hue + '30'; g.fillRect(X(SOFT), 0, X(L) - X(SOFT), H); }
        g.fillStyle = hue + '55'; g.beginPath(); for (let db = SOFT; db <= 0; db++) g.lineTo(X(db), Y(out(db))); g.lineTo(X(0), Y(0)); g.lineTo(X(SOFT), Y(SOFT)); g.closePath(); g.fill();
        g.strokeStyle = '#fff'; g.lineWidth = 2.5; g.beginPath(); for (let db = SOFT; db <= 0; db += .5) g.lineTo(X(db), Y(out(db))); g.stroke();
        g.fillStyle = '#ffffff70'; g.fillRect(Math.round(X(P['threshold' + n])), Y(P['threshold' + n]), 1, H);
        if (L > SOFT) { g.fillStyle = hue; g.beginPath(); g.arc(X(L), Y(L + fixed + held[n]), 5, 0, 7); g.fill(); }
        g.restore();
        g.strokeStyle = '#ffffff30'; g.lineWidth = 1; g.strokeRect(X(SOFT) + .5, Y(0) + .5, X(0) - X(SOFT), Y(SOFT) - Y(0));
        for (const db of [-60, -40, -20]) label(g, String(db).replace('-', '−'), X(db), H - 8, INK, 'center');
        const names = {compress: {down: 'Loud parts down', up: 'Quiet parts up'}, expand: {down: 'Quiet parts down', up: 'Loud parts up'}};
        label(g, `Band ${n}: ${names[P['mode' + n]][P['range' + n] > 0 ? 'up' : 'down']}`, X(SOFT) + 6, Y(0) + 16, hue);
      }
      g.globalAlpha = 1;
    }

    sync(); told();
    return {el, sync, frame, close() { finding = null; if (effect.listening) effect.listen(0); }};
  };
}
