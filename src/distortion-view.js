'use strict';
/* The picture for Distortion, in two parts.
   - Left, by frequency: what goes into the bend (Tight and Focus) and what is made of it afterwards (Low, Mid, High, Top and the cabinet), over the
     sound that comes in and goes out. On the rails below, what stays clean and what is cut.
   - Right: the bend itself, with Drive and Lean to drag, how far the sound reaches into it now, and the overtones that it adds. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', HUE = {before: '#ffa552', after: '#74bdff', drive: '#ff6b5e', clean: '#a5e36a', even: '#d9a2ff'};
  const {xOf, fOf} = DAW.pictureScale, F = .64, MID = .4, TALL = .31, MOST = 18, BASE = .79, RAILS = [.86, .95], N = 257, SIDE = .055; // of the picture; TALL is for MOST decibels
  const yOf = db => MID - db / MOST * TALL, dbOf = y => { const v = (MID - y) / TALL * MOST; return Math.abs(v) < .4 ? 0 : v; };
  const BEND = [.07, .56], TONES = [.64, .9], LAST = 12; // where the bend and the overtones are in the height, and how many

  DAW.effectViews.distortion = DAW.knobView((effect, host) => {
    const C = effect.constructor, schema = id => C.schema.find(p => p.id === id), show = id => DAW.format(schema(id), effect.params[id]), label = DAW.pictureLabel, p = () => effect.params;
    const x0 = F + SIDE, x1 = 1 - SIDE / 2, span = x1 - x0, deep = schema('drive').max;
    const bell = (name, f, g, hue, q) => ({name, hue, f, g, q, keys: () => [f, g], at: () => [xOf(p()[f]) * F, yOf(p()[g])], to: (x, y) => ({[f]: fOf(x / F), [g]: dbOf(y)})});
    const cut = (name, f, hue, rail, off) => ({name, hue, f, ring: true, keys: () => [f, null], at: () => [clamp(xOf(p()[f]) * F, .011, F - .008), RAILS[rail]], to: x => ({[f]: off === 'low' && x <= .013 ? 20 : off === 'high' && x >= F - .012 ? 20000 : fOf(x / F)})});
    const list = [
      bell('Focus', 'focusFreq', 'focus', HUE.before), bell('Low', 'lowFreq', 'low', HUE.after), bell('Mid', 'midFreq', 'mid', HUE.after, 'midQ'), bell('High', 'highFreq', 'high', HUE.after),
      cut('Tight', 'tight', HUE.before, 0, 'low'), cut('Top', 'top', HUE.after, 0, 'high'), cut('Clean below', 'clean', HUE.clean, 1, 'low'),
      {name: 'Drive and lean', hue: HUE.drive, keys: () => ['lean', 'drive'], at: () => [x0 + (p().lean + 1) / 2 * span, BEND[1] - p().drive / deep * (BEND[1] - BEND[0])],
        to: (x, y) => { const lean = (x - x0) / span * 2 - 1; return {lean: Math.abs(lean) < .04 ? 0 : lean, drive: (BEND[1] - y) / (BEND[1] - BEND[0]) * deep}; }}
    ];
    let marks = null, done = null, pick = 0, bar = null, key = '', curves = null, bend = null, tones = [], heard = '', reach = 0;

    /* The numbers of the picked point. */
    function makeBar() {
      const el = h('div', {className: 'space-bar'}, h('div', {className: 'space-numbers'}));
      let was = -1;
      for (const n of ['pointerdown', 'dblclick']) el.addEventListener(n, e => e.stopPropagation());
      el.sync = () => {
        if (was !== pick) {
          was = pick;
          const t = list[pick], read = id => DAW.readout({...schema(id), group: C.label}, () => p()[id], v => { host.touch(id); effect.set(id, v); done(); });
          el.parts = [t.g, t.f, t.q].filter(Boolean).map(read);
          el.firstChild.style.setProperty('--hue', t.hue);
          el.firstChild.replaceChildren(h('i', {}), h('b', {}, t.name), ...el.parts.flatMap((x, i) => i === 2 ? [h('span', {}, 'Q'), x] : [x]));
        }
        for (const x of el.parts) x.sync();
      };
      return el;
    }
    const total = filters => { const sr = effect.ctx.sampleRate; return Float32Array.from({length: N}, (_, i) => { const f = fOf(i / (N - 1)); return filters.reduce((sum, [type, at, db, q]) => sum + (type === 'peaking' && !db || type.endsWith('shelf') && !db ? 0 : DAW.biquadDb(type, at, db, /pass/.test(type) ? 10 ** (q / 20) : q, sr, f)), 0); }); };
    /* The overtones of a plain wave as loud as the sound is now, in decibels under the loudest. */
    function overtones(level) {
      const n = 96, wave = C.bent(p(), Array.from({length: n}, (_, i) => level * Math.sin((i + .5) / n * 2 * Math.PI)));
      const all = Array.from({length: LAST}, (_, k) => { let a = 0, b = 0; wave.forEach((v, i) => { const w = (k + 1) * (i + .5) / n * 2 * Math.PI; a += v * Math.cos(w); b += v * Math.sin(w); }); return Math.hypot(a, b); }), top = Math.max(...all, 1e-9);
      return all.map(v => 20 * Math.log10(v / top + 1e-6));
    }
    const samples = new Float32Array(1024);

    return {
      label: 'What is shaped before and after the drive by frequency, how the drive bends the wave, and the overtones it adds',
      mount(plot, changed) {
        done = changed;
        marks = DAW.points(effect, host, plot, done, list);
        plot.append(bar = makeBar());
        const nodes = [...plot.querySelectorAll('.band')], over = e => nodes.indexOf(e.target.closest?.('.band'));
        plot.addEventListener('focusin', e => { const i = over(e); if (i >= 0 && list[i].f) { pick = i; bar.sync(); } });
        plot.addEventListener('wheel', e => { // how wide Mid is
          if (e.offsetX > plot.clientWidth * F && !e.target.closest('.band')) return;
          const i = over(e), t = list[i >= 0 ? i : pick];
          if (!t.q) return;
          e.preventDefault(); pick = list.indexOf(t);
          const q = schema(t.q);
          host.touch('wheel' + t.q); effect.set(t.q, clamp(p()[t.q] * Math.exp((e.deltaY || e.deltaX) * (e.shiftKey ? .0006 : .003)), q.min, q.max)); done();
        }, {passive: false});
      },
      sync() { marks?.place(); bar?.sync(); },
      draw(g, W, H) {
        const now = JSON.stringify(p()), bright = effect.on ? 1 : .35, w = Math.round(W * F), base = BASE * H;
        if (now !== key) { // only when something was turned
          key = now;
          curves = [total(C.before(p())), total([...C.after(p()), ...p().cab === 'none' ? [] : C.box(p())])];
          const still = C.VOICES[p().voice].bends, k = C.gains(p()), off = C.off(p()), at = x => still.reduce((v, f, i) => f(clamp(v * k[i] + (i ? 0 : off), -8, 8)) - f(i ? 0 : off), x);
          bend = Float32Array.from({length: 161}, (_, i) => at((i / 80 - 1) ** 3)); // quiet sound gets most of the width and the height, or a strong drive would be a plain step;
        }
        // ---------- how far the sound reaches into the bend
        effect.felt.node.getFloatTimeDomainData(samples);
        let peak = 0; for (const v of samples) { const m = Math.abs(v); if (m > peak) peak = m; }
        reach = Math.max(peak * 8 / C.gains(p())[0], reach * .93);
        const level = reach > .002 ? Math.min(1, reach) : .25, step = Math.round(20 * Math.log10(level)) + now;
        if (step !== heard) { heard = step; tones = overtones(level); }
        // ---------- by frequency
        g.globalAlpha = bright;
        g.save(); g.beginPath(); g.rect(0, 0, w, H); g.clip();
        DAW.pictureSpectrum(g, effect.came.node, w, base, '#8f8aa84d');
        DAW.pictureSpectrum(g, effect.look.node, w, base, HUE.drive + '40');
        const lines = [50, 100, 200, 500, 1000, 2000, 5000, 10000];
        for (const f of lines) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(xOf(f) * w), 0, 1, base); }
        for (const db of [-12, 0, 12]) { g.fillStyle = db ? '#ffffff14' : '#ffffff45'; g.fillRect(0, Math.round(yOf(db) * H), w, 1); }
        g.fillStyle = '#ffffff30'; g.fillRect(0, Math.round(base), w, 1);
        g.save(); g.beginPath(); g.rect(0, 0, w, base); g.clip();
        for (const [line, hue] of [[curves[1], HUE.after], [curves[0], HUE.before]]) {
          g.strokeStyle = hue; g.lineWidth = 2.5; g.lineJoin = 'round'; g.beginPath();
          line.forEach((v, i) => g.lineTo(i / (N - 1) * w, yOf(Math.max(v, -40)) * H)); g.stroke();
        }
        g.restore();
        for (const f of lines) label(g, f >= 1000 ? f / 1000 + 'k' : f, xOf(f) * w + 4, base - 5, INK);
        label(g, 'Before the drive', w - 8, 16, HUE.before, 'right'); label(g, p().cab === 'none' ? 'After it' : 'After it, with cabinet', w - 8, 31, HUE.after, 'right');
        // the rails
        const [r0, r1] = RAILS.map(y => y * H), tx = list[4].at()[0] * W, hx = list[5].at()[0] * W, cx = list[6].at()[0] * W, low = p().clean > 20;
        g.fillStyle = '#ffffff1c'; g.fillRect(0, r0 - 1, w, 2); g.fillRect(0, r1 - 1, w, 2);
        g.fillStyle = HUE.drive + 'c0'; g.fillRect(Math.max(tx, low ? cx : 0), r0 - 1.5, Math.max(0, hx - Math.max(tx, low ? cx : 0)), 3);
        if (low) { g.fillStyle = HUE.clean + '1c'; g.fillRect(0, 0, cx, base); g.fillStyle = HUE.clean; g.fillRect(0, r1 - 1.5, cx, 3); }
        label(g, `Tight ${show('tight')}`, tx + 13, r0 + 4, HUE.before);
        label(g, p().top >= 20000 ? 'Top open' : `Top ${show('top')}`, hx - 13, r0 + 4, HUE.after, 'right');
        label(g, low ? `Clean below ${show('clean')}` : 'Clean below: off', cx + 13, r1 + 4, HUE.clean);
        list.slice(0, 4).forEach(t => { const [x, y] = t.at(); if (p()[t.g] || t === list[pick]) label(g, t.name, x * W, y * H + (p()[t.g] < 0 ? 23 : -14), t.hue, 'center'); });
        g.restore();
        // ---------- the bend
        const X = x0 * W, wide = span * W, top = BEND[0] * H, tall = (BEND[1] - BEND[0]) * H, my = top + tall / 2, mx = X + wide / 2;
        g.fillStyle = '#ffffff0b'; g.fillRect(w, 0, W - w, H); g.fillStyle = '#ffffff30'; g.fillRect(w, 0, 1, H);
        const r = Math.cbrt(Math.min(1, reach)) * wide / 2;
        if (r > 1) { g.fillStyle = HUE.drive + '2e'; g.fillRect(mx - r, top, r * 2, tall); }
        g.fillStyle = '#ffffff2a'; g.fillRect(X, Math.round(my), wide, 1); g.fillRect(Math.round(mx), top, 1, tall);
        const most = Math.max(...bend.map(Math.abs), .05);
        g.strokeStyle = '#fff'; g.lineWidth = 2.5; g.beginPath(); bend.forEach((v, i) => g.lineTo(X + i / 160 * wide, my - Math.cbrt(v / most) * tall * .46)); g.stroke();
        const [dx, dy] = list[7].at();
        g.fillStyle = HUE.drive + '80'; g.fillRect(dx * W - 1, dy * H, 2, BEND[1] * H - dy * H);
        label(g, `Drive ${show('drive')}`, w + 9, H - 6, HUE.drive);
        if (p().lean) label(g, `Lean ${show('lean')}`, W - 8, H - 6, HUE.even, 'right');
        const shut = p().gate > -80 && peak * 8 / C.gains(p())[0] < 10 ** (p().gate / 20);
        if (shut) label(g, 'Gate closed', mx, top - 3, INK, 'center');
        // ---------- the overtones
        const foot = TONES[1] * H, high = (TONES[1] - TONES[0]) * H, each = (W - w - 16) / LAST;
        tones.forEach((db, i) => {
          const y = clamp((db + 54) / 54, .012, 1) * high;
          g.fillStyle = i ? i % 2 ? HUE.even : '#ffd84d' : '#fff'; g.fillRect(w + 9 + i * each, foot - y, each - 3, y);
        });
        label(g, 'Overtones', w + 9, TONES[0] * H - 3, INK);
        g.globalAlpha = 1;
      }
    };
  });
}
