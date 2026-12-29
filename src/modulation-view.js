'use strict';
/* The pictures for phaser, flanger and chorus, with points to drag. On the left, what the effect does right now: the
   curve it gives the sound, or where each chorus voice is. On the right, the wave that moves it. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', DARK = '#1c1a26', SIDES = ['#6fd3ff', '#ff9a8f'], VOICES = DAW.BAND_HUES ?? ['#ff7b7b', '#ffa552', '#ffd84d', '#a5e36a', '#55dcc7', '#74bdff'];
  const HUE = {near: '#ffd84d', far: '#ffa552', cut: '#a5e36a', speed: '#d9a2ff'};
  const LOW = 20, SPAN = Math.log(1000), xOf = f => Math.log(f / LOW) / SPAN, fOf = x => LOW * Math.exp(clamp(x, 0, 1) * SPAN);
  const RANGE = 24, yOf = db => .5 - db / RANGE / 2 * .92, FEED = .4; // of the height, for full feedback
  const label = (g, s, x, y, color = INK, align = 'left') => { // stays readable on top of the curves
    g.font = `600 11.5px ${DAW.FONT}`; g.textAlign = align; g.lineJoin = 'round';
    g.lineWidth = 4; g.strokeStyle = DARK; g.strokeText(s, x, y); g.fillStyle = color; g.fillText(s, x, y); g.textAlign = 'left';
  };
  const find = (effect, id) => effect.constructor.schema.find(p => p.id === id), show = (effect, id) => DAW.format(find(effect, id), effect.params[id]);
  const speedOf = effect => effect.params.sync === 'tempo' ? 'note' : 'rate';

  /* Points on a picture. Each is {name, hue, ring, keys: [across, up], at() => [x, y], to(x, y) => settings}, with
     x and y from 0 to 1 of the picture, y downwards, `when()` if it is not always there, and `both(settings)` if the arrow keys have to move something along with it. `keys` are the settings that the arrow keys and a double-click change. */
  function points(effect, host, plot, done, list) {
    const nodes = list.map(p => {
      const n = h('button', {type: 'button', className: p.ring ? 'band dot ring' : 'band dot'});
      n.style.setProperty('--hue', p.hue);
      plot.append(n);
      return n;
    });
    const put = (changes, key) => {
      host.touch(key);
      if (effect.change) { effect.change(Object.fromEntries(Object.entries(changes).map(([id, v]) => { const p = find(effect, id); return [id, clamp(v, p.min, p.max)]; }))); done(); return; } // all of them as one
      for (const id in changes) { const p = find(effect, id); let v = clamp(changes[id], p.min, p.max); if (p.step) v = Math.round(v / p.step) * p.step; if (v !== effect.params[id]) effect.set(id, v); }
      done();
    };
    let d = null;
    plot.addEventListener('pointerdown', e => {
      const i = nodes.indexOf(e.target.closest('.band'));
      if (e.button || i < 0) return;
      plot.setPointerCapture(e.pointerId);
      nodes[i].focus({preventScroll: true});
      const [x, y] = list[i].at();
      d = {i, x, y, px: e.clientX, py: e.clientY, key: 'point' + performance.now(), moved: false};
      e.preventDefault();
    });
    plot.addEventListener('pointermove', e => {
      if (!d) return;
      const r = plot.getBoundingClientRect(), fine = e.shiftKey ? .15 : 1, dx = e.clientX - d.px, dy = e.clientY - d.py;
      if (!d.moved && Math.hypot(dx, dy) < 3) return;
      d.moved = true; d.px = e.clientX; d.py = e.clientY;
      d.x += dx / r.width * fine; d.y += dy / r.height * fine;
      put(list[d.i].to(d.x, d.y), d.key);
    });
    for (const n of ['pointerup', 'pointercancel']) plot.addEventListener(n, () => { d = null; });
    plot.addEventListener('dblclick', e => {
      const i = nodes.indexOf(document.elementFromPoint(e.clientX, e.clientY)?.closest('.band'));
      if (i >= 0) put(Object.fromEntries(list[i].keys().filter(Boolean).map(id => [id, find(effect, id).def])), 'reset' + performance.now());
    });
    plot.addEventListener('keydown', e => {
      const i = nodes.indexOf(e.target), way = {ArrowRight: [0, 1], ArrowLeft: [0, -1], ArrowUp: [1, 1], ArrowDown: [1, -1]}[e.key];
      if (i < 0 || !way || e.metaKey || e.ctrlKey) return;
      e.preventDefault(); e.stopPropagation();
      const id = list[i].keys()[way[0]];
      if (!id) return;
      const p = find(effect, id), by = way[1] * (list[i].turned?.[way[0]] ? -1 : 1);
      const changes = {[id]: p.step ? effect.params[id] + by * p.step : DAW.toVal(p, DAW.toPos(p, effect.params[id]) + by * (e.shiftKey ? .003 : .015))};
      put(list[i].both?.(changes) ?? changes, 'key' + i);
    });
    return {
      place() {
        list.forEach((p, i) => {
          nodes[i].hidden = !!p.when && !p.when();
          if (nodes[i].hidden) return;
          const [x, y] = p.at();
          nodes[i].style.left = clamp(x, 0, 1) * 100 + '%'; nodes[i].style.top = clamp(y, .04, .96) * 100 + '%';
          nodes[i].setAttribute('aria-label', `${p.name}: ${p.keys().filter(Boolean).map(id => `${find(effect, id).label} ${show(effect, id)}`).join(', ')}`);
        });
      }
    };
  }

  /* The S beside the picked node of a band, which plays that band alone. A click keeps it on until the next click. Held down, it plays only that long,
     and moving it sideways meanwhile moves the band. `at()` is the node, or null; `others()` are the nodes it keeps clear of;
     `on()`, `set(on)` and `name()` are what it does; `slide(dx, key)` moves the band by so many pixels, if it can be moved; `first` is the side it goes to if there is room. */
  const HOLD = 350; // milliseconds
  function soloMark(plot, {at, others, on, set, name, slide, first = 'right'}) {
    const el = h('button', {type: 'button', className: 'solo-mark'}, 'S');
    plot.append(el);
    let d = null, side = '';
    for (const n of ['dblclick', 'wheel']) el.addEventListener(n, e => { if (n === 'dblclick') { e.preventDefault(); e.stopPropagation(); } });
    el.addEventListener('pointerdown', e => {
      if (e.button) return;
      e.preventDefault(); e.stopPropagation();
      el.focus({preventScroll: true}); el.setPointerCapture(e.pointerId);
      d = {x: e.clientX, since: performance.now(), key: 'slide' + performance.now(), was: on(), moved: false};
      if (!d.was) { set(true); place(); }
    });
    el.addEventListener('pointermove', e => {
      if (!d) return;
      e.stopPropagation();
      const dx = e.clientX - d.x;
      if (!slide || !d.moved && Math.abs(dx) < 4) return;
      d.moved = true; d.x = e.clientX;
      slide(dx * (e.shiftKey ? .15 : 1), d.key); place();
    });
    const end = e => {
      if (!d) return;
      const was = d; d = null;
      e.stopPropagation();
      if (e.type === 'pointercancel' || (was.was ? !was.moved : was.moved || performance.now() - was.since > HOLD)) set(false);
      place();
    };
    for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, end);
    el.addEventListener('click', e => { e.stopPropagation(); if (!e.detail) { set(!on()); place(); } }); // from the keyboard
    /* At the node's side, or wherever there is room around it. */
    function place() {
      const node = at(), W = plot.clientWidth, H = plot.clientHeight;
      el.hidden = !node || node.hidden || !W;
      plot.classList.toggle('soloing', on());
      if (el.hidden) return;
      const spot = n => [n.offsetLeft + n.offsetWidth / 2 + (parseFloat(n.style.translate) || 0), n.offsetTop + n.offsetHeight / 2], [x, y] = spot(node), far = node.offsetWidth / 2 + 14;
      const taken = others().filter(n => n !== node && !n.hidden).map(n => [...spot(n), n.offsetWidth / 2 + 9, n.offsetHeight / 2 + 9]);
      const spots = {right: [far, 0], left: [-far, 0], up: [far * .75, -far * .85], upleft: [-far * .75, -far * .85], down: [far * .75, far * .85], downleft: [-far * .75, far * .85], above: [0, -far - 2]};
      const fits = k => { const px = x + spots[k][0], py = y + spots[k][1]; return px > 10 && px < W - 10 && py > 10 && py < H - 10 && !taken.some(([a, b, w, t]) => Math.abs(a - px) < w && Math.abs(b - py) < t); };
      if (!d && !(side && fits(side))) side = [first, ...Object.keys(spots)].find(fits) ?? (x > W / 2 ? 'left' : 'right');
      el.style.left = clamp(x + spots[side || 'right'][0], 9, W - 9) + 'px'; el.style.top = clamp(y + spots[side || 'right'][1], 9, H - 9) + 'px';
      el.setAttribute('aria-pressed', on()); el.setAttribute('aria-label', `Solo ${name()}`);
    }
    return {el, place};
  }

  Object.assign(DAW, {points, soloMark, pictureLabel: label, picturePad: (...a) => pad(...a), pictureScale: {xOf, fOf, SPAN}, pictureSpectrum: (...a) => spectrum(...a), PAD: .27});

  // ---------- the wave: speed across, and a second setting up
  const PAD = .27; // of the picture
  const pad = (effect, up, name) => {
    const inner = .08, x0 = 1 - PAD, span = PAD * (1 - 2 * inner), left = x0 + PAD * inner; // room for the point at either end
    const along = () => { const id = speedOf(effect), p = find(effect, id), x = DAW.toPos(p, effect.params[id]); return x; };
    const high = find(effect, up);
    return {
      point: {name: 'Speed', hue: HUE.speed, keys: () => [speedOf(effect), up], at: () => [left + along() * span, .86 - DAW.toPos(high, effect.params[up]) * .66],
        to: (x, y) => ({[speedOf(effect)]: DAW.toVal(find(effect, speedOf(effect)), (x - left) / span), [up]: DAW.toVal(high, (.86 - y) / .66)})},
      /* `phases` are the turns by which each line is ahead of the first. */
      draw(g, W, H, phases, hues) {
        const X = Math.round(x0 * W), w = W - X, now = effect.phase, mid = H * .53, tall = H * .25, id = speedOf(effect), p = find(effect, id);
        g.fillStyle = '#ffffff0b'; g.fillRect(X, 0, w, H); g.fillStyle = '#ffffff30'; g.fillRect(X, 0, 1, H);
        for (const v of p.step ? [0, 3, 5, 7, 10, 12] : [.1, 1, 10]) if (v >= p.min && v <= p.max) {
          const x = (left + DAW.toPos(p, v) * span) * W;
          g.fillStyle = '#ffffff17'; g.fillRect(Math.round(x), 0, 1, H);
          g.font = `500 11px ${DAW.FONT}`; g.fillStyle = INK; g.textAlign = 'center'; if (!p.step || w > 170 || v % 5 === 0) g.fillText(p.step ? p.names[v] : v + ' Hz', x, H - 6); g.textAlign = 'left';
        }
        phases.forEach((ahead, i) => { // one turn of the wave, with a dot where it is now
          g.strokeStyle = hues[i % hues.length]; g.globalAlpha *= .55; g.lineWidth = 1.5; g.beginPath();
          for (let x = 0; x <= w; x += 3) g.lineTo(X + x, mid - effect.sweep.value(x / w + ahead) * tall);
          g.stroke(); g.globalAlpha /= .55;
          g.fillStyle = hues[i % hues.length]; g.beginPath(); g.arc(X + now * w, mid - effect.sweep.value(now + ahead) * tall, 4, 0, 7); g.fill();
        });
        label(g, show(effect, id), X + 9, 17, HUE.speed);
        label(g, `${name} ${show(effect, up)}`, W - 9, 17, HUE.speed, 'right');
      }
    };
  };

  // ---------- phaser and flanger: the curve for each side as it is now
  const bins = new Float32Array(2048);
  function spectrum(g, node, W, H, color = '#8f8aa84d') {
    const n = node.frequencyBinCount, hz = node.context.sampleRate / 2 / n;
    node.getFloatFrequencyData(bins);
    g.beginPath(); g.moveTo(0, H);
    for (let x = 0; x <= W; x += 2) {
      const a = fOf(x / W) / hz, b = fOf((x + 2) / W) / hz;
      let db = -200;
      if (b - a < 1) { const j = Math.min(n - 2, Math.floor(a)), t = a - j; db = bins[j] * (1 - t) + bins[j + 1] * t; }
      else for (let j = Math.floor(a); j < Math.min(n, b); j++) if (bins[j] > db) db = bins[j];
      db = Number.isFinite(db) ? db + 3 * Math.log2(fOf(x / W) / 1000) : -200;
      g.lineTo(x, H * clamp((-12 - db) / 78, 0, 1));
    }
    g.lineTo(W, H); g.closePath(); g.fillStyle = color; g.fill();
  }
  /* `ends` are the ids of the two ends of the sweep, `mark` turns such a setting into the frequency where it is shown and back. */
  const curves = (ends, mark, back, title) => (effect, host) => {
    const wide = 1 - PAD, side = pad(effect, 'stereo', 'Stereo'), feed = () => .5 - effect.params.feedback * FEED;
    const end = (id, hue) => ({name: find(effect, id).label, hue, keys: () => [id, 'feedback'], turned: [back(1) > back(2)], at: () => [xOf(mark(effect.params[id])) * wide, feed()],
      to: (x, y) => ({[id]: back(fOf(x / wide)), feedback: (.5 - y) / FEED})});
    const cut = {name: 'Low cut', hue: HUE.cut, keys: () => ['lowCut', 'mix'], at: () => [Math.max(.014, xOf(effect.params.lowCut) * wide), .93 - effect.params.mix * .86], to: (x, y) => ({lowCut: fOf((x <= .014 ? 0 : x) / wide), mix: (.93 - y) / .86})};
    let marks = null;
    return {
      label: title,
      mount(plot, done) { marks = points(effect, host, plot, done, [cut, end(ends[1], HUE.far), end(ends[0], HUE.near), side.point]); },
      sync() { marks?.place(); },
      draw(g, all, H) {
        const p = effect.params, W = Math.round(all * wide), bright = effect.on ? 1 : .35;
        g.save(); g.beginPath(); g.rect(0, 0, W, H); g.clip();
        spectrum(g, effect.meter, W, H);
        // the part below Low cut is left alone
        const from = xOf(p.lowCut) * W;
        if (from > 1) { g.fillStyle = HUE.cut + '1c'; g.fillRect(0, 0, from, H); g.fillStyle = HUE.cut + '80'; g.fillRect(Math.round(from), 0, 1, H); }
        const lines = [50, 100, 200, 500, 1000, 2000, 5000, 10000];
        for (const f of lines) { g.fillStyle = '#ffffff1e'; g.fillRect(Math.round(xOf(f) * W), 0, 1, H); }
        g.font = `500 11px ${DAW.FONT}`;
        for (const db of [-12, 0, 12]) { const y = yOf(db) * H; g.fillStyle = db ? '#ffffff1c' : '#ffffff55'; g.fillRect(0, Math.round(y), W, 1); g.fillStyle = INK; g.fillText(db ? (db > 0 ? '+12' : '−12') : '0', 6, y - 4); }
        // how far the sweep goes, at the height of the feedback
        const [a, b] = ends.map(id => xOf(mark(p[id])) * W).sort((x, y) => x - y), fy = feed() * H;
        g.globalAlpha = bright;
        g.fillStyle = HUE.near + '14'; g.fillRect(a, 0, b - a, H);
        g.strokeStyle = HUE.near + 'b0'; g.lineWidth = 2; g.setLineDash([2, 5]); g.beginPath(); g.moveTo(a, fy); g.lineTo(b, fy); g.stroke(); g.setLineDash([]);
        const phases = p.stereo > .5 ? [0, p.stereo / 360] : [0], hues = phases.length > 1 ? SIDES : ['#fff'], now = effect.phase;
        phases.forEach((ahead, i) => {
          const w = effect.where(now + ahead), db = f => { const [re, im] = effect.response(f, w); return 10 * Math.log10(re * re + im * im + 1e-9); };
          g.strokeStyle = hues[i]; g.lineWidth = 2; g.lineJoin = 'round'; g.beginPath();
          const often = effect.dense(w), y = v => yOf(clamp(v, -40, 40)) * H, close = clamp(Math.ceil(W * xOf(W / (SPAN * 9 * often))), 0, W + 1); // from here, notches are less than 9 pixels apart
          for (let x = 0; x < (often ? close : W + 1); x++) g.lineTo(x, y(db(fOf(x / W))));
          g.stroke();
          if (often && close < W) { // too close together to see one by one: the space between the highest and the lowest
            const top = [], low = [];
            for (let x = close; x <= W + 8; x += 8) {
              let lo = 99, hi = -99;
              for (let j = 0; j < 16; j++) { const v = db(fOf(x / W) + j / 16 / often); if (v < lo) lo = v; if (v > hi) hi = v; }
              top.push([x, y(hi)]); low.unshift([x, y(lo)]);
            }
            g.beginPath(); for (const p of [...top, ...low]) g.lineTo(...p); g.closePath();
            g.globalAlpha = bright * .28; g.fillStyle = hues[i]; g.fill();
            g.globalAlpha = bright; g.beginPath(); for (const p of top) g.lineTo(...p); g.stroke();
          }
          // the frequency being swept
          g.fillStyle = hues[i]; g.beginPath(); g.arc(xOf(mark(w)) * W, fy, 4, 0, 7); g.fill();
        });
        for (const f of lines) label(g, f >= 1000 ? f / 1000 + 'k' : f, xOf(f) * W + 4, H - 6);
        const above = fy > 60 ? -17 : 25, texts = ends.map(id => ({s: show(effect, id), x: xOf(mark(p[id])) * W, c: id === ends[0] ? HUE.near : HUE.far})).sort((x, y) => x.x - y.x);
        texts.forEach((t, i) => label(g, t.s, clamp(t.x + (i ? -6 : 6), 4, W - 4), fy + above, t.c, i ? 'left' : 'right'));
        if (b - a > 120) label(g, `Feedback ${show(effect, 'feedback')}`, (a + b) / 2, fy + above, INK, 'center');
        const [cx, cy] = cut.at(), low = p.lowCut > find(effect, 'lowCut').min;
        label(g, `${low ? `Low cut ${show(effect, 'lowCut')}, mix` : 'Mix'} ${show(effect, 'mix')}`, cx * all + 16, cy * H + 4, HUE.cut);
        if (phases.length > 1) ['L', 'R'].forEach((s, i) => label(g, s, W - 28 + i * 14, 17, SIDES[i]));
        g.restore();
        g.globalAlpha = bright;
        side.draw(g, all, H, phases, hues);
        g.globalAlpha = 1;
      }
    };
  };
  DAW.effectViews.phaser = DAW.knobView(curves(['low', 'high'], f => f, f => f, 'What the phaser does to each frequency'));
  // a delay is shown at the first frequency that it cancels
  DAW.effectViews.flanger = DAW.knobView((effect, host) => {
    const half = () => effect.params.polarity === 'minus' ? 1 : 2;
    return curves(['near', 'far'], t => 1 / (half() * t), f => 1 / (half() * f), 'What the flanger does to each frequency')(effect, host);
  });

  // ---------- chorus: every voice by how late it is and where it plays
  DAW.effectViews.chorus = DAW.knobView((effect, host) => {
    const wide = 1 - PAD, side = pad(effect, 'mix', 'Mix'), MOST = .055, LEFT = .06, x = t => (LEFT + Math.sqrt(Math.max(0, t) / MOST) * (1 - LEFT)) * wide, back = v => Math.max(0, (v / wide - LEFT) / (1 - LEFT)) ** 2 * MOST, TALL = .33;
    const row = pan => .47 + pan * TALL;
    const list = [
      {name: 'Delay and width', hue: '#fff', ring: true, keys: () => ['delay', 'width'], at: () => [x(effect.params.delay), row(-effect.params.width)], to: (a, b) => ({delay: back(a), width: (.47 - b) / TALL})},
      {name: 'Depth', hue: '#fff', ring: true, keys: () => ['depth', null], at: () => [x(effect.params.delay + effect.depth), row(Math.max(effect.params.width, .5))], to: a => ({depth: back(a) - effect.params.delay})},
      side.point
    ];
    let marks = null;
    return {
      label: 'The voices of the chorus by delay and pan',
      mount(plot, done) { marks = points(effect, host, plot, done, list); },
      sync() { marks?.place(); },
      draw(g, all, H) {
        const p = effect.params, W = Math.round(all * wide), n = p.voices, now = effect.phase, [dry, wet] = effect.parts, px = t => x(t) * all;
        g.font = `500 11px ${DAW.FONT}`;
        for (const ms of [0, 2, 5, 10, 20, 30, 40, 50]) { const at = px(ms / 1000); g.fillStyle = ms ? '#ffffff1c' : '#ffffff55'; g.fillRect(Math.round(at), 0, 1, H); g.fillStyle = INK; if (at < W - 38) g.fillText(ms ? ms + ' ms' : '0', at + 4, H - 6); } // stretched for short delays, where small changes are heard most
        for (const [s, pan] of [['L', -1], ['C', 0], ['R', 1]]) { g.fillStyle = '#ffffff14'; g.fillRect(0, Math.round(row(pan) * H), W, 1); g.fillStyle = INK; g.fillText(s, 7, row(pan) * H + 4); }
        g.globalAlpha = effect.on ? 1 : .35;
        const full = g.globalAlpha, from = px(p.delay - effect.depth), to = px(p.delay + effect.depth);
        g.fillStyle = HUE.near + '14'; g.fillRect(from, 0, to - from, H);
        // the plain sound
        g.globalAlpha = full * (.25 + .75 * dry); g.fillStyle = '#fff'; g.beginPath(); g.arc(px(0), row(0) * H, 7, 0, 7); g.fill(); g.globalAlpha = full;
        label(g, 'Dry', px(0) + 12, row(0) * H - 9);
        for (let i = 0; i < n; i++) {
          const y = row(effect.pan(i)) * H, hue = VOICES[i];
          g.strokeStyle = hue + '70'; g.lineWidth = 3; g.lineCap = 'round'; g.beginPath(); g.moveTo(from, y); g.lineTo(Math.max(to, from + .1), y); g.stroke(); g.lineCap = 'butt';
          for (let k = 8; k >= 0; k--) { // where it was a moment ago fades away
            g.globalAlpha = full * (k ? .3 * (1 - k / 9) : .35 + .65 * wet); g.fillStyle = hue;
            g.beginPath(); g.arc(px(effect.late(i, now - k * .02 * Math.min(1, effect.hz))), y, k ? 5 : 7, 0, 7); g.fill();
          }
          g.globalAlpha = full;
        }
        const [dx, dy] = list[1].at(), [tx, ty] = list[0].at();
        label(g, `${show(effect, 'delay')}, width ${show(effect, 'width')}`, tx * all + 17, ty * H - 12, '#fff');
        label(g, `±${DAW.format({unit: 's'}, effect.depth)}`, dx * all + 17, dy * H + 4, '#fff');
        label(g, `Out of tune by up to ${DAW.format({unit: 'ct'}, effect.detune).replace(' ct', '')} cents`, W - 9, H - 23, INK, 'right');
        side.draw(g, all, H, Array.from({length: n}, (_, i) => i / n), VOICES);
        g.globalAlpha = 1;
      }
    };
  });
}
