'use strict';
/* The picture for the Advanced Reverb. On the left, frequency: the blue curve is how long each frequency rings, the white one is the
   equalizer for what comes out, and the buttons above choose which of them has its points out. The picked point's numbers are beside the buttons,
   to type over. On the right, time: the sound itself, the wait before the room answers, and how the room dies away. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', RING = '#6fd3ff', SIDES = ['#fff', '#d9a2ff'], HUE = {wait: '#ffd84d', decay: '#ffa552', hold: '#a5e36a'};
  const {xOf, fOf} = DAW.pictureScale, PAD = .3, wide = 1 - PAD, MID = .54, TALL = .36; // of the height, for four times the decay or 18 dB
  const LAST = 13, T0 = .055, tx = t => wide + PAD * (T0 + (clamp(t, 0, LAST) / LAST) ** .4 * (.94 - T0)), tOf = x => clamp(((x - wide) / PAD - T0) / (.94 - T0), 0, 1) ** 2.5 * LAST;
  const base = .84, high = .62;

  DAW.effectViews.space = DAW.knobView((effect, host) => {
    const C = effect.constructor, schema = id => C.schema.find(p => p.id === id), show = id => DAW.format(schema(id), effect.params[id]), label = DAW.pictureLabel, p = () => effect.params;
    const HUES = DAW.BAND_HUES, tempo = () => p().sync === 'tempo', cut = () => p().shape !== 'open';
    let tool = 'decay', pick = {decay: 3, eq: 3}, marks = null, bar = null, done = () => {}, drawn = null, shape = [];
    const yRing = v => MID - Math.log2(v) / 2 * TALL, yGain = db => MID - db / 18 * TALL;
    const nearest = (list, value, t) => list.reduce((best, _, i) => Math.abs(value(i) - t) < Math.abs(value(best) - t) ? i : best, 0);
    const beat = () => effect.clock.beat, quarters = {'0': 0};
    for (const n of schema('holdNote').names) if (n !== '0') { const [, a, b, more] = n.match(/^(\d+)\/(\d+)(.*)$/); quarters[n] = 4 * a / b * (more === ' dot' ? 1.5 : more === ' trip' ? 2 / 3 : 1); }
    const note = (id, t) => ({[id]: clamp(nearest(schema(id).names, i => quarters[schema(id).names[i]] * beat(), t), schema(id).min, schema(id).max)});
    const point = (kind, i) => {
      const n = i + 1, ring = kind === 'decay', [type] = (ring ? C.RINGS : C.POST)[i], ends = type.endsWith('cut'), f = (ring ? 'bandFreq' : 'eqFreq') + n, v = ring ? 'band' + n : ends ? null : 'eqGain' + n;
      return {kind, i, type, f, v, q: type === 'bell' ? (ring ? 'bandQ' : 'eqQ') + n : null,
        name: ring ? `Decay ${n}` : `EQ ${n}`, hue: HUES[Math.min(i, HUES.length - 1)], ring, keys: () => [f, v],
        at: () => [xOf(p()[f]) * wide, v ? ring ? yRing(p()[v]) : yGain(p()[v]) : yGain(-3)],
        to: (x, y) => ({[f]: fOf(x / wide), ...v && {[v]: ring ? 2 ** (Math.abs(MID - y) < .012 ? 0 : (MID - y) / TALL * 2) : Math.abs(MID - y) < .012 ? 0 : (MID - y) / TALL * 18}}),
        when: () => tool === kind};
    };
    const bands = [...C.RINGS.map((_, i) => point('decay', i)), ...C.POST.map((_, i) => point('eq', i))];
    const list = [...bands,
      {name: 'Pre-delay and mix', hue: HUE.wait, keys: () => [tempo() ? 'preNote' : 'predelay', 'mix'], at: () => [tx(effect.times.wait), base - p().mix * high], to: (x, y) => ({...tempo() ? note('preNote', tOf(x)) : {predelay: tOf(x)}, mix: (base - y) / high})},
      {name: 'Decay and distance', hue: HUE.decay, keys: () => ['decay', 'distance'], at: () => [tx(effect.times.wait + p().decay), base - p().distance * high], to: (x, y) => ({decay: tOf(x) - effect.times.wait, distance: (base - y) / high})},
      {name: 'Length', hue: HUE.hold, ring: true, keys: () => [tempo() ? 'holdNote' : 'hold', null], at: () => [tx(effect.times.wait + effect.times.hold), .93], to: x => { const t = tOf(x) - effect.times.wait; return tempo() ? note('holdNote', t) : {hold: t}; }, when: cut}
    ];
    const chosen = () => bands.find(b => b.kind === tool && b.i === pick[tool]);
    const put = (id, v, key = id) => { host.touch(key); effect.set(id, clamp(v, schema(id).min, schema(id).max)); done(); };

    // ---------- the buttons, and the numbers of the picked point
    function makeBar() {
      const tabs = [['decay', 'Decay'], ['eq', 'EQ']].map(([id, text]) => h('button', {type: 'button', 'data-id': id, onclick: () => { tool = id; done(); }}, text)), numbers = h('div', {className: 'space-numbers'});
      const el = h('div', {className: 'space-bar'}, h('div', {role: 'group', 'aria-label': 'Points to show'}, tabs), numbers);
      let was = '';
      el.addEventListener('pointerdown', e => e.stopPropagation()); el.addEventListener('dblclick', e => e.stopPropagation());
      el.sync = () => {
        for (const t of tabs) t.setAttribute('aria-pressed', t.dataset.id === tool);
        const b = chosen(), now = b.kind + b.i;
        if (was !== now) {
          was = now;
          const read = id => id && DAW.readout({...schema(id), group: C.label}, () => p()[id], v => put(id, v)), n = b.i + 1;
          const choice = b.kind === 'eq' && ['eqPlace' + n, 'eqSlope' + n].map(schema).find(Boolean);
          const select = choice && h('select', {'aria-label': choice.label, onchange: () => { const v = choice.options[select.selectedIndex][0]; select.blur(); host.touch(choice.id); effect.set(choice.id, v); done(); }}, choice.options.map(o => h('option', {}, o[1])));
          if (select) select.sync = () => { select.selectedIndex = choice.options.findIndex(o => o[0] === p()[choice.id]); };
          el.parts = [read(b.f), read(b.v), read(b.q), select].filter(Boolean);
          numbers.style.setProperty('--hue', b.hue);
          numbers.replaceChildren(h('i', {}), ...el.parts.flatMap((x, k) => k && el.parts[k] === el.parts.find(y => y.tagName === 'OUTPUT' && b.q && y === el.parts[2]) ? [h('span', {}, 'Q'), x] : [x]));
        }
        for (const x of el.parts) x.sync();
      };
      return el;
    }
    function mount(plot, changed) {
      done = changed;
      marks = DAW.points(effect, host, plot, done, list);
      plot.append(bar = makeBar());
      const nodes = [...plot.querySelectorAll('.band')], over = e => bands[nodes.indexOf(e.target.closest?.('.band'))];
      plot.addEventListener('focusin', e => { const b = over(e); if (b) { pick[b.kind] = b.i; bar.sync(); } });
      plot.addEventListener('wheel', e => { // how wide a band is
        const b = over(e) ?? (e.offsetX < plot.clientWidth * wide ? chosen() : null);
        if (!b?.q) return;
        e.preventDefault(); pick[b.kind] = b.i;
        put(b.q, p()[b.q] * Math.exp((e.deltaY || e.deltaX) * (e.shiftKey ? .0006 : .003)), 'wheel' + b.q);
      }, {passive: false});
    }

    return {
      label: 'How long each frequency rings, the equalizer, and the room over time',
      mount,
      sync() { marks?.place(); bar?.sync(); },
      draw(g, all, H) {
        const W = Math.round(all * wide), bright = effect.on ? 1 : .35, q = p(), rings = tool === 'decay';
        // ---------- frequency
        g.save(); g.beginPath(); g.rect(0, 0, W, H); g.clip();
        DAW.pictureSpectrum(g, effect.look.node, W, H);
        const lines = [50, 100, 200, 500, 1000, 2000, 5000, 10000];
        for (const f of lines) { g.fillStyle = '#ffffff1e'; g.fillRect(Math.round(xOf(f) * W), 0, 1, H); }
        for (const k of [-2, -1, 0, 1, 2]) { const y = yRing(2 ** k) * H; g.fillStyle = k ? '#ffffff17' : '#ffffff50'; g.fillRect(0, Math.round(y), W, 1); }
        g.globalAlpha = bright;
        const curve = (fn, color, width, fill) => {
          g.beginPath();
          for (let x = 0; x <= W; x += 2) g.lineTo(x, clamp(fn(fOf(x / W)), -.1, 1.1) * H);
          g.strokeStyle = color; g.lineWidth = width; g.lineJoin = 'round'; g.stroke();
          if (fill) { g.lineTo(W, MID * H); g.lineTo(0, MID * H); g.closePath(); g.fillStyle = fill; g.fill(); }
        };
        // the tone and the decay that the style itself has, as a dotted line under what the bands make of it
        g.setLineDash([2, 5]); curve(f => yRing(effect.decayAt(f) / q.decay), RING + (rings ? 'a0' : '40'), 1.5); g.setLineDash([]);
        const eq = () => (effect.apart ? ['side', 'mid'] : ['mid']).forEach((row, i, a) => curve(f => yGain(effect.eqDb(f, row)), row === 'side' ? SIDES[1] : SIDES[0], rings ? 1.5 : 2.5, rings || i < a.length - 1 ? null : '#ffffff14'));
        if (rings) { g.globalAlpha = bright * .45; eq(); g.globalAlpha = bright; }
        curve(f => yRing(effect.bandsAt(f)), RING, rings ? 2.5 : 1.5, rings ? RING + '26' : null);
        if (!rings) eq();
        for (const f of lines) label(g, f >= 1000 ? f / 1000 + 'k' : f, xOf(f) * W + 4, H - 6);
        for (const k of [-1, 0, 1]) label(g, rings ? DAW.format({unit: 's'}, q.decay * 2 ** k) : DAW.format({unit: 'dB', bipolar: true}, k * 9), 6, yRing(2 ** k) * H - 4, rings ? RING : INK);
        if (effect.apart && !rings) { label(g, 'Mid', W - 62, H - 24, SIDES[0]); label(g, 'Side', W - 34, H - 24, SIDES[1]); }
        const b = chosen(); if (b) { const [x, y] = b.at(); g.strokeStyle = '#fff'; g.lineWidth = 2; g.beginPath(); g.arc(x * all, clamp(y, .04, .96) * H, 13, 0, 7); g.stroke(); }
        g.restore();
        // ---------- time
        g.globalAlpha = 1;
        g.fillStyle = '#ffffff0b'; g.fillRect(W, 0, all - W, H); g.fillStyle = '#ffffff30'; g.fillRect(W, 0, 1, H);
        const {wait, hold} = effect.times, buffer = effect.impulse, px = 3, floor = base * H;
        if (buffer && drawn !== buffer) {
          drawn = buffer; shape = [];
          const [l, r] = [0, 1].map(c => buffer.getChannelData(c)), B = 128;
          for (let i = 0; i < l.length; i += B) { let m = 0; for (let j = i, end = Math.min(l.length, i + B); j < end; j += 2) m = Math.max(m, Math.abs(l[j]), Math.abs(r[j])); shape.push(m); }
        }
        const step = 128 / (buffer?.sampleRate ?? 48000), top = Math.max(1e-6, ...shape), first = Math.floor(tx(0) * all);
        for (const t of [.1, .5, 1, 2, 5, 10]) { const x = tx(t) * all; g.fillStyle = '#ffffff17'; g.fillRect(Math.round(x), 0, 1, H); g.font = `500 11px ${DAW.FONT}`; g.fillStyle = INK; g.textAlign = 'center'; if (all - W > 260 || t !== .5 && t !== 2) g.fillText(t < 1 ? `.${t * 10}` : `${t} s`, x, H - 6); g.textAlign = 'left'; }
        g.globalAlpha = bright * Math.min(1, 1.2 - q.mix * .8); g.fillStyle = '#fff'; g.fillRect(first - 1, floor - high * H, 3, high * H); // the sound itself
        g.fillStyle = effect.frozen ? '#e8fbff' : RING; g.globalAlpha = bright * (.35 + q.mix * .65);
        for (let x = first; x < all; x += px) {
          const a = tOf(x / all) - wait, z = tOf((x + px) / all) - wait;
          if (z <= 0) continue;
          let m = 0;
          for (let j = Math.max(0, Math.floor(a / step)), end = Math.min(shape.length, Math.max(j + 1, Math.ceil(z / step))); j < end; j++) m = Math.max(m, shape[j]);
          let y = m ? clamp((20 * Math.log10(m / top) + 60) / 60, 0, 1) : 0;
          if (effect.frozen) y = .62;
          g.fillRect(x, floor - y * high * H, px - 1, y * high * H);
        }
        g.globalAlpha = bright;
        if (effect.frozen) label(g, 'Frozen: nothing new comes in', (W + all) / 2, floor + 16, '#e8fbff', 'center');
        const [wx, wy] = list[bands.length].at(), [dx, dy] = list[bands.length + 1].at();
        label(g, wait ? show(tempo() ? 'preNote' : 'predelay') : 'No wait', W + 9, 17, HUE.wait); label(g, `mix ${show('mix')}`, W + 9, 33, HUE.wait);
        label(g, `Decay ${show('decay')}`, all - 9, 17, HUE.decay, 'right');
        label(g, `distance ${show('distance')}`, all - 9, 33, HUE.decay, 'right');
        if (cut()) { const x = list[bands.length + 2].at()[0] * all, right = x > all - 90; g.strokeStyle = HUE.hold + '90'; g.setLineDash([2, 4]); g.lineWidth = 1.5; g.beginPath(); g.moveTo(x, floor - high * H); g.lineTo(x, H * .93); g.stroke(); g.setLineDash([]); label(g, `Length ${show(tempo() ? 'holdNote' : 'hold')}`, x + (right ? -13 : 13), H * .93 + 4, HUE.hold, right ? 'right' : 'left'); }
        g.globalAlpha = 1;
      }
    };
  });
}
