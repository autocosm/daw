'use strict';
/* The pictures of the String Model, in the Graph view of the Sound panel: the string with what plays it, how long each harmonic rings, the body, and the controls
   of the chosen instrument. synth-view.js puts them in place, and hands over its tools: `picture`, `block`, `find`, `show` and `settings`. */
{
  const {h, clamp, toPos, toVal, pictureLabel: label} = DAW, INK = '#c9c7d4', QUIET = '#ffffff17', HUE = {string: '#ffe9b0', play: '#ffd84d', pickup: '#6fd3ff', ring: '#74e0a8', damp: '#ff9a8f', body: '#ffa552'};
  const L = .045, Rt = .955, REST = .56, HIGH = .4; // where the string begins and ends, and how far it can be pulled, in parts of the picture

  // ---------- the string
  function stringPlot(s, host, {picture, show, settings}) {
    const xOf = place => Rt - place * (Rt - L), placeOf = x => (Rt - x) / (Rt - L), yOf = () => REST - .1 - s.get('force') * (HIGH - .1);
    let trail = [], turn = 0, asked = 0, voice = null, size = .02;
    const listen = () => { // the newest note tells how its string stands
      const v = [...s.voices].findLast(v => v.node && !v.off_), now = performance.now();
      if (v !== voice) { voice = v; trail = []; asked = 0; size = .02; }
      if (!v || asked && now - asked < 250) return;
      asked = now; turn = (turn + .031) % 1;
      v.look(turn, shape => { if (v !== voice) return; asked = 0; trail.push(shape); if (trail.length > 7) trail.shift(); });
    };
    const plot = picture('The string', (g, W, T) => {
      const p = s.params, y0 = REST * T, a = L * W, b = Rt * W, x = xOf(p.position) * W, y = yOf() * T, fret = p.kind === 'fretted';
      if (s.voices.size) listen(); else { voice = null; trail = []; }
      // what it is stretched over
      if (fret || p.kind === 'sitar') { g.fillStyle = '#ffffff0b'; g.fillRect(a, y0 - T * .1, (b - a) * .72, T * .2); for (let i = 1; i <= 19; i++) { const f = a + (b - a) * (1 - 2 ** (-i / 12)); if (f > a + (b - a) * .72) break; g.fillStyle = '#ffffff26'; g.fillRect(f, y0 - T * .1, 1.5, T * .2); if ([3, 5, 7, 9, 12, 15].includes(i)) { const back = a + (b - a) * (1 - 2 ** (-(i - 1) / 12)); g.beginPath(); g.arc((f + back) / 2, y0 + T * .055, 2.2, 0, 7); g.fill(); } } }
      if (fret && p.mute > 0) { const wide = (b - a) * (.04 + .16 * p.mute); g.fillStyle = `rgba(255,154,143,${.15 + .3 * p.mute})`; g.beginPath(); g.roundRect(b - wide, y0 - T * .15, wide, T * .3, 9); g.fill(); label(g, 'Palm', b - wide / 2, y0 + T * .15 + 13, HUE.damp, 'center'); }
      if (fret && p.harmonic) { const f = a + (b - a) / (Math.round(p.harmonic) + 1); g.beginPath(); g.arc(f, y0 - 6, 6, 0, 7); g.fillStyle = '#d9a2ff'; g.fill(); label(g, 'Finger', f, y0 - 18, '#d9a2ff', 'center'); }
      g.fillStyle = INK; g.fillRect(a - 4, y0 - T * .11, 4, T * .22);
      g.beginPath(); g.moveTo(b - 3, y0); g.lineTo(b + 9, y0 + T * .13); g.lineTo(b - 9, y0 + T * .13); g.closePath(); g.fill();
      g.font = `500 11px ${DAW.FONT}`; g.fillStyle = INK; g.textAlign = 'center'; g.fillText('Nut', a, T - 8); g.fillText('Bridge', b - 4, T - 8); g.textAlign = 'left';
      if (p.listen === 'pickup') { const at = xOf(p.pickup) * W; g.fillStyle = '#0c0b12'; g.strokeStyle = HUE.pickup; g.lineWidth = 1.5; g.beginPath(); g.roundRect(at - 8, y0 + T * .13, 16, T * .16, 4); g.fill(); g.stroke(); label(g, 'Pickup', at + (at > W * .8 ? -13 : 13), y0 + T * .27, HUE.pickup, at > W * .8 ? 'right' : 'left'); }
      // the string, or the strings of a note
      const many = Math.round(p.strings), gap = many > 1 ? 4 : 0, thick = 1.6 + (1 - toPos({min: .4, max: 2.5, curve: 'log'}, 1)) * .8;
      if (trail.length) {
        let top = 0; for (const v of trail.at(-1)) top = Math.max(top, Math.abs(v));
        size = Math.max(size * .995, top, .004);
        const k = T * .34 / Math.max(size, .35 * size + .01);
        trail.forEach((shape, j) => {
          g.beginPath(); for (let i = 0; i < shape.length; i++) g.lineTo(a + (b - a) * i / (shape.length - 1), y0 - shape[i] * k);
          g.strokeStyle = HUE.string; g.globalAlpha = j === trail.length - 1 ? 1 : .08 + .3 * j / trail.length; g.lineWidth = j === trail.length - 1 ? 2.4 : 1.4; g.stroke();
        });
        g.globalAlpha = 1;
      } else for (let i = 0; i < many; i++) { const y1 = y0 + (i - (many - 1) / 2) * gap; g.beginPath(); g.moveTo(a, y1); g.lineTo(b, y1); g.strokeStyle = HUE.string; g.lineWidth = thick; g.stroke(); }
      // what plays it
      const hue = HUE.play;
      g.strokeStyle = hue; g.fillStyle = hue; g.lineWidth = 1.5;
      if (p.exciter === 'pluck') { if (!trail.length) { g.setLineDash([5, 4]); g.beginPath(); g.moveTo(a, y0); g.lineTo(x, y); g.lineTo(b, y0); g.stroke(); g.setLineDash([]); } }
      else if (p.exciter === 'bow') { g.lineWidth = 3; g.beginPath(); g.moveTo(x - 12, T * .1); g.lineTo(x + 5, T * .9); g.stroke(); g.lineWidth = 1; g.globalAlpha = .7; g.beginPath(); g.moveTo(x - 17, T * .1); g.lineTo(x, T * .9); g.stroke(); g.globalAlpha = 1; }
      else if (p.exciter === 'hammer') { g.lineWidth = 2.5; g.beginPath(); g.moveTo(x, y); g.lineTo(x, 6); g.stroke(); g.globalAlpha = .35 + .5 * p.hardness; g.beginPath(); g.roundRect(x - 10, y - 5, 20, 17, 7); g.fill(); g.globalAlpha = 1; }
      else if (p.exciter === 'magnet') { g.setLineDash([2, 4]); for (const r of [14, 24, 34]) { g.beginPath(); g.arc(x, y, r * (.6 + p.force * .6), Math.PI * .2, Math.PI * .8); g.stroke(); } g.setLineDash([]); }
      else { g.globalAlpha = .8; g.beginPath(); let n = 5; for (let i = 0; i <= 90; i++) { n = n * 16807 % 2147483647; g.lineTo(a + (b - a) * i / 90, y0 - (n / 1073741823.5 - 1) * T * .22 * (.3 + p.force)); } g.lineWidth = 1; g.stroke(); g.globalAlpha = 1; }
      const right = x > W * .66;
      label(g, `${show(s, 'position')} from the bridge, force ${show(s, 'force')}`, x + (right ? -16 : 16), Math.max(13, y - 9), hue, right ? 'right' : 'left');
    });
    const marks = DAW.points(settings(s), host, plot, host.changed, [
      {name: 'Pickup', hue: HUE.pickup, ring: true, when: () => s.get('listen') === 'pickup', keys: () => ['pickup', null], turned: [true], at: () => [xOf(s.get('pickup')), REST + .21], to: x => ({pickup: placeOf(x)})},
      {name: 'Where and how hard it is played', hue: HUE.play, keys: () => ['position', 'force'], turned: [true], at: () => [xOf(s.get('position')), yOf()], to: (x, y) => ({position: placeOf(x), force: (REST - .1 - y) / (HIGH - .1)})}
    ]);
    plot.sync = () => { marks.place(); plot.draw(); };
    plot.live = true;
    return plot;
  }

  // ---------- how long each harmonic rings
  const RATE = 48000, F0 = 261.63, COUNT = 20, PICK = 8, WIDE = 27, LONG = {min: .02, max: 40, curve: 'log'};
  /* Where harmonic `n` is, as a multiple of the lowest, by the same filters as in string-core.js. */
  const stretched = (stiff, n) => {
    const N = RATE / F0, more = stiff ** 2 * N * .55;
    if (more <= .05) return n;
    const r = 1 + more / 4, c = (1 - r) / (1 + r), late = w => 4 * (w - 2 * Math.atan2(c * Math.sin(w), 1 + c * Math.cos(w))), w0 = 2 * Math.PI / N, room = N - late(w0) / w0;
    let lo = w0 * n * .9, hi = Math.min(Math.PI, w0 * n * 6);
    for (let i = 0; i < 40; i++) { const w = (lo + hi) / 2; if (w * room + late(w) < 2 * Math.PI * n) lo = w; else hi = w; }
    return lo / w0;
  };
  const share = f => (1 - Math.cos(2 * Math.PI * f / RATE)) / (1 - Math.cos(2 * Math.PI * 4000 / RATE)), lasts = (p, k) => 60 / (60 / p.ring + 3 * 1000 ** p.damp * (share(F0 * k) - share(F0)));
  function ringPlot(s, host, {picture, show, settings}) {
    const LEFT = .03, xOf = k => LEFT + (k - .4) / WIDE * (.98 - LEFT), TOP = .13, FLOOR = .87, yOf = t => FLOOR - toPos(LONG, clamp(t, LONG.min, LONG.max)) * (FLOOR - TOP), tOf = y => toVal(LONG, clamp((FLOOR - y) / (FLOOR - TOP), 0, 1));
    const plot = picture('How long each harmonic rings', (g, W, T) => {
      const p = s.params;
      g.font = `500 11px ${DAW.FONT}`;
      for (const [t, text] of [[.1, '0.1 s'], [1, '1 s'], [10, '10 s']]) { const y = Math.round(yOf(t) * T); g.fillStyle = QUIET; g.fillRect(0, y, W, 1); g.fillStyle = INK; g.textAlign = 'right'; g.fillText(text, W - 6, y - 4); g.textAlign = 'left'; }
      const w = Math.max(3, W / WIDE * .5);
      for (let n = 1; n <= COUNT; n++) {
        const k = stretched(p.stiff, n), x = xOf(k) * W, y = yOf(lasts(p, k)) * T, loud = p.exciter === 'noise' ? .8 : Math.abs(Math.sin(n * Math.PI * p.position)) ** .7 * (.35 + .65 * p.hardness ** (n / 12));
        if (x > W) break;
        g.fillStyle = '#ffffff2b'; g.fillRect(xOf(n) * W - .5, FLOOR * T, 1, 5); // where it would be on a string without stiffness
        g.globalAlpha = .16 + .84 * clamp(loud, 0, 1); g.fillStyle = HUE.ring; g.fillRect(x - w / 2, y, w, FLOOR * T - y); g.globalAlpha = 1;
      }
      g.beginPath(); for (let k = 1; k <= WIDE; k += .25) g.lineTo(xOf(k) * W, yOf(lasts(p, k)) * T); g.strokeStyle = '#ffffffa0'; g.lineWidth = 1.5; g.stroke();
      label(g, `Ring ${show(s, 'ring')}`, 8, 14, HUE.ring);
      label(g, `Damping ${show(s, 'damp')}, stiffness ${show(s, 'stiff')}`, W - 6, 14, HUE.damp, 'right');
      g.fillStyle = INK; g.textAlign = 'center'; for (const n of [1, 4, 8, 12, 16, 20]) g.fillText(n, xOf(n) * W, T - 6); g.textAlign = 'left';
    });
    const most = stretched(1, PICK);
    const marks = DAW.points(settings(s), host, plot, host.changed, [
      {name: 'Ring', hue: HUE.ring, keys: () => [null, 'ring'], at: () => [xOf(1), yOf(s.get('ring'))], to: (x, y) => ({ring: tOf(y)})},
      {name: 'Damping and stiffness', hue: HUE.damp, keys: () => ['stiff', 'damp'], turned: [false, true], at: () => { const k = stretched(s.get('stiff'), PICK); return [xOf(k), yOf(lasts(s.params, k))]; }, to: (x, y) => {
        const k = clamp((x - LEFT) / (.98 - LEFT) * WIDE + .4, PICK, most);
        let lo = 0, hi = 1; for (let i = 0; i < 24; i++) { const m = (lo + hi) / 2; if (stretched(m, PICK) < k) lo = m; else hi = m; }
        const rate = (60 / Math.min(tOf(y), s.get('ring') * .995) - 60 / s.get('ring')) / Math.max(1e-6, share(F0 * k) - share(F0));
        return {stiff: k <= PICK * 1.0002 ? 0 : lo, damp: Math.log(Math.max(rate, 3) / 3) / Math.log(1000)};
      }}
    ]);
    plot.sync = () => { marks.place(); plot.draw(); };
    return plot;
  }

  // ---------- the body
  const LOW = 50, SPAN = Math.log(10000 / LOW), FREQS = Array.from({length: 160}, (_, i) => LOW * Math.exp(i / 159 * SPAN)), SIZE = {min: .4, max: 2.5, curve: 'log'};
  function bodyPlot(s, host, {picture, show, settings}) {
    let had = '', curve = [];
    const has = () => s.get('body') !== 'none', sx = v => .92 - toPos(SIZE, v) * .84, sy = v => .84 - v * .62; // a large body is low, so to the left
    const plot = picture('Body', (g, W, T) => {
      const p = s.params, key = [p.body, p.bodySize, p.bodyRing].join();
      if (key !== had) { had = key; curve = DAW.stringBody.curve(p.body, p.bodySize, p.bodyRing, FREQS); }
      g.font = `500 11px ${DAW.FONT}`;
      for (const f of [100, 1000, 5000]) { const x = Math.log(f / LOW) / SPAN * W; g.fillStyle = QUIET; g.fillRect(Math.round(x), 0, 1, T); g.fillStyle = INK; g.fillText(f < 1000 ? f : f / 1000 + 'k', x + 4, T - 6); }
      if (!has()) { label(g, 'No body: only the string', W / 2, T / 2, INK, 'center'); return; }
      const line = () => { g.beginPath(); curve.forEach((v, i) => g.lineTo(i / 159 * W, clamp(.5 - v / 62 - .12, .02, .98) * T)); };
      line(); g.lineTo(W, T); g.lineTo(0, T); g.globalAlpha = .1 + .45 * p.bodyMix; g.fillStyle = HUE.body; g.fill(); g.globalAlpha = 1;
      line(); g.strokeStyle = HUE.body; g.lineWidth = 2; g.stroke();
      const x = sx(p.bodySize) * W, right = x > W * .5;
      label(g, `Size ${show(s, 'bodySize')}, ${show(s, 'bodyMix')}`, x + (right ? -14 : 14), sy(p.bodyMix) * T + 4, '#fff', right ? 'right' : 'left');
    });
    const marks = DAW.points(settings(s), host, plot, host.changed, [{name: 'Body size and amount', hue: '#fff', when: has, keys: () => ['bodySize', 'bodyMix'], turned: [true], at: () => [sx(s.get('bodySize')), sy(s.get('bodyMix'))], to: (x, y) => ({bodySize: toVal(SIZE, clamp((.92 - x) / .84, 0, 1)), bodyMix: (.84 - y) / .62})}]);
    plot.sync = () => { marks.place(); plot.draw(); };
    return plot;
  }

  /* All of it, as [parts to keep up to date, sections]. */
  DAW.stringGraph = (s, host, tools) => {
    const {block, find} = tools, extras = [];
    const pick = (id, word) => { const p = find(s, id), el = h('select', {'aria-label': word ?? p.label, onchange: () => { s.set(id, el.value); host.changed(); }}, p.options.map(([v, text]) => h('option', {value: v}, text))); (el.sync = () => { el.value = s.get(id); })(); extras.push(el); return el; };
    const string = stringPlot(s, host, tools), ring = ringPlot(s, host, tools), body = bodyPlot(s, host, tools);
    const own = h('div', {className: 'knobs'});
    let kind = null, knobs = [];
    own.sync = () => { // another instrument has other knobs
      if (s.get('kind') !== kind) { kind = s.get('kind'); knobs = s.constructor.schema.filter(p => s.constructor.OWN[kind].includes(p.id)).map(p => DAW.knob(p, () => s.get(p.id), v => { s.set(p.id, v); host.changed(); })); own.replaceChildren(...knobs); }
      for (const k of knobs) k.sync();
    };
    own.sync();
    const heard = DAW.choice({...find(s, 'listen'), label: 'Heard at'}, () => s.get('listen'), v => { s.set('listen', v); host.changed(); });
    extras.push(heard, own);
    const sections = [
      block('String', 4.6, [pick('exciter'), heard], string), block('Harmonics', 3, null, ring), block('Body', 2.3, [pick('body')], body),
      (el => { el.classList.add('own-knobs'); return el; })(block('Instrument', 1.7, [pick('kind', 'Instrument')], own))];
    return [[string, ring, body, ...extras], sections];
  };
}
