'use strict';
/* The picture for Phase Control, in three parts.
   - Left, by frequency: how far the two sounds are apart, as dots, and the curve by which this one is turned, with points to drag. Below it, how well
     they go together in each part of the spectrum.
   - Middle, over time: both waves at the last hit, and how much earlier or later this one comes, to drag.
   - Right: the two sounds against each other. A line upwards is the same in both, one across is the opposite. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', TWO = ['#6fd3ff', '#ff9a8f'], OTHER = '#a8a3bf', HUE = {turn: '#ffd84d', time: '#55dcc7', mono: '#bba5ff'}, HUES = ['#ff7b7b', '#ffa552', '#a5e36a', '#74bdff'];
  const {xOf, fOf} = DAW.pictureScale, F = .5, T = .25, MID = .46, TALL = .36, FLOOR = .9; // of the picture; TALL is for 180 degrees
  const {compare, empty, bands, solve, SIZE, FAR} = DAW.Compare, SPAN = .008, LOOKS = 12; // seconds of wave on show, and how often the finder looks
  /* From red, for opposites, over yellow to green, for the same. */
  const SHADES = Array.from({length: 41}, (_, i) => { const c = i / 20 - 1, to = c < 0 ? [255, 93, 93] : [95, 224, 138], x = Math.abs(c); return `rgb(${[255, 216, 77].map((v, k) => Math.round(v + (to[k] - v) * x)).join()})`; });
  const good = c => SHADES[Math.round((clamp(c, -1, 1) + 1) * 20)];

  DAW.effectViews.phase = DAW.knobView((effect, host) => {
    const C = effect.constructor, schema = id => C.schema.find(p => p.id === id), show = id => DAW.format(schema(id), effect.params[id]), label = DAW.pictureLabel, p = () => effect.params;
    const yOf = deg => MID - deg / 180 * TALL, up = y => { const v = (MID - y) / TALL * 180; return Math.abs(v) < 4 ? 0 : v; };
    /* Time to the right is later. The scale is wider around the middle, where a hair matters. */
    const tx = ms => F + T * (.5 + Math.sign(ms) * Math.sqrt(Math.abs(ms) / 30) * .46), ms = x => { const v = ((x - F) / T - .5) / .46, out = Math.sign(v) * Math.min(1, Math.abs(v)) ** 2 * 30; return Math.abs(out) < .02 ? 0 : out; };
    const turns = C.KINDS.map((kind, i) => {
      const n = i + 1;
      return {name: `Turn ${n}`, hue: HUES[i], n, q: kind === 'bell' ? 'q' + n : null, keys: () => ['freq' + n, 'turn' + n], at: () => [xOf(p()['freq' + n]) * F, clamp(yOf(p()['turn' + n]), .06, .86)], to: (x, y) => ({['freq' + n]: fOf(x / F), ['turn' + n]: up(y)})};
    });
    const list = [...turns,
      {name: 'Rotate', hue: HUE.turn, ring: true, keys: () => [null, 'rotate'], at: () => [.011, yOf(p().rotate)], to: (x, y) => ({rotate: up(y)})},
      {name: 'Mono below', hue: HUE.mono, ring: true, keys: () => ['mono', null], at: () => [Math.max(.034, xOf(p().mono) * F), .78], to: x => ({mono: x <= .034 ? 20 : fOf(x / F)})},
      {name: 'Time', hue: HUE.time, keys: () => ['delay', null], at: () => [tx(p().delay), FLOOR - .02], to: x => ({delay: ms(x)})}
    ];
    let marks = null, done = null, pick = 0, bar = null, finding = null, said = '';

    // ---------- under the knobs: the finder, and hearing it in mono
    const button = (text, name, onclick) => h('button', {type: 'button', className: 'toggle', 'aria-label': name, onclick}, text);
    const time = button('Align time', 'Find the time and the polarity that fit best', () => find(false)), all = button('Match phase', 'Find the time, the polarity and the turns that fit best', () => find(true));
    const hear = DAW.choice({id: 'check', label: 'Hear', group: C.label, options: [['', 'Stereo'], ['mono', 'Mono'], ['side', 'Side']]}, () => effect.checking, v => { effect.check(v); });
    const note = h('p', {className: 'phase-note', role: 'status'});
    const held = h('p', {className: 'phase-note'});
    const say = text => { said = text; note.textContent = text; };
    const names = () => effect.foreign ? [host.track(effect.key)?.name ?? 'the other track'] : ['the other side'];
    /* Listens for a few seconds and then sets what brings the two together. */
    function find(turn) {
      if (finding) { finding = null; say('Stopped'); buttons(); return; }
      if (!effect.foreign && !['left', 'right'].includes(p().place)) { host.touch(); effect.set('place', 'right'); done(); } // one side has to move
      finding = {turn, sums: empty(FAR * 2), looks: 0, at: 0, since: performance.now()};
      say(`Listening for ${names()[0]}`);
      buttons();
    }
    const buttons = () => { time.setAttribute('aria-pressed', !!finding && !finding.turn); all.setAttribute('aria-pressed', !!finding?.turn); };
    const [fa, fb] = [new Float32Array(FAR), new Float32Array(FAR)], power = d => { let x = 0; for (let i = 0; i < d.length; i += 4) x += d[i] * d[i]; return x * 4 / d.length; };
    function search() {
      const f = finding, now = performance.now();
      if (!f || now - f.at < 260) return;
      const ok = effect.listen(fa, fb, true); // this also starts the listening
      if (!f.at) { f.at = now + 200; return; } // until the first is full
      f.at = now;
      if (ok && power(fa) > 1e-8 && power(fb) > 1e-8) { compare(fa, fb, f.sums, FAR * 2); f.looks++; say(`Listening, ${Math.round(f.looks / LOOKS * 100)}%`); }
      else if (now - f.since > 6000 && !f.looks) { finding = null; say('Nothing to hear yet. Press Play first.'); buttons(); return; }
      if (f.looks < LOOKS && now - f.since < 20000) return;
      finding = null; buttons();
      const s = solve(f.sums, effect.ctx.sampleRate);
      if (!s || s.alike < .3) { say(`Too little in common with ${names()[0]}. Nothing was changed.`); return; }
      host.touch();
      const none = {rotate: 0, turn1: 0, turn2: 0, turn3: 0, turn4: 0};
      effect.take({delay: s.delay, flip: s.flip ? 'on' : 'off', ...f.turn && {...none, ...s.fit()}});
      done();
      say(`${s.delay ? show('delay') : 'Same time'}${s.flip ? ', flipped' : ''}${f.turn ? ', phase matched' : ''}`);
    }

    // ---------- the numbers of the picked point
    function makeBar() {
      const el = h('div', {className: 'space-bar'}, h('div', {className: 'space-numbers'}));
      let was = -1;
      for (const n of ['pointerdown', 'dblclick']) el.addEventListener(n, e => e.stopPropagation());
      el.sync = () => {
        if (was !== pick) {
          was = pick;
          const t = turns[pick], read = id => DAW.readout({...schema(id), group: C.label}, () => p()[id], v => { host.touch(id); effect.set(id, v); done(); });
          el.parts = [read('turn' + t.n), read('freq' + t.n), t.q && read(t.q)].filter(Boolean);
          el.firstChild.style.setProperty('--hue', t.hue);
          el.firstChild.replaceChildren(h('i', {}), el.parts[0], el.parts[1], ...t.q ? [h('span', {}, 'Q'), el.parts[2]] : []);
        }
        for (const x of el.parts) x.sync();
      };
      return el;
    }

    // ---------- measuring, some twenty times a second
    const a = new Float32Array(SIZE), b = new Float32Array(SIZE), sums = empty(SIZE), wave = {a: null, b: null, peak: 0, at: 0};
    let seen = [], measured = 0, whole = 0, loud = 0;
    function measure() {
      const now = performance.now();
      if (now - measured < 45) return;
      const gone = Math.min(1, (now - measured) / 350);
      measured = now;
      const sr = effect.ctx.sampleRate;
      loud = 0;
      if (!effect.listen(a, b)) return;
      loud = Math.min(power(a), power(b));
      for (const k in sums) { const s = sums[k], keep = 1 - gone; for (let i = 0; i < s.length; i++) s[i] *= keep; }
      if (loud > 1e-9) compare(a, b, sums);
      seen = bands(sums, sr);
      let c = 0, x = 0, y = 0;
      for (const s of seen) { c += s.c; x += s.a; y += s.b; }
      whole = x * y > 1e-12 ? c / Math.sqrt(x * y) : 0;
      // the waves around the last hit: a new one when it is about as loud as the one on show
      const half = Math.round(SPAN / 2 * sr), from = SIZE / 2;
      let peak = 0, at = 0;
      for (let i = from; i < SIZE - half * 2; i++) { const v = Math.abs(b[i]); if (v > peak) { peak = v; at = i; } }
      wave.peak *= .93;
      if (peak > 1e-4 && peak > wave.peak) { wave.peak = peak; wave.a = a.slice(at - half, at + half); wave.b = b.slice(at - half, at + half); }
    }

    return {
      label: 'How far the two sounds are apart at each frequency, their waves over time, and one against the other',
      below: h('div', {className: 'phase-side'}, h('div', {className: 'row'}, time, all, hear), note, held),
      mount(plot, changed) {
        done = changed;
        marks = DAW.points(effect, host, plot, done, list);
        plot.append(bar = makeBar());
        const nodes = [...plot.querySelectorAll('.band')], over = e => nodes.indexOf(e.target.closest?.('.band'));
        turns.forEach((t, i) => { nodes[i].textContent = t.n; nodes[i].classList.add('turn'); });
        plot.addEventListener('focusin', e => { const i = over(e); if (i >= 0 && i < 4) { pick = i; bar.sync(); } });
        plot.addEventListener('wheel', e => { // how wide a turn is
          const i = over(e), t = turns[i >= 0 && i < 4 ? i : pick];
          if (!t.q || e.offsetX > plot.clientWidth * F) return;
          e.preventDefault(); pick = turns.indexOf(t);
          host.touch('wheel' + t.q); effect.set(t.q, clamp(p()[t.q] * Math.exp((e.deltaY || e.deltaX) * (e.shiftKey ? .0006 : .003)), .3, 12)); done();
        }, {passive: false});
      },
      sync() { marks?.place(); bar?.sync(); hear.sync(); held.textContent = effect.latency ? `Takes ${Math.round(effect.latency * 1000)} ms. The other tracks wait for it.` : ''; },
      close() { effect.check(''); finding = null; },
      draw(g, W, H) {
        measure(); search();
        const bright = effect.on ? 1 : .35, w = Math.round(W * F), t0 = w, t1 = Math.round(W * (F + T)), {foreign} = effect, hues = foreign ? ['#fff', OTHER] : TWO, live = loud > 1e-9;
        const who = foreign ? ['This', (host.track(effect.key)?.name ?? '').slice(0, 14)] : ['L', 'R'];
        // ---------- by frequency
        g.save(); g.beginPath(); g.rect(0, 0, w, H); g.clip();
        const lines = [50, 100, 200, 500, 1000, 2000, 5000, 10000], base = FLOOR * H;
        for (const f of lines) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(xOf(f) * w), 0, 1, base); }
        for (const deg of [-180, -90, 0, 90, 180]) { const y = Math.round(yOf(deg) * H); g.fillStyle = deg ? '#ffffff17' : '#ffffff50'; g.fillRect(0, y, w, 1); }
        g.fillStyle = '#5fe08a12'; g.fillRect(0, yOf(60) * H, w, (yOf(-60) - yOf(60)) * H); // where they help each other
        if (p().mono > 20) { const x = xOf(p().mono) * w; g.fillStyle = HUE.mono + '1e'; g.fillRect(0, 0, x, base); g.fillStyle = HUE.mono + '90'; g.fillRect(Math.round(x), 0, 1, base); }
        if (live) {
          const top = Math.max(...seen.map(s => s.a * s.b)) ** .5;
          for (const s of seen) {
            const x = xOf(s.f) * w, strong = Math.sqrt(s.a * s.b), db = 10 * Math.log10(strong / top + 1e-9);
            if (db < -55 || !strong) continue;
            const same = s.c / strong, sure = Math.hypot(s.c, s.s) / strong, deg = Math.atan2(s.s, s.c) * 180 / Math.PI, seenHow = clamp((db + 55) / 40, 0, 1);
            g.globalAlpha = bright * (.15 + .85 * seenHow); g.fillStyle = good(same);
            g.fillRect(x - w / 58 / 2, base + 5, w / 58 - 1, H - base - 9);
            g.globalAlpha = bright * clamp((sure - .25) / .5, 0, 1) * (.25 + .75 * seenHow); // only where there is anything to compare
            g.beginPath(); g.arc(x, clamp(yOf(deg), .02, .88) * H, 2 + 2.6 * seenHow, 0, 7); g.fill();
          }
        } else { g.fillStyle = '#ffffff14'; g.fillRect(0, base + 5, w, H - base - 9); }
        g.globalAlpha = bright;
        g.strokeStyle = HUE.turn; g.lineWidth = 2.5; g.lineJoin = 'round'; g.beginPath();
        for (let x = 0, was = null; x <= w; x += 2) { // round the clock: what leaves at the top comes back at the bottom
          let deg = C.turned(p(), fOf(x / w)); deg = ((deg + 180) % 360 + 360) % 360 - 180;
          const y = yOf(deg) * H;
          if (was !== null && Math.abs(deg - was) > 180) g.moveTo(x, y); else g.lineTo(x, y);
          was = deg;
        }
        g.stroke();
        for (const f of lines) label(g, f >= 1000 ? f / 1000 + 'k' : f, xOf(f) * w + 4, base - 5, INK);
        for (const deg of [180, 90, 0, -90, -180]) label(g, (deg > 0 ? '+' : '') + String(deg).replace('-', '−') + '°', w - 6, yOf(deg) * H + (deg === 180 ? 13 : -4), INK, 'right');
        if (p().mono > 20) label(g, `Mono below ${show('mono')}`, xOf(p().mono) * w + 13, .78 * H + 4, HUE.mono);
        { const [x, y] = turns[pick].at(); g.strokeStyle = '#fff'; g.lineWidth = 2; g.beginPath(); g.arc(x * W, clamp(y, .04, .96) * H, 13, 0, 7); g.stroke(); }
        g.restore();
        // ---------- over time
        const tw = t1 - t0, mid = t0 + tw / 2, zero = H * .42, tall = H * .27;
        g.fillStyle = '#ffffff0b'; g.fillRect(t0, 0, tw, H); g.fillStyle = '#ffffff30'; g.fillRect(t0, 0, 1, H); g.fillRect(t1, 0, 1, H);
        g.fillStyle = '#ffffff17'; g.fillRect(t0, Math.round(zero), tw, 1); g.fillRect(Math.round(mid), 34, 1, H * .72 - 34);
        g.save(); g.beginPath(); g.rect(t0 + 1, 0, tw - 1, H); g.clip();
        if (wave.a) [[wave.b, hues[1]], [wave.a, hues[0]]].forEach(([d, hue]) => {
          let top = 1e-5; for (const v of d) top = Math.max(top, Math.abs(v));
          g.strokeStyle = hue; g.lineWidth = 1.8; g.globalAlpha = bright * (live ? 1 : .45); g.beginPath();
          for (let x = 0, n = d.length; x <= tw; x++) g.lineTo(t0 + x, zero - d[Math.min(n - 1, Math.floor(x / tw * n))] / top * tall);
          g.stroke();
        });
        g.globalAlpha = bright;
        const rail = (FLOOR - .02) * H;
        g.fillStyle = '#ffffff40'; g.fillRect(tx(-30) * W, rail, (tx(30) - tx(-30)) * W, 1);
        for (const v of [-20, -10, -5, -1, 0, 1, 5, 10, 20]) { const x = Math.round(tx(v) * W); g.fillStyle = v ? '#ffffff50' : '#fff'; g.fillRect(x, rail - (v ? 3 : 6), 1, v ? 7 : 13); }
        const dx = tx(p().delay) * W, zx = tx(0) * W; g.fillStyle = HUE.time; g.fillRect(Math.min(dx, zx), rail - 1, Math.abs(dx - zx), 3);
        label(g, p().delay ? show('delay') : 'On time', t0 + 9, 17, HUE.time);
        if (p().delay) { const m = Math.abs(p().delay) * .343; label(g, `${p().delay < 0 ? 'Earlier' : 'Later'}, ${(m * 3.281).toFixed(1)} ft or ${m < 1 ? Math.round(m * 100) + ' cm' : m.toFixed(1) + ' m'}`, t0 + 9, 33, INK); }
        label(g, 'Earlier', t0 + 9, rail - 13, INK); label(g, 'Later', t1 - 9, rail - 13, INK, 'right');
        g.restore();
        // ---------- one against the other
        const cx = (t1 + W) / 2, cy = H * .43, R = Math.min((W - t1) / 2 - 12, H * .37);
        g.globalAlpha = 1; g.strokeStyle = '#ffffff22'; g.lineWidth = 1;
        g.beginPath(); g.moveTo(cx, cy - R); g.lineTo(cx + R, cy); g.lineTo(cx, cy + R); g.lineTo(cx - R, cy); g.closePath(); g.moveTo(cx, cy - R); g.lineTo(cx, cy + R); g.moveTo(cx - R, cy); g.lineTo(cx + R, cy); g.moveTo(cx - R / 2, cy - R / 2); g.lineTo(cx + R / 2, cy + R / 2); g.moveTo(cx + R / 2, cy - R / 2); g.lineTo(cx - R / 2, cy + R / 2); g.stroke();
        if (live) {
          const n = 1400, from = SIZE - n; let ta = 1e-4, tb = 1e-4;
          for (let i = from; i < SIZE; i++) { ta = Math.max(ta, Math.abs(a[i])); tb = Math.max(tb, Math.abs(b[i])); }
          if (!foreign) ta = tb = Math.max(ta, tb); // two tracks are rarely equally loud, and that is not what this is about
          g.globalAlpha = bright * .7; g.fillStyle = good(whole);
          for (let i = from; i < SIZE; i++) { const l = a[i] / ta, r = b[i] / tb; g.fillRect(cx + (r - l) / 2 * R - .8, cy - (l + r) / 2 * R - .8, 1.6, 1.6); }
        }
        g.globalAlpha = bright;
        label(g, who[0], t1 + 9, 17, hues[0]); label(g, who[1], W - 9, 17, hues[1], 'right');
        const mx = t1 + 14, mw = W - 14 - mx, my = FLOOR * H - 2, at = mx + (whole + 1) / 2 * mw;
        g.fillStyle = '#ffffff2a'; g.fillRect(mx, my, mw, 5); g.fillStyle = '#ffffff70'; g.fillRect(Math.round(mx + mw / 2), my - 3, 1, 11);
        if (live) { g.fillStyle = good(whole); g.fillRect(Math.min(at, mx + mw / 2), my, Math.abs(at - mx - mw / 2), 5); g.beginPath(); g.arc(at, my + 2.5, 5, 0, 7); g.fill(); }
        label(g, '−1', mx, my + 18, INK); label(g, '+1', mx + mw, my + 18, INK, 'right');
        label(g, live ? `Correlation ${(whole >= 0 ? '+' : '−') + Math.abs(whole).toFixed(2)}` : 'Correlation', cx, my - 9, live ? good(whole) : INK, 'center');
        if (effect.checking) label(g, effect.checking === 'mono' ? 'You hear it in mono' : 'You hear only the sides', cx, 33, '#fff', 'center');
        g.globalAlpha = 1;
      }
    };
  });
}
