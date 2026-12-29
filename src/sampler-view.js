'use strict';
/* The pictures of the Sampler, in the Graph view of the Sound panel: which instrument, its recordings by key and velocity, and the note that comes out of one.
   synth-view.js puts them in place, and hands over its tools: `picture`, `block`, `find`, `show`, `settings` and `envelope`. */
{
  const {h, clamp, toPos, toVal, pictureLabel: label} = DAW, INK = '#c9c7d4', QUIET = '#ffffff17', HUE = {touch: '#ffd84d', start: '#6fd3ff', endless: '#74e0a8', wave: '#ffe9b0'};
  const LOWEST = 21, HIGHEST = 108, KEYS = HIGHEST - LOWEST + 1, BLACK = [1, 3, 6, 8, 10];
  const size = x => (x.bytes / 1e6).toFixed(1) + ' MB', state = x => ({idle: `${size(x)}, not loaded yet`, loading: x.playable ? `Playable, ${Math.floor(x.done * 100)}% loaded` : `Loading, ${Math.floor(x.done * 100)}%`, ready: 'Loaded', failed: 'Not loaded'})[x.state];

  // ---------- which instrument
  function picker(s, host) {
    const {all} = DAW.sampler, again = h('button', {type: 'button', onclick: () => { s.instrument.load().catch(() => {}); el.sync(); }}, 'Try again'), why = h('p', {}, again, h('span'));
    const buttons = all.map(x => { const b = h('button', {type: 'button', role: 'radio', onclick: () => { if (s.get('instrument') === x.id) return; s.choose(x.id); host.changed(true); }}, h('b', {}, x.name), h('span'), h('i')); return b; });
    const el = h('div', {className: 'instruments', role: 'radiogroup', 'aria-label': 'Instrument'}, buttons, why);
    el.sync = () => {
      all.forEach((x, i) => { const b = buttons[i], [, text, bar] = b.children, now = state(x); b.setAttribute('aria-checked', x === s.instrument); if (text.textContent !== now) text.textContent = now; bar.style.setProperty('--done', x.state === 'loading' ? x.done : 0); });
      const {error} = s.instrument; why.hidden = !error; if (why.lastChild.textContent !== error) why.lastChild.textContent = error;
    };
    let was = '';
    el.frame = () => { const now = all.map(x => x.state + x.done).join(); if (now !== was) { was = now; el.sync(); } };
    return el;
  }

  // ---------- its recordings: keys from left to right, velocity upwards. A press plays that key that hard.
  function mapPlot(s, host, {picture, show, settings}) {
    const TOP = .1, FLOOR = .82, xOf = key => (key - LOWEST) / KEYS, yOf = v => FLOOR - v / 127 * (FLOOR - TOP), shift = () => Math.round(s.get('oct') * 12 + s.get('semi'));
    let areas = [], had = '';
    const build = () => { // which recording each key plays at each velocity, as rectangles
      const x = s.instrument, key = [x.id, x.done, ...['velTone', 'touch', 'oct', 'semi'].map(id => s.get(id))].join();
      if (key === had) return;
      had = key; areas = [];
      const bands = []; for (let v = 1; v <= 127; v++) { const l = s.layer(v), last = bands.at(-1); if (last?.layer === l) last.to = v; else bands.push({layer: l, from: v, to: v}); }
      for (const b of bands) for (let k = LOWEST; k <= HIGHEST; k++) { const zone = x.zone(k + shift(), b.layer), last = areas.at(-1); if (zone && last?.zone === zone && last.band === b && last.to === k - 1) last.to = k; else if (zone) areas.push({zone, band: b, from: k, to: k}); }
    };
    const plot = picture('Keys and layers', (g, W, T) => {
      build();
      const x = s.instrument, layers = x.tops.length, hue = l => `hsl(${220 - 190 * (layers < 2 ? .6 : l / (layers - 1))} 62% 62%)`, lit = new Map();
      for (const v of s.voices) if (v.zone) lit.set(v.zone, 1);
      for (const a of areas) {
        const X = Math.round(xOf(a.from) * W) + .5, Y = Math.round(yOf(a.band.to) * T) + .5, wide = Math.round(xOf(a.to + 1) * W) - X - .5, high = Math.round(yOf(a.band.from - 1) * T) - Y - .5;
        g.fillStyle = hue(a.zone.layer); g.globalAlpha = lit.has(a.zone) ? .95 : .3; g.fillRect(X, Y, wide, high);
        const root = xOf(a.zone.key - shift() + .5) * W; if (root > X && root < X + wide) { g.globalAlpha = .9; g.fillRect(root - 1, Y + high - 5, 2, 5); } // the key it was recorded at
      }
      g.globalAlpha = 1;
      if (!areas.length) label(g, x.state === 'failed' ? 'No recordings' : `${state(x)}`, W / 2, T * .45, INK, 'center');
      const w = W / KEYS, foot = FLOOR * T + 4;
      for (let k = LOWEST; k <= HIGHEST; k++) { const black = BLACK.includes(k % 12), on = [...s.voices].some(v => v.note === k); g.fillStyle = on ? HUE.touch : black ? '#0c0b12' : '#dcdae6'; g.fillRect(xOf(k) * W + .5, foot, Math.max(1, w - 1), T - foot - 3); }
      for (const v of s.voices) if (v.zone) { g.beginPath(); g.arc(xOf(v.note + .5) * W, yOf(v.velocity) * T, 4.5, 0, 7); g.fillStyle = '#fff'; g.fill(); }
      g.font = `500 11px ${DAW.FONT}`;
      label(g, 'Hard', 7, 13); label(g, `Touch ${show(s, 'touch')}`, W - 22, yOf(at()) * T + 4, HUE.touch, 'right');
      g.fillStyle = HUE.touch; g.globalAlpha = .5; g.fillRect(0, Math.round(yOf(at()) * T), W, 1); g.globalAlpha = 1;
    });
    const at = () => 64 + s.get('touch') * 63; // the point stands higher the harder it sounds
    const marks = DAW.points(settings(s), host, plot, host.changed, [{name: 'Touch', hue: HUE.touch, keys: () => [null, 'touch'], at: () => [1 - 10 / Math.max(plot.clientWidth, 60), yOf(at())], to: (x, y) => ({touch: ((FLOOR - y) / (FLOOR - TOP) * 127 - 64) / 63})}]);
    let down = null;
    const spot = e => { const r = plot.getBoundingClientRect(); return [clamp(Math.floor((e.clientX - r.left) / r.width * KEYS) + LOWEST, LOWEST, HIGHEST), (e.clientY - r.top) / r.height]; };
    const play = e => { const [key, y] = spot(e); if (key === down) return; if (down !== null) s.noteOff(down); down = key; s.noteOn(key, y > FLOOR ? 90 : Math.round(clamp((FLOOR - y) / (FLOOR - TOP) * 127, 1, 127))); };
    plot.addEventListener('pointerdown', e => { if (e.button || e.target.closest('.band')) return; plot.setPointerCapture(e.pointerId); if (s.ctx.state === 'suspended') s.ctx.resume(); play(e); });
    plot.addEventListener('pointermove', e => { if (down !== null) play(e); });
    for (const n of ['pointerup', 'pointercancel']) plot.addEventListener(n, () => { if (down !== null) s.noteOff(down); down = null; });
    plot.classList.add('keymap');
    plot.sync = () => { marks.place(); plot.draw(); };
    let was = 0;
    plot.frame = () => { const {done} = s.instrument; if (done !== was) { was = done; plot.draw(); } };
    plot.live = true;
    return plot;
  }

  // ---------- one note, from its start until it is gone
  const shapes = new WeakMap(), STEP = .01;
  const shapeOf = buffer => { // the largest sample of every hundredth of a second
    if (!shapes.has(buffer)) { const d = buffer.getChannelData(0), n = Math.round(buffer.sampleRate * STEP), out = new Float32Array(Math.floor(d.length / n)); for (let i = 0; i < out.length; i++) { let top = 0; for (let j = i * n, end = j + n; j < end; j += 3) { const a = Math.abs(d[j]); if (a > top) top = a; } out[i] = top; } shapes.set(buffer, out); }
    return shapes.get(buffer);
  };
  function notePlot(s, host, {picture, show, settings}) {
    const LONG = 8, HEAD = .16, FOOT = .86, MID = (HEAD + FOOT) / 2, xOf = t => t / LONG, ringing = () => s.instrument.rings;
    let last = {note: 60, velocity: 96};
    const plot = picture('A note', (g, W, T) => {
      const v = [...s.voices].findLast(v => v.zone); if (v) last = {note: v.note, velocity: v.velocity};
      const x = s.instrument, p = s.params, zone = x.playable && x.zone(last.note + 12 * p.oct + p.semi, s.layer(last.velocity));
      for (let t = 1; t < LONG; t++) { g.fillStyle = QUIET; g.fillRect(Math.round(xOf(t) * W), 0, 1, T); g.fillStyle = INK; g.font = `500 11px ${DAW.FONT}`; g.fillText(`${t} s`, xOf(t) * W + 4, T - 6); }
      if (!zone) { label(g, x.state === 'failed' ? 'No recordings' : state(x), W / 2, T * .5, INK, 'center'); return; }
      const shape = shapeOf(zone.buffer), {loop, fall} = zone, skip = Math.min(p.start, zone.buffer.duration * .8), speed = 2 ** ((last.note + 12 * p.oct + p.semi - zone.key) / 12), wait = loop ? Math.max(0, loop[0] - skip) / speed : Infinity;
      const lift = loop ? fall * p.endless * wait * speed / 20 : 0, high = (FOOT - HEAD) / 2 * T;
      const heard = t => { // what is left of it after t seconds
        let at = skip + t * speed; if (loop && at >= loop[1]) at = loop[0] + (at - loop[0]) % (loop[1] - loop[0]);
        const own = !loop ? 1 : 10 ** (t < wait ? lift * t / wait : lift - fall * (1 - p.endless) * speed * (t - wait) / 20), a = Math.max(p.attack, .002);
        return (shape[Math.floor(at / STEP)] ?? 0) * own * (t < a ? t / a : p.sustain + (1 - p.sustain) * Math.exp(-(t - a) * 4 / p.decay));
      };
      const line = turn => { for (let i = 0; i <= W; i += 2) g.lineTo(i, MID * T - turn * clamp((heard(i / W * LONG) / .7) ** .6, 0, 1) * high); };
      if (loop && xOf(wait) < 1) { g.fillStyle = HUE.endless + '14'; g.fillRect(xOf(wait) * W, HEAD * T, W, (FOOT - HEAD) * T); label(g, p.endless > .995 ? 'Goes on until the key is let go' : 'Loop, fading like the recording did', ...xOf(wait) * W > W - 200 ? [W - 6, FOOT * T - 7, HUE.endless, 'right'] : [xOf(wait) * W + 6, FOOT * T - 7, HUE.endless]); }
      g.beginPath(); line(1); g.lineTo(W, MID * T); g.lineTo(0, MID * T); g.moveTo(0, MID * T); line(-1); g.lineTo(W, MID * T); g.fillStyle = HUE.wave + 'c0'; g.fill();
      if (v) { const now = (s.ctx.currentTime - v.began) / LONG; if (now < 1) { g.fillStyle = '#fff'; g.fillRect(now * W, HEAD * T, 1.5, (FOOT - HEAD) * T); } }
      label(g, `Start ${show(s, 'start')}`, 8, 14, HUE.start);
      label(g, `${DAW.noteName(last.note)}${W > 380 ? `, velocity ${last.velocity}` : ''}, layer ${zone.layer + 1} of ${x.tops.length}`, W / 2, 14, INK, 'center');
      if (ringing()) label(g, `Endless ${show(s, 'endless')}`, W - 8, 14, HUE.endless, 'right');
    });
    const START = {min: 0, max: 1.5}, RAIL = .24;
    const marks = DAW.points(settings(s), host, plot, host.changed, [
      {name: 'Start', hue: HUE.start, keys: () => ['start', null], at: () => [.02 + s.get('start') / START.max * RAIL, HEAD + .03], to: x => ({start: (x - .02) / RAIL * START.max})},
      {name: 'Endless', hue: HUE.endless, when: ringing, keys: () => [null, 'endless'], at: () => [1 - 12 / Math.max(plot.clientWidth, 60), MID - s.get('endless') * (MID - HEAD - .06)], to: (x, y) => ({endless: (MID - y) / (MID - HEAD - .06)})}
    ]);
    plot.sync = () => { marks.place(); plot.draw(); };
    let was = 0;
    plot.frame = () => { const {done} = s.instrument; if (done !== was) { was = done; plot.draw(); } };
    plot.live = true;
    return plot;
  }

  /* All of it, as [parts to keep up to date, sections]. */
  DAW.samplerGraph = (s, host, tools) => {
    const {block, envelope} = tools, pick = picker(s, host), map = mapPlot(s, host, tools), note = notePlot(s, host, tools), env = envelope(s, host, 'Volume envelope', ['attack', 'decay', 'sustain', 'release'], '#ffa552');
    return [[pick, map, note, env], [block('Instrument', 1.5, null, pick), block('Keys and layers', 3.9, null, map), block('A note', 3.4, null, note), block('Volume envelope', 2.4, null, env)]];
  };
}
