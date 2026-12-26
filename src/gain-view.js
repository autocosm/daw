'use strict';
/* The picture for the Gain Stage. From left to right: how loud each side comes in, how the sides are connected, the gain to drag, how
   loud each side goes out, and both over the last seconds. All levels share one scale. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', DIM = '#a8a3bf', HUE = '#7ee0a1', HOT = '#ff6b6b', SIDES = ['#6fd3ff', '#ff9a8f'];
  const FLOOR = -60, TOP = 6, y0 = .1, y1 = .9; // decibels, and where they are in the height
  const yOf = db => y1 - (clamp(db, FLOOR, TOP) - FLOOR) / (TOP - FLOOR) * (y1 - y0), dB = x => 20 * Math.log10(Math.max(x, 1e-6));
  const IN = .065, WIRES = [.135, .285], KNOB = .345, OUT = .42, PAST = .53, STEP = 40; // places across, and milliseconds for each column of the past
  const say = (v, digits = 1) => v <= FLOOR ? '−∞' : (v < 0 ? '−' : '') + Math.abs(v).toFixed(digits), LISTEN = 5000;

  DAW.effectViews.gain = DAW.knobView((effect, host) => {
    const C = effect.constructor, p = () => effect.params, label = DAW.pictureLabel, gain = C.schema.find(s => s.id === 'gain');
    /* The scale is wider around the middle, where a decibel matters. */
    const place = v => .5 - Math.sign(v) * Math.sqrt(Math.abs(v) / 36) * .36, back = y => { const u = (.5 - y) / .36, v = Math.sign(u) * Math.min(1, Math.abs(u)) ** 2 * 36; return Math.abs(v) < .1 ? 0 : v; };
    let marks = null, done = null, finding = null;
    const button = h('button', {type: 'button', className: 'toggle', 'aria-label': `Listen, and set the gain so that the sound is at ${say(C.AIM, 0)} decibels on the whole`, onclick: () => find()}, 'Set gain');
    const note = h('p', {className: 'phase-note', role: 'status'});
    function find(stop = !!finding) {
      finding = stop ? null : {since: performance.now(), heard: 0, powers: [], peak: 0};
      button.setAttribute('aria-pressed', !!finding);
      note.textContent = finding ? 'Listening' : 'Stopped';
    }
    /* Collects how loud the sound is while there is any, and then sets the gain. */
    function listen(power, peak, ms) {
      const f = finding;
      if (!f) return;
      if (power > 1e-7) { f.powers.push(power); f.peak = Math.max(f.peak, peak); f.heard += ms; note.textContent = `Listening, ${Math.min(99, Math.round(f.heard / LISTEN * 100))}%`; }
      else if (performance.now() - f.since > 8000 && !f.heard) { find(true); note.textContent = 'Nothing to hear yet. Press Play first.'; return; }
      if (f.heard < LISTEN) return;
      const mean = list => list.reduce((a, b) => a + b, 0) / list.length, gate = mean(f.powers) / 10; // pauses do not count
      const loud = 10 * Math.log10(mean(f.powers.filter(x => x > gate))), top = dB(f.peak), v = clamp(Math.round(Math.min(C.AIM - loud, C.MOST - top) * 10) / 10, gain.min, gain.max);
      find(true);
      host.touch(); effect.set('gain', v); done();
      note.textContent = `It came in at ${say(loud, 0)} dB with peaks at ${say(top, 0)}. Gain is now ${DAW.format(gain, v)}.`;
    }

    // ---------- measuring
    const N = 2048, wave = [0, 1, 2, 3].map(() => new Float32Array(N)), now = [0, 1, 2, 3].map(() => ({db: FLOOR, hold: FLOOR, at: 0})), past = [];
    let last = 0, col = null, mono = null;
    function measure() {
      const t = performance.now(), ms = Math.min(200, t - last), n = Math.min(N, Math.ceil((ms + 4) / 1000 * effect.ctx.sampleRate));
      last = t;
      [...effect.ins, ...effect.outs].forEach((g, i) => g.node.getFloatTimeDomainData(wave[i]));
      const peaks = [0, 0, 0, 0], powers = [0, 0, 0, 0]; let both = 0;
      const [a, b] = [wave[2], wave[3]];
      for (let i = N - n; i < N; i++) {
        for (let k = 0; k < 4; k++) { const v = wave[k][i], m = Math.abs(v); if (m > peaks[k]) peaks[k] = m; powers[k] += v * v; }
        both += (a[i] + b[i]) ** 2 / 4;
      }
      now.forEach((s, k) => {
        const v = dB(peaks[k]);
        s.db = Math.max(v, s.db - ms * .03);
        if (v >= s.hold || t - s.at > 2500) { s.hold = v >= s.hold ? v : Math.max(v, s.hold - ms * .05); if (v >= s.hold) s.at = t; }
      });
      const inner = (powers[0] + powers[1]) / 2 / n, outer = (powers[2] + powers[3]) / 2 / n;
      // how much a single speaker loses, over about half a second
      mono ??= [0, 0]; const keep = Math.exp(-ms / 500); mono[0] = mono[0] * keep + both / n; mono[1] = mono[1] * keep + outer;
      if (!col || t - col.t >= STEP) { if (col) past.push(col); col = {t: t - (t % STEP), a: 0, b: 0, p: 0, n: 0}; if (past.length > 1200) past.splice(0, 600); }
      col.a = Math.max(col.a, peaks[0], peaks[1]); col.b = Math.max(col.b, peaks[2], peaks[3]); col.p += outer; col.n++;
      listen(inner, Math.max(peaks[0], peaks[1]), ms);
    }

    return {
      label: 'How loud each side comes in and goes out, how the sides are connected, and the last seconds',
      below: h('div', {className: 'phase-side'}, h('div', {className: 'row'}, button), note),
      mount(plot, changed) {
        done = changed;
        marks = DAW.points(effect, host, plot, done, [{name: 'Gain', hue: HUE, keys: () => [null, 'gain'], at: () => [KNOB, place(p().gain)], to: (x, y) => ({gain: back(y)})}]);
        plot.querySelector('.band').classList.add('cap');
      },
      sync() { marks?.place(); },
      close() { finding = null; },
      draw(g, W, H) {
        measure();
        const bright = effect.on ? 1 : .35, wide = Math.max(9, W * .02), line = (db, color) => { g.fillStyle = color; g.fillRect(0, Math.round(yOf(db) * H), W, 1); };
        g.globalAlpha = bright;
        for (const db of [-48, -36, -24, -12]) line(db, '#ffffff12');
        line(0, HOT + '70'); line(C.AIM, HUE + '55');
        for (const db of [0, -12, -24, -36, -48]) label(g, String(db).replace('-', '−'), 5, yOf(db) * H + 4, db ? INK : HOT);
        // the meters
        const meter = (x, k, hue, name) => {
          const s = now[k], X = x * W, y = yOf(s.db) * H, zero = yOf(0) * H;
          g.fillStyle = '#ffffff12'; g.fillRect(X, y0 * H, wide, (y1 - y0) * H);
          g.fillStyle = hue; g.globalAlpha = bright * .85; g.fillRect(X, Math.max(y, zero), wide, y1 * H - Math.max(y, zero)); g.globalAlpha = bright;
          if (y < zero) { g.fillStyle = HOT; g.fillRect(X, y, wide, zero - y); }
          if (s.hold > FLOOR) { g.fillStyle = s.hold > 0 ? HOT : '#fff'; g.fillRect(X, yOf(s.hold) * H - 1, wide, 2); }
          label(g, name, X + wide / 2, H - 6, INK, 'center');
        };
        const gap = (wide + 3) / W;
        meter(IN, 0, DIM, 'L'); meter(IN + gap, 1, DIM, 'R'); meter(OUT, 2, SIDES[0], 'L'); meter(OUT + gap, 3, SIDES[1], 'R');
        const top = (a, b) => Math.max(now[a].hold, now[b].hold);
        for (const [name, x, v] of [['In', IN, top(0, 1)], ['Out', OUT, top(2, 3)]]) label(g, `${name} ${say(v)}`, x * W + wide + 1, 14, v > 0 ? HOT : INK, 'center'); // the highest peak of the last seconds
        // how the sides are connected
        const [a, b] = WIRES.map(x => x * W), rows = [.3 * H, .7 * H], m = effect.matrix, live = effect.on, single = p().sound === 'mono', half = (a + b) / 2, mid = H / 2;
        const dot = (x, y, hue, r = 4.5) => { g.fillStyle = hue; g.beginPath(); g.arc(x, y, r, 0, 7); g.fill(); };
        const wire = (x, y, to, end, hue, flipped) => {
          g.strokeStyle = hue; g.lineWidth = 3; g.beginPath(); g.moveTo(x, y); g.bezierCurveTo((x + to) / 2, y, (x + to) / 2, end, to, end); g.stroke();
          if (!flipped) return;
          const cx = x + (to - x) * .3, cy = y + (end - y) * .12; g.fillStyle = '#1c1a26'; g.strokeStyle = '#fff'; g.lineWidth = 1.8; // a circle with a stroke through it: turned around
          g.beginPath(); g.arc(cx, cy, 7, 0, 7); g.fill(); g.stroke(); g.beginPath(); g.moveTo(cx - 6.5, cy + 6.5); g.lineTo(cx + 6.5, cy - 6.5); g.stroke();
        };
        for (const i of [0, 1]) { // from the left, then from the right
          const [l, r] = [m[i * 2], m[i * 2 + 1]];
          if (single) { if (l || r) wire(a, rows[i], half, mid, SIDES[i], live && l + r < 0); }
          else [l, r].forEach((v, k) => { if (v) wire(a, rows[i], b, rows[k], SIDES[i], live && v < 0); });
          dot(a, rows[i], l || r ? SIDES[i] : '#ffffff40'); label(g, 'LR'[i], a, rows[i] - 10, SIDES[i], 'center');
        }
        if (single) { for (const y of rows) wire(half, mid, b, y, '#fff'); dot(half, mid, '#fff', 6); }
        rows.forEach((y, i) => { dot(b, y, '#fff'); label(g, 'LR'[i], b, y - 10, INK, 'center'); });
        // the gain
        const kx = KNOB * W, ky = place(p().gain) * H;
        g.fillStyle = '#ffffff20'; g.fillRect(kx - 2, .14 * H, 4, .72 * H); g.fillStyle = HUE; g.fillRect(kx - 2, Math.min(ky, H / 2), 4, Math.abs(ky - H / 2));
        g.fillStyle = '#ffffff70'; for (const v of [-24, -12, -6, 0, 6, 12, 24]) g.fillRect(kx + 5, Math.round(place(v) * H), v ? 4 : 8, 1);
        label(g, DAW.format(gain, p().gain), kx, H - 6, HUE, 'center');
        // the last seconds
        const x0 = Math.round(PAST * W), count = Math.floor((W - x0) / 2), from = past.length - count, foot = y1 * H;
        g.fillStyle = '#ffffff0b'; g.fillRect(x0, 0, W - x0, H); g.fillStyle = '#ffffff30'; g.fillRect(x0, 0, 1, H);
        const bar = (v, x, hue) => { const y = yOf(v) * H; if (v > FLOOR) { g.fillStyle = hue; g.fillRect(x, y, 2, foot - y); } };
        for (let i = Math.max(0, from); i < past.length; i++) { const c = past[i], x = W - (past.length - i) * 2, out = dB(c.b); bar(out, x, HUE + '70'); if (out > 0) bar(out, x, HOT + '90'); }
        for (const [key, hue, w] of [['a', DIM, 1.2], ['p', '#fff', 1.8]]) { // how high the peaks came in, and how loud it goes out on the whole
          g.strokeStyle = hue; g.lineWidth = w; g.beginPath();
          let smooth = 0;
          for (let i = Math.max(0, from - 20); i < past.length; i++) { const c = past[i], v = key === 'a' ? dB(c.a) : (smooth += (c.p / c.n - smooth) * .12, 10 * Math.log10(smooth + 1e-9)); if (i >= from) g.lineTo(W - (past.length - i) * 2 + 1, yOf(v) * H); }
          g.stroke();
        }
        const mean = past.slice(-75).reduce((s, c) => [s[0] + c.p, s[1] + c.n], [0, 0]), whole = 10 * Math.log10(mean[0] / Math.max(1, mean[1]) + 1e-9);
        label(g, `Average ${say(whole)} dB`, x0 + 9, 14, '#fff'); label(g, 'Peaks out', x0 + 9, H - 6, HUE); label(g, 'in', x0 + 9 + 58, H - 6, DIM);
        label(g, `Aim ${say(C.AIM, 0)}`, W - 6, yOf(C.AIM) * H - 5, HUE, 'right');
        const loss = 10 * Math.log10(mono[0] / Math.max(mono[1], 1e-12) + 1e-6), heard = mono[1] > 1e-6;
        label(g, single && live ? 'You hear it in mono' : heard ? `In mono ${loss > -.05 ? '0' : say(loss)} dB` : 'In mono', W - 6, 14, single && live ? '#fff' : heard && loss < -6 ? HOT : INK, 'right');
        g.globalAlpha = 1;
      }
    };
  });
}
