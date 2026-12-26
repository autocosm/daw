'use strict';
/* The picture for the rotary speaker. On the left, which notes go to the horn and which to the drum. In the middle, both from above
   as they turn, with the two microphones to drag. On the right, how fast they turn: the points are the slow and the fast speed, the dots
   where horn and drum are now. */
{
  const {clamp} = DAW, INK = '#c9c7d4', SIDES = ['#6fd3ff', '#ff9a8f'], HUE = {horn: '#ffd84d', drum: '#ffa552', cut: '#a5e36a', slow: '#74bdff', fast: '#d9a2ff'};
  const {xOf, fOf} = DAW.pictureScale, LEFT = .32, RIGHT = .27; // of the picture's width
  const TOP = .16, BASE = .68; // of the height

  DAW.effectViews.rotary = DAW.knobView((effect, host) => {
    const C = effect.constructor, schema = id => C.schema.find(p => p.id === id), show = id => DAW.format(schema(id), effect.params[id]), label = DAW.pictureLabel, p = () => effect.params;
    let marks = null, plot = null, W = 800, H = 200;
    // ---------- the cabinet from above
    const size = () => { W = plot?.clientWidth || W; H = plot?.clientHeight || H; };
    const middle = () => ({x: W * (LEFT + (1 - LEFT - RIGHT) / 2), y: H * .44});
    const room = () => Math.min(H * .5, W * (1 - LEFT - RIGHT) / 2 - 16), body = () => room() * .42; // how far away a microphone can be, and the cabinet's size
    const away = d => body() + 10 + d * (room() - body() - 10);
    const mic = side => { const {x, y} = middle(), a = p().angle / 360 * Math.PI, r = away(p().distance); return [x + side * Math.sin(a) * r, y + Math.cos(a) * r]; };
    // ---------- speeds
    const LO = .15, HI = 14, sx = hz => 1 - RIGHT + RIGHT * (.09 + .82 * clamp(Math.log(hz / LO) / Math.log(HI / LO), 0, 1)), shz = x => LO * (HI / LO) ** clamp(((x - 1 + RIGHT) / RIGHT - .09) / .82, 0, 1);
    const up = id => BASE - DAW.toPos(schema(id), p()[id]) * (BASE - TOP - .1), down = (id, y) => DAW.toVal(schema(id), clamp((BASE - y) / (BASE - TOP - .1), 0, 1));
    const list = [
      {name: 'Crossover and balance', hue: HUE.horn, keys: () => ['split', 'balance'], at: () => [xOf(p().split) * LEFT, .5 - p().balance * .3], to: (x, y) => ({split: fOf(x / LEFT), balance: Math.abs(.5 - y) < .012 ? 0 : (.5 - y) / .3})},
      {name: 'High cut', hue: HUE.cut, ring: true, keys: () => ['highCut', null], at: () => [xOf(p().highCut) * LEFT, .9], to: x => ({highCut: fOf(x / LEFT)})},
      {name: 'Microphones', hue: SIDES[1], keys: () => ['angle', 'distance'], turned: [false, true], at: () => { size(); const [x, y] = mic(1); return [x / W, y / H]; },
        to: (x, y) => { const c = middle(), dx = Math.max(0, x * W - c.x), dy = y * H - c.y; return {angle: clamp(Math.atan2(dx, dy) / Math.PI * 360, 0, 180), distance: (Math.hypot(dx, dy) - body() - 10) / Math.max(1, room() - body() - 10)}; }},
      {name: 'Slow speed and drum speed', hue: HUE.slow, keys: () => ['slow', 'drum'], at: () => [sx(p().slow), up('drum')], to: (x, y) => ({slow: shz(x), drum: down('drum', y)})},
      {name: 'Fast speed and speed-up', hue: HUE.fast, keys: () => ['fast', 'rise'], at: () => [sx(p().fast), up('rise')], to: (x, y) => ({fast: shz(x), rise: down('rise', y)})}
    ];
    /* How loud a frequency is in the horn (`high`) or the drum. */
    const part = (f, high) => { const {split, highCut, balance} = p(), a = (f / split) ** 4, b = (f / highCut) ** 4; return Math.min(1, high ? 1 + balance : 1 - balance) * (high ? a / (1 + a) / Math.sqrt(1 + b) : 1 / (1 + a)); };
    return {
      label: 'The rotary speaker from above, its crossover and its speeds',
      mount(el, done) { plot = el; marks = DAW.points(effect, host, plot, done, list); new ResizeObserver(() => marks.place()).observe(plot); },
      sync() { marks?.place(); },
      draw(g, all, tall) {
        W = all; H = tall;
        const bright = effect.on ? 1 : .35, A = Math.round(LEFT * W), Z = Math.round((1 - RIGHT) * W), now = effect.now;
        // ---------- crossover
        g.save(); g.beginPath(); g.rect(0, 0, A, H); g.clip();
        DAW.pictureSpectrum(g, effect.look.node, A, H * .86);
        for (const f of [100, 1000, 10000]) { g.fillStyle = '#ffffff1e'; g.fillRect(Math.round(xOf(f) * A), 0, 1, H); }
        g.globalAlpha = bright;
        for (const high of [false, true]) {
          const hue = high ? HUE.horn : HUE.drum;
          g.beginPath();
          for (let x = 0; x <= A; x += 2) { const v = 20 * Math.log10(part(fOf(x / A), high) + 1e-5); g.lineTo(x, H * clamp(.3 - v / 60, 0, .86)); }
          g.strokeStyle = hue; g.lineWidth = 2; g.lineJoin = 'round'; g.stroke();
          g.lineTo(A, H * .86); g.lineTo(0, H * .86); g.closePath(); g.fillStyle = hue + '16'; g.fill();
        }
        g.fillStyle = HUE.horn + '70'; g.fillRect(Math.round(xOf(p().split) * A), 0, 1, H * .86);
        for (const f of [100, 1000]) label(g, f < 1000 ? f : '1k', xOf(f) * A + 4, H * .9, INK);
        label(g, 'Drum', 9, 17, HUE.drum); label(g, 'Horn', A - 9, 17, HUE.horn, 'right');
        const [cx, cy] = list[0].at(), flip = cx * W > A - 90;
        label(g, `${show('split')}${Math.abs(p().balance) > .005 ? `, ${show('balance')}` : ''}`, cx * W + (flip ? -14 : 14), cy * H + 4, HUE.horn, flip ? 'right' : 'left');
        g.restore();
        // ---------- from above
        g.globalAlpha = bright;
        const c = middle(), R = body(), point = (turn, r) => { const a = (turn - .5) * 2 * Math.PI; return [c.x - Math.sin(a) * r, c.y + Math.cos(a) * r]; }; // half a turn points at the listener, down
        g.save(); g.beginPath(); g.rect(A, 0, Z - A, H); g.clip();
        g.fillStyle = '#ffffff12'; g.strokeStyle = '#ffffff45'; g.lineWidth = 1.5;
        g.beginPath(); g.roundRect(c.x - R, c.y - R, R * 2, R * 2, 7); g.fill(); g.stroke();
        for (const d of [0, .5, 1]) { g.strokeStyle = '#ffffff14'; g.beginPath(); g.arc(c.x, c.y, away(d), 0, 7); g.stroke(); }
        // the drum: a scoop on one side of a wheel
        const wheel = R * .86, sweep = Math.min(.45, now.drum.hz * .035);
        g.fillStyle = HUE.drum + '26'; g.beginPath(); g.arc(c.x, c.y, wheel, 0, 7); g.fill();
        const da = Math.PI / 2 + (now.drum.turn - .5) * 2 * Math.PI, ha = Math.PI / 2 + (now.horn.turn - .5) * 2 * Math.PI;
        g.fillStyle = HUE.drum + 'a0'; g.beginPath(); g.arc(c.x, c.y, wheel, da - .8 - sweep, da + .8); g.arc(c.x, c.y, wheel * .72, da + .8, da - .8 - sweep, true); g.fill();
        // the horn, with a blind one on the other side for balance
        const cone = (a, color, fill) => { g.save(); g.translate(c.x, c.y); g.rotate(a); g.beginPath(); g.moveTo(0, -R * .07); g.quadraticCurveTo(R * .4, -R * .09, R * .66, -R * .24); g.lineTo(R * .66, R * .24); g.quadraticCurveTo(R * .4, R * .09, 0, R * .07); g.closePath(); g.fillStyle = color; if (fill) g.fill(); else { g.strokeStyle = color; g.lineWidth = 1.5; g.stroke(); } g.restore(); };
        cone(ha + Math.PI, HUE.horn + '60', false);
        for (let k = 3; k > 0; k--) if (now.horn.hz > 2) { g.globalAlpha = bright * .16; cone(ha - k * Math.min(.25, now.horn.hz * .03), HUE.horn, true); }
        g.globalAlpha = bright; cone(ha, HUE.horn, true);
        g.fillStyle = '#1c1a26'; g.beginPath(); g.arc(c.x, c.y, R * .1, 0, 7); g.fill();
        // microphones, and how much sound each gets from the horn
        for (const [i, side] of [-1, 1].entries()) {
          const [x, y] = mic(side), face = (1 + Math.cos(2 * Math.PI * (now.horn.turn - .5 + side * p().angle / 720))) / 2, dx = c.x - x, dy = c.y - y, l = Math.hypot(dx, dy) || 1;
          const start = [x + dx / l * (l - R * .7), y + dy / l * (l - R * .7)];
          g.strokeStyle = SIDES[i]; g.globalAlpha = bright * (.1 + .75 * face); g.lineWidth = 1 + 3 * face; g.beginPath(); g.moveTo(...start); g.lineTo(x, y); g.stroke();
          g.globalAlpha = bright; g.fillStyle = SIDES[i]; g.beginPath(); g.arc(x, y, i ? 9 : 6.5, 0, 7); g.fill();
        }
        const [lx, ly] = mic(-1), [rx, ry] = mic(1), low = Math.min(H - 8, ly + 21);
        if (rx - lx > 30) { label(g, 'L', lx, low, SIDES[0], 'center'); label(g, 'R', rx, low, SIDES[1], 'center'); }
        label(g, `Mics ${show('angle')} apart, distance ${show('distance')}`, c.x, 15, SIDES[1], 'center');
        g.restore();
        // ---------- speeds
        g.globalAlpha = 1;
        g.fillStyle = '#ffffff0b'; g.fillRect(Z, 0, W - Z, H); g.fillStyle = '#ffffff30'; g.fillRect(A, 0, 1, H); g.fillRect(Z, 0, 1, H);
        for (const v of [.2, 1, 5, 10]) { const x = Math.round(sx(v) * W); g.fillStyle = '#ffffff17'; g.fillRect(x, 0, 1, H); g.font = `500 11px ${DAW.FONT}`; g.fillStyle = INK; g.textAlign = 'center'; if (v !== 10) g.fillText(v + ' Hz', x, H - 6); g.textAlign = 'left'; }
        g.globalAlpha = bright;
        const ends = [sx(p().slow) * W, sx(p().fast) * W], line = H * .78;
        for (const [k, y] of [['horn', line - 9], ['drum', line + 9]]) {
          const r = k === 'horn' ? 1 : p().drum, hz = now[k].hz, on = hz > LO;
          g.strokeStyle = HUE[k] + '55'; g.lineWidth = 3; g.lineCap = 'round'; g.beginPath(); g.moveTo(sx(p().slow * r) * W, y); g.lineTo(sx(p().fast * r) * W, y); g.stroke(); g.lineCap = 'butt';
          g.globalAlpha = bright * (on ? 1 : .4); g.fillStyle = HUE[k]; g.beginPath(); g.arc(sx(Math.max(LO, hz)) * W, y, 5.5, 0, 7); g.fill(); g.globalAlpha = bright;
        }
        for (const [i, id] of ['slow', 'fast'].entries()) { const y = list[3 + i].at()[1] * H; g.strokeStyle = HUE[id] + (p().speed === id ? 'c0' : '50'); g.lineWidth = 1.5; g.setLineDash([2, 4]); g.beginPath(); g.moveTo(ends[i], y); g.lineTo(ends[i], line); g.stroke(); g.setLineDash([]); }
        label(g, `Slow ${show('slow')}`, Z + 9, 15, HUE.slow); label(g, `Fast ${show('fast')}`, W - 9, 15, HUE.fast, 'right');
        label(g, `Drum ${show('drum')}`, Z + 9, 31, HUE.slow); label(g, `in ${show('rise')}`, W - 9, 31, HUE.fast, 'right');
        g.globalAlpha = 1;
      }
    };
  });
}
