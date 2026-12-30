'use strict';
/* The editor for De-Bleed.
   - Left, by frequency: this microphone, gray, and what is left of it, green. The pink line is how loud the bleed comes in, and Duck turns down what does not stand out over the dotted one. The yellow curve lifts or
     lowers that: Sensitivity for all of it, three points around one frequency each. The S plays what is taken away there. The two rings on the rail are the range.
   - Right on top, how Duck goes about it: after the sound that is wanted it goes down within Release, by Duck at most, and comes back up after Tail.
   - Right below, how the other microphone's sound arrives in this one, as it was learned: how much later, how loud, and all its reflections. Length says how much of that is used, and Cancel how much of it is taken away. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', BRIGHT = '#fff', LEFT = '#8fe3a4', BLEED = '#ff8fc7', MORE = '#ffd84d', DOWN = '#ff8a8a', TIME = '#d9a2ff', PATH = '#6fd3ff', RANGE = '#6fd3ff';
  const {xOf, fOf} = DAW.pictureScale, F = .6, MID = .4, TALL = .3, SPAN = 24, BASE = .84, RAIL = .9, LOW = 20, HIGH = 20000; // of the picture: the left part; the middle and the height of the yellow curve, for so many decibels
  const X0 = F + .035, X1 = .978, U0 = .12, U1 = .42, V0 = .63, V1 = .9, BEFORE = .006, AFTER = .16; // the upper right, the lower right, and the seconds it shows
  const minus = s => String(s).replace('-', '−'), PARTS = {release: [.04, .3], tail: [0, .3]};
  const tx = t => X0 + Math.sqrt(clamp((t + BEFORE) / (AFTER + BEFORE), 0, 1)) * (X1 - X0), xt = x => clamp((x - X0) / (X1 - X0), 0, 1) ** 2 * (AFTER + BEFORE) - BEFORE;
  const bins = new Float32Array(4096);
  /* The power at each of `cols` places from the lowest to the highest frequency, in decibels, with 3 more for every octave up, as our ears judge it. */
  const levels = (node, cols, out) => {
    const n = node.frequencyBinCount, hz = node.context.sampleRate / 2 / n;
    node.getFloatFrequencyData(bins);
    for (let i = 0; i < cols; i++) {
      const f = fOf(i / (cols - 1)), a = f * .985 / hz, b = f * 1.015 / hz;
      let db = -200;
      if (b - a < 1) { const m = f / hz, j = Math.min(n - 2, Math.floor(m)), u = m - j; db = bins[j] * (1 - u) + bins[j + 1] * u; }
      else { let s = 0, c = 0; for (let j = Math.floor(a); j < Math.min(n, b); j++) { s += 10 ** (bins[j] / 10); c++; } db = 10 * Math.log10(s / Math.max(1, c) + 1e-20); }
      out[i] = Number.isFinite(db) ? db + 3 * Math.log2(f / 1000) : -200;
    }
    return out;
  };

  DAW.effectViews.debleed = (effect, host) => {
    const C = effect.constructor, p = () => effect.params, schema = id => C.schema.find(s => s.id === id), label = DAW.pictureLabel, W_ = X1 - X0, show = id => DAW.format(schema(id), p()[id]);
    const project = () => DAW.project, engine = () => project().engine, mine = () => engine().chains.find(c => c.effects.includes(effect)), other = () => engine().strip(effect.key), name = () => host.track(effect.key)?.name ?? 'the other track';
    const done = () => { host.changed(); sync(); }, put = (changes, key) => { host.touch(key); effect.change(changes); done(); };
    let pick = 2, learning = null, closed = false;

    // ---------- the points
    const at = f => xOf(f) * F, yOf = db => MID - db / SPAN * TALL, dbOf = y => (MID - y) / TALL * SPAN;
    const wide = id => (PARTS[id][0] + PARTS[id][1] * DAW.toPos(schema(id), p()[id])) * W_, thin = (id, w) => DAW.toVal(schema(id), clamp((w / W_ - PARTS[id][0]) / PARTS[id][1], 0, 1));
    const A = X0 + .13 * W_, Z = X0 + .64 * W_, depth = db => U0 + clamp(db / C.MOST, 0, 1) * (U1 - U0), cut = v => V1 - (V1 - V0) * v; // where the wanted sound ends, and the bleed
    const list = [
      ...C.POINTS.map(n => ({n, name: `Point ${n}`, hue: MORE, when: () => effect.ready, keys: () => ['freq' + n, 'amount' + n], at: () => [at(p()['freq' + n]), yOf(p().sense + p()['amount' + n])], to: (x, y) => ({['freq' + n]: fOf(clamp(x / F, 0, 1)), ['amount' + n]: dbOf(y) - p().sense})})),
      {name: 'Sensitivity', hue: MORE, cap: true, when: () => effect.ready, keys: () => [null, 'sense'], at: () => [F - .017, yOf(p().sense)], to: (x, y) => ({sense: dbOf(y)})},
      {name: 'From', hue: RANGE, ring: true, keys: () => ['low', null], at: () => [at(p().low), RAIL], to: x => ({low: x <= .002 ? LOW : Math.min(fOf(x / F), p().high / 1.1)})},
      {name: 'Up to', hue: RANGE, ring: true, keys: () => ['high', null], at: () => [at(p().high), RAIL], to: x => ({high: x >= F - .002 ? HIGH : Math.max(fOf(x / F), p().low * 1.1)})},
      {name: 'Release', hue: TIME, keys: () => ['release', null], at: () => [A + wide('release'), depth(p().duck)], to: x => ({release: thin('release', x - A)})},
      {name: 'Duck', hue: DOWN, cap: true, keys: () => [null, 'duck'], turned: [false, true], at: () => [(A + W_ * .34 + Z) / 2, depth(p().duck)], to: (x, y) => ({duck: (y - U0) / (U1 - U0) * C.MOST})},
      {name: 'Tail', hue: TIME, keys: () => ['tail', null], at: () => [Z + wide('tail'), depth(p().duck)], to: x => ({tail: thin('tail', x - Z)})},
      {name: 'Length and Cancel', hue: PATH, when: () => effect.ready && effect.learned.high > 0, keys: () => ['length', 'cancel'], at: () => [tx(effect.learned.arrive + p().length), cut(p().cancel)], to: (x, y) => ({length: xt(x) - effect.learned.arrive, cancel: (V1 - y) / (V1 - V0)})}
    ];

    // ---------- pieces
    const canvas = h('canvas', {role: 'img', 'aria-label': 'By frequency, this microphone, the bleed in it and what is left; how it is turned down; and how the other microphone arrives here'}), plot = h('div', {className: 'plot'}, canvas);
    const marks = DAW.points(effect, host, plot, done, list), nodes = [...plot.querySelectorAll('.band')];
    list.forEach((t, i) => { if (t.cap) nodes[i].classList.add('cap'); if (t.n) { nodes[i].classList.add('turn'); nodes[i].textContent = t.n; } });
    plot.addEventListener('focusin', e => { const t = list[nodes.indexOf(e.target)]; if (t?.n && t.n !== pick) { pick = t.n; if (effect.listening.startsWith('point')) effect.listen('point' + pick); sync(); } });
    const solo = DAW.soloMark(plot, {at: () => nodes[pick - 1], others: () => nodes, on: () => effect.listening === 'point' + pick, set: on => listen(on ? 'point' + pick : ''), name: () => `what is taken away around point ${pick}`, first: 'up',
      slide: (dx, key) => put({['freq' + pick]: clamp(p()['freq' + pick] * Math.exp(dx / plot.clientWidth / F * DAW.pictureScale.SPAN), LOW, HIGH)}, key)});
    plot.addEventListener('wheel', e => { // over the left part the width of the point that is picked, over the upper right Duck
      const r = plot.getBoundingClientRect(), x = (e.clientX - r.left) / r.width, y = (e.clientY - r.top) / r.height, by = (e.deltaY || e.deltaX) * (e.shiftKey ? .1 : 1);
      if (x > F && y > .5) return;
      e.preventDefault();
      if (x <= F) put({['width' + pick]: clamp(p()['width' + pick] * Math.exp(by * .002), .3, 4)}, 'wheel'); else put({duck: clamp(p().duck + by * .02, 0, C.MOST)}, 'wheel duck');
    }, {passive: false});

    const listen = what => { if (what && effect.aside) effect.compare(false); effect.listen(what); sync(); };
    const button = (text, name, run, cls = 'toggle') => h('button', {type: 'button', className: cls, ...name && {'aria-label': name}, onclick: run}, text);
    const preset = DAW.presetChoice(effect, host, () => { sync(); if (!effect.key) host.say(host.tracks().length ? 'Now choose the other microphone under Take out.' : 'This needs another track to take out.'); });
    const key = DAW.keyChoice(effect, host, ...C.reacts, () => { sync(); if (effect.key && !effect.ready) learn(); });
    const teach = button('Learn', '', () => learn(), 'toggle find');
    /* Which of the two microphones is heard: the tracks' own solos, so they show on the tracks too. */
    const heard = () => { const on = engine().strips.concat(engine().drums).filter(s => s.strip.solo && !(s.kit?.some(d => d.strip.solo))), a = mine(), b = other(); return !on.length ? '' : on.every(s => s === a || s === b) ? on.length > 1 ? 'both' : on[0] === a ? 'this' : 'other' : 'more'; };
    const alone = DAW.choice({id: 'solo', label: 'Solo', group: 'De-Bleed', options: [['', 'Off'], ['this', 'This mic'], ['other', 'Other mic'], ['both', 'Both']]}, heard, v => {
      const want = [v === 'this' || v === 'both' ? mine() : null, v === 'other' || v === 'both' ? other() : null].filter(Boolean);
      if (v && !want.length) return;
      for (const s of [...engine().drums, ...engine().strips]) if (s.strip.solo && !want.includes(s)) s.setStrip({solo: false});
      for (const s of want) if (!s.strip.solo) s.setStrip({solo: true});
      done(); host.solos?.();
    });
    const ab = DAW.choice({id: 'ab', label: 'A/B', group: 'De-Bleed', options: [['with', 'With'], ['without', 'Without']]}, () => effect.aside ? 'without' : 'with', v => { if (effect.listening) effect.listen(''); effect.compare(v === 'without'); sync(); });
    const detail = DAW.choice({...schema('detail'), group: 'De-Bleed'}, () => p().detail, v => put({detail: v}, 'detail' + performance.now()));
    const gone = button('Hear removed', 'Hear only what is taken away', () => listen(effect.listening === 'taken' ? '' : 'taken'));
    const knob = (id, text = schema(id).label) => DAW.knob({...schema(id), label: text, short: text, group: 'De-Bleed'}, () => p()[id], v => put({[id]: v}, id));
    const knobs = ['cancel', 'length', 'duck', 'sense', 'smooth', 'release', 'tail', 'low', 'high', 'output'].map(id => knob(id, {sense: 'Sensitiv.', smooth: 'Smooth'}[id])), three = Object.fromEntries(C.POINTS.map(n => [n, ['freq', 'amount', 'width'].map(id => knob(id + n, `${n} ${{freq: 'Freq', amount: 'Amt', width: 'Width'}[id]}`))]));
    const el = h('div', {className: 'eq multi gate debleed'},
      h('div', {className: 'tools'}, preset, key, teach),
      plot,
      h('div', {className: 'side'}, h('div', {className: 'row named'}, alone), h('div', {className: 'row named'}, ab, gone), h('div', {className: 'multi-knobs'}, knobs, Object.values(three).flat()), h('div', {className: 'row named'}, detail)));

    // ---------- learning
    const told = () => { teach.setAttribute('aria-pressed', !!learning); teach.textContent = learning ? `Learning ${Math.round(learning.part * 100)}%` : effect.ready ? 'Learn again' : 'Learn'; teach.disabled = !effect.key; };
    async function learn() {
      if (learning) { learning.stop = true; return; }
      if (!other()) { host.say('Choose the other microphone first.'); return; }
      const me = learning = {part: 0, stop: false}, {key} = effect, {loop} = project(), title = name();
      told();
      const there = () => !me.stop && !effect.gone && effect.key === key && !!mine();
      try {
        const got = await effect.learn(project(), {loop: loop?.on ? [loop.start, loop.end] : null, progress: x => { me.part = x; if (!closed) told(); }, stopped: () => !there()});
        if (!there()) return;
        if (!got) { host.say(loop?.on ? 'There is nothing to learn from in the loop. Move it to where both tracks play, or turn it off.' : 'There is nothing to learn from: the two tracks have too little sound at the same time.'); return; }
        host.touch('learn' + performance.now()); effect.know(got); host.changed();
        host.say(got.clean < 1.5 ? `Learned from ${title}, but there was hardly a moment with only the bleed. Check that the sound you want stays whole, or loop a passage with a pause and learn again.`
          : got.high ? `Learned from ${title}. Where only the bleed plays, Cancel takes out ${Math.round(got.fall)} dB.` : `Learned from ${title}. Its sound arrives here a different way every time, so Cancel can't help and Duck does the work.`);
      } catch (e) { if (there()) { console.error(e); host.say('That did not work. Press Learn to try again.'); } }
      finally { if (learning === me) learning = null; if (!closed) sync(); }
    }

    function sync() {
      marks.place(); solo.place(); if (!effect.ready) solo.el.hidden = true;
      for (const c of [preset, key, alone, ab, detail, ...knobs, ...Object.values(three).flat()]) c.sync();
      for (const n of C.POINTS) for (const k of three[n]) k.hidden = n !== pick;
      nodes.forEach((n, i) => { if (list[i].n) n.classList.toggle('off', !p()['amount' + list[i].n] && list[i].n !== pick); });
      alone.hidden = !mine()?.setStrip || !host.track(effect.key);
      gone.setAttribute('aria-pressed', effect.listening === 'taken'); gone.disabled = !effect.ready; ab.toggleAttribute('inert', !effect.ready);
      el.classList.toggle('bypassed', !effect.on || effect.aside);
      told();
    }

    // ---------- drawing
    let was = '', path = null;
    const own = new Float32Array(400), far = new Float32Array(400), left = new Float32Array(400), sum = a => { let s = 0; for (let i = 0; i < a.length; i++) s += 10 ** (a[i] / 10); return 10 * Math.log10(s + 1e-12); };
    /* The filter as the highest and the lowest value for every pixel. */
    const drawn = cols => {
      const {learned} = effect, sought = [learned?.data, p().length, p().low, p().high, cols].join();
      if (path?.sought === sought) return path;
      const cut_ = effect.filter, all = effect.whole, rate = effect.ctx.sampleRate, out = {sought, whole: new Float32Array(cols * 2), used: new Float32Array(cols * 2)};
      let top = 1e-9;
      if (cut_) for (const [sides, to] of [[all.sides, out.whole], [cut_.sides, out.used]]) for (const f of sides.flat()) for (let i = 0; i < f.length; i++) { const x = (tx((i - all.pre) / rate) - X0) / W_ * cols | 0; if ((i - all.pre) / rate < -BEFORE || x >= cols) continue; const v = f[i]; if (v > to[x * 2]) to[x * 2] = v; if (v < to[x * 2 + 1]) to[x * 2 + 1] = v; top = Math.max(top, Math.abs(v)); }
      for (const d of [out.whole, out.used]) for (let i = 0; i < d.length; i++) d[i] = Math.sign(d[i]) * (Math.abs(d[i]) / top) ** .45;
      return path = out;
    };
    function frame() {
      const k = devicePixelRatio, W = plot.clientWidth, H = plot.clientHeight;
      if (!W || !H) return;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); solo.place(); if (!effect.ready) solo.el.hidden = true; }
      const now = [heard(), effect.ready, effect.key].join(); if (now !== was) { was = now; sync(); } // solos can change on the tracks as well
      const g = canvas.getContext('2d'), w = Math.round(W * F), P = p(), {ready} = effect, bright = effect.on && !effect.aside ? 1 : .4, cols = 200, base = BASE * H, top = H * .06;
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);

      // by frequency
      for (const f of [100, 1000, 10000]) { g.fillStyle = '#ffffff17'; g.fillRect(Math.round(xOf(f) * w), 0, 1, base); }
      g.fillStyle = '#ffffff26'; g.fillRect(0, Math.round(MID * H), w, 1);
      levels(effect.looks.own.node, cols, own); if (effect.keyNode) levels(effect.looks.other.node, cols, far); else far.fill(-200, 0, cols);
      const through = effect.used && !effect.aside && effect.unit; if (through) levels(effect.looks.out.node, cols, left);
      const X = i => i / (cols - 1) * w, Y = db => top + clamp((-14 - db) / 76, 0, 1) * (base - top), area = (d, color) => { g.beginPath(); g.moveTo(0, base); for (let i = 0; i < cols; i++) g.lineTo(X(i), Y(d[i])); g.lineTo(w, base); g.closePath(); g.fillStyle = color; g.fill(); };
      area(own, '#8f8aa866');
      if (through) area(left, LEFT + 'a0');
      if (ready) {
        g.save(); g.beginPath(); g.rect(0, 0, w, base); g.clip();
        g.lineJoin = 'round'; g.globalAlpha = bright;
        const all = Array.from({length: cols}, (_, i) => effect.expected(fOf(i / (cols - 1))));
        for (const [id, color, dash] of [['first', BLEED, []], ['now', MORE, [2, 3]]]) {
          if (id === 'now' && !P.duck) continue;
          g.strokeStyle = color; g.lineWidth = id === 'now' ? 1.2 : 1.8; g.setLineDash(dash); g.beginPath(); let on = false;
          for (let i = 0; i < cols; i++) { const e = all[i][id]; if (e === null || far[i] < -110) { on = false; continue; } const y = Y(far[i] + e); if (on) g.lineTo(X(i), y); else g.moveTo(X(i), y); on = true; }
          g.stroke();
        }
        g.setLineDash([]);
        g.beginPath(); for (let i = 0; i < cols; i++) g.lineTo(X(i), yOf(effect.shape(fOf(i / (cols - 1)))) * H);
        g.strokeStyle = MORE; g.lineWidth = 2.2; g.stroke(); g.lineTo(w, MID * H); g.lineTo(0, MID * H); g.closePath(); g.fillStyle = MORE + '1f'; g.fill();
        g.restore(); g.globalAlpha = 1;
      }
      const a = at(effect.low) * W, b = at(effect.high) * W;
      g.fillStyle = '#17161c9c'; g.fillRect(0, 0, a, base); g.fillRect(b, 0, w - b, base); g.fillStyle = RANGE; if (effect.low > LOW) g.fillRect(a, 0, 1, base); if (effect.high < HIGH) g.fillRect(b, 0, 1, base);
      g.fillStyle = '#ffffff1c'; g.fillRect(0, RAIL * H - 1, w, 2); g.fillStyle = RANGE; g.fillRect(a, RAIL * H - 1.5, b - a, 3);
      for (const [f, s] of [[100, '100'], [1000, '1k'], [10000, '10k']]) label(g, s, xOf(f) * w, H - 4, INK, 'center');
      if (!ready) {
        const say = learning ? [`Learning how ${name()} arrives here`, `${Math.round(learning.part * 100)}%`] : !host.tracks().length ? ['This needs another track to take out'] : !host.track(effect.key) ? ['Choose the other microphone under Take out'] : ['Press Learn to find out how it arrives here'];
        say.forEach((s, i) => label(g, s, w / 2, H * .3 + i * 18, BRIGHT, 'center'));
        if (learning) { g.fillStyle = '#ffffff26'; g.fillRect(w * .3, H * .3 + 28, w * .4, 4); g.fillStyle = MORE; g.fillRect(w * .3, H * .3 + 28, w * .4 * learning.part, 4); }
      } else { label(g, `Amount at ${pick}: ${show('amount' + pick)}`, 8, 16, MORE); label(g, 'Bleed', 8, 32, BLEED); label(g, 'This mic', 48, 32, INK); label(g, 'What is left', 104, 32, LEFT); }

      // how Duck goes about it
      g.fillStyle = '#ffffff0b'; g.fillRect(w, 0, W - w, H); g.fillStyle = '#ffffff30'; g.fillRect(w, 0, 1, H); g.fillRect(w, Math.round(H * .5), W - w, 1);
      g.globalAlpha = bright;
      const x0 = X0 * W, x1 = X1 * W, u0 = U0 * H, u1 = U1 * H, lo = depth(P.duck) * H, r = (A + wide('release')) * W, z = Z * W, t = (Z + wide('tail')) * W, up = t + .04 * W_ * W, line = () => { g.beginPath(); g.moveTo(x0, u0); g.lineTo(A * W, u0); g.lineTo(r, lo); g.lineTo(t, lo); g.lineTo(up, u0); g.lineTo(x1, u0); };
      for (const v of [10, 20, 30]) { g.fillStyle = '#ffffff14'; g.fillRect(x0, Math.round(depth(v) * H), x1 - x0, 1); }
      g.fillStyle = LEFT + '30'; g.fillRect(x0, u1 + 3, A * W - x0, 4); g.fillStyle = BLEED + '90'; g.fillRect(x0, u1 + 9, z - x0, 4);
      line(); g.lineTo(x1, u1); g.lineTo(x0, u1); g.closePath(); g.fillStyle = DOWN + '24'; g.fill();
      line(); g.strokeStyle = BRIGHT; g.lineWidth = 2.5; g.lineJoin = 'round'; g.stroke();
      g.globalAlpha = 1;
      label(g, `Release ${show('release')}`, x0, 16, TIME); label(g, `Duck ${show('duck')}`, x1 - 4, u1 - 6, DOWN, 'right'); label(g, `Tail ${show('tail')}`, x1, 16, TIME, 'right');

      // how the other microphone arrives
      const v0 = V0 * H, v1 = V1 * H, mid = (v0 + v1) / 2, tall = (v1 - v0) / 2, {learned} = effect;
      if (ready && learned.high) {
        const n = Math.max(20, Math.round(x1 - x0)), d = drawn(n);
        for (const ms of [0, 10, 50, 100]) { const x = Math.round(tx(ms / 1000) * W); g.fillStyle = '#ffffff17'; g.fillRect(x, v0, 1, v1 - v0); label(g, ms === 100 ? '100 ms' : ms, x, H - 4, INK, 'center'); }
        for (const [q, color] of [[d.whole, '#8f8aa8aa'], [d.used, PATH]]) { g.fillStyle = color; const s = q === d.used ? tall * P.cancel : tall; for (let i = 0; i < n; i++) { const y = mid - q[i * 2] * s, y2 = mid - q[i * 2 + 1] * s; if (y2 - y > .3) g.fillRect(x0 + i, y, 1, Math.max(1, y2 - y)); } }
        const cx = tx(learned.arrive + P.length) * W, cy = cut(P.cancel) * H; g.fillStyle = PATH; g.fillRect(cx, cy, 1, v1 - cy); g.setLineDash([3, 3]); g.strokeStyle = PATH; g.lineWidth = 1; g.beginPath(); g.moveTo(x0, cy); g.lineTo(cx, cy); g.stroke(); g.setLineDash([]);
        const ms = learned.arrive * 1000, when = Math.abs(ms) < .05 ? 'Arrives at the same time' : `Arrives ${Math.abs(ms).toFixed(1)} ms ${ms > 0 ? 'later' : 'earlier'}`;
        label(g, `${when}, ${minus(Math.round(learned.level))} dB${learned.flip ? ', flipped' : ''}`, x0, H * .5 + 16, PATH); if (x1 - x0 > 260) label(g, P.cancel ? `Cancel ${show('cancel')}` : 'Cancel off', x1, H * .5 + 16, INK, 'right');
      } else if (ready) { label(g, 'It arrives a different way every time,', x0, mid - 6, INK); label(g, 'so there is nothing for Cancel. Duck does the work.', x0, mid + 11, INK); }
      else label(g, 'How the other mic arrives here', (x0 + x1) / 2, mid, INK, 'center');

      // by how much it is quieter now
      const quiet = through ? sum(left.subarray(0, cols)) : 0, loud = through ? sum(own.subarray(0, cols)) : 0;
      if (through && loud > -75) label(g, `${minus(Math.min(0, quiet - loud).toFixed(1))} dB now`, w - 26, 16, LEFT, 'right');
    }

    sync();
    return {el, sync, frame, close() { closed = true; if (effect.listening) effect.listen(''); effect.compare(false); }};
  };
}
