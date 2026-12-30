'use strict';
/* The editor for the Envelope Filter.
   - Left, by frequency: the sound, the filter as it is now, and faint where it is at rest and all the way. Rest and Peak are the two ends of its way; up and down is the resonance.
     The rail below is what it reacts to, between two edges. For Talk, a map of vowels takes the place of the curve.
   - Right on top, the last seconds: how loud it is, with a line for Start and one for Full, and in front how far the filter went.
   - Right below, either the envelope (Attack, Hold, Release, and how level becomes distance, with Bend and Dynamics) or the wave of Wobble. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', BRIGHT = '#fff', REST = '#74bdff', PEAK = '#ffd84d', PEDAL = '#ff9ad5', TIME = '#d9a2ff', EAR = '#55dcc7', FULL = '#ffa552', WAY = '#8fe3a4';
  const {xOf, fOf} = DAW.pictureScale, F = .56, RAIL = .9, BASE = .83; // of the picture: where the right part begins; the rail; the foot of the curve
  const X0 = F + .025, X1 = .982, MID = .8, U0 = .06, U1 = .42, L0 = .58, L1 = .92, FLOOR = -72, LISTEN = 5000, LOW = 20, HIGH = 20000, PACE = 2; // the right part, and where its lower half is split; its upper and lower half; the lowest level drawn; milliseconds; pixels a frame at 60 a second
  const HI = 27, DEEP = 57, yOf = v => .02 + clamp((HI - v) / DEEP, 0, 1) * (BASE - .02), minus = s => String(s).replace('-', '−');
  const PARTS = {attack: [.04, .26], hold: [0, .2], release: [.05, .36]}; // the least width of each, and how much more there is with the knob all the way up
  const V = [600, 2600, 220, 900], over = (v, a, b) => Math.log(v / a) / Math.log(b / a), under = (x, a, b) => a * (b / a) ** clamp(x, 0, 1); // the map of vowels
  const vx = f => F * (.06 + .88 * over(f, V[0], V[1])), vy = f => .1 + .66 * over(f, V[2], V[3]), fx = x => under((x / F - .06) / .88, V[0], V[1]), fy = y => under((y - .1) / .66, V[2], V[3]);

  DAW.effectViews.envelope = (effect, host) => {
    const C = effect.constructor, p = () => effect.params, schema = id => C.schema.find(s => s.id === id), label = DAW.pictureLabel, show = id => DAW.format(schema(id), p()[id]);
    const done = () => { host.changed(); sync(); }, put = (changes, key) => { host.touch(key); effect.change(changes); done(); };
    const talk = () => p().type === 'talk', byHand = () => p().mode === 'pedal', switched = () => !byHand() && p().mode !== 'follow', waving = () => byHand() || lower === 'wobble';
    let finding = null, lower = 'envelope', ear = 'low';

    // ---------- the points
    const below = .11; // how far below the way between two vowels the pedal is
    /* The height of Rest and Peak: on top of the curve, where the resonance puts it. */
    const RISE = {low: [-3, .62], high: [-3, .62], band: [2, .42], notch: [-3, .5], peak: [0, .55]}, level = () => { const [a, b] = RISE[p().type] ?? [0, 0]; return a + b * p().res; }, resOf = y => { const [a, b] = RISE[p().type]; return (HI - (y - .02) / (BASE - .02) * DEEP - a) / b; };
    const at = f => xOf(f) * F, wayX = t => at(p().rest * (p().open / p().rest) ** t), low = () => clamp(yOf(level()) + .13, 0, .76);
    const W_ = MID - .02 - X0, wide = id => { const [least, more] = PARTS[id]; return (least + more * DAW.toPos(schema(id), p()[id])) * W_; }, thin = (id, w) => DAW.toVal(schema(id), clamp((w / W_ - PARTS[id][0]) / PARTS[id][1], 0, 1));
    const ends = () => { const a = X0 + .03 * W_, b = a + wide('attack'), c = b + (switched() ? wide('hold') : .12 * W_); return [a, b, c, c + wide('release')]; }; // where it leaves rest, is all the way, turns back, is at rest
    const levelY = L => U0 + clamp(L / FLOOR, 0, 1) * (U1 - U0), levelOf = y => (y - U0) / (U1 - U0) * FLOOR, far = t => L1 - t * (L1 - L0);
    const B0 = MID + .015, B1 = X1, half = () => C.reach({...p()}, (p().start + Math.max(p().full, p().start + 3)) / 2);
    const speed = () => p().sync === 'tempo' ? 'note' : 'rate', S0 = X0 + .02, S1 = X1 - .02;
    const list = [
      {name: 'Rest', hue: REST, when: () => !talk(), keys: () => ['rest', 'res'], at: () => [at(p().rest), yOf(level())], to: (x, y) => ({rest: fOf(x / F), res: resOf(y)})},
      {name: 'Peak', hue: PEAK, when: () => !talk(), keys: () => ['open', 'res'], at: () => [at(p().open), yOf(level())], to: (x, y) => ({open: fOf(x / F), res: resOf(y)})},
      {name: 'Rest vowel', hue: REST, when: talk, keys: () => ['f2a', 'f1a'], turned: [false, true], at: () => [vx(p().f2a), vy(p().f1a)], to: (x, y) => ({f2a: fx(x), f1a: fy(y)})},
      {name: 'Peak vowel', hue: PEAK, when: talk, keys: () => ['f2b', 'f1b'], turned: [false, true], at: () => [vx(p().f2b), vy(p().f1b)], to: (x, y) => ({f2b: fx(x), f1b: fy(y)})},
      {name: 'Pedal', hue: PEDAL, when: byHand, keys: () => ['pedal', null], at: () => talk() ? [vx(p().f2a) + (vx(p().f2b) - vx(p().f2a)) * p().pedal, vy(p().f1a) + (vy(p().f1b) - vy(p().f1a)) * p().pedal + below] : [wayX(p().pedal), low()],
        to: (x, y) => { // along the way between the two ends
          if (!talk()) { const a = wayX(0), b = wayX(1); return Math.abs(b - a) < .004 ? {} : {pedal: (x - a) / (b - a)}; }
          const a = [vx(p().f2a), vy(p().f1a) * .4], b = [vx(p().f2b), vy(p().f1b) * .4], dx = b[0] - a[0], dy = b[1] - a[1], n = dx * dx + dy * dy;
          return n < 1e-5 ? {} : {pedal: ((x - a[0]) * dx + ((y - below) * .4 - a[1]) * dy) / n};
        }},
      {name: 'Start', hue: EAR, cls: 'level', when: () => !byHand(), keys: () => [null, 'start'], at: () => [X1 - .012, levelY(p().start)], to: (x, y) => { const L = levelOf(y); return {start: L, ...effect.uses('full') && L > p().full - 3 && {full: L + 3}}; }},
      {name: 'Full', hue: FULL, cls: 'level', when: () => effect.uses('full'), keys: () => [null, 'full'], at: () => [X1 - .045, levelY(p().full)], to: (x, y) => { const L = levelOf(y); return {full: L, ...L < p().start + 3 && {start: L - 3}}; }},
      {name: 'Attack', hue: TIME, when: () => !waving(), keys: () => ['attack', null], at: () => [ends()[1], L0], to: x => ({attack: thin('attack', x - ends()[0])})},
      {name: 'Hold', hue: TIME, when: () => !waving() && switched(), keys: () => ['hold', null], at: () => [ends()[2], L0], to: x => ({hold: thin('hold', x - ends()[1])})},
      {name: 'Release', hue: TIME, when: () => !waving(), keys: () => ['release', null], at: () => [ends()[3], L1], to: x => ({release: thin('release', x - ends()[2])})},
      {name: 'Dynamics', hue: FULL, cls: 'level', when: () => !waving() && switched(), keys: () => [null, 'dyn'], turned: [false, true], at: () => [B0 + .012, far(1 - p().dyn)], to: (x, y) => ({dyn: (y - L0) / (L1 - L0)})},
      {name: 'Bend', hue: WAY, when: () => !waving() && effect.uses('full'), keys: () => [null, 'bend'], at: () => [(B0 + B1) / 2, far(half())],
        to: (x, y) => { const t = clamp((L1 - y) / (L1 - L0), 0, 1), v = switched() ? 1 - (1 - t) / Math.max(.05, p().dyn) : t; return {bend: -Math.log(Math.log(clamp(v, .001, .999)) / Math.log(.5)) / Math.log(4)}; }},
      {name: 'Wobble', hue: PEDAL, when: waving, keys: () => [speed(), 'wobble'], at: () => [S0 + DAW.toPos(schema(speed()), p()[speed()]) * (S1 - S0), far(p().wobble)], to: (x, y) => ({[speed()]: DAW.toVal(schema(speed()), clamp((x - S0) / (S1 - S0), 0, 1)), wobble: (L1 - y) / (L1 - L0)})},
      {name: 'Reacts from', hue: EAR, ring: true, ear: 'low', when: () => !byHand(), keys: () => ['low', null], at: () => [at(p().low), RAIL], to: x => ({low: x <= .002 ? LOW : Math.min(fOf(x / F), p().high / 1.1)})},
      {name: 'Reacts up to', hue: EAR, ring: true, ear: 'high', when: () => !byHand(), keys: () => ['high', null], at: () => [at(p().high), RAIL], to: x => ({high: x >= F - .002 ? HIGH : Math.max(fOf(x / F), p().low * 1.1)})}
    ];

    // ---------- pieces
    const canvas = h('canvas', {role: 'img', 'aria-label': 'The filter by frequency, how far it went over the last seconds, and its envelope'}), plot = h('div', {className: 'plot'}, canvas);
    const marks = DAW.points(effect, host, plot, done, list), nodes = [...plot.querySelectorAll('.band')];
    list.forEach((t, i) => { if (t.cls) nodes[i].classList.add('cap'); });
    plot.addEventListener('focusin', e => { const t = list[nodes.indexOf(e.target)]; if (t?.ear) { ear = t.ear; solo.place(); } });
    const solo = DAW.soloMark(plot, {at: () => nodes[list.findIndex(t => t.ear === ear)], others: () => nodes, on: () => effect.listening, set: on => listen(on), name: () => 'what the filter reacts to',
      slide: (dx, key) => { const by = Math.exp(dx / plot.clientWidth / F * DAW.pictureScale.SPAN), {low, high} = p(), open = [low <= LOW, high >= HIGH], k = clamp(by, open[0] ? 0 : LOW / low, open[1] ? 1e9 : HIGH / high); if (!open[0] || !open[1]) put({...!open[0] && {low: Math.min(low * k, high / 1.1)}, ...!open[1] && {high: Math.max(high * k, low * 1.1)}}, key); }});
    const tabs = DAW.choice({id: 'lower', label: 'Shows', group: 'Shows', options: [['envelope', 'Envelope'], ['wobble', 'Wobble']]}, () => waving() ? 'wobble' : 'envelope', v => { lower = v; sync(); }), corner = h('div', {className: 'plot-tools lower'}, tabs);
    plot.append(corner);
    plot.addEventListener('wheel', e => { // over the filter: the pedal, or the resonance
      const r = plot.getBoundingClientRect(), x = (e.clientX - r.left) / r.width, by = (e.deltaY || e.deltaX) * (e.shiftKey ? .1 : 1);
      if (x > F) return;
      e.preventDefault();
      if (byHand()) put({pedal: clamp(p().pedal - by * .0015, 0, 1)}, 'wheel'); else put({res: clamp(p().res - by * .03, 0, 30)}, 'wheel');
    }, {passive: false});

    const listen = on => { effect.listen(on); sync(); };
    const button = (text, name, run, cls = 'toggle') => h('button', {type: 'button', className: cls, ...name && {'aria-label': name}, onclick: run}, text);
    const preset = DAW.presetChoice(effect, host, () => {
      sync();
      const group = C.presets.find(x => x[0] === effect.preset)?.[2];
      if (group === C.OTHER && !host.track(effect.key)) host.say(host.tracks().length ? 'Now choose the track it reacts to under Other track.' : 'This one needs another track to react to.');
      if (group === C.PEDAL && !p().wobble) host.say('Drag the pink point to play the pedal. With Write on, the moves are recorded while the song plays.');
    }), key = DAW.keyChoice(effect, host, ...C.reacts, () => sync());
    const pick = (id, options, key = id) => DAW.choice({...schema(id), group: 'Envelope Filter', ...options && {options}}, () => p()[id], v => put({[id]: v}, key + performance.now()));
    const type = h('select', {'aria-label': 'Filter type', onchange: () => { put({type: type.value}, 'type' + performance.now()); type.blur(); }}, schema('type').options.map(([v, text]) => h('option', {value: v}, text)));
    const slope = pick('slope'), mode = pick('mode'), link = pick('link', [['both', 'L+R'], ['apart', 'L, R apart']]), sync_ = pick('sync'), place = pick('place', [['before', 'Drive before'], ['after', 'After']]), shape = pick('shape');
    const learn = button('Set levels', 'Listen, and set Start and Full by how loud it is', () => { finding = finding ? null : {since: performance.now(), last: performance.now(), heard: 0, levels: []}; told(); }, 'toggle find');
    const knob = id => DAW.knob({...schema(id), label: schema(id).short ?? schema(id).label, group: 'Envelope Filter'}, () => p()[id], v => put({[id]: v}, id));
    const knobs = Object.fromEntries(['pedal', 'start', 'full', 'dyn', 'attack', 'hold', 'release', 'rest', 'open', 'res', 'drive', 'wobble', 'rate', 'note', 'spread', 'low', 'high', 'lowCut', 'mix', 'output'].map(id => [id, knob(id)]));
    const el = h('div', {className: 'eq multi gate enveloped'},
      h('div', {className: 'tools'}, preset, type, slope, key, learn),
      plot,
      h('div', {className: 'side'}, h('div', {className: 'row'}, mode), h('div', {className: 'multi-knobs'}, Object.values(knobs)), h('div', {className: 'row'}, link, place), h('div', {className: 'row'}, sync_, shape)));

    // ---------- listening to set the levels
    const told = () => { learn.setAttribute('aria-pressed', !!finding); learn.textContent = finding ? `Listening ${Math.min(99, Math.round(finding.heard / LISTEN * 100))}%` : 'Set levels'; };
    function listenIn(level) {
      const f = finding, t = performance.now(), ms = Math.min(100, t - f.last);
      f.last = t;
      if (level < -66 && !f.heard) { if (t - f.since > 8000) { finding = null; told(); host.say('Nothing to hear yet. Press Play first.'); } return; }
      f.heard += ms; f.levels.push(level); told();
      if (f.heard < LISTEN) return;
      finding = null; told();
      const all = f.levels.filter(L => L > -66).sort((a, b) => a - b), part = x => all[Math.floor((all.length - 1) * x)], full = Math.round(clamp(part(.94), -57, 6)), start = Math.round(clamp(switched() ? full - 14 : clamp(part(.2), full - 30, full - 10), -70, -3));
      put({start, full}, 'learn' + performance.now());
      host.say(switched() ? `It opens for anything over ${show('start')}, as loud as the music gets now.` : `The filter now moves between ${show('start')} and ${show('full')}, as loud as the music gets.`);
    }

    function sync() {
      if (byHand() && effect.listening) effect.listen(false);
      marks.place(); solo.place();
      for (const c of [preset, key, mode, slope, link, sync_, place, shape, tabs, ...Object.values(knobs)]) c.sync();
      type.value = p().type;
      for (const id in knobs) knobs[id].hidden = !effect.uses(id);
      corner.hidden = byHand(); learn.disabled = key.inert = byHand();
      el.classList.toggle('bypassed', !effect.on);
    }

    // ---------- drawing
    const wave = new Float32Array(2048), peak = node => { node.getFloatTimeDomainData(wave); let m = 0; for (const x of wave) m = Math.max(m, Math.abs(x)); return Math.max(FLOOR - 10, 20 * Math.log10(m + 1e-6)); };
    let past = [], since = performance.now(), still = 0;
    /* A curve is worked out again only for what has changed since. */
    const kept = {};
    const curve = (name, t, side, w, H) => {
      const id = [Math.round(t * 400), side, w, H, ...['type', 'slope', 'rest', 'open', 'res', 'spread', 'lowCut', 'mix', 'output', 'link', 'f1a', 'f2a', 'f1b', 'f2b'].map(k => p()[k])].join(), was = kept[name];
      if (was?.id === id) return was.path;
      const path = new Path2D();
      for (let x = 0; x <= w; x += 2) path.lineTo(x, yOf(effect.response(fOf(x / w), t, side)) * H);
      kept[name] = {id, path};
      return path;
    };
    function frame() {
      const k = devicePixelRatio, W = plot.clientWidth, H = plot.clientHeight, t = performance.now();
      if (!W || !H) return;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); solo.place(); }
      const g = canvas.getContext('2d'), w = Math.round(W * F), P = p(), bright = effect.on ? 1 : .35, two = effect.sides === 2, hand = byHand();
      const seen = peak(effect.level.node), where = effect.place(0), other = two ? effect.place(1) : where, mark = (x, y, r, hue) => { g.fillStyle = hue; g.beginPath(); g.arc(x, y, r, 0, 7); g.fill(); };
      if (finding) listenIn(seen);
      still = seen > FLOOR || Math.abs(where - (past.at(-1)?.[1] ?? 0)) > .002 ? 0 : still + 1;
      const steps = Math.min(8, Math.max(1, Math.round((t - since) / 1000 * 60))); since = t;
      if (still < 40) for (let i = 0; i < steps; i++) past.push([seen, where, other]);
      const x0 = X0 * W, x1 = X1 * W, cols = Math.ceil((x1 - x0) / PACE) + 1;
      if (past.length > cols) past.splice(0, past.length - cols);
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H); g.globalAlpha = bright;
      const text = (s, x, y, hue, align) => label(g, s, x, y, hue, align);

      // the filter
      const base = BASE * H;
      g.save(); g.beginPath(); g.rect(0, 0, w, base); g.clip();
      if (talk()) {
        for (const [f1, f2] of [[p().f1a, p().f2a], [p().f1b, p().f2b]]) { g.fillStyle = '#ffffff0a'; g.fillRect(0, vy(f1) * H, w, 1); g.fillRect(vx(f2) * W, 0, 1, H); }
        g.textAlign = 'center'; g.textBaseline = 'middle';
        for (const [name, f1, f2] of C.VOWELS) { g.font = `700 ${Math.round(clamp(H * .1, 16, 30))}px ${DAW.FONT}`; g.fillStyle = '#ffffff5c'; g.fillText(name, vx(f2) * W, vy(f1) * H); }
        g.textBaseline = 'alphabetic'; g.textAlign = 'left';
        const X = v => (vx(P.f2a) + (vx(P.f2b) - vx(P.f2a)) * v) * W, Y = v => (vy(P.f1a) + (vy(P.f1b) - vy(P.f1a)) * v) * H;
        g.strokeStyle = '#ffffff60'; g.lineWidth = 2; g.setLineDash([2, 5]); g.beginPath(); g.moveTo(X(0), Y(0)); g.lineTo(X(1), Y(1)); g.stroke(); g.setLineDash([]);
        if (hand) { g.strokeStyle = PEDAL + '90'; g.lineWidth = 4; g.lineCap = 'round'; g.beginPath(); g.moveTo(X(0), Y(0) + below * H); g.lineTo(X(1), Y(1) + below * H); g.stroke(); g.lineCap = 'butt'; }
        for (const v of two ? [where, other] : [where]) mark(X(v), Y(v), 6, WAY);
        text('Mouth open wide', 8, base - 8, INK); text('Nearly closed', 8, 16, INK); text('Tongue forward', w - 8, 16, INK, 'right');
      } else {
        for (const f of [50, 100, 200, 500, 1000, 2000, 5000, 10000]) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(xOf(f) * w), 0, 1, base); }
        for (const v of [12, 0, -12, -24]) { g.fillStyle = v ? '#ffffff14' : '#ffffff3c'; g.fillRect(0, Math.round(yOf(v) * H), w, 1); }
        g.save(); DAW.pictureSpectrum(g, effect.look.node, w, base, '#8f8aa84d'); g.restore();
        const ny = yOf(level()) * H, a = wayX(0) * W, b = wayX(1) * W;
        g.fillStyle = WAY + '12'; g.fillRect(Math.min(a, b), 0, Math.abs(b - a), base);
        for (const [v, hue] of [[0, REST], [1, PEAK]]) { g.strokeStyle = hue + '66'; g.lineWidth = 1.5; g.stroke(curve('end' + v, v, 0, w, H)); }
        g.lineJoin = 'round';
        const body = curve('now0', where, 0, w, H);
        g.strokeStyle = two ? '#6fd3ff' : BRIGHT; g.lineWidth = 2.5; g.stroke(body);
        if (two) { g.strokeStyle = '#ff9a8f'; g.stroke(curve('now1', other, 1, w, H)); }
        // the way between the two ends
        g.strokeStyle = '#ffffff70'; g.lineWidth = 2; g.setLineDash([2, 5]); g.beginPath(); g.moveTo(a, ny); g.lineTo(b, ny); g.stroke(); g.setLineDash([]);
        if (hand) { const y = low() * H; g.strokeStyle = PEDAL + '90'; g.lineWidth = 4; g.lineCap = 'round'; g.beginPath(); g.moveTo(a, y); g.lineTo(b, y); g.stroke(); g.lineCap = 'butt'; }
        mark(wayX(where) * W, ny, 5, WAY); if (two) mark(wayX(other) * W, ny, 5, '#ff9a8f');
      }
      g.restore();
      if (!talk()) { for (const v of [12, 0, -12, -24]) text(v > 0 ? '+' + v : minus(v), 6, yOf(v) * H - 4, INK); text(`Rest ${show('rest')}`, 34, 16, REST); text(`Peak ${show('open')}`, w - 8, 16, PEAK, 'right'); }
      // the rail
      const rail = RAIL * H;
      g.fillStyle = '#17161c70'; g.fillRect(0, base, w, H - base);
      if (!hand) {
        const [fa, fb] = C.ends(P), a = xOf(fa) * w, b = xOf(fb) * w, whole = fa <= LOW && fb >= HIGH;
        g.save(); g.beginPath(); g.rect(a, base, b - a, rail - base); g.clip(); g.translate(0, base - (rail - base) * 1.4); DAW.pictureSpectrum(g, effect.ear.node, w, (rail - base) * 2.4, EAR + '55'); g.restore();
        g.fillStyle = '#ffffff1c'; g.fillRect(0, rail - 1, w, 2); g.fillStyle = EAR; g.fillRect(a, rail - 1.5, b - a, 3);
        text(`Reacts to ${effect.keyNode ? host.track(effect.key)?.name ?? 'the other track' : 'itself'}${whole ? '' : fa <= LOW ? `, up to ${DAW.format(schema('low'), fb)}` : fb >= HIGH ? `, from ${DAW.format(schema('low'), fa)}` : `, ${DAW.format(schema('low'), fa)} to ${DAW.format(schema('low'), fb)}`}`, w / 2, base + 13, EAR, 'center');
      }
      if (!talk() || !hand) for (const [f, s] of [[50, '50'], [100, '100'], [200, '200'], [500, '500'], [1000, '1k'], [2000, '2k'], [5000, '5k'], [10000, '10k']]) if (w > 330 || !/^[25]/.test(s)) text(s, xOf(f) * w, H - 4, INK, 'center');

      // the last seconds
      g.fillStyle = '#ffffff0b'; g.fillRect(w, 0, W - w, H); g.fillStyle = '#ffffff30'; g.fillRect(w, 0, 1, H); g.fillRect(w, Math.round(H * .465), W - w, 1);
      const u0 = U0 * H, u1 = U1 * H, X = i => x1 - (past.length - 1 - i) * PACE, run = (fn, close) => { g.beginPath(); past.forEach((c, i) => g.lineTo(X(i), fn(c))); if (close && past.length) { g.lineTo(X(past.length - 1), u1); g.lineTo(X(0), u1); g.closePath(); } };
      g.save(); g.beginPath(); g.rect(x0, 0, x1 - x0, H * .465); g.clip();
      const up = v => u1 - clamp(v, -.05, 1.1) * (u1 - u0);
      if (!hand) { run(c => levelY(c[0]) * H, true); g.fillStyle = '#8f8aa866'; g.fill(); }
      run(c => up(c[1]), true); g.fillStyle = WAY + '30'; g.fill();
      for (const i of two ? [2, 1] : [1]) { run(c => up(c[i])); g.strokeStyle = i === 2 ? '#ff9a8f' : two ? '#6fd3ff' : WAY; g.lineWidth = 2; g.lineJoin = 'round'; g.stroke(); }
      g.restore();
      if (!hand) {
        for (const [id, hue, dash] of [['start', EAR, []], ...effect.uses('full') ? [['full', FULL, [5, 4]]] : []]) { const y = levelY(P[id]) * H; g.strokeStyle = hue; g.lineWidth = 1.5; g.setLineDash(dash); g.beginPath(); g.moveTo(x0, y); g.lineTo(x1, y); g.stroke(); g.setLineDash([]); }
        const ys = levelY(P.start) * H, yf = levelY(P.full) * H;
        text(`${switched() ? 'Opens over' : 'Starts at'} ${show('start')}`, x0 + 2, ys + 14 > H * .455 ? ys - 5 : ys + 14, EAR);
        if (effect.uses('full')) text(`Full at ${show('full')}`, x0 + 2, yf < 20 ? yf + 14 : yf - 5, FULL);
      } else text(`Pedal ${show('pedal')}`, x0 + 2, 17, PEDAL);
      if (!past.length) text('Press Play to see it move', (x0 + x1) / 2, (u0 + u1) / 2, BRIGHT, 'center');

      // the envelope, or the wave
      const l0 = L0 * H, l1 = L1 * H, tall = l1 - l0, head = H * .465 + 17;
      if (waving()) {
        const id = speed(), q = schema(id), left = S0 * W, wide_ = (S1 - S0) * W;
        for (const v of q.step ? [0, 3, 5, 7, 10, 12] : [.1, 1, 10]) { const x = left + DAW.toPos(q, v) * wide_; g.fillStyle = '#ffffff17'; g.fillRect(Math.round(x), l0, 1, tall); text(q.step ? q.names[v] : v + ' Hz', x, H - 4, INK, 'center'); }
        const now = effect.phase, mid_ = (l0 + l1) / 2, high = P.wobble / 2 * tall;
        g.fillStyle = '#ffffff30'; g.fillRect(x0, Math.round(mid_), x1 - x0, 1);
        g.strokeStyle = PEDAL; g.lineWidth = 2; g.beginPath(); for (let x = 0; x <= x1 - x0; x += 3) g.lineTo(x0 + x, mid_ - effect.sweep.value(x / (x1 - x0)) * high); g.stroke();
        mark(x0 + now * (x1 - x0), mid_ - effect.sweep.value(now) * high, 4, PEDAL);
        text(hand ? `Wobble ${show('wobble')}, ${show(id)}` : `${show('wobble')}, ${show(id)}`, x0, head, PEDAL);
      } else {
        const [a, b, c, d] = ends().map(x => x * W), end = (MID - .012) * W, line = () => { g.beginPath(); g.moveTo(x0, l1); g.lineTo(a, l1); g.lineTo(b, l0); g.lineTo(c, l0); g.lineTo(d, l1); g.lineTo(end, l1); };
        line(); g.closePath(); g.fillStyle = WAY + '30'; g.fill(); if (switched()) { g.fillStyle = TIME + '18'; g.fillRect(b, l0, c - b, tall); }
        line(); g.strokeStyle = BRIGHT; g.lineWidth = 2.5; g.lineJoin = 'round'; g.stroke();
        const small = (MID - X0) * W < 190;
        text(small ? show('attack') : `Attack ${show('attack')}`, x0, H - 4, TIME); text(small ? show('release') : `Release ${show('release')}`, end, H - 4, TIME, 'right');
        if (switched()) text(`Hold ${show('hold')}`, (b + c) / 2 < x0 + 40 ? x0 : (b + c) / 2, l0 + tall * .5, TIME, (b + c) / 2 < x0 + 40 ? 'left' : 'center');
        // how level becomes distance
        const m0 = B0 * W, m1 = B1 * W, from = P.start, top = Math.max(P.full, P.start + 3), y = L => l1 - C.reach(P, L) * tall;
        g.fillStyle = '#ffffff0c'; g.fillRect(m0, l0, m1 - m0, tall);
        if (effect.uses('full') || switched()) {
          g.beginPath(); for (let i = 0; i <= 40; i++) g.lineTo(m0 + i / 40 * (m1 - m0), y(from + i / 40 * (top - from))); g.strokeStyle = WAY; g.lineWidth = 2; g.stroke();
          if (seen > from) mark(m0 + clamp((seen - from) / (top - from), 0, 1) * (m1 - m0), y(seen), 4, BRIGHT);
        }
        text(m1 - m0 < 90 ? 'Quiet' : 'Quiet to loud', m0, H - 4, INK); if (m1 - m0 < 90) text('Loud', m1, H - 4, INK, 'right');
      }
      g.globalAlpha = 1;
    }

    sync(); told();
    return {el, sync, frame, close() { finding = null; if (effect.listening) effect.listen(false); }};
  };
}
