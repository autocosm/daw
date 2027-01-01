'use strict';
/* Editors for effects made of knobs: presets and choices on top, a picture on the left, knobs on
   the right. The pictures are in PICTURES, by effect type. eq-view.js explains the view contract. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', BRIGHT = '#fff', WARM = '#ffd84d', COOL = '#74bdff';
  const lin = db => 10 ** (db / 20), db = x => 20 * Math.log10(Math.max(x, 1e-6));
  const text = (g, s, x, y, color = INK, align = 'left') => { g.font = `500 11.5px ${DAW.FONT}`; g.fillStyle = color; g.textAlign = align; g.fillText(s, x, y); g.textAlign = 'left'; };
  const peak = (() => { const a = new Float32Array(1024); return node => { node.getFloatTimeDomainData(a); let m = 0; for (const x of a) m = Math.max(m, Math.abs(x)); return m; }; })();

  /* A list of the other channels, for an effect that can react to one. */
  DAW.keyChoice = (effect, host, label, none, done, field = 'key') => {
    const pick = h('select', {'aria-label': label, onchange: () => {
      pick.blur();
      host.touch();
      effect[field] = pick.value;
      host.route();
      host.changed(); done();
    }});
    const el = h('label', {className: 'key'}, label, pick);
    el.sync = () => {
      pick.replaceChildren(h('option', {value: ''}, none), ...host.tracks().map(c => h('option', {value: c.id}, c.host ? `${c.host.name}: ${c.name}` : c.name)));
      pick.value = host.track(effect[field]) ? effect[field] : '';
      el.hidden = pick.length < 2; // in Mastering there is no other track
    };
    el.sync();
    return el;
  };
  /* Presets as options. Those that say what they are for, as a third entry, are listed under that. */
  const sorted = presets => {
    const out = [], option = p => h('option', {value: p[0]}, p[0]);
    for (const p of presets) { if (!p[2]) out.push(option(p)); else if (out.at(-1)?.label === p[2]) out.at(-1).append(option(p)); else out.push(h('optgroup', {label: p[2]}, option(p))); }
    return out;
  };
  /* The list of presets. Where `host` has a place for it, `presets`, the list is hidden and the host shows them its own way: `use(preset)` takes one, and
     the host's `follow()` is called when another is on. */
  DAW.presetChoice = (effect, host, done) => {
    const {presets, label} = effect.constructor;
    const pick = h('select', {'aria-label': `${label} preset`, onchange: () => {
      const p = presets.find(p => p[0] === pick.value);
      pick.blur(); // so Space plays again
      if (p) pick.use(p);
    }}, h('option', {value: '', disabled: true}, 'Your own setting'), ...sorted(presets));
    pick.use = p => { host.touch(); effect.usePreset(p); host.changed(); done(); };
    pick.sync = () => { pick.value = presets.some(p => p[0] === effect.preset) ? effect.preset : ''; pick.follow?.(); };
    if ('presets' in host) { host.presets = pick; pick.hidden = true; }
    return pick;
  };

  const PICTURES = {
    /* The level curve with the present level on it, and the last few seconds of level and reduction. */
    compressor(e, host) {
      const past = [];
      let level = -90;
      return {
        label: 'Compression curve and gain reduction',
        draw(g, W, H) {
          const S = Math.min(H, W * .4), at = d => clamp((d + 60) / 60, 0, 1) * S, p = e.params, curve = e.curve();
          level = Math.max(db(peak(e.meter)), level - 1.5);
          past.push([level, e.reduction]);
          const X0 = S + 16, most = Math.ceil((W - X0) / 2);
          if (past.length > most) past.splice(0, past.length - most);
          for (let d = -48; d < 0; d += 12) {
            g.fillStyle = '#ffffff17'; g.fillRect(at(d), H - S, 1, S); g.fillRect(0, H - at(d), S, 1); g.fillRect(X0, H - at(d), W - X0, 1);
            text(g, `−${-d}`, 5, H - at(d) - 4);
          }
          g.strokeStyle = '#ffffff40'; g.lineWidth = 1; g.beginPath(); g.moveTo(0, H); g.lineTo(S, H - S); g.stroke();
          g.strokeStyle = BRIGHT; g.lineWidth = 2.5; g.beginPath();
          for (let x = 0; x <= S; x += 2) g.lineTo(x, H - at(curve(x / S * 60 - 60)));
          g.stroke();
          if (level > -60) { g.fillStyle = WARM; g.beginPath(); g.arc(at(level), H - at(curve(level)), 6, 0, 7); g.fill(); }
          g.fillStyle = '#ffffff30'; g.fillRect(S, 0, 1, H);
          const from = W - past.length * 2;
          g.fillStyle = '#8f8aa866';
          past.forEach(([l], i) => g.fillRect(from + i * 2, H - at(l), 2, at(l)));
          g.fillStyle = '#ffffff70'; g.fillRect(X0, H - at(p.threshold), W - X0, 1);
          g.strokeStyle = COOL; g.lineWidth = 2; g.beginPath();
          past.forEach(([, r], i) => g.lineTo(from + i * 2, Math.min(H, -r / 60 * S * 2 + 2)));
          g.stroke();
          const now = past.at(-1)[1], on = host.track(e.key);
          g.fillStyle = '#1c1a26'; g.fillRect(W - 158, 5, 158, 21);
          text(g, `Turned down ${now < -.05 ? now.toFixed(1).replace('-', '') : '0'} dB`, W - 10, 20, COOL, 'right');
          text(g, on ? `Reacting to ${on.name}` : 'Level', X0, H - 8);
          text(g, 'Threshold', X0, H - at(p.threshold) - 5);
        }
      };
    },
    /* The room's impulse over time, on a decibel scale. */
    reverb(e) {
      let drawn = null, shape = [];
      return {
        label: 'How the reverb dies away',
        draw(g, W, H) {
          const b = e.impulse, p = e.params, span = Math.max(.6, (p.decay * 1.1 + p.predelay) * 1.05), px = 3, n = Math.ceil(W / px);
          if (drawn !== b) {
            drawn = b;
            shape = [0, 1].map(c => { const d = b.getChannelData(c), B = 256, out = []; for (let i = 0; i < d.length; i += B) { let m = 0; for (let j = i; j < Math.min(d.length, i + B); j++) m = Math.max(m, Math.abs(d[j])); out.push(m); } return out; });
          }
          const top = Math.max(...shape[0], ...shape[1]), mid = H / 2, high = m => clamp((db(m / top) + 60) / 60, 0, 1) * (mid - 26);
          const step = [.1, .2, .5, 1, 2, 5].find(s => span / s <= 9) ?? 5;
          for (let t = step; t < span; t += step) { const x = t / span * W; g.fillStyle = '#ffffff17'; g.fillRect(x, 0, 1, H); text(g, `${+t.toFixed(1)} s`, x + 5, H - 8); }
          g.fillStyle = BRIGHT; g.globalAlpha = Math.min(1, 1.2 - p.mix * .8);
          g.fillRect(0, 22, 3, H - 44);
          g.fillStyle = COOL; g.globalAlpha = .35 + p.mix * .65;
          for (let i = 0; i < n; i++) {
            const t0 = i * px / W * span - p.predelay, t1 = t0 + px / W * span;
            if (t1 < 0) continue;
            shape.forEach((s, c) => {
              let m = 0;
              for (let j = Math.max(0, Math.floor(t0 * b.sampleRate / 256)), end = Math.min(s.length, Math.max(j + 1, Math.ceil(t1 * b.sampleRate / 256))); j < end; j++) m = Math.max(m, s[j]);
              const y = m ? high(m) : 0;
              g.fillRect(i * px, c ? mid + 1 : mid - 1 - y, px - 1, y);
            });
          }
          g.globalAlpha = 1;
          text(g, 'Left', W - 10, 20, INK, 'right'); text(g, 'Right', W - 10, H - 8, INK, 'right');
        }
      };
    },
    /* The bend itself, and what it does to a plain wave. */
    saturation(e) {
      let level = 0;
      return {
        label: 'Saturation curve and its effect on a sine wave',
        draw(g, W, H) {
          const S = Math.min(H, W * .4), p = e.params, f = e.constructor.curve(p.kind, p.drive), k = e.constructor.balance(p.kind, p.drive);
          const bend = x => (f(x) * k) * p.mix + x * (1 - p.mix), Y = (y, r = 1.15) => H / 2 - clamp(y / r, -1, 1) * H / 2;
          const top = Math.max(1, ...[-1, 1].map(x => Math.abs(bend(x)))) * 1.12, left = S + 16;
          level = Math.max(peak(e.meter), level * .92);
          g.fillStyle = '#ffffff2a'; g.fillRect(S / 2, 0, 1, H); g.fillRect(0, H / 2, S, 1); g.fillRect(S, 0, 1, H); g.fillRect(left, H / 2, W - left, 1);
          if (level > .001) { const w = Math.min(1, level) * S / 2; g.fillStyle = WARM + '30'; g.fillRect(S / 2 - w, 0, w * 2, H); }
          g.strokeStyle = '#ffffff40'; g.lineWidth = 1; g.beginPath(); g.moveTo(0, Y(-1, top)); g.lineTo(S, Y(1, top)); g.stroke();
          g.strokeStyle = BRIGHT; g.lineWidth = 2.5; g.beginPath();
          for (let x = 0; x <= S; x += 2) g.lineTo(x, Y(bend(x / S * 2 - 1), top));
          g.stroke();
          const wave = (color, width, fn) => { g.strokeStyle = color; g.lineWidth = width; g.beginPath(); for (let x = left; x <= W; x += 2) g.lineTo(x, Y(fn(.7 * Math.sin((x - left) / (W - left) * Math.PI * 4)), top)); g.stroke(); };
          wave('#ffffff45', 1.5, x => x);
          wave(WARM, 2.5, bend);
          text(g, 'In', 6, H / 2 - 6); text(g, 'Out', S / 2 + 6, 18);
          text(g, 'A plain wave before and after', left, H - 8);
        }
      };
    }
  };

  /* Makes an editor around a picture, a function (effect, host) => {label, draw(g, width, height)}. A picture may also have
     `mount(plot, done)`, to add points to drag that call `done` after a change, `below`, more for under the knobs, `close()`, and `sync()`, for when settings have changed.
     A setting marked `hidden` has no knob, because the picture has it. */
  const make = DAW.knobView = paint => (effect, host) => {
    const C = effect.constructor, picture = paint(effect, host), group = C.label;
    const canvas = h('canvas', {role: 'img', 'aria-label': picture.label}), plot = h('div', {className: 'plot'}, canvas);
    const done = () => { host.changed(); sync(); };
    const get = p => () => effect.params[p.id], set = p => v => { host.touch(p.id); effect.set(p.id, v); done(); };
    const shown = C.schema.filter(p => !p.hidden), controls = shown.map(p => (p.options ? DAW.choice : DAW.knob)({group, ...p}, get(p), set(p)));
    const isKnob = c => c.classList.contains('knob');
    const preset = DAW.presetChoice(effect, host, () => sync());
    const key = C.reacts ? DAW.keyChoice(effect, host, ...Array.isArray(C.reacts) ? C.reacts : ['React to', 'This track'], () => sync()) : null;
    const el = h('div', {className: 'eq'},
      h('div', {className: 'tools'}, preset, controls.filter(c => !isKnob(c)), key),
      plot,
      h('div', {className: 'side'}, h('div', {className: `knobs${controls.filter(isKnob).length > 8 ? ' many' : ''}${picture.five ? ' five' : ''}`}, controls.filter(isKnob)), picture.below));
    function sync() {
      for (const c of [...controls, preset, key, picture]) c?.sync?.();
      shown.forEach((p, i) => {
        if (p.when) controls[i].hidden = !p.when(effect.params);
        if (p.called) { const name = p.called(effect.params); controls[i].querySelector('span').textContent = name; controls[i].querySelector('.dial').setAttribute('aria-label', `${group}: ${name}`); }
      });
      el.classList.toggle('bypassed', !effect.on);
    }
    function frame() {
      const k = devicePixelRatio, W = plot.clientWidth, H = plot.clientHeight;
      if (!W || !H) return;
      if (canvas.width !== Math.round(W * k) || canvas.height !== Math.round(H * k)) { canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); }
      const g = canvas.getContext('2d');
      g.setTransform(k, 0, 0, k, 0, 0);
      g.clearRect(0, 0, W, H);
      picture.draw(g, W, H);
    }
    picture.mount?.(plot, done);
    sync();
    return {el, sync, frame, close() { picture.close?.(); }};
  };
  for (const type in PICTURES) DAW.effectViews[type] = make(PICTURES[type]);
}
