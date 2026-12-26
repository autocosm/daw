'use strict';
/* The picture for the ring modulator. On the left, the sound that comes in and what comes out of it by frequency, with the
   carrier to drag: sideways its frequency, up and down the mix. Lines go from the loudest tone coming in to the two that it turns into.
   On the right, the wave that sweeps the carrier. */
{
  const {clamp} = DAW, INK = '#c9c7d4', SIDES = ['#6fd3ff', '#ff9a8f'], HUE = {carrier: '#ffd84d', low: '#a5e36a', high: '#ffa552'};
  const {xOf, fOf, SPAN} = DAW.pictureScale, wide = 1 - DAW.PAD, LOW = 20, TOP = .14, BASE = .84; // of the height
  const x0 = .07; // the carrier goes lower than the picture, so its lowest place is at the left edge

  DAW.effectViews.ring = DAW.knobView((effect, host) => {
    const C = effect.constructor, schema = id => C.schema.find(p => p.id === id), show = id => DAW.format(schema(id), effect.params[id]), label = DAW.pictureLabel;
    const p = () => effect.params, side = DAW.picturePad(effect, 'depth', 'Depth'), hold = {};
    const f = () => p().tune === 'note' ? DAW.mtof(p().pitch) : p().freq;
    /* Below 20 Hz a carrier has a strip of its own at the left, where it is heard as a movement and not as a tone. */
    const place = v => (v >= LOW ? x0 + xOf(v) * (1 - x0) : x0 * Math.max(0, Math.log(v / .5) / Math.log(LOW / .5))) * wide;
    const back = x => { x /= wide; return x >= x0 ? fOf((x - x0) / (1 - x0)) : .5 * (LOW / .5) ** clamp(x / x0, 0, 1); };
    const list = [
      {name: 'Carrier and mix', hue: HUE.carrier, keys: () => [p().tune === 'note' ? 'pitch' : 'freq', 'mix'], at: () => [Math.max(.012, place(f())), BASE - p().mix * (BASE - TOP)],
        to: (x, y) => ({...p().tune === 'note' ? {pitch: 69 + 12 * Math.log2(back(x) / 440)} : {freq: back(x)}, mix: (BASE - y) / (BASE - TOP)})},
      {name: 'Low cut', hue: HUE.low, ring: true, keys: () => ['lowCut', null], at: () => [place(p().lowCut), .93], to: x => ({lowCut: back(x)})},
      {name: 'High cut', hue: HUE.high, ring: true, keys: () => ['highCut', null], at: () => [place(p().highCut), .93], to: x => ({highCut: back(x)})},
      side.point
    ];
    let marks = null, tone = 0;
    const bins = new Float32Array(2048);
    /* The loudest tone coming in, or 0. */
    const loudest = () => {
      const node = effect.came.node, hz = node.context.sampleRate / node.fftSize;
      node.getFloatFrequencyData(bins);
      let best = 0, at = -75;
      for (let i = 2; i < 6000 / hz; i++) if (bins[i] > at) { at = bins[i]; best = i; }
      if (!best) return 0;
      const [a, b, c] = [bins[best - 1], bins[best], bins[best + 1]], d = a - 2 * b + c;
      return (best + (d < 0 ? (a - c) / 2 / d : 0)) * hz;
    };
    return {
      label: 'The carrier, and what it makes of the sound',
      mount(plot, done) { marks = DAW.points(effect, host, plot, done, list); },
      sync() { marks?.place(); },
      draw(g, all, H) {
        const W = Math.round(all * wide), bright = effect.on ? 1 : .35, X = v => place(v) * all, now = effect.phase, from = Math.round(x0 * W), pace = effect.paceOf(p()), swing = pace.swing;
        g.save(); g.beginPath(); g.rect(0, 0, W, H); g.clip();
        g.save(); g.translate(from, 0);
        DAW.pictureSpectrum(g, effect.came.node, W - from, H * .86, '#8f8aa84d');
        DAW.pictureSpectrum(g, effect.look.node, W - from, H * .86, HUE.carrier + '38');
        g.restore();
        g.fillStyle = '#ffffff0a'; g.fillRect(0, 0, from, H); g.fillStyle = '#ffffff30'; g.fillRect(from, 0, 1, H);
        const lines = [50, 100, 200, 500, 1000, 2000, 5000, 10000];
        for (const v of lines) { g.fillStyle = '#ffffff1e'; g.fillRect(Math.round(X(v)), 0, 1, H); }
        g.fillStyle = '#ffffff45'; g.fillRect(0, Math.round(H * .86), W, 1);
        g.globalAlpha = bright;
        // what Low cut and High cut leave
        g.strokeStyle = '#ffffff66'; g.lineWidth = 2; g.beginPath(); g.moveTo(X(p().lowCut), H * .93); g.lineTo(X(p().highCut), H * .93); g.stroke();
        // how far the carrier is swept, and where it is on each side
        const sides = effect.widens ? ['left', 'right'] : ['left'], base = H * .86, foreign = effect.foreign;
        if (!foreign) {
          if (swing > 0) { const a = X(Math.max(.5, pace.left - swing)), b = X(pace.right + swing); g.fillStyle = HUE.carrier + '1a'; g.fillRect(a, 0, Math.max(1, b - a), base); }
          sides.forEach((s, i) => {
            const at = Math.max(.5, pace[s] + swing * Math.sin(now * 2 * Math.PI)), x = X(at);
            g.fillStyle = sides.length > 1 ? SIDES[i] : HUE.carrier; g.fillRect(x - 1, 0, 2, base);
            g.beginPath(); g.moveTo(x - 5, 0); g.lineTo(x + 5, 0); g.lineTo(x, 7); g.fill();
          });
        }
        // the loudest tone, and the two it turns into
        const heard = loudest();
        tone = heard ? tone && Math.abs(Math.log(heard / tone)) < .3 ? tone * .7 + heard * .3 : heard : 0;
        if (tone && !foreign) {
          const y = H * .5, tx = X(tone), wet = Math.min(1, 2 * p().mix);
          sides.forEach((s, i) => {
            g.strokeStyle = sides.length > 1 ? SIDES[i] : HUE.carrier; g.lineWidth = 1.5; g.globalAlpha = bright * (.25 + .6 * wet);
            for (const v of effect.targets(tone, s, swing * Math.sin(now * 2 * Math.PI))) {
              const x = X(Math.max(1, v)); if (Math.abs(x - tx) < 2) continue;
              g.beginPath(); g.moveTo(tx, base); g.quadraticCurveTo((tx + x) / 2, base - Math.min(H * .45, Math.abs(x - tx) * .5 + 14), x, base); g.stroke();
              const lean = x > tx ? -1 : 1; g.fillStyle = g.strokeStyle; g.beginPath(); g.moveTo(x, base); g.lineTo(x + lean * 7, base - 8); g.lineTo(x + lean * 9, base - 1); g.fill();
            }
          });
          g.globalAlpha = bright; g.fillStyle = '#fff'; g.beginPath(); g.arc(tx, base, 4, 0, 7); g.fill();
        }
        for (const v of lines) label(g, v >= 1000 ? v / 1000 + 'k' : v, X(v) + 4, 16, INK);
        const [cx, cy] = list[0].at(), right = cx * all > W - 190, name = foreign ? 'Mix' : `${show(p().tune === 'note' ? 'pitch' : 'freq')}, mix`;
        label(g, `${name} ${show('mix')}`, cx * all + (right ? -15 : 15), cy * H + 4, HUE.carrier, right ? 'right' : 'left');
        if (p().lowCut > 20) label(g, show('lowCut'), X(p().lowCut) - 13, H * .93 + 4, HUE.low, 'right');
        if (p().highCut < 20000) { const x = X(p().highCut), left = x > W - 70; label(g, show('highCut'), x + (left ? -13 : 13), H * .93 + 4, HUE.high, left ? 'right' : 'left'); }
        if (foreign) label(g, `Multiplied by ${host.track(effect.key)?.name ?? ''}`, from + 10, H * .82, HUE.carrier);
        if (sides.length > 1) ['L', 'R'].forEach((s, i) => label(g, s, W - 28 + i * 14, 33, SIDES[i]));
        g.restore();
        g.globalAlpha = bright;
        side.draw(g, all, H, [0], [foreign ? '#8f8aa8' : '#fff']);
        g.globalAlpha = 1;
      }
    };
  });
}
