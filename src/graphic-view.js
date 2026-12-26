'use strict';
/* The picture for the Graphic EQ: ten sliders on top of the spectrum, with the curve they make together. A slider can be dragged by its cap,
   or a line can be drawn across all of them. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', HUE = '#ffb454';
  const {xOf, fOf} = DAW.pictureScale, MID = .43, TALL = .335; // of the height, for 12 decibels
  const yOf = db => MID - db / 12 * TALL, dbOf = y => { const v = (MID - y) / TALL * 12; return Math.abs(v) < .35 ? 0 : v; };

  DAW.effectViews.graphic = DAW.knobView((effect, host) => {
    const {HZ, IDS, schema} = effect.constructor, p = () => effect.params, label = DAW.pictureLabel, X = HZ.map(xOf);
    const list = HZ.map((f, i) => ({name: schema.find(s => s.id === IDS[i]).label, hue: HUE, keys: () => [null, IDS[i]], at: () => [X[i], yOf(p()[IDS[i]])], to: (x, y) => ({[IDS[i]]: dbOf(y)})}));
    let marks = null, key = '', line = null, evened = 0;
    return {
      label: 'Ten sliders, the curve they make, and the sound',
      mount(plot, done) {
        marks = DAW.points(effect, host, plot, done, list);
        for (const n of plot.querySelectorAll('.band')) n.classList.add('cap');
        // drawing across the sliders
        let d = null;
        const spot = e => { const r = plot.getBoundingClientRect(); return [(e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height]; };
        plot.addEventListener('pointerdown', e => { if (e.button || e.target.closest('.band')) return; d = {from: spot(e), x: e.clientX, y: e.clientY, key: 'draw' + performance.now(), on: false}; plot.setPointerCapture(e.pointerId); });
        plot.addEventListener('pointermove', e => {
          if (!d || (!d.on && Math.hypot(e.clientX - d.x, e.clientY - d.y) < 4)) return;
          const [x0, y0] = d.from, [x1, y1] = spot(e), near = X.reduce((best, x, i) => Math.abs(x - x1) < Math.abs(X[best] - x1) ? i : best, 0);
          d.on = true; d.from = [x1, y1];
          host.touch(d.key);
          X.forEach((x, i) => { // those that were passed since the last move, and the one nearest to the pointer
            const passed = x >= Math.min(x0, x1) && x <= Math.max(x0, x1);
            if (!passed && i !== near) return;
            const v = clamp(dbOf(passed && x1 !== x0 ? y0 + (y1 - y0) * (x - x0) / (x1 - x0) : y1), -12, 12);
            if (v !== p()[IDS[i]]) effect.set(IDS[i], v);
          });
          done();
        });
        for (const n of ['pointerup', 'pointercancel']) plot.addEventListener(n, () => { d = null; });
      },
      sync() { marks?.place(); },
      draw(g, W, H) {
        const now = JSON.stringify(p()), base = (MID + TALL) * H, foot = H * .86, w = Math.round(W / 60);
        g.globalAlpha = effect.on ? 1 : .35;
        DAW.pictureSpectrum(g, effect.came.node, W, foot, '#8f8aa840');
        DAW.pictureSpectrum(g, effect.look.node, W, foot, HUE + '30');
        for (const db of [-12, -6, 0, 6, 12]) { g.fillStyle = db ? '#ffffff14' : '#ffffff45'; g.fillRect(0, Math.round(yOf(db) * H), W, 1); }
        if (key !== now) { // only when something was turned
          key = now;
          const db = effect.answer();
          line = Float32Array.from({length: 257}, (_, i) => db(fOf(i / 256)));
          evened = effect.evened;
        }
        HZ.forEach((f, i) => {
          const x = Math.round(X[i] * W), v = p()[IDS[i]];
          g.fillStyle = '#ffffff20'; g.fillRect(x - 2, (MID - TALL) * H, 4, TALL * 2 * H);
          if (v) { const y = yOf(v) * H, z = MID * H; g.fillStyle = HUE + 'b0'; g.fillRect(x - 2, Math.min(y, z), 4, Math.abs(y - z)); }
        });
        const trace = () => { g.beginPath(); line.forEach((v, i) => g.lineTo(i / 256 * W, clamp(yOf(v), .015, .85) * H)); };
        trace(); g.lineTo(W, MID * H); g.lineTo(0, MID * H); g.closePath(); g.fillStyle = HUE + '1c'; g.fill();
        trace(); g.strokeStyle = HUE; g.lineWidth = 2.5; g.lineJoin = 'round'; g.stroke();
        HZ.forEach((f, i) => {
          const v = p()[IDS[i]], x = X[i] * W, text = f >= 1000 ? f / 1000 + 'k' : String(f), at = clamp(x, 16, W - 16);
          label(g, text, at, H - 6, INK, 'center');
          if (v) label(g, (v > 0 ? '+' : '−') + Math.abs(v).toFixed(1), at, H - 20, HUE, 'center');
        });
        for (const db of [12, -12]) label(g, (db > 0 ? '+' : '−') + '12', W - 5, yOf(db) * H + (db > 0 ? -5 : 13), INK, 'right');
        if (evened && Math.abs(evened) >= .05) label(g, `Kept as loud: ${evened > 0 ? '+' : '−'}${Math.abs(evened).toFixed(1)} dB`, W * .5, 14, INK, 'center');
        else if (IDS.every(id => !p()[id])) label(g, 'Drag a slider, or draw a line across them', W * .5, 14, INK, 'center');
        g.globalAlpha = 1;
      }
    };
  });
}
