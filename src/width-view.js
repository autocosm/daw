'use strict';
/* The editor for Width.
   - Left, by frequency, with the left side on top and the right side at the bottom: a slab for each band, as tall as it is wide. Its numbered node sets the width and moves the
     band, the handle under it adds Spread, the ring on its middle line is Pan. On the rail are the borders between the bands, and Mono below. Behind them is where the
     sound that comes out really is: mono is a thin line in the middle.
   - Right, the scope: every moment as a dot, straight up when both sides are the same. Outside the two slanted lines they work against each other. Beside it is how
     alike they are, from +1 to −1, below it which side is louder, and what it was over the last seconds.
   A double-click splits a band in two. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', DIM = '#a8a3bf', HUES = ['#ff8f7a', '#ffc24d', '#a5e36a', '#55dcc7'], COOL = '#6fd3ff', HOT = '#ff8a8a', GOOD = '#8fe3a4';
  const {xOf, fOf} = DAW.pictureScale, SHARE = .68, MID = .44, REACH = .275, EXTRA = .07, GAP = .035, BASE = .89, RAIL = .95; // of the picture. SHARE is for the left part, REACH is for 200%, EXTRA for all of Spread, GAP what its handle keeps from the slab
  const LEAST = 1.2, LOW = 30, HIGH = 16000, LISTEN = 5000, N = [1, 2, 3, 4]; // how narrow a band may get, where borders can be, and how long the buttons listen, in milliseconds
  const view = {scope: 'dots'}; // kept while the app is open
  const say = v => Math.abs(v) < .05 ? '0' : `${v < 0 ? '−' : ''}${Math.abs(v).toFixed(1)}`, part = v => `${Math.round(v * 100)}%`;

  DAW.effectViews.width = (effect, host) => {
    const C = effect.constructor, p = () => effect.params, schema = id => C.schema.find(s => s.id === id), label = DAW.pictureLabel, count = () => p().bands, ends = n => C.ends(p(), n);
    let pick = Math.min(2, count()), finding = null, F = SHARE; // all of the picture where there is no room for the scope
    const done = () => { host.changed(); sync(); };
    const put = (changes, key) => { host.touch(key); effect.change(changes); done(); };
    const mine = id => id + pick, once = name => name + performance.now();

    // ---------- the bands beside each other
    const middle = n => { const [low, high] = ends(n); return (xOf(low) + xOf(high)) / 2; };
    /* What moving border i to a frequency changes. It stays between its neighbors. */
    const border = (i, f) => ({['split' + i]: clamp(f, i > 1 ? ends(i)[0] * LEAST : LOW, i < count() - 1 ? ends(i + 1)[1] / LEAST : HIGH)});
    /* Moves band n by moving both of its borders. */
    const shift = (n, to) => {
      const from = middle(n), last = count(), by = Math.exp((to - from) * DAW.pictureScale.SPAN * (n === 1 || n === last ? 2 : 1)), [low, high] = ends(n); // the band at either end has only one
      if (last === 1 || Math.abs(to - from) < 1e-6) return {};
      return {...n > 1 && border(n - 1, clamp(low * by, 0, high / LEAST)), ...n < last && border(n, Math.max(high * by, low * LEAST))};
    };
    const like = (to, from) => Object.fromEntries(['width', 'spread', 'pan', 'on'].map(id => [id + to, p()[id + from]]));
    function add(f) {
      const all = count();
      if (all === C.MOST) { host.say('All four bands are in use. Remove one first.'); return; }
      const n = C.has(p()).find(n => f <= ends(n)[1]) ?? all, [low, high] = [Math.max(LOW, ends(n)[0] * (n > 1 ? LEAST : 1)), Math.min(HIGH, ends(n)[1] / (n < all ? LEAST : 1))];
      if (low >= high) { host.say('This band is too narrow to split.'); return; }
      const changes = {bands: all + 1};
      for (let i = all; i >= n; i--) { Object.assign(changes, like(i + 1, i)); if (i < all) changes['split' + (i + 1)] = p()['split' + i]; }
      changes['split' + n] = clamp(f, low, high);
      pick = n + 1;
      put(changes, once('add'));
    }
    /* Splits the widest band. */
    const spare = () => { const [low, high] = C.has(p()).map(ends).sort((a, b) => b[1] / b[0] - a[1] / a[0])[0]; add(Math.sqrt(low * high)); };
    /* The band below takes its place, or the one above when it is the lowest. */
    function remove(n) {
      const all = count();
      if (all < 2) return;
      if (effect.listening) effect.listen(0);
      const changes = {bands: all - 1};
      for (let i = n; i < all; i++) Object.assign(changes, like(i, i + 1));
      for (let i = Math.max(1, n - 1); i < all - 1; i++) changes['split' + i] = p()['split' + (i + 1)];
      pick = Math.max(1, n - 1);
      put(changes, once('remove'));
    }
    function choose(n) { if (n === pick) return; pick = n; if (effect.listening) effect.listen(n); sync(); }

    // ---------- the points
    const line = n => MID + p()['pan' + n] * REACH, half = n => p()['width' + n] / 2 * REACH, under = n => line(n) + Math.max(half(n) + GAP, .1), /* where the handle of Spread begins, clear of the one for the width */ snug = (v, at, by) => Math.abs(v - at) < by ? at : v; // near a round value it holds on to that
    const list = N.flatMap(n => {
      const here = () => n <= count(), hue = HUES[n - 1];
      return [
        {n, name: `Band ${n}`, hue, when: here, keys: () => [null, 'width' + n], at: () => [middle(n) * F, line(n) - half(n)], to: (x, y) => ({...shift(n, x / F), ['width' + n]: Math.round(snug(clamp((line(n) - y) / REACH * 2, 0, 2), 1, .025) * 100) / 100})},
        {n, name: `Band ${n} spread`, hue, cap: true, when: here, keys: () => [null, 'spread' + n], turned: [false, true], at: () => [middle(n) * F, under(n) + p()['spread' + n] * EXTRA], to: (x, y) => ({['spread' + n]: Math.round(clamp((y - under(n)) / EXTRA, 0, 1) * 100) / 100})},
        {n, name: `Band ${n} pan`, hue, ring: true, when: here, keys: () => [null, 'pan' + n], turned: [false, true], at: () => { const [low, high] = ends(n); return [(xOf(low) * .76 + xOf(high) * .24) * F, line(n)]; }, to: (x, y) => ({['pan' + n]: Math.round(snug(clamp((y - MID) / REACH, -1, 1), 0, .04) * 100) / 100})}
      ];
    });
    for (const i of [1, 2, 3]) list.push({border: true, name: `Border ${i}`, hue: '#fff', ring: true, when: () => i < count(), keys: () => ['split' + i, null], at: () => [xOf(ends(i)[1]) * F, RAIL], to: x => border(i, fOf(x / F)), both: c => border(i, c['split' + i])});
    list.push({name: 'Mono below', hue: COOL, keys: () => ['under', null], at: () => [Math.max(.016, xOf(p().under) * F), RAIL], to: x => ({under: x <= .017 ? 20 : clamp(fOf(x / F), 20, 500)})});

    // ---------- pieces
    const canvas = h('canvas', {role: 'img', 'aria-label': 'The width of each band by frequency, and a scope of the left and right side'}), plot = h('div', {className: 'plot'}, canvas);
    const scope = DAW.choice({id: 'scope', label: 'Scope', group: 'Picture', options: [['dots', 'Dots'], ['rays', 'Rays'], ['xy', 'X/Y']]}, () => view.scope, v => { view.scope = v; trail = null; rays.fill(0); });
    const tools = h('div', {className: 'plot-tools scopes'}, h('span', {}), scope); tools.style.left = `calc(${SHARE * 100}% + 6px)`;
    plot.append(tools);
    const marks = DAW.points(effect, host, plot, done, list), nodes = [...plot.querySelectorAll('.band')];
    list.forEach((t, i) => { if (t.cap) nodes[i].classList.add('cap'); else if (t.n && !t.ring) { nodes[i].classList.remove('dot'); nodes[i].append(h('b', {}, String(t.n))); } if (t.border || t.name === 'Mono below') nodes[i].classList.add('across'); });
    const solo = DAW.soloMark(plot, {at: () => nodes[list.findIndex(t => t.n === pick && !t.cap && !t.ring)], others: () => nodes, on: () => !!effect.listening, set: on => { effect.listen(on ? pick : 0); sync(); }, name: () => `band ${pick}`, first: 'left',
      slide: (dx, key) => put(shift(pick, middle(pick) + dx / plot.clientWidth / F), key)});
    plot.addEventListener('focusin', e => { const t = list[nodes.indexOf(e.target)]; if (t?.n) choose(t.n); });
    const at = e => { const r = plot.getBoundingClientRect(); return [(e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height]; };
    plot.addEventListener('pointerdown', e => { const [x, y] = at(e); if (e.button || e.target !== plot && e.target !== canvas || x > F || y > BASE) return; const f = fOf(x / F); choose(C.has(p()).find(n => f <= ends(n)[1]) ?? count()); });
    plot.addEventListener('dblclick', e => { const [x, y] = at(e); if (e.target.closest('.plot-tools') || document.elementFromPoint(e.clientX, e.clientY)?.closest('.band') || x > F || y > BASE) return; add(fOf(x / F)); });
    plot.addEventListener('keydown', e => { const t = list[nodes.indexOf(e.target)]; if (!t?.n || e.key !== 'Delete' && e.key !== 'Backspace') return; e.preventDefault(); e.stopPropagation(); remove(t.n); });
    plot.addEventListener('wheel', e => { if (at(e)[0] > F) return; e.preventDefault(); put({[mine('width')]: clamp(p()[mine('width')] - (e.deltaY || e.deltaX) * (e.shiftKey ? .0002 : .001), 0, 2)}, 'wheel'); }, {passive: false});

    const chips = N.map(n => { const c = h('button', {type: 'button', className: 'chip', onclick: () => n <= count() ? choose(n) : spare()}, h('b', {}, String(n))); c.style.setProperty('--hue', HUES[n - 1]); return c; });
    const preset = DAW.presetChoice(effect, host, () => { pick = clamp(pick, 1, count()); if (effect.listening) effect.listen(0); sync(); });
    const button = (text, name, run, cls = 'toggle') => h('button', {type: 'button', className: cls, ...name && {'aria-label': name}, onclick: run}, text);
    const learn = button('Set borders', 'Listen, and put the borders where the sound has gaps', () => find('learn'), 'toggle find'), safe = button('Make mono-safe', 'Listen, and narrow the bands that would lose too much in mono', () => find('safe'), 'toggle find');
    const power = button('On', '', () => put({[mine('on')]: p()[mine('on')] === 'on' ? 'off' : 'on'}, once('on'))), hear = button('Listen', '', () => { effect.listen(effect.listening ? 0 : pick); sync(); }), away = button('Remove', '', () => remove(pick));
    const mono = button('Hear in mono', '', () => { effect.hear(!effect.mono); sync(); });
    const own = [['width', 'Width'], ['spread', 'Spread'], ['pan', 'Pan']].map(([id, text]) => DAW.knob({...schema(id + 1), group: 'Band', label: text}, () => p()[mine(id)], v => put({[mine(id)]: v}, mine(id))));
    const all = ['all', 'under', 'delay'].map(id => DAW.knob({...schema(id), group: 'Width'}, () => p()[id], v => put({[id]: v}, id)));
    const style = DAW.choice({...schema('style'), group: 'Width'}, () => p().style, v => put({style: v}, once('style')));
    const el = h('div', {className: 'eq multi wide'},
      h('div', {className: 'tools'}, preset, learn, safe),
      plot,
      h('div', {className: 'side'}, h('div', {className: 'chips', role: 'group', 'aria-label': 'Bands'}, chips), h('div', {className: 'row'}, power, hear, away), h('div', {className: 'wide-knobs'}, own, all), h('div', {className: 'row'}, style, mono)));

    // ---------- listening to set something
    const STEPS = 54, stepOf = f => Math.log(f / 40) / Math.log(350) * STEPS; // from 40 Hz to 14 kHz, a sixth of an octave each or so
    function find(kind) {
      if (kind === 'learn' && count() < 2 && finding?.kind !== kind) { host.say('There is only one band, so no border. Add a band with +.'); return; }
      finding = finding?.kind === kind ? null : {kind, since: performance.now(), last: performance.now(), heard: 0, looks: 0, power: new Float64Array(STEPS), bands: N.map(() => [0, 0])};
      told();
    }
    const told = () => { for (const [b, kind, text] of [[learn, 'learn', 'Set borders'], [safe, 'safe', 'Make mono-safe']]) { const on = finding?.kind === kind; b.setAttribute('aria-pressed', on); b.textContent = on ? `Listening ${Math.min(99, Math.round(finding.heard / LISTEN * 100))}%` : text; } };
    function listenIn(now) {
      const f = finding, ms = Math.min(100, now - f.last), step = effect.ctx.sampleRate / 2 / bins[0].length;
      f.last = now;
      let sum = 0;
      for (let i = 1; i < bins[0].length; i++) {
        const hz = i * step, m = 10 ** (bins[0][i] / 10), s = 10 ** (bins[1][i] / 10), k = Math.floor(stepOf(hz)), n = C.has(p()).find(n => hz < ends(n)[1]);
        if (!Number.isFinite(m + s)) continue;
        sum += m + s; if (k >= 0 && k < STEPS) f.power[k] += m + s; if (n) { f.bands[n - 1][0] += m; f.bands[n - 1][1] += s; }
      }
      if (sum < 1e-8) { if (now - f.since > 8000 && !f.heard) { finding = null; told(); host.say('Nothing to hear yet. Press Play first.'); } return; }
      f.heard += ms; f.looks++;
      told();
      if (f.heard < LISTEN) return;
      finding = null; told();
      if (f.kind === 'learn') {
        const db = Array.from(f.power, v => 10 * Math.log10(v / f.looks + 1e-14)), soft = db.map((_, i) => { const a = db.slice(Math.max(0, i - 1), i + 2); return a.reduce((x, v) => x + v, 0) / a.length; });
        const mean = (STEPS - 1) / 2, avg = soft.reduce((a, v) => a + v, 0) / STEPS, tilt = soft.reduce((a, v, i) => a + (i - mean) * (v - avg), 0) / soft.reduce((a, _, i) => a + (i - mean) ** 2, 0), rest = soft.map((v, i) => v - avg - tilt * (i - mean)); // what is left when an even fall toward the highs is taken out
        const around = {2: [[90, 2500]], 3: [[80, 450], [1500, 8000]], 4: [[70, 260], [400, 2000], [3000, 9000]]}[count()], changes = {};
        around.forEach(([a, b], i) => { let best = Math.ceil(stepOf(a)); for (let k = best; k <= stepOf(b); k++) if (rest[k] < rest[best]) best = k; changes['split' + (i + 1)] = Math.round(40 * 350 ** ((best + .5) / STEPS)); });
        put(changes, once('learn'));
        host.say(`Put the ${count() === 2 ? 'border' : 'borders'} at ${Object.entries(changes).map(([id, v]) => DAW.format(schema(id), v)).join(', ')}, where the sound has the least. Undo brings the old ones back.`);
        return;
      }
      const changes = {}, told_ = []; let most = 0;
      for (const n of C.has(p())) {
        const [m, s] = f.bands[n - 1], limit = ends(n)[1] <= 260 ? .06 : .5; // how strong the sides may be against the middle: next to nothing in the lows
        most = Math.max(most, 10 * Math.log10((m + s) / Math.max(m, 1e-20)));
        if (!(m + s > 1e-9) || s <= m * limit) continue;
        const k = Math.sqrt(m * limit / s), d = C.does(p(), n);
        if (!d.width && !d.spread) continue;
        changes['width' + n] = Math.floor((p()['on' + n] === 'on' ? p()['width' + n] : 1) * k * 100) / 100; changes['spread' + n] = Math.floor((p()['on' + n] === 'on' ? p()['spread' + n] : 0) * k * 100) / 100; changes['on' + n] = 'on'; told_.push(`band ${n} to ${part(changes['width' + n])}`);
      }
      if (told_.length) { put(changes, once('safe')); host.say(`Narrowed ${new Intl.ListFormat('en').format(told_)}, so that little is lost in mono. Undo brings the old width back.`); }
      else host.say(`It is safe already. The most a band loses in mono is ${say(most)} dB.`);
    }

    function sync() {
      const all_ = count(), on = p()[mine('on')] !== 'off';
      if (pick > all_) { pick = all_; if (effect.listening) effect.listen(pick); }
      marks.place(); solo.place();
      for (const c of [preset, style, ...own, ...all]) c.sync();
      all[2].hidden = p().style !== 'delay';
      power.textContent = on ? 'On' : 'Off'; power.setAttribute('aria-pressed', on); power.setAttribute('aria-label', `Band ${pick} is ${on ? 'on' : 'off'}`);
      hear.setAttribute('aria-pressed', !!effect.listening); hear.setAttribute('aria-label', `Listen to band ${pick}`); away.setAttribute('aria-label', `Remove band ${pick}`); away.disabled = all_ < 2;
      mono.setAttribute('aria-pressed', effect.mono);
      for (const k of own) k.toggleAttribute('inert', !on);
      chips.forEach((c, i) => { const n = i + 1, has = n <= all_; c.firstChild.textContent = has ? n : '+'; c.classList.toggle('off', !has || p()['on' + n] === 'off'); c.classList.toggle('empty', !has); c.classList.toggle('picked', n === pick); c.setAttribute('aria-pressed', n === pick); c.setAttribute('aria-label', has ? `Band ${n}` : 'Add a band'); });
      list.forEach((t, i) => { if (t.n) { nodes[i].classList.toggle('off', p()['on' + t.n] === 'off'); nodes[i].classList.toggle('picked', t.n === pick && !t.ring && !t.cap); } });
      el.classList.toggle('bypassed', !effect.on);
    }

    // ---------- drawing
    const glasses = [effect.middle, effect.side, effect.left, effect.right], bins = glasses.map(() => new Float32Array(4096)), waves = [new Float32Array(8192), new Float32Array(8192)], heard = N.map(() => [0, 0]);
    const RAYS = 61, rays = new Float32Array(RAYS), past = []; // energy by direction, and the correlation over the last seconds
    let last = 0, loud = .05, trail = null, alike = null, lean = 0, noted = 0;
    function measure(now) {
      const keep = Math.exp(-Math.min(500, now - last) / 900), step = effect.ctx.sampleRate / 2 / bins[0].length, sums = N.map(() => [0, 0]), tops = C.has(p()).map(n => ends(n)[1]);
      last = now;
      glasses.forEach((g, i) => g.node.getFloatFrequencyData(bins[i]));
      let n = 0;
      for (let i = 1; i < bins[0].length; i++) { while (n < tops.length - 1 && i * step > tops[n]) n++; sums[n][0] += 10 ** (bins[0][i] / 10); sums[n][1] += 10 ** (bins[1][i] / 10); }
      sums.forEach((s, n) => s.forEach((v, i) => { heard[n][i] = heard[n][i] * keep + (Number.isFinite(v) ? v : 0) * (1 - keep); }));
      effect.left.node.getFloatTimeDomainData(waves[0]); effect.right.node.getFloatTimeDomainData(waves[1]);
      let ll = 0, rr = 0, lr = 0;
      for (let i = 4096; i < 8192; i++) { const a = waves[0][i], b = waves[1][i]; ll += a * a; rr += b * b; lr += a * b; }
      const sound = ll + rr > 1e-7;
      if (!sound) alike = null;
      else { const c = ll * rr > 1e-14 ? lr / Math.sqrt(ll * rr) : 0, soft = .15; alike = alike === null ? c : alike + (c - alike) * soft; lean += ((Math.sqrt(rr) - Math.sqrt(ll)) / (Math.sqrt(rr) + Math.sqrt(ll)) - lean) * soft; }
      if (now - noted > 60) { noted = now; past.push(alike); if (past.length > 170) past.shift(); }
    }
    function drawField(g, w, H, bright) {
      const P = p(), base = BASE * H, Y = v => v * H, bands = C.has(P);
      g.save(); g.beginPath(); g.rect(0, 0, w, H); g.clip();
      for (const f of [50, 100, 200, 500, 1000, 2000, 5000, 10000]) { g.fillStyle = '#ffffff12'; g.fillRect(Math.round(xOf(f) * w), 0, 1, base); }
      // the slabs
      for (const n of bands) {
        const [low, high] = ends(n), a = n === 1 ? 0 : xOf(low) * w, b = n === bands.length ? w : xOf(high) * w, on = P['on' + n] === 'on', shut = effect.listening && effect.listening !== n, c = Y(line(n)), tall = half(n) * H, d = C.does(P, n), hue = HUES[n - 1], much = P['spread' + n] * EXTRA * H;
        g.globalAlpha = bright * (shut || !on ? .3 : 1);
        g.fillStyle = hue + (n === pick ? '16' : '0a'); g.fillRect(a, 0, b - a, base);
        g.fillStyle = hue + (n === pick ? '4a' : '30'); g.fillRect(a + 1, c - Math.max(1, tall), b - a - 2, Math.max(2, tall * 2));
        if (much > .5) { g.fillStyle = hue + '26'; g.fillRect(a + 1, c - tall - much, b - a - 2, much); g.fillRect(a + 1, c + tall, b - a - 2, much); g.fillStyle = hue + '90'; for (let x = a + 3; x < b - 3; x += 7) { g.fillRect(x, c - tall - much, 3.5, 1); g.fillRect(x, c + tall + much, 3.5, 1); } }
        if (P.all !== 1 && on) { const real = clamp(d.width / 2, 0, 1) * REACH * H; g.strokeStyle = hue + 'a0'; g.setLineDash([3, 3]); g.strokeRect(a + 1.5, c - real, b - a - 3, real * 2); g.setLineDash([]); } // with All
        g.fillStyle = hue; g.fillRect(a + 1, c - tall - 1, b - a - 2, 2); g.fillRect(a + 1, c + tall - 1, b - a - 2, 2);
      }
      // where the sound is
      const step = 3, bin = effect.ctx.sampleRate / 2 / bins[0].length, [M, S, L, R] = bins;
      for (let x = 0; x < w; x += step) {
        const from = Math.max(1, Math.floor(fOf(x / w) / bin)), to = Math.min(M.length, Math.max(from + 1, Math.floor(fOf((x + step) / w) / bin)));
        let m = 0, s = 0, l = 0, r = 0;
        for (let i = from; i < to; i++) { m += 10 ** (M[i] / 10); s += 10 ** (S[i] / 10); l += 10 ** (L[i] / 10); r += 10 ** (R[i] / 10); }
        const level = clamp((10 * Math.log10((m + s) / (to - from) + 1e-20) + 92 + 9 * x / w) / 58, 0, 1);
        if (level < .02) continue;
        l = Math.sqrt(l); r = Math.sqrt(r);
        const far = Math.min(1.3, Math.atan2(Math.sqrt(s), Math.sqrt(m)) / (Math.PI / 4)) * REACH * H * .8, c = Y(MID) + clamp((r - l) / Math.max(l + r, 1e-12), -1, 1) * REACH * H * .8;
        g.globalAlpha = bright * (.1 + level * .75); g.fillStyle = s > m * 1.05 ? HOT : COOL; g.fillRect(x, c - Math.max(.75, far), step - .8, Math.max(1.5, far * 2));
      }
      g.globalAlpha = bright;
      g.fillStyle = '#ffffff70'; g.fillRect(0, Math.round(Y(MID)), w, 1);
      for (const v of [-1, -.5, .5, 1]) { g.fillStyle = '#ffffff22'; g.fillRect(0, Math.round(Y(MID + v * REACH)), w, 1); }
      label(g, 'L', 6, Y(MID - REACH) + 13); label(g, '200%', 18, Y(MID - REACH) + 13, DIM); label(g, 'R', 6, Y(MID + REACH) - 5);
      // mono below
      if (P.under > 20.5) { const x = xOf(P.under) * w; g.fillStyle = '#1c1a26b0'; g.fillRect(0, 0, x, base); g.save(); g.beginPath(); g.rect(0, 0, x, base); g.clip(); g.strokeStyle = COOL + '40'; g.lineWidth = 1; g.beginPath(); for (let k = -base; k < x; k += 9) { g.moveTo(k, base); g.lineTo(k + base, 0); } g.stroke(); g.restore(); g.fillStyle = COOL; g.fillRect(0, Y(MID) - 1, x, 2); g.fillRect(x - .5, 0, 1, RAIL * H); if (x > 40) label(g, 'Mono', x / 2, Y(MID) - 8, '#fff', 'center'); }
      // the numbers
      const wide = n => { const [low, high] = ends(n); return (xOf(high) - xOf(low)) * w; };
      for (const n of bands) {
        const x = middle(n) * w, on = P['on' + n] === 'on', [m, s] = heard[n - 1], hue = n === pick ? '#fff' : HUES[n - 1];
        if (wide(n) > 78) label(g, on ? part(P['width' + n]) : 'Off', x + 17, clamp(Y(line(n) - half(n)) + 4, 14, H), hue);
        if (wide(n) > 78 && on && P['spread' + n] > 0) label(g, `+${part(P['spread' + n])}`, x + 19, Y(under(n) + P['spread' + n] * EXTRA) + 4, hue);
        if (wide(n) > 62 && m + s > 1e-9) { const lost = 10 * Math.log10(m / (m + s) + 1e-6); label(g, `${wide(n) > 104 ? 'In mono ' : ''}${say(lost)} dB`, x, base - 5, lost < -3 ? HOT : INK, 'center'); }
      }
      if (alike !== null && heard.every(([m, s]) => s <= m * 1e-5) && !effect.mono && bands.every(n => C.does(P, n).width > 0)) label(g, 'This sound is mono. Width has nothing to widen, Spread has.', w / 2, 30, '#fff', 'center');
      else if (effect.mono) label(g, 'You hear it in mono', 8, 30, '#fff');
      // the rail
      g.fillStyle = '#ffffff30'; g.fillRect(0, base, w, 1);
      for (const n of bands) { const [low, high] = ends(n), a = n === 1 ? 0 : xOf(low) * w, b = n === bands.length ? w : xOf(high) * w; g.fillStyle = HUES[n - 1]; g.fillRect(a, RAIL * H - 1.5, b - a, 3); if (n > 1) { g.fillStyle = '#ffffff80'; g.fillRect(Math.round(a), 0, 1, RAIL * H); } }
      for (const [f, t] of [[100, '100'], [1000, '1k'], [10000, '10k']]) label(g, t, xOf(f) * w + 4, 13, DIM);
      g.restore();
    }
    function drawScope(g, x0, W, H, bright, now) {
      const k = devicePixelRatio, xy = view.scope === 'xy', top = 34, trace = H > 210 ? 34 : 0, foot = H - trace - 25, wide = W - x0 - 40, R = Math.max(20, xy ? Math.min(wide / 2, (foot - top) / 2) : Math.min(wide / 2, foot - top)), cx = x0 + 10 + wide / 2, cy = xy ? (top + foot) / 2 : foot - Math.max(0, (foot - top - R) / 2);
      g.fillStyle = '#ffffff0b'; g.fillRect(x0, 0, W - x0, H); g.fillStyle = '#ffffff30'; g.fillRect(x0, 0, 1, H);
      g.strokeStyle = '#ffffff38'; g.lineWidth = 1; g.beginPath();
      if (xy) { g.moveTo(cx - R, cy); g.lineTo(cx, cy - R); g.lineTo(cx + R, cy); g.lineTo(cx, cy + R); g.closePath(); g.moveTo(cx, cy - R); g.lineTo(cx, cy + R); g.moveTo(cx - R, cy); g.lineTo(cx + R, cy); g.moveTo(cx - R / 2, cy - R / 2); g.lineTo(cx + R / 2, cy + R / 2); g.moveTo(cx + R / 2, cy - R / 2); g.lineTo(cx - R / 2, cy + R / 2); }
      else { g.arc(cx, cy, R, Math.PI, 0); g.closePath(); g.moveTo(cx + R / 2, cy); g.arc(cx, cy, R / 2, 0, Math.PI, true); g.moveTo(cx, cy); g.lineTo(cx, cy - R); }
      g.stroke();
      const d = R * Math.SQRT1_2;
      if (!xy) { g.strokeStyle = '#ffffff80'; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(cx, cy); g.lineTo(cx - d, cy - d); g.moveTo(cx, cy); g.lineTo(cx + d, cy - d); g.stroke(); g.setLineDash([]); label(g, 'L', cx - d - 5, cy - d - 3, INK, 'right'); label(g, 'R', cx + d + 5, cy - d - 3, INK); }
      else { label(g, 'L', cx - R / 2 - 8, cy - R / 2 - 4, INK, 'right'); label(g, 'R', cx + R / 2 + 8, cy - R / 2 - 4, INK); }
      // the sound
      const [A, B] = waves; let peak = 0;
      for (let i = 6000; i < 8192; i += 2) peak = Math.max(peak, Math.abs(A[i]), Math.abs(B[i]));
      loud = Math.max(.004, peak > loud ? loud + (peak - loud) * .3 : loud * .994);
      const size = Math.ceil((xy ? 2 : 1) * R * k) + 2, broad = Math.ceil(2 * R * k) + 2;
      if (view.scope !== 'rays') {
        if (!trail || trail.width !== broad || trail.height !== size) { trail = document.createElement('canvas'); trail.width = broad; trail.height = size; }
        const t = trail.getContext('2d'), rk = R * k, ox = rk + 1, oy = xy ? rk + 1 : rk + 1;
        t.globalCompositeOperation = 'destination-out'; t.fillStyle = '#0000002e'; t.fillRect(0, 0, broad, size); t.globalCompositeOperation = 'source-over';
        const dot = Math.max(1.2, 1.3 * k);
        for (const [hue, out] of [[COOL, false], [HOT, true]]) {
          t.fillStyle = hue; t.globalAlpha = .8;
          for (let i = 7400; i < 8192; i += 2) {
            const m = (A[i] + B[i]) / 2 / loud, s = (A[i] - B[i]) / 2 / loud, r = Math.hypot(m, s);
            if (r < .03 || Math.abs(s) > Math.abs(m) !== out) continue;
            const reach = Math.min(1, r) ** .7 / r * rk, flip = !xy && m < 0 ? -1 : 1;
            t.fillRect(ox - s * flip * reach - dot / 2, oy - m * flip * reach - dot / 2, dot, dot);
          }
        }
        t.globalAlpha = 1;
        g.drawImage(trail, cx - R - 1 / k, cy - R - 1 / k, broad / k, size / k);
      } else {
        for (let i = 0; i < RAYS; i++) rays[i] *= .9;
        for (let i = 6500; i < 8192; i += 2) { const m = (A[i] + B[i]) / 2 / loud, s = (A[i] - B[i]) / 2 / loud, a = Math.atan2(-s * (m < 0 ? -1 : 1), Math.abs(m)); rays[clamp(Math.round((a / Math.PI + .5) * (RAYS - 1)), 0, RAYS - 1)] += (m * m + s * s) / 850; }
        const most = Math.max(.02, ...rays);
        g.lineWidth = 2.5; g.lineCap = 'round';
        rays.forEach((v, i) => { const a = (i / (RAYS - 1) - .5) * Math.PI, r = Math.sqrt(v / most) * R * Math.min(1, Math.sqrt(most / .05)); if (r < 2) return; g.strokeStyle = Math.abs(a) > Math.PI / 4 + .03 ? HOT : COOL; g.beginPath(); g.moveTo(cx, cy); g.lineTo(cx + Math.sin(a) * r, cy - Math.cos(a) * r); g.stroke(); });
        g.lineCap = 'butt';
      }
      // how alike the sides are
      const bx = W - 17, by = v => top + (1 - v) / 2 * (foot - top);
      g.fillStyle = '#ffffff1a'; g.fillRect(bx, top, 7, foot - top); g.fillStyle = '#ff8a8a40'; g.fillRect(bx, by(0), 7, foot - by(0));
      label(g, '+1', bx - 3, top + 9, DIM, 'right'); label(g, '0', bx - 3, by(0) + 4, DIM, 'right'); label(g, '−1', bx - 3, foot, DIM, 'right');
      if (alike !== null) { g.fillStyle = alike < 0 ? HOT : GOOD; g.fillRect(bx - 2, by(alike) - 1.5, 11, 3); }
      // which side is louder
      const y = foot + 10, bl = x0 + 24, bw = W - x0 - 48;
      label(g, 'L', x0 + 10, y + 5, DIM); label(g, 'R', W - 10, y + 5, DIM, 'right');
      g.fillStyle = '#ffffff1a'; g.fillRect(bl, y - 2, bw, 5); g.fillStyle = '#ffffff60'; g.fillRect(bl + bw / 2, y - 4, 1, 9);
      if (alike !== null) { g.fillStyle = '#fff'; g.fillRect(bl + bw / 2 + clamp(lean, -1, 1) * bw / 2 - 1.5, y - 4, 4, 9); }
      if (trace) { // the last ten seconds
        const t0 = H - trace + 1, t1 = H - 6, ty = v => t0 + (1 - v) / 2 * (t1 - t0);
        g.fillStyle = '#ffffff10'; g.fillRect(x0 + 10, t0, W - x0 - 20, t1 - t0); g.fillStyle = '#ffffff40'; g.fillRect(x0 + 10, Math.round(ty(0)), W - x0 - 20, 1);
        const dx = (W - x0 - 20) / 170;
        past.forEach((v, i) => { if (v === null) return; const x = x0 + 10 + (170 - past.length + i) * dx, y = ty(v); g.fillStyle = v < 0 ? HOT : GOOD; g.fillRect(x, Math.min(y, ty(0)), Math.max(1, dx - .3), Math.max(1.5, Math.abs(y - ty(0)))); });
      }
      if (alike !== null) label(g, `Alike ${alike < 0 ? '−' : ''}${Math.abs(alike).toFixed(2)}`, x0 + 10, trace ? H - trace + 12 : top - 2, alike < 0 ? HOT : '#fff');
    }
    function frame() {
      const k = devicePixelRatio, W = plot.clientWidth, H = plot.clientHeight, now = performance.now();
      if (!W || !H) return;
      const share = W < 420 ? 1 : SHARE;
      if (share !== F) { F = share; tools.hidden = F === 1; marks.place(); solo.place(); }
      measure(now);
      if (finding) listenIn(now);
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); solo.place(); }
      const g = canvas.getContext('2d'), w = Math.round(W * F), bright = effect.on ? 1 : .35;
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);
      g.globalAlpha = bright;
      drawField(g, w, H, bright);
      g.globalAlpha = bright;
      if (F < 1) drawScope(g, w, W, H, bright, now);
      g.globalAlpha = 1;
    }

    sync(); told();
    return {el, sync, frame, close() { finding = null; if (effect.listening) effect.listen(0); if (effect.mono) effect.hear(false); }};
  };
}
