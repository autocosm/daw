'use strict';
/* The editor for the Noise Gate.
   - Left, the last seconds: what comes in, dark, and what is left of it, bright, with a line for Threshold and one for the level it closes at. The strip at the top is lit while it is open.
   - Right on top, one opening and closing: Attack, Hold, Release, and Range as its floor. For the expander, its rule by level.
   - Right below, by frequency: what it reacts to, between two edges. The S plays only that. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', BRIGHT = '#fff', OPEN = '#8fe3a4', SHUT = '#ff8a8a', OVER = '#ffd84d', UNDER = '#ffa552', TIME = '#d9a2ff', EAR = '#6fd3ff';
  const {xOf, fOf} = DAW.pictureScale, F = .56, TOP = .1, BASE = .93, X0 = F + .03, X1 = .978, U0 = .13, U1 = .43, L0 = .56, L1 = .9, RAIL = .9; // of the picture: the history up to F; then the upper and the lower part
  const FLOOR = -80, LISTEN = 5000, LOW = 20, HIGH = 20000, PACE = 2; // the lowest level drawn; how long Set threshold listens, in milliseconds; pixels a frame at 60 a second
  const yOf = L => TOP + clamp(L / FLOOR, 0, 1) * (BASE - TOP), lOf = y => (y - TOP) / (BASE - TOP) * FLOOR, minus = s => String(s).replace('-', '−');
  const inX = L => X0 + (1 - L / FLOOR) * (X1 - X0), inY = L => U0 + clamp(L / FLOOR, 0, 1) * (U1 - U0), backX = x => (1 - (x - X0) / (X1 - X0)) * FLOOR;
  const PARTS = {attack: [.03, .28], hold: [0, .24], release: [.04, .36]}; // the least width of each, and how much more there is with the knob all the way up, in parts of the upper right

  DAW.effectViews.gate = (effect, host) => {
    const C = effect.constructor, p = () => effect.params, schema = id => C.schema.find(s => s.id === id), label = DAW.pictureLabel, W_ = X1 - X0;
    const done = () => { host.changed(); sync(); }, put = (changes, key) => { host.touch(key); effect.change(changes); done(); };
    const switches = () => effect.switches, duck = () => p().mode === 'duck', show = id => DAW.format(schema(id), p()[id]);
    let finding = null;

    // ---------- the points
    const wide = id => { const [least, more] = PARTS[id]; return (least + more * DAW.toPos(schema(id), p()[id])) * W_; }, thin = (id, w) => DAW.toVal(schema(id), clamp((w / W_ - PARTS[id][0]) / PARTS[id][1], 0, 1));
    const ends = () => { const a = X0 + .04 * W_, b = a + wide('attack'), c = b + wide('hold'); return [a, b, c, c + wide('release')]; }; // where it starts to open, is open, starts to close, is closed
    /* The levels an open and a closed gate are drawn at. A ducker is the other way round. */
    const depth = R => U0 + clamp(R / C.SILENT, 0, 1) * (U1 - U0), up = () => duck() ? depth(p().range) : U0, down = () => duck() ? U0 : depth(p().range);
    const law = () => C.law(p()), mark = f => clamp(X0 + xOf(f) * W_, X0, X1), far = x => fOf((x - X0) / W_);
    /* Where the expander's line has gone as far as Range lets it, or leaves the picture before that: [level, level that comes out]. */
    const corner = () => { const {threshold: T, range: R, ratio: r} = p(), L = T - R / (r - 1); return L - R >= FLOOR ? [L, L - R] : [(FLOOR + T * (r - 1)) / r, FLOOR]; };
    const list = [
      {name: 'Threshold', hue: OVER, cls: 'level', keys: () => [null, 'threshold'], at: () => [F - .02, yOf(p().threshold)], to: (x, y) => ({threshold: lOf(y)})},
      {name: 'Closes at', hue: UNDER, cls: 'level', when: switches, keys: () => [null, 'close'], turned: [false, true], at: () => [F - .055, yOf(p().threshold - p().close)], to: (x, y) => ({close: p().threshold - lOf(y)})},
      {name: 'Attack', hue: TIME, when: switches, keys: () => ['attack', null], at: () => [ends()[1], up()], to: x => ({attack: thin('attack', x - ends()[0])})},
      {name: 'Hold', hue: TIME, when: switches, keys: () => ['hold', null], at: () => [ends()[2], up()], to: x => ({hold: thin('hold', x - ends()[1])})},
      {name: 'Release', hue: TIME, when: switches, keys: () => ['release', null], at: () => [ends()[3], down()], to: x => ({release: thin('release', x - ends()[2])})},
      {name: 'Range', hue: SHUT, cap: true, when: switches, keys: () => [null, 'range'], turned: [false, true], at: () => duck() ? [(ends()[1] + ends()[2]) / 2, depth(p().range) + .055] : [X0 + .025 * W_, depth(p().range)], to: (x, y) => ({range: (y - (duck() ? .055 : 0) - U0) / (U1 - U0) * C.SILENT})},
      {name: 'Threshold by level', hue: OVER, when: () => !switches(), keys: () => ['threshold', null], at: () => [inX(p().threshold), inY(p().threshold + (law()?.out(p().threshold) ?? 0))], to: x => ({threshold: backX(x)})},
      {name: 'Ratio and range', hue: SHUT, when: () => !switches(), keys: () => ['ratio', 'range'], turned: [false, true], at: () => { const [L, out] = corner(); return [clamp(inX(L), X0, X1), inY(out)]; },
        to: (x, y) => {
          const T = p().threshold, L = clamp(backX(x), FLOOR, T - .5), out = (y - U0) / (U1 - U0) * FLOOR, R = clamp(L - out, 0, C.SILENT);
          if (out < FLOOR + 1) return {ratio: clamp((T - FLOOR) / (T - L), 1.05, 20), range: Math.max(p().range, L - FLOOR)}; // along the bottom only the ratio
          return {range: R, ...R > .3 && {ratio: clamp(1 + R / (T - L), 1.05, 20)}};
        }},
      {name: 'Reacts from', hue: EAR, ring: true, ear: 'low', keys: () => ['low', null], at: () => [mark(p().low), RAIL], to: x => ({low: x <= X0 + .002 ? LOW : Math.min(far(x), p().high / 1.1)})},
      {name: 'Reacts up to', hue: EAR, ring: true, ear: 'high', keys: () => ['high', null], at: () => [mark(p().high), RAIL], to: x => ({high: x >= X1 - .002 ? HIGH : Math.max(far(x), p().low * 1.1)})}
    ];

    // ---------- pieces
    const canvas = h('canvas', {role: 'img', 'aria-label': 'The level over the last seconds, how the gate opens and closes, and what it reacts to'}), plot = h('div', {className: 'plot'}, canvas);
    const marks = DAW.points(effect, host, plot, done, list), nodes = [...plot.querySelectorAll('.band')];
    list.forEach((t, i) => { if (t.cap || t.cls) nodes[i].classList.add('cap'); });
    let ear = 'low'; // the edge that S stands beside
    plot.addEventListener('focusin', e => { const t = list[nodes.indexOf(e.target)]; if (t?.ear) { ear = t.ear; solo.place(); } });
    const solo = DAW.soloMark(plot, {at: () => nodes[list.findIndex(t => t.ear === ear)], others: () => nodes, on: () => effect.listening === 'key', set: on => listen(on ? 'key' : ''), name: () => 'what the gate reacts to',
      slide: (dx, key) => { const by = Math.exp(dx / plot.clientWidth / W_ * DAW.pictureScale.SPAN), {low, high} = p(), open = [low <= LOW, high >= HIGH], k = clamp(by, open[0] ? 0 : LOW / low, open[1] ? 1e9 : HIGH / high); if (!open[0] || !open[1]) put({...!open[0] && {low: Math.min(low * k, high / 1.1)}, ...!open[1] && {high: Math.max(high * k, low * 1.1)}}, key); }});
    const at = e => { const r = plot.getBoundingClientRect(); return [(e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height]; };
    plot.addEventListener('wheel', e => { // over the history the threshold, over the upper right the range
      const [x, y] = at(e), by = (e.deltaY || e.deltaX) * (e.shiftKey ? .005 : .03);
      if (x > F && y > .5) return;
      e.preventDefault();
      if (x <= F) put({threshold: clamp(p().threshold - by, -80, 0)}, 'wheel'); else put({range: clamp(p().range + by, 0, C.SILENT)}, 'wheel range');
    }, {passive: false});
    plot.addEventListener('dblclick', e => { const [x, y] = at(e); if (x < F && !document.elementFromPoint(e.clientX, e.clientY)?.closest('.band')) put({threshold: Math.round(clamp(lOf(y), -80, 0) * 2) / 2}, 'set' + performance.now()); });

    const listen = what => { effect.listen(what); sync(); };
    const button = (text, name, run, cls = 'toggle') => h('button', {type: 'button', className: cls, ...name && {'aria-label': name}, onclick: run}, text);
    const preset = DAW.presetChoice(effect, host, () => { sync(); if (C.presets.find(x => x[0] === effect.preset)?.[2] === C.OTHER && !host.track(effect.key)) host.say(host.tracks().length ? 'Now choose the track it reacts to under Other track.' : 'This one needs another track to react to.'); }), key = DAW.keyChoice(effect, host, ...C.reacts, () => sync());
    const learn = button('Set threshold', 'Listen, and set the threshold between the quiet and the loud', () => { finding = finding ? null : {since: performance.now(), last: performance.now(), heard: 0, levels: []}; told(); }, 'toggle find');
    const mode = DAW.choice({...schema('mode'), group: 'Noise Gate'}, () => p().mode, v => put({mode: v}, 'mode' + performance.now()));
    const link = DAW.choice({...schema('link'), group: 'Noise Gate', options: [['both', 'L+R'], ['apart', 'L, R apart']]}, () => p().link, v => put({link: v}, 'link' + performance.now()));
    const hear = button('Listen', 'Listen to what the gate reacts to', () => listen(effect.listening === 'key' ? '' : 'key')), rest = button('Hear removed', 'Hear only what the gate takes away', () => listen(effect.listening === 'taken' ? '' : 'taken'));
    const knob = id => DAW.knob({...schema(id), label: schema(id).short ?? schema(id).label, group: 'Noise Gate'}, () => p()[id], v => put({[id]: v}, id));
    const knobs = Object.fromEntries(['threshold', 'close', 'ratio', 'range', 'attack', 'hold', 'knee', 'release', 'low', 'high', 'ahead', 'output'].map(id => [id, knob(id)]));
    knobs.close.setAttribute('aria-label', 'Noise Gate Hysteresis');
    const el = h('div', {className: 'eq multi gate'},
      h('div', {className: 'tools'}, preset, key, learn),
      plot,
      h('div', {className: 'side'}, h('div', {className: 'row'}, mode), h('div', {className: 'multi-knobs'}, Object.values(knobs)), h('div', {className: 'row'}, link, hear), h('div', {className: 'row'}, rest)));

    // ---------- listening to set the threshold
    const told = () => { learn.setAttribute('aria-pressed', !!finding); learn.textContent = finding ? `Listening ${Math.min(99, Math.round(finding.heard / LISTEN * 100))}%` : 'Set threshold'; };
    function listenIn(level) {
      const f = finding, t = performance.now(), ms = Math.min(100, t - f.last);
      f.last = t;
      if (level < -76 && !f.heard) { if (t - f.since > 8000) { finding = null; told(); host.say('Nothing to hear yet. Press Play first.'); } return; }
      f.heard += ms; f.levels.push(Math.max(-90, level)); told();
      if (f.heard < LISTEN) return;
      finding = null; told();
      // the level that parts the quiet from the loud best: where the means of the two are the furthest apart, weighed by how often each comes
      const all = f.levels.sort((a, b) => a - b), n = all.length, sum = all.reduce((a, v) => a + v, 0);
      let best = 0, quiet = 0, loud = 0, low = 0;
      all.forEach((v, i) => { if (!i) { low = v; return; } const a = low / i, b = (sum - low) / (n - i), apart = i * (n - i) * (b - a) ** 2; if (apart > best) { best = apart; quiet = a; loud = b; } low += v; });
      if (loud - quiet < 8) { host.say('Nothing here is much quieter than the rest, so there is no gap to close.'); return; }
      put({threshold: Math.round((quiet + (loud - quiet) * .6) * 2) / 2}, 'learn' + performance.now());
      host.say(`Threshold is now ${show('threshold')}, between the quiet at about ${minus(Math.round(quiet))} dB and the loud at ${minus(Math.round(loud))} dB.`);
    }

    function sync() {
      marks.place(); solo.place();
      for (const c of [preset, key, mode, link, ...Object.values(knobs)]) c.sync();
      for (const id in knobs) knobs[id].hidden = !effect.uses(id);
      hear.setAttribute('aria-pressed', effect.listening === 'key'); rest.setAttribute('aria-pressed', effect.listening === 'taken');
      el.classList.toggle('bypassed', !effect.on);
    }

    // ---------- drawing
    const wave = new Float32Array(2048), peak = node => { node.getFloatTimeDomainData(wave); let m = 0; for (const x of wave) m = Math.max(m, Math.abs(x)); return Math.max(FLOOR - 10, 20 * Math.log10(m + 1e-6)); };
    let past = [], since = performance.now(), still = 0;
    function frame() {
      const k = devicePixelRatio, W = plot.clientWidth, H = plot.clientHeight, t = performance.now();
      if (!W || !H) return;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); solo.place(); }
      const g = canvas.getContext('2d'), w = Math.round(W * F), P = p(), own = !effect.keyNode && P.low <= LOW && P.high >= HIGH, bright = effect.on ? 1 : .35;
      const come = peak(effect.inside.node), gone = peak(effect.outside.node), seen = own ? come : peak(effect.reacts.node), turned = effect.reduction;
      if (finding) listenIn(seen);
      // it stands still when nothing plays, so that the last seconds can be looked at
      still = Math.max(come, seen) > FLOOR ? 0 : still + 1;
      const steps = Math.min(8, Math.max(1, Math.round((t - since) / 1000 * 60))); since = t;
      if (still < 40) for (let i = 0; i < steps; i++) past.push([come, gone, seen, turned]);
      const cols = Math.ceil(w / PACE) + 1;
      if (past.length > cols) past.splice(0, past.length - cols);
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H); g.globalAlpha = bright;

      // the last seconds
      const base = BASE * H, X = i => w - (past.length - 1 - i) * PACE, Y = L => yOf(L) * H, run = (j, close) => { g.beginPath(); past.forEach((c, i) => g.lineTo(X(i), Y(c[j]))); if (close && past.length) { g.lineTo(X(past.length - 1), base); g.lineTo(X(0), base); g.closePath(); } };
      g.save(); g.beginPath(); g.rect(0, 0, w, H); g.clip();
      for (const L of [-20, -40, -60]) { g.fillStyle = '#ffffff14'; g.fillRect(0, Math.round(Y(L)), w, 1); }
      run(0, true); g.fillStyle = '#8f8aa84d'; g.fill();
      run(1, true); g.fillStyle = OPEN + 'a0'; g.fill();
      if (!own) { run(2, false); g.strokeStyle = EAR; g.lineWidth = 1.5; g.lineJoin = 'round'; g.stroke(); }
      past.forEach((c, i) => { const part = P.range > .05 ? clamp(-c[3] / P.range, 0, 1) : 0; g.fillStyle = part < .5 ? OPEN : SHUT; g.globalAlpha = bright * (.35 + .65 * Math.abs(part - .5) * 2); g.fillRect(X(i) - PACE, 0, PACE + .5, 4); });
      g.globalAlpha = bright;
      for (const [L, hue, dash] of [[P.threshold, OVER, []], ...switches() ? [[P.threshold - P.close, UNDER, [5, 4]]] : []]) { g.strokeStyle = hue; g.lineWidth = 1.5; g.setLineDash(dash); g.beginPath(); g.moveTo(0, Y(L)); g.lineTo(w, Y(L)); g.stroke(); g.setLineDash([]); }
      for (const L of [-20, -40, -60]) label(g, minus(L), 6, Y(L) - 4, INK);
      label(g, `${duck() ? 'Ducks over' : switches() ? 'Opens at' : 'Threshold'} ${show('threshold')}`, 40, Y(P.threshold) - 6 < 20 ? Y(P.threshold) + 15 : Y(P.threshold) - 6, OVER);
      if (switches() && Y(P.threshold - P.close) - Y(P.threshold) > 3 && Y(P.threshold - P.close) < base - 2) label(g, `${duck() ? 'Until' : 'Closes at'} ${DAW.format(schema('threshold'), P.threshold - P.close)}`, 40, Y(P.threshold - P.close) + 14, UNDER);
      if (!past.length) label(g, 'Press Play to see the sound here', w / 2, H * .3, BRIGHT, 'center');
      g.restore();
      label(g, turned > -.05 ? '0 dB' : turned <= -C.SILENT + .4 ? 'Silent' : `${minus(turned.toFixed(1))} dB`, w - 8, H - 6, turned > -.05 ? OPEN : BRIGHT, 'right'); label(g, own ? 'In and out' : effect.keyNode ? `In, out, and ${host.track(effect.key)?.name ?? 'the other track'}` : 'In, out, and what it reacts to', 6, H - 6, INK);

      // one opening and closing, or the rule
      g.fillStyle = '#ffffff0b'; g.fillRect(w, 0, W - w, H); g.fillStyle = '#ffffff30'; g.fillRect(w, 0, 1, H); g.fillRect(w, Math.round(H * .5), W - w, 1);
      const x0 = X0 * W, x1 = X1 * W, u0 = U0 * H, u1 = U1 * H;
      if (switches()) {
        const [a, b, c, d] = ends().map(x => x * W), hi = up() * H, lo = down() * H, line = () => { g.beginPath(); g.moveTo(x0, lo); g.lineTo(a, lo); g.lineTo(b, hi); g.lineTo(c, hi); g.lineTo(d, lo); g.lineTo(x1, lo); };
        for (const R of [0, 20, 40, 60, 80]) { g.fillStyle = '#ffffff14'; g.fillRect(x0, Math.round(depth(R) * H), x1 - x0, 1); }
        line(); g.lineTo(x1, u1); g.lineTo(x0, u1); g.closePath(); g.fillStyle = OPEN + '38'; g.fill();
        g.fillStyle = TIME + '18'; g.fillRect(b, u0, c - b, u1 - u0);
        line(); g.strokeStyle = BRIGHT; g.lineWidth = 2.5; g.lineJoin = 'round'; g.stroke();
        const now = depth(-turned) * H; g.fillStyle = turned > -.05 ? OPEN : SHUT; g.beginPath(); g.moveTo(x1 + 1, now); g.lineTo(x1 + 8, now - 5); g.lineTo(x1 + 8, now + 5); g.fill();
        label(g, `Attack ${show('attack')}`, x0, 16, TIME); label(g, `Hold ${show('hold')}`, (x0 + x1) / 2, 16, TIME, 'center'); label(g, `Release ${show('release')}`, x1, 16, TIME, 'right');
        label(g, `Range ${show('range')}`, x1 - 2, Math.min(H * .5 - 6, depth(P.range) * H + 14), SHUT, 'right');
      } else {
        const rule = law(), out = L => L + (rule?.out(L) ?? 0), x = L => inX(L) * W, y = L => inY(L) * H;
        for (const L of [-60, -40, -20]) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(x(L)), u0, 1, u1 - u0); g.fillRect(x0, Math.round(y(L)), x1 - x0, 1); }
        g.strokeStyle = '#ffffff50'; g.lineWidth = 1; g.beginPath(); g.moveTo(x0, u1); g.lineTo(x1, u0); g.stroke();
        g.save(); g.beginPath(); g.rect(x0, u0 - 2, x1 - x0, u1 - u0 + 3); g.clip();
        g.fillStyle = SHUT + '30'; g.beginPath(); for (let L = FLOOR; L <= 0; L++) g.lineTo(x(L), U0 * H + -out(L) / -FLOOR * (u1 - u0)); g.lineTo(x1, u0); g.lineTo(x0, u1); g.closePath(); g.fill();
        g.strokeStyle = BRIGHT; g.lineWidth = 2.5; g.beginPath(); for (let L = FLOOR; L <= 0; L += .5) g.lineTo(x(L), U0 * H + -out(L) / -FLOOR * (u1 - u0)); g.stroke();
        g.restore();
        if (seen > FLOOR) { g.fillStyle = OPEN; g.beginPath(); g.arc(x(Math.min(0, seen)), y(seen + turned), 5, 0, 7); g.fill(); }
        label(g, `Ratio ${show('ratio')}`, x0, 16, SHUT); label(g, `Range ${show('range')}`, x1, 16, SHUT, 'right');
      }

      // what it reacts to
      const l0 = L0 * H, l1 = L1 * H, wide_ = x1 - x0, [fa, fb] = C.ends(P), a = mark(fa) * W, b = mark(fb) * W;
      g.save(); g.beginPath(); g.rect(x0, H * .5 + 1, wide_, l1 - H * .5); g.clip();
      for (const f of [100, 1000, 10000]) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(x0 + xOf(f) * wide_), l0, 1, l1 - l0); }
      g.save(); g.translate(x0, l0); DAW.pictureSpectrum(g, effect.look.node, wide_, l1 - l0, EAR + '50'); g.restore();
      g.fillStyle = '#17161ca0'; g.fillRect(x0, l0, a - x0, l1 - l0); g.fillRect(b, l0, x1 - b, l1 - l0);
      g.fillStyle = EAR; if (fa > LOW) g.fillRect(a, l0, 1, l1 - l0); if (fb < HIGH) g.fillRect(b, l0, 1, l1 - l0);
      g.restore();
      g.fillStyle = '#ffffff1c'; g.fillRect(x0, l1 - 1, wide_, 2); g.fillStyle = EAR; g.fillRect(a, l1 - 1.5, b - a, 3);
      for (const [f, s] of [[100, '100'], [1000, '1k'], [10000, '10k']]) label(g, s, x0 + xOf(f) * wide_, H - 4, INK, 'center');
      label(g, `Reacts to ${effect.keyNode ? host.track(effect.key)?.name ?? 'the other track' : 'itself'}${fa <= LOW && fb >= HIGH ? '' : `, ${fa <= LOW ? 'up to ' + show(P.low <= P.high ? 'high' : 'low') : fb >= HIGH ? 'from ' + show(P.low <= P.high ? 'low' : 'high') : `${DAW.format(schema('low'), fa)} to ${DAW.format(schema('low'), fb)}`}`}`, x0, H * .5 + 16, EAR);
      g.globalAlpha = 1;
    }

    sync(); told();
    return {el, sync, frame, close() { finding = null; if (effect.listening) effect.listen(''); }};
  };
}
