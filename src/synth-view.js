'use strict';
/* The pictures of the two synths, in the Sound panel beside the knobs: Graph (points to drag on the filter and the envelopes, and
   harmonics to draw), Routing (the patch bay) and Modules (step sequencers and macro knobs). See routing.js for what cables are. */
{
  const {h, clamp, toPos, toVal, pictureLabel: label} = DAW, R = DAW.Routing, H = DAW.Harmonics, INK = '#c9c7d4', QUIET = '#ffffff17';
  const HUE = {a: '#6fd3ff', b: '#ff9a8f', sub: '#d9a2ff', filter: '#ffd84d', env: '#ffa552', level: '#ffd84d'};
  const VIEWS = [['graph', 'Graph'], ['knobs', 'Knobs'], ['routing', 'Routing'], ['modules', 'Modules']];
  const CABLE = {lfo1: '#6fd3ff', lfo2: '#74e0a8', env2: '#ffa552', env1: '#ffd84d', velocity: '#ff9a8f', key: '#d9a2ff', random: '#d5d3de', oscB: '#b8ea6a', m1: '#ff7bc5', m2: '#8fa8ff', m3: '#5fe0e0', m4: '#f0c3a0'};
  const SHORT = {env2: 'Env 2', env1: 'Vol env', oscB: 'Osc B', width: 'Width', resonance: 'Reso', pitchB: 'Pitch B', lfo1: 'LFO 1 rate', bright: 'Bright'};
  const fit = c => {
    const r = devicePixelRatio, w = Math.round(c.clientWidth * r), t = Math.round(c.clientHeight * r);
    if (c.width !== w || c.height !== t) { c.width = w; c.height = t; }
    const g = c.getContext('2d'); g.setTransform(r, 0, 0, r, 0, 0); g.clearRect(0, 0, w, t);
    return [g, c.clientWidth, c.clientHeight];
  };
  const find = (s, id) => s.constructor.schema.find(p => p.id === id), show = (s, id) => DAW.format(find(s, id), s.get(id));
  /* The module sources that a sound has, with a name each: [['m1', 'Steps 1'], ...]. */
  const modules = s => R.MODULES.filter(m => s.get(m + 'Kind')).map((m, _, all) => { const kind = s.get(m + 'Kind'); return [m, `${kind === 'steps' ? 'Steps' : 'Knob'} ${all.filter(x => s.get(x + 'Kind') === kind).indexOf(m) + 1}`]; });
  const sourcesOf = s => [...s.constructor.SOURCES, ...modules(s)];

  /* A sound as DAW.points wants it. A preset gives it new params, so they are looked up each time. */
  const settings = s => ({constructor: s.constructor, get params() { return s.params; }, set: (id, v) => s.set(id, v)});

  /* A picture: a canvas that is drawn again when something changes. `parts` go on top of it. */
  const picture = (name, draw, ...parts) => {
    const canvas = h('canvas', {'aria-hidden': 'true'}), el = h('div', {className: 'plot', role: 'group', 'aria-label': name}, canvas, parts.flat());
    el.draw = () => { if (el.clientWidth) draw(...fit(canvas)); };
    return el;
  };
  const block = (name, wide, tools, ...body) => { const el = h('section', {className: 'group pic', role: 'group', 'aria-label': name}, h('div', {className: 'top'}, h('h3', {}, name), h('div', {className: 'tools-row'}, tools)), body); el.style.flexGrow = wide; return el; };

  /* Levels in a row, drawn with the pointer. `at(i)` and `put([[i, height], ...])` deal in heights from 0 to 1. `words(i)` says one of them. */
  function drawable(plot, {count, at, put, words, inset = [0, 0], step = .02}) {
    let last = null, now = 0;
    plot.tabIndex = 0; plot.classList.add('drawn');
    const spot = e => { const r = plot.getBoundingClientRect(), n = count(), high = r.height - inset[0] - inset[1]; return [clamp(Math.floor((e.clientX - r.left) / r.width * n), 0, n - 1), clamp(1 - (e.clientY - r.top - inset[0]) / high, 0, 1)]; };
    plot.addEventListener('pointerdown', e => {
      if (e.button || e.target.closest('.band')) return;
      plot.setPointerCapture(e.pointerId);
      last = spot(e); now = last[0];
      put([last]);
    });
    plot.addEventListener('pointermove', e => {
      if (!last) return;
      const [i, v] = spot(e), [j, u] = last, all = [];
      if (i === j) all.push([i, v]); else for (let k = j + Math.sign(i - j); ; k += Math.sign(i - j)) { all.push([k, u + (v - u) * (k - j) / (i - j)]); if (k === i) break; } // also what a quick stroke jumped over
      last = [i, v]; now = i;
      put(all);
    });
    for (const n of ['pointerup', 'pointercancel']) plot.addEventListener(n, () => { last = null; });
    const say = () => { plot.setAttribute('aria-label', words(now)); plot.picked = now; };
    plot.setAttribute('role', 'slider');
    plot.addEventListener('focus', say);
    plot.addEventListener('keydown', e => {
      const d = {ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, 1], ArrowDown: [0, -1]}[e.key];
      if (!d || e.target !== plot || e.metaKey || e.ctrlKey) return;
      e.preventDefault(); e.stopPropagation();
      now = clamp(now + d[0], 0, count() - 1);
      if (d[1]) put([[now, clamp(at(now) + d[1] * (typeof step === 'function' ? step() : step), 0, 1)]]);
      say(); plot.draw();
    });
  }

  // ---------- an envelope: each stage as wide as its knob is turned
  function envelope(s, host, name, ids, hue) {
    const [a, d, u, r] = ids, wide = [.27, .29, .1, .29], left = .025, top = .13, floor = .76;
    const x = id => toPos(find(s, id), s.get(id)), y = v => floor - v * (floor - top);
    const xa = () => left + x(a) * wide[0], xd = () => xa() + .015 + x(d) * wide[1], xs = () => xd() + wide[2], xr = () => xs() + .015 + x(r) * wide[3];
    const back = (id, v) => toVal(find(s, id), v);
    const plot = picture(name, (g, W, T) => {
      const X = [left, xa(), xd(), xs(), xr()].map(v => v * W), sus = s.get(u), Y = v => y(v) * T;
      g.fillStyle = QUIET; g.fillRect(0, Math.round(Y(0)), W, 1); g.fillRect(0, Math.round(Y(1)), W, 1);
      const line = () => {
        g.beginPath(); g.moveTo(X[0], Y(0)); g.lineTo(X[1], Y(1));
        for (let i = 1; i <= 24; i++) { const k = i / 24; g.lineTo(X[1] + (X[2] - X[1]) * k, Y(sus + (1 - sus) * (Math.exp(-4 * k) - Math.exp(-4) * k))); }
        g.lineTo(X[3], Y(sus));
        for (let i = 1; i <= 24; i++) { const k = i / 24; g.lineTo(X[3] + (X[4] - X[3]) * k, Y(sus * (Math.exp(-5 * k) - Math.exp(-5) * k))); }
      };
      line(); g.lineTo(X[0], Y(0)); g.fillStyle = hue + '2e'; g.fill(); line(); g.strokeStyle = hue; g.lineWidth = 2.2; g.lineJoin = 'round'; g.stroke();
      g.font = `600 11.5px ${DAW.FONT}`; g.fillStyle = INK;
      ids.forEach((id, i) => { g.textAlign = ['left', 'left', 'left', 'right'][i]; g.fillText(`${'ADSR'[i]} ${show(s, id)}`, [.025, .27, .53, .975][i] * W, T - 6); }); g.textAlign = 'left';
    });
    const marks = DAW.points(settings(s), host, plot, host.changed, [
      {name: `${name}, attack`, hue, keys: () => [a, null], at: () => [xa(), y(1)], to: v => ({[a]: back(a, (v - left) / wide[0])})},
      {name: `${name}, decay and sustain`, hue, keys: () => [d, u], at: () => [xd(), y(s.get(u))], to: (v, w) => ({[d]: back(d, (v - xa() - .015) / wide[1]), [u]: (floor - w) / (floor - top)})},
      {name: `${name}, release`, hue, keys: () => [r, null], at: () => [xr(), y(0)], to: v => ({[r]: back(r, (v - xs() - .015) / wide[3])})}
    ]);
    plot.sync = () => { marks.place(); plot.draw(); };
    return plot;
  }

  // ---------- Subtractive: the harmonics of the waves, and what the filter leaves of them
  const LOW = 25, SPAN = Math.log(20000 / LOW), xOf = f => Math.log(f / LOW) / SPAN, fOf = x => LOW * Math.exp(clamp(x, 0, 1) * SPAN), MIDDLE = 261.63;
  const PARTIAL = {sine: n => n === 1 ? 1 : 0, triangle: n => n % 2 ? .81 / n ** 2 : 0, sawtooth: n => .45 / n, square: n => n % 2 ? .64 / n : 0, pulse: (n, w) => .7 / n * Math.abs(Math.sin(n * Math.PI * w))};
  const bins = new Float32Array(2048);
  function filterCurve(p, f, slope) {
    if (p.filterType === 'off') return 0;
    const x = f / p.cutoff, band = p.filterType === 'bandpass', side = p.filterType === 'highpass' ? 40 * Math.log10(x) : 0;
    const stage = db => side - 10 * Math.log10((1 - x * x) ** 2 + (x / 10 ** (db / 20)) ** 2), pass = q => 20 * Math.log10(x / q) - 10 * Math.log10((1 - x * x) ** 2 + (x / q) ** 2);
    return band ? pass(.5 + p.resonance * .5) + (slope === 24 ? pass(.7) : 0) : slope === 24 ? stage(p.resonance + 2.33) + stage(-5.33) : stage(p.resonance);
  }
  function filterPlot(s, host) {
    const TOP = 27, BOTTOM = -57, yOf = db => clamp((TOP - db) / (TOP - BOTTOM), 0, 1.05), peak = () => .5 - s.get('resonance') / 24 * .36, FOOT = .8;
    const plot = picture('Waves and filter', (g, W, T) => {
      const p = s.params, slope = s.get('slope'), bend = f => filterCurve(p, f, slope), base = yOf(BOTTOM) * T;
      g.font = `500 11px ${DAW.FONT}`;
      for (const f of [50, 100, 200, 500, 1000, 2000, 5000, 10000]) { const x = xOf(f) * W; g.fillStyle = QUIET; g.fillRect(Math.round(x), 0, 1, T); g.fillStyle = INK; g.fillText(f < 1000 ? f : f / 1000 + 'k', x + 4, T - 5); }
      if (s.look && s.voices.size) { // what is sounding now
        const n = s.look.frequencyBinCount, hz = s.ctx.sampleRate / 2 / n;
        s.look.getFloatFrequencyData(bins);
        g.beginPath(); g.moveTo(0, T);
        for (let x = 0; x <= W; x += 2) { const a = fOf(x / W) / hz, b = Math.max(a + 1, fOf((x + 2) / W) / hz); let db = -200; for (let j = Math.floor(a); j < Math.min(n, b); j++) db = Math.max(db, bins[j]); g.lineTo(x, Math.min(T, yOf(db + 3 * Math.log2(Math.max(fOf(x / W), 60) / 250) + 22) * T)); }
        g.lineTo(W, T); g.fillStyle = '#ffffff1f'; g.fill();
      }
      const draw = (hue, shape, width, level, ratio) => {
        if (level <= .001) return;
        for (let n = 1; n <= 80; n++) {
          const f = MIDDLE * ratio * n, v = level * PARTIAL[shape](n, width);
          if (f > 20000) break;
          if (v < 1e-4) continue;
          const db = 20 * Math.log10(v), x = Math.round(xOf(f) * W), thick = n < 6 ? 3 : n < 20 ? 2 : 1.2;
          if (x < 0) continue;
          g.fillStyle = hue + '38'; g.fillRect(x, yOf(db) * T, thick, Math.max(0, base - yOf(db) * T));
          const y = yOf(db + bend(f)) * T; g.fillStyle = hue; if (y < base) g.fillRect(x, y, thick, base - y);
        }
      };
      if (s.get('noise') > 0) { g.beginPath(); g.moveTo(0, base); for (let x = 0; x <= W; x += 3) g.lineTo(x, Math.min(base, yOf(20 * Math.log10(s.get('noise')) - 26 + bend(fOf(x / W))) * T)); g.lineTo(W, base); g.fillStyle = '#ffffff2b'; g.fill(); }
      const ratio = k => 2 ** (p[`osc${k}Oct`] + p[`osc${k}Semi`] / 12);
      draw(HUE.a, p.oscAShape, p.oscAWidth, p.oscALevel, ratio('A')); draw(HUE.b, p.oscBShape, p.oscBWidth, p.oscBLevel, ratio('B')); draw(HUE.sub, 'sine', .5, p.sub, .5);
      if (p.filterType !== 'off') {
        const line = by => { g.beginPath(); for (let x = 0; x <= W; x += 2) g.lineTo(x, clamp(yOf(filterCurve({...p, cutoff: clamp(p.cutoff * by, 10, 24000)}, fOf(x / W), slope)), -.1, 1.1) * T); };
        if (Math.abs(p.fAmount) > .02) { line(2 ** p.fAmount); g.strokeStyle = HUE.env + '90'; g.setLineDash([4, 4]); g.lineWidth = 1.6; g.stroke(); g.setLineDash([]); g.fillStyle = HUE.env + '80'; const a = xOf(p.cutoff) * W, b = clamp(xOf(p.cutoff * 2 ** p.fAmount), 0, 1) * W; g.fillRect(Math.min(a, b), FOOT * T - 1, Math.abs(b - a), 2); }
        line(1); g.strokeStyle = HUE.filter; g.lineWidth = 2.4; g.stroke();
        const x = xOf(p.cutoff) * W, right = x > W * .62;
        label(g, `${show(s, 'cutoff')}, ${show(s, 'resonance')}`, x + (right ? -15 : 15), peak() * T - 11, HUE.filter, right ? 'right' : 'left');
        const e = clamp(xOf(p.cutoff * 2 ** p.fAmount), .01, .99) * W, side = e > W * .7;
        label(g, `Env ${show(s, 'fAmount')}`, e + (side ? -14 : 14), FOOT * T - 8, HUE.env, side ? 'right' : 'left');
      }
      let x = 10; for (const [name, hue, on] of [['A', HUE.a, p.oscALevel], ['B', HUE.b, p.oscBLevel], ['Sub', HUE.sub, p.sub]]) if (on > 0) { label(g, name, x, 18, hue); x += 22; }
    });
    const marks = DAW.points(settings(s), host, plot, host.changed, [
      {name: 'Envelope on the filter', hue: HUE.env, ring: true, keys: () => ['fAmount', null], at: () => [xOf(s.get('cutoff') * 2 ** s.get('fAmount')), FOOT], to: x => ({fAmount: Math.log2(LOW * Math.exp(x * SPAN) / s.get('cutoff'))})},
      {name: 'Filter', hue: HUE.filter, keys: () => ['cutoff', 'resonance'], at: () => [xOf(s.get('cutoff')), peak()], to: (x, y) => ({cutoff: fOf(x), resonance: (.5 - y) / .36 * 24})}
    ]);
    plot.sync = () => { marks.place(); plot.draw(); };
    plot.live = true;
    return plot;
  }

  // ---------- Additive: harmonics to draw, and the way from Tone A to Tone B
  const DEEP = 54, heightOf = v => v > 0 ? clamp(1 + 20 * Math.log10(v) / DEEP, 0, 1) : 0, levelOf = y => y < .012 ? 0 : 10 ** ((y - 1) * DEEP / 20);
  function harmonicPlot(s, host, state) {
    const id = () => state.tone === 'B' ? 'toneB' : 'toneA', HEAD = 24, FOOT = 40, RAIL = [.12, .88];
    const plot = picture('Harmonics', (g, W, T) => {
      const n = H.COUNT, w = W / n, high = T - HEAD - FOOT, mine = H.read(s.get(id())), other = H.read(s.get(id() === 'toneA' ? 'toneB' : 'toneA')), hue = state.tone === 'B' ? HUE.b : HUE.a, that = state.tone === 'B' ? HUE.a : HUE.b, count = s.get('partials');
      const {mix} = H.spectrum({...s.params}), top = Math.max(...mix) || 1;
      for (let i = 0; i < n; i++) {
        const x = i * w, y = HEAD + high * (1 - heightOf(mine[i])), out = i >= count;
        g.fillStyle = i % 2 ? '#ffffff08' : '#ffffff10'; g.fillRect(x, HEAD, w, high);
        g.fillStyle = out ? hue + '40' : hue; g.fillRect(x + 1.5, y, w - 3, HEAD + high - y);
        if (other[i] > 0) { g.fillStyle = out ? that + '40' : that; g.fillRect(x + 1.5, HEAD + high * (1 - heightOf(other[i])) - 1, w - 3, 2); }
        if (document.activeElement === plot && plot.matches(':focus-visible') && plot.picked === i) { g.strokeStyle = '#fff'; g.lineWidth = 1.5; g.strokeRect(x + .75, HEAD + .75, w - 1.5, high - 1.5); }
        if (w > 17 || i % 4 === 3 || !i) { g.font = `500 10.5px ${DAW.FONT}`; g.textAlign = 'center'; g.fillStyle = out ? INK + '70' : INK; g.fillText(i + 1, x + w / 2, T - FOOT + 12); g.textAlign = 'left'; }
      }
      g.beginPath(); mix.forEach((v, i) => { const y = HEAD + high * (1 - heightOf(v / top)); g.lineTo(i * w, y); g.lineTo((i + 1) * w, y); }); // what sounds: morphed, tilted and cut off
      g.strokeStyle = '#fff'; g.lineWidth = 1.4; g.stroke();
      label(g, `Tone ${state.tone}`, 8, 16, hue); label(g, `Tone ${state.tone === 'A' ? 'B' : 'A'}`, 62, 16, that); label(g, 'What sounds', 116, 16, '#fff');
      const y = T - 13, [a, b] = RAIL.map(v => v * W);
      const shade = g.createLinearGradient(a, 0, b, 0); shade.addColorStop(0, HUE.a); shade.addColorStop(1, HUE.b); g.fillStyle = shade; g.fillRect(a, y - 1.5, b - a, 3);
      label(g, 'Tone A', a - 14, y + 4, HUE.a, 'right'); label(g, 'Tone B', b + 14, y + 4, HUE.b); label(g, `Morph ${show(s, 'morph')}`, W - 8, 16, INK, 'right');
    });
    drawable(plot, {count: () => H.COUNT, inset: [HEAD, FOOT], at: i => heightOf(H.read(s.get(id()))[i]), words: i => `Tone ${state.tone}, harmonic ${i + 1}: ${Math.round(H.read(s.get(id()))[i] * 100)}%`,
      put: list => { const v = [...H.read(s.get(id()))]; for (const [i, y] of list) v[i] = levelOf(y); s.set(id(), H.write(v)); host.changed(); }});
    const marks = DAW.points(settings(s), host, plot, host.changed, [
      {name: 'Morph', hue: '#fff', keys: () => ['morph', null], at: () => [RAIL[0] + s.get('morph') * (RAIL[1] - RAIL[0]), 1 - 13 / Math.max(plot.clientHeight, 60)], to: x => ({morph: (x - RAIL[0]) / (RAIL[1] - RAIL[0])})}
    ]);
    plot.sync = () => { marks.place(); plot.draw(); };
    return plot;
  }

  // ---------- the patch bay
  function patchBay(s, host) {
    const REACH = s.constructor.REACH, name = ([id, long]) => SHORT[id] ?? long, froms = sourcesOf(s), tos = REACH;
    const xs = (i, n) => (i + .5) / n, Y = [27, -27], hueOf = id => CABLE[id] ?? INK;
    const jack = (side, item, i, n) => {
      const el = h('button', {type: 'button', className: 'jack ' + side, 'data-id': item[0], 'aria-label': `${side === 'from' ? 'From' : 'To'} ${item[1]}`}, h('i'), h('span', {}, side === 'to' ? name(item) : SHORT[item[0]] && item[0] !== 'lfo1' ? SHORT[item[0]] : item[1]));
      el.style.left = xs(i, n) * 100 + '%'; el.style.width = 100 / n + '%';
      if (side === 'from') el.style.setProperty('--hue', hueOf(item[0]));
      return el;
    };
    const top = froms.map((x, i) => jack('from', x, i, froms.length)), low = tos.map((x, i) => jack('to', x, i, tos.length)), beads = new Map();
    let pull = null, chosen = null;
    const spot = (side, id) => { const list = side === 'from' ? froms : tos, i = list.findIndex(x => x[0] === id); return i < 0 ? null : [xs(i, list.length), side === 'from' ? Y[0] : Y[1]]; };
    const wire = (g, W, T, a, b, hue, wide, dash) => { // hangs a little, as a cable does
      const x1 = a[0] * W, y1 = a[1] < 0 ? T + a[1] : a[1], x2 = b[0] * W, y2 = b[1] < 0 ? T + b[1] : b[1], sag = Math.abs(y2 - y1) * .55;
      g.beginPath(); g.moveTo(x1, y1); g.bezierCurveTo(x1, y1 + sag, x2, y2 - sag * .7, x2, y2); g.strokeStyle = hue; g.lineWidth = wide; g.setLineDash(dash ?? []); g.lineCap = 'round'; g.stroke(); g.setLineDash([]); g.lineCap = 'butt';
    };
    const middle = (c, T, k = .5) => { const a = spot('from', c.from), b = spot('to', c.to), y1 = Y[0], y2 = T + Y[1], sag = (y2 - y1) * .55, q = 1 - k; return [a[0] * (q ** 3 + 3 * q * q * k) + b[0] * (3 * q * k * k + k ** 3), q ** 3 * y1 + 3 * q * q * k * (y1 + sag) + 3 * q * k * k * (y2 - sag * .7) + k ** 3 * y2]; };
    const amount = c => reading(s, c);
    const plot = picture('Patch bay', (g, W, T) => {
      for (const [from, to, id] of s.constructor.LINKS) { const v = s.get(id); if (v) { const a = spot('from', from), b = spot('to', to); if (a && b) wire(g, W, T, a, b, hueOf(from) + '80', 1.3, [2, 5]); } }
      const now = R.list(s.params);
      for (const c of now) { const a = spot('from', c.from), b = spot('to', c.to); if (!a || !b) continue; const lit = chosen === c.slot; wire(g, W, T, a, b, '#0009', 6.5 + Math.abs(c.amount) * 2); wire(g, W, T, a, b, hueOf(c.from) + (c.amount ? '' : '70'), (lit ? 3.4 : 2.2) + Math.abs(c.amount) * 2.2); }
      if (pull) { const near = pull.over ? spot(pull.side === 'from' ? 'to' : 'from', pull.over) : [pull.x / W, pull.y]; const a = spot(pull.side, pull.id); wire(g, W, T, ...(pull.side === 'from' ? [a, near] : [near, a]), pull.side === 'from' ? hueOf(pull.id) : '#fff', 3, [7, 5]); }
      else if (!now.length) label(g, 'Drag from a source to what it should move', W / 2, T / 2 + 4, INK, 'center');
      for (const c of now) if (chosen === c.slot && spot('from', c.from) && spot('to', c.to)) { const [x, y] = middle(c, T, place(c.slot, now)); label(g, amount(c), x * W + (x > .85 ? -15 : 15), y + 4, '#fff', x > .85 ? 'right' : 'left'); }
    }, top, low);
    const place = (slot, now) => .38 + .24 * (now.findIndex(c => c.slot === slot) % 4) / 3; // beads sit at different heights, so they don't hide each other
    plot.classList.add('bay');
    const connect = (from, to) => {
      const now = R.list(s.params), same = now.find(c => c.from === from && c.to === to), slot = same?.slot ?? R.SLOTS.find(c => !now.some(x => x.slot === c));
      if (!slot) { host.say(`A sound can have ${R.MOST} cables. Remove one first.`); return; }
      if (!same) { s.set(slot + 'Amt', from.startsWith('m') ? 1 : .4); s.set(slot + 'To', to); s.set(slot + 'From', from); }
      chosen = slot;
      host.changed(true);
    };
    const near = e => { const el = document.elementFromPoint(e.clientX, e.clientY)?.closest?.('.jack'); return el && plot.contains(el) && !el.classList.contains(pull.side) ? el.dataset.id : null; };
    plot.addEventListener('pointerdown', e => {
      const j = e.target.closest('.jack'), b = e.target.closest('.bead');
      if (e.button || (!j && !b)) return;
      e.preventDefault(); plot.setPointerCapture(e.pointerId);
      const r = plot.getBoundingClientRect();
      if (j) { j.focus({preventScroll: true}); pull = {side: j.classList.contains('from') ? 'from' : 'to', id: j.dataset.id, x: e.clientX - r.left, y: e.clientY - r.top}; plot.classList.add('pulling-' + pull.side); }
      else { b.focus({preventScroll: true}); chosen = b.dataset.slot; plot.held = {slot: chosen, y: e.clientY, v: s.get(chosen + 'Amt')}; }
      plot.draw();
    });
    plot.addEventListener('pointermove', e => {
      const r = plot.getBoundingClientRect(), d = plot.held;
      if (pull) { pull.x = e.clientX - r.left; pull.y = e.clientY - r.top; pull.over = near(e); for (const el of [...top, ...low]) el.classList.toggle('over', el.dataset.id === pull.over && !el.classList.contains(pull.side)); plot.draw(); }
      if (d) { d.v = clamp(d.v + (d.y - e.clientY) / (e.shiftKey ? 700 : 120), -1, 1); d.y = e.clientY; s.set(d.slot + 'Amt', Math.abs(d.v) < .02 ? 0 : +d.v.toFixed(3)); host.changed(); }
    });
    const drop = e => {
      const was = pull; plot.held = null;
      if (!was) return;
      const over = e.type === 'pointerup' ? near(e) : null;
      pull = null; plot.classList.remove('pulling-from', 'pulling-to'); for (const el of [...top, ...low]) el.classList.remove('over');
      if (over) connect(...(was.side === 'from' ? [was.id, over] : [over, was.id])); else plot.draw();
    };
    for (const n of ['pointerup', 'pointercancel']) plot.addEventListener(n, drop);
    plot.addEventListener('keydown', e => {
      const b = e.target.closest?.('.bead'), d = {ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1}[e.key];
      if (!b) return;
      if (d) { e.preventDefault(); e.stopPropagation(); s.set(b.dataset.slot + 'Amt', clamp(+(s.get(b.dataset.slot + 'Amt') + d * (e.shiftKey ? .005 : .03)).toFixed(3), -1, 1)); chosen = b.dataset.slot; host.changed(); }
      if (e.key === 'Backspace' || e.key === 'Delete') { e.preventDefault(); e.stopPropagation(); unplug(s, host, b.dataset.slot); }
    });
    plot.sync = () => {
      const now = R.list(s.params), T = plot.clientHeight;
      for (const [slot, el] of beads) if (!now.some(c => c.slot === slot)) { el.remove(); beads.delete(slot); }
      for (const c of now) {
        if (!spot('from', c.from) || !spot('to', c.to)) continue;
        let el = beads.get(c.slot);
        if (!el) { el = h('button', {type: 'button', className: 'band dot bead', 'data-slot': c.slot, onfocus: () => { chosen = c.slot; plot.draw(); }}); beads.set(c.slot, el); plot.append(el); }
        const [x, y] = middle(c, T, place(c.slot, now));
        el.style.left = x * 100 + '%'; el.style.top = y + 'px'; el.style.setProperty('--hue', hueOf(c.from));
        el.setAttribute('aria-label', `Cable from ${nameOf(froms, c.from)} to ${nameOf(tos, c.to)}: ${amount(c)}`);
      }
      const count = (key, id) => now.some(c => c[key] === id) || s.constructor.LINKS.some(l => l[key === 'from' ? 0 : 1] === id && s.get(l[2]));
      for (const el of top) el.classList.toggle('used', count('from', el.dataset.id));
      for (const el of low) el.classList.toggle('used', count('to', el.dataset.id));
      plot.draw();
    };
    return plot;
  }
  const nameOf = (list, id) => list.find(x => x[0] === id)?.[1] ?? id;
  /* What a cable's amount comes to: "±3 oct". */
  const reading = (s, c) => { const [, , span, unit] = s.constructor.REACH.find(r => r[0] === c.to) ?? [0, 0, 1, '%'], v = R.strength(c.amount) * span; return DAW.format({unit, bipolar: true}, v); };
  const unplug = (s, host, slot) => { s.set(slot + 'From', ''); s.set(slot + 'To', ''); s.set(slot + 'Amt', 0); host.changed(true); };
  /* The same cables as a list, for exact choices and for the keyboard. */
  function cableList(s, host) {
    const options = (list, now) => list.map(([id, text]) => h('option', {value: id, selected: id === now}, text)), froms = sourcesOf(s), syncs = [];
    const rows = R.list(s.params).map(c => {
      const {slot} = c, pick = (key, list, word) => h('select', {'aria-label': word, onchange: e => { s.set(slot + key, e.target.value); host.changed(true); }}, options(list, s.get(slot + key)));
      const slide = h('input', {type: 'range', min: -1, max: 1, step: .01, 'aria-label': 'Amount', oninput: () => { s.set(slot + 'Amt', Math.abs(slide.value) < .03 ? 0 : +slide.value); host.changed(); }, ondblclick: () => { s.set(slot + 'Amt', 0); host.changed(); }}), text = h('output');
      syncs.push(() => { slide.value = s.get(slot + 'Amt'); text.textContent = reading(s, {to: s.get(slot + 'To'), amount: s.get(slot + 'Amt')}); });
      const row = h('li', {}, h('i'), pick('From', froms, 'From'), pick('To', s.constructor.REACH, 'To'), slide, text, h('button', {type: 'button', className: 'icon-button', 'aria-label': 'Remove this cable', onclick: () => unplug(s, host, slot)}, DAW.icon('close')));
      row.style.setProperty('--hue', CABLE[c.from]);
      return row;
    });
    const own = s.constructor.LINKS.filter(l => s.get(l[2])).map(([from, to, id]) => h('li', {className: 'own'}, `${nameOf(froms, from)} to ${nameOf(s.constructor.REACH, to).toLowerCase()}: ${show(s, id)}`));
    const el = h('div', {className: 'cables'}, rows.length ? h('ul', {}, rows) : h('p', {}, 'No cables yet.'), own.length ? h('p', {className: 'small'}, 'Dotted lines are set with knobs:') : null, own.length ? h('ul', {className: 'owns'}, own) : null);
    el.sync = () => { for (const f of syncs) f(); };
    return el;
  }

  // ---------- modules
  const FIRST = {free: '0.9 -0.4 0.3 -0.8 0.6 -0.2 1 -0.6', notes: '0 0 0.5 0 0.2917 0 0.5 0.4167'};
  const clear = (s, m) => { for (const p of R.moduleSchema(m)) delete s.params[p.id]; };
  const FILLS = {
    'Flat': (i, n) => 0, 'Up': (i, n) => n < 2 ? 0 : i / (n - 1) * 2 - 1, 'Down': (i, n) => n < 2 ? 0 : 1 - i / (n - 1) * 2, 'Up and down': (i, n) => 1 - Math.abs(i / n * 2 - 1) * 2,
    'Off-beats': i => i % 4 === 2 ? 1 : -1, 'Every fourth': i => i % 4 ? -1 : 1, 'Three and three and two': i => [0, 3, 6].includes(i % 8) ? 1 : -1, 'Random': () => Math.random() * 2 - 1
  };
  function moduleCard(s, host, [m, name]) {
    const kind = s.get(m + 'Kind'), hue = CABLE[m], get = k => s.get(m + k), syncs = [], schema = k => R.moduleSchema(m).find(p => p.id === m + k);
    const put = (k, v) => { s.set(m + k, v); host.changed(); };
    const drop = h('button', {type: 'button', className: 'icon-button', 'aria-label': `Remove ${name}`, onclick: async () => { if (!await host.sure(name, kind === 'steps' ? 'Its pattern and its cables go too.' : 'Its cables go too.') || !s.get(m + 'Kind')) return; for (const c of R.list(s.params)) if (c.from === m) for (const [k, v] of [['From', ''], ['To', ''], ['Amt', 0]]) s.set(c.slot + k, v); s.params[m + 'Kind'] = ''; clear(s, m); s.apply(); host.changed(true); }}, DAW.icon('close'));
    /* What it moves: its first cable, set right here. More can be plugged in on the patch bay. */
    const mine = () => R.list(s.params).filter(c => c.from === m);
    const feed = h('select', {'aria-label': `${name} moves`, onchange: () => {
      const [first] = mine(), now = R.list(s.params), slot = first?.slot ?? R.SLOTS.find(c => !now.some(x => x.slot === c));
      if (!slot) { host.say(`A sound can have ${R.MOST} cables. Remove one first.`); host.changed(); return; }
      if (!feed.value) { unplug(s, host, slot); return; }
      if (!first) s.set(slot + 'Amt', 1); s.set(slot + 'To', feed.value); s.set(slot + 'From', m); host.changed(true);
    }}, h('option', {value: ''}, 'nothing yet'), s.constructor.REACH.map(([id, text]) => h('option', {value: id}, text)));
    const more = h('span'), strength = h('input', {type: 'range', min: -1, max: 1, step: .01, 'aria-label': `Amount of ${name}`, oninput: () => { const [c] = mine(); if (c) { s.set(c.slot + 'Amt', Math.abs(strength.value) < .03 ? 0 : +strength.value); host.changed(); } }}), text = h('output');
    syncs.push(() => { const all = mine(); feed.value = all[0]?.to ?? ''; strength.disabled = !all.length; strength.value = all[0]?.amount ?? 0; text.textContent = all.length ? reading(s, all[0]) : ''; more.textContent = all.length > 1 ? `and ${all.length - 1} more` : ''; });
    const feeds = h('div', {className: 'feeds'}, h('label', {}, h('span', {}, 'Moves'), feed), more, strength, text);
    if (kind === 'knob') {
      const knob = DAW.knob({...schema('Value'), label: name, short: name, group: 'Modules'}, () => get('Value'), v => put('Value', v));
      syncs.push(knob.sync);
      const el = h('section', {className: 'module small', role: 'group', 'aria-label': name}, h('div', {className: 'top'}, h('h3', {}, name), drop), h('div', {className: 'macro'}, knob, feeds));
      el.style.setProperty('--hue', hue); el.sync = () => { for (const f of syncs) f(); };
      return el;
    }
    const steps = () => R.levels(get('Steps')), snap = v => get('Snap') === 'notes' ? Math.round(v * R.OCTAVES) / R.OCTAVES : v;
    const say = v => get('Snap') === 'notes' ? DAW.format({unit: 'st', bipolar: true}, Math.round(v * R.OCTAVES)) : DAW.format({unit: '%', bipolar: true}, v);
    const plot = picture(name, (g, W, T) => {
      const all = steps(), n = all.length, w = W / n, Y = v => 6 + (1 - v) / 2 * (T - 12), shape = get('Shape'), at = where();
      if (get('Snap') === 'notes') for (let k = -24; k <= 24; k += 12) { g.fillStyle = k ? QUIET : '#ffffff45'; g.fillRect(0, Math.round(Y(k / 24)), W, 1); } else { g.fillStyle = '#ffffff45'; g.fillRect(0, Math.round(Y(0)), W, 1); }
      all.forEach((v, i) => {
        const x = i * w, on = at !== null && Math.floor(at) === i, [a, b] = {hold: [v, v], glide: [v, all[(i + 1) % n]], fall: [v, -1], rise: [-1, v]}[shape], ground = shape === 'fall' || shape === 'rise' ? -1 : 0;
        if (i % 4 === 0) { g.fillStyle = '#ffffff0c'; g.fillRect(x, 0, w, T); }
        if (on) { g.fillStyle = '#ffffff24'; g.fillRect(x, 0, w, T); }
        const line = () => { for (let k = 0; k <= 12; k++) { const q = k / 12; g.lineTo(x + 1.5 + (w - 3) * q, Y(a + (b - a) * (shape === 'fall' ? 1 - (1 - q) ** 3 : q))); } };
        g.beginPath(); g.moveTo(x + 1.5, Y(ground)); line(); g.lineTo(x + w - 1.5, Y(ground)); g.fillStyle = hue + (on ? '90' : '48'); g.fill();
        g.beginPath(); line(); g.strokeStyle = on ? '#fff' : hue; g.lineWidth = 2.6; g.stroke();
        if (document.activeElement === plot && plot.matches(':focus-visible') && plot.picked === i) { g.strokeStyle = '#fff'; g.lineWidth = 1.5; g.strokeRect(x + 1, 1, w - 2, T - 2); }
        if (w > 26 && get('Snap') === 'notes') { g.font = `600 11px ${DAW.FONT}`; g.textAlign = 'center'; label(g, say(v).replace(' st', ''), x + w / 2, v > .7 ? Y(v) + 16 : Y(v) - 6, '#fff', 'center'); }
      });
    });
    drawable(plot, {count: () => steps().length, inset: [6, 6], at: i => (steps()[i] + 1) / 2, step: () => get('Snap') === 'notes' ? 1 / R.OCTAVES / 2 : .02, words: i => `${name}, step ${i + 1} of ${steps().length}: ${say(steps()[i])}`,
      put: list => { const v = steps(); for (const [i, y] of list) { const x = y * 2 - 1; v[i] = snap(get('Snap') === 'free' && Math.abs(x) < .04 ? 0 : x); } put('Steps', R.text(v)); }});
    /* Where the sequencer is in what is heard, or null when nothing sounds. */
    const where = () => {
      const engine = DAW.engines.get(s.ctx), t = s.ctx.currentTime - (s.ctx.outputLatency || 0), voice = [...s.voices].at(-1), loop = s.rack.loop(m, s.params);
      if (!loop || (!voice && !engine.passes)) return null;
      return s.rack.place(loop, s.params, m, t, voice?.cables?.t ?? t);
    };
    const length = by => { const v = steps(), n = clamp(v.length + by, 1, R.LONGEST); while (v.length < n) v.push(v[v.length % steps().length]); put('Steps', R.text(v.slice(0, n))); };
    const count = h('output'), choice = k => { const c = DAW.choice({...schema(k), group: name}, () => get(k), v => { put(k, v); }); syncs.push(c.sync); return c; };
    syncs.push(() => { count.textContent = `${steps().length} steps`; });
    const note = h('select', {'aria-label': `${name}, length of a step`, onchange: () => put('Note', +note.value)}, R.NOTES.map(([text], i) => h('option', {value: i}, text)));
    syncs.push(() => { note.value = get('Note'); });
    const fill = h('select', {'aria-label': `${name}, fill in a pattern`, onchange: () => { const v = steps(); put('Steps', R.text(v.map((_, i) => snap(FILLS[fill.value](i, v.length))))); fill.value = ''; }}, h('option', {value: ''}, 'Fill in'), Object.keys(FILLS).map(k => h('option', {value: k}, k)));
    const el = h('section', {className: 'module', role: 'group', 'aria-label': name},
      h('div', {className: 'top'}, h('h3', {}, name), h('div', {className: 'tools-row'}, note, h('div', {className: 'step', role: 'group', 'aria-label': `${name}, number of steps`}, h('button', {type: 'button', 'aria-label': 'One step less', onclick: () => length(-1)}, '−'), count, h('button', {type: 'button', 'aria-label': 'One step more', onclick: () => length(1)}, '+')), fill), drop),
      plot, h('div', {className: 'under'}, choice('Shape'), choice('Snap'), choice('Run'), feeds));
    el.style.setProperty('--hue', hue);
    el.sync = () => { for (const f of syncs) f(); plot.draw(); };
    el.frame = () => { const w = where(), now = w === null ? null : Math.floor(w); if (now !== el.step) { el.step = now; plot.draw(); } };
    return el;
  }
  function moduleRack(s, host) {
    const have = modules(s), free = R.MODULES.find(m => !s.get(m + 'Kind'));
    const add = (kind, settings) => { clear(s, free); Object.assign(s.params, {[free + 'Kind']: kind, ...settings}); s.apply(); host.changed(true); };
    const cards = have.map(x => moduleCard(s, host, x));
    const offer = (title, text, act) => h('button', {type: 'button', onclick: act}, h('b', {}, title), have.length ? null : h('span', {}, text));
    const el = h('div', {className: 'rack' + (have.length ? '' : ' empty')}, cards, free ? h('div', {className: 'offers'},
      offer('Add a step sequencer', 'Up to 32 levels in time with the song. Send them to pitch, volume, or anything else that a cable reaches.', () => add('steps', {[free + 'Steps']: FIRST.free})),
      offer('Add a melody sequencer', 'The same, in semitones and sent to pitch: a held note plays a pattern.', () => { const now = R.list(s.params), slot = R.SLOTS.find(c => !now.some(x => x.slot === c)); add('steps', {[free + 'Steps']: FIRST.notes, [free + 'Snap']: 'notes', [free + 'Note']: 5, ...slot && {[slot + 'From']: free, [slot + 'To']: 'pitch', [slot + 'Amt']: 1}}); }),
      offer('Add a macro knob', 'One knob that moves several settings together.', () => add('knob', {}))) : null);
    el.sync = () => { for (const c of cards) c.sync(); };
    el.frame = () => { for (const c of cards) c.frame?.(); };
    return el;
  }

  // ---------- the panel
  class SynthView {
    /* `host` has changed() for after a change, say(text), and sure(name, lost), which asks before something is deleted. As with
       knobs, changes here are not undo steps. */
    constructor(host) {
      this.el = h('div', {className: 'synth-view'});
      this.tone = 'A';
      this.host = {...host, touch() {}, changed: anew => { host.changed(anew); if (anew) this.build(); else this.sync(); }};
      new ResizeObserver(() => this.sync()).observe(this.el);
    }
    show(source, view) {
      if (this.source !== source) { this.leave(); this.source = source; }
      this.view = view;
      this.build();
      return this.el;
    }
    /* Listens to the synth only while its graph is on show. */
    listen(on) {
      const s = this.source;
      if (!s || !!s.look === on) return;
      if (on) { s.look = s.ctx.createAnalyser(); s.look.fftSize = 4096; s.look.smoothingTimeConstant = .7; s.output.connect(s.look); } else { try { s.output.disconnect(s.look); } catch { /* the track let go of all of it when it got another source */ } s.look = null; }
    }
    leave() { this.listen(false); this.source = null; }
    build() {
      const s = this.source, {host} = this, choice = (id, more) => DAW.choice({...find(s, id), ...more}, () => s.get(id), v => { s.set(id, v); host.changed(); }), extras = [];
      const keep = el => { extras.push(el); return el; }, focus = document.activeElement?.closest?.('.synth-view') ? document.activeElement.getAttribute('aria-label') : null;
      /* An oscillator's shape. The second one is off until it has a level. */
      const wave = k => {
        const id = `osc${k}Shape`, level = `osc${k}Level`, el = h('select', {'aria-label': `Shape of oscillator ${k}`, onchange: () => { if (el.value) { s.set(id, el.value); if (!s.get(level)) s.set(level, .6); } else s.set(level, 0); host.changed(); }}, h('option', {value: ''}, `${k}: Off`), find(s, id).options.map(([v, text]) => h('option', {value: v}, `${k}: ${text}`)));
        el.sync = () => { el.value = s.get(level) > 0 ? s.get(id) : ''; };
        return keep(el);
      };
      this.parts = [];
      if (this.view === 'graph' && ['strings', 'sampler'].includes(s.constructor.type)) {
        const [parts, sections] = DAW[s.constructor.type === 'strings' ? 'stringGraph' : 'samplerGraph'](s, host, {picture, block, find, show, settings, envelope});
        this.parts = parts;
        this.el.replaceChildren(...sections);
      } else if (this.view === 'graph') {
        const sub = s.constructor.type === 'synth', tone = DAW.choice({id: 'tone', label: 'Tone', group: 'Harmonics', options: [['A', 'Tone A'], ['B', 'Tone B']]}, () => this.tone, v => { this.tone = v; this.sync(); });
        const from = sub ? null : h('select', {'aria-label': 'Start this tone from', onchange: () => { s.set(this.tone === 'B' ? 'toneB' : 'toneA', H.write(H.SHAPES[from.value])); from.value = ''; host.changed(); }}, h('option', {value: ''}, 'Start from'), Object.keys(H.SHAPES).map(k => h('option', {value: k}, k)));
        const main = sub ? filterPlot(s, host) : harmonicPlot(s, host, this), e2 = envelope(s, host, 'Envelope 2', ['fAttack', 'fDecay', 'fSustain', 'fRelease'], HUE.env), e1 = envelope(s, host, 'Volume envelope', ['attack', 'decay', 'sustain', 'release'], HUE.level);
        this.parts = [main, e2, e1];
        this.el.replaceChildren(block(sub ? 'Waves and filter' : 'Harmonics', sub ? 5 : 6, sub ? [wave('A'), wave('B'), keep(choice('filterType')), keep(choice('slope', {label: 'dB per octave'}))] : [keep(tone), from], main), block('Envelope 2', 2.6, null, e2), block('Volume envelope', 2.6, null, e1));
      } else if (this.view === 'routing') {
        const bay = patchBay(s, host), list = cableList(s, host);
        this.parts = [bay, list];
        this.el.replaceChildren(block('Patch bay', 5, null, bay), block('Cables', 2.5, null, list));
      } else { const rack = moduleRack(s, host); this.parts = [rack]; this.el.replaceChildren(rack); }
      this.parts.push(...extras);
      this.el.dataset.view = this.view;
      this.listen(this.view === 'graph' && s.constructor.type === 'synth');
      this.sync();
      if (focus) [...this.el.querySelectorAll('[aria-label]')].find(e => e.getAttribute('aria-label') === focus && e.tabIndex >= 0)?.focus({preventScroll: true});
    }
    sync() { if (this.source && this.el.isConnected) for (const p of this.parts) p.sync?.(); }
    frame() {
      if (!this.source || !this.el.isConnected) return;
      const loud = this.source.voices.size > 0;
      for (const p of this.parts) { p.frame?.(); if (p.live && (loud || this.loud)) p.draw(); }
      this.loud = loud;
    }
  }
  Object.assign(DAW, {SynthView, SYNTH_VIEWS: VIEWS});
}
