'use strict';
/* The Stunts page of Play: a picture of what is heard and where in the song it comes from, the eight keys, and the settings of the key, or the block, that is chosen.
   What a stunt is stands in stunts.js, and stunt-play.js plays and writes them. */
{
  const {h, clamp} = DAW, S = DAW.Stunts, {KINDS, ORDER} = S, BIN = .01; // seconds
  const NS = 'http://www.w3.org/2000/svg';
  const drawn = d => { const s = document.createElementNS(NS, 'svg'), p = document.createElementNS(NS, 'path'); s.setAttribute('viewBox', '0 0 24 24'); s.setAttribute('aria-hidden', 'true'); p.setAttribute('d', d); s.append(p); return s; };
  const plural = (n, what) => `${n} ${what}${n === 1 ? '' : 's'}`;

  const make = on => {
    const {project, transport, engine} = on, player = DAW.stuntPlay, {stunts} = project;
    let pad = 0, block = null; // what the panel shows: a key, or a block by its id
    const heard = []; // how loud the mix was, a value for each BIN of the song
    let song = project.id, guess = null, played = []; // `played`: stunts of this pass that are not kept, for the picture
    player.onpeaks = (t, step, peaks) => { peaks.forEach((v, i) => { const k = Math.floor((t + i * step) / BIN); if (k >= 0) { heard[k] = v; if (heard[k + 1] === undefined) heard[k + 1] = v; } }); };

    player.onplayed = k => { played = [...played.slice(-30), {...k, played: true}]; };

    // ---------- the stage
    const canvas = h('canvas', {}), g = canvas.getContext('2d'), trouble = h('p', {className: 'stunt-news', role: 'status', hidden: true}, 'This window can’t run stunts. Open the DAW in Chrome, by itself.');
    const picture = h('div', {className: 'stunt-picture'}, canvas, trouble);
    const keys = stunts.pads.map((_, i) => {
      const bar = h('i'), name = h('b'), text = h('span'), pic = h('span', {className: 'pic'});
      const el = h('button', {type: 'button', className: 'stunt-key'}, h('kbd', {}, i + 1), pic, name, text, h('span', {className: 'track-bar', ariaHidden: 'true'}, bar));
      el.addEventListener('pointerdown', e => {
        if (e.button || DAW.forMenu(e)) return;
        el.setPointerCapture(e.pointerId);
        origin(e); down(i, e.shiftKey);
      });
      for (const n of ['pointerup', 'pointercancel']) el.addEventListener(n, () => up(i));
      el.addEventListener('contextmenu', e => DAW.menu(e, [...ORDER.map(kind => ({text: KINDS[kind].label, on: stunts.pads[i].kind === kind, run: () => swap(i, kind)})), '-', {text: 'Back to how it came', run: () => swap(i, stunts.pads[i].kind)}], `Key ${i + 1}`));
      el.addEventListener('click', e => { if (!e.detail) choose(i); }); // by Enter: there is no letting go to wait for
      return {el, bar, name, text, pic};
    });
    const el = h('div', {className: 'stunts-page'}, picture, h('div', {className: 'stunt-keys', role: 'group', 'aria-label': 'Stunts'}, keys.map(k => k.el)));

    // ---------- playing
    let from = null, mouse = [0, 0]; // where the mouse was as the key went down
    const origin = e => { mouse = [e.clientX, e.clientY]; };
    addEventListener('pointermove', e => {
      mouse = [e.clientX, e.clientY];
      const now = player.current;
      if (!now || !stunts.mouse || !from) return;
      const dx = e.clientX - from.x, dy = e.clientY - from.y;
      if (!from.moved && Math.hypot(dx, dy) < 6) return;
      from.moved = true;
      const f = clamp(from.filter + dx / 260, -1, 1);
      player.steer(clamp(from.amount - dy / 200, 0, 1), Math.abs(f) < .04 ? 0 : f);
    });
    function choose(i, id = null) { if (pad === i && block === id) return; pad = i; block = id; draw(); }
    function down(i, stay) {
      choose(i);
      if (!transport.playing) { on.say(`Press Play first. Then hold ${i + 1}, and let go to be back in the song.`); return; }
      const {set} = stunts.pads[i];
      from = {x: mouse[0], y: mouse[1], amount: set.amount, filter: set.filter, moved: false};
      player.press(i, stay);
      look();
    }
    function up(i) { player.lift(i); look(); }
    /* Another trick for a key, with the settings it comes with. */
    function swap(i, kind) { stunts.pads[i] = {kind, set: S.fresh(kind)}; pad = i; block = null; saved(); draw(); }
    addEventListener('blur', () => player.letGo());
    document.addEventListener('visibilitychange', () => { if (document.hidden) player.letGo(); });
    player.onchange = () => { trouble.hidden = player.able !== false; look(); };

    // ---------- the panel
    /* What it sets: {kind, set, to}, of a block or of a key. */
    const what = () => stunts.get(block) ?? {...stunts.pads[pad], to: stunts.to};
    const saved = () => { player.sync(); on.save(); };
    let marked = {key: '', at: 0};
    /* A setting is changed. On a block that is an undo step, and turning one knob is one of them. */
    const change = (key, fn) => {
      const k = stunts.get(block);
      if (k) { const now = performance.now(); if (marked.key !== block + key || now - marked.at > 1200) project.mark(); marked = {key: block + key, at: now}; project.revision++; }
      fn(k ?? stunts.pads[pad]);
      saved(); if (k) on.timeline.globals.stunts.place();
      look();
    };
    const panel = h('div', {className: 'stunt-panel'});
    const part = (title, ...kids) => h('section', {}, typeof title === 'string' ? h('h3', {}, title) : title, ...kids);
    const control = p => {
      const get = () => what().set[p.id], set = v => change(p.id, k => { k.set[p.id] = v; if (k.ride && (p.id === 'amount' || p.id === 'filter')) delete k.ride; }), q = {...p, group: KINDS[what().kind].label};
      return p.options ? DAW.choice(q, get, v => { set(v); look(); }) : DAW.knob(q, get, set);
    };
    const select = (label, options, get, set) => h('label', {}, h('span', {}, label), h('select', {onchange: e => set(+e.target.value)}, options.map(([v, text]) => h('option', {value: v, selected: v === get()}, text))));
    const toggle = (text, get, set) => { const b = h('button', {type: 'button', className: 'toggle', 'aria-pressed': get(), onclick: () => { set(!get()); b.setAttribute('aria-pressed', get()); on.save(); }}, text); return b; };
    let undo = null, rec = null, had = '';
    function draw() {
      if (block && !stunts.get(block)) block = null;
      const k = what(), at = stunts.get(block), schema = KINDS[k.kind].schema, knobs = list => h('div', {className: 'stunt-knobs'}, list.map(control));
      const kind = h('select', {'aria-label': at ? 'Which stunt' : `What key ${pad + 1} does`, onchange: e => { const v = e.target.value; if (at) { project.edit(() => { at.kind = v; at.set = S.fresh(v); delete at.ride; }); draw(); } else swap(pad, v); }}, ORDER.map(v => h('option', {value: v, selected: v === k.kind}, KINDS[v].label)));
      const whole = !k.to.length, grab = to => { if (at) change('to', x => { x.to = to; }); else { stunts.to = to; saved(); } draw(); };
      const chip = (text, pressed, run) => h('button', {type: 'button', 'aria-pressed': pressed, onclick: run}, text);
      undo = h('button', {type: 'button', onclick: () => player.undoLast()}, 'Undo the last one');
      rec = at ? null : h('button', {type: 'button', onclick: () => player.onask?.()}, 'Record');
      DAW.Play.view?.tint();
      const scroll = panel.scrollTop;
      panel.replaceChildren(
        part(h('h3', {}, at ? h('span', {}, 'Block') : h('kbd', {}, pad + 1), kind), schema.filter(p => p.options).map(control), ...schema.some(p => !p.options) ? [knobs(schema.filter(p => !p.options))] : []),
        at ? part('This block', h('p', {}, `${project.meter.say(at.start)}, ${+(at.length / project.beat).toFixed(2)} ${Math.abs(at.length / project.beat - 1) < .005 ? 'beat' : 'beats'} long.${at.ride ? ' The mouse moved its amount and filter.' : ''}`),
            h('div', {className: 'stunt-row'}, h('button', {type: 'button', onclick: () => transport.seek(Math.max(0, project.meter.where(Math.max(0, at.start - project.beat)).start))}, 'Go to it'), h('button', {type: 'button', 'aria-pressed': !!at.mute, onclick: () => { project.edit(() => { if (at.mute) delete at.mute; else at.mute = true; }); }}, 'Mute'), h('button', {type: 'button', onclick: () => { project.edit(() => stunts.remove(at.id)); }}, 'Delete')),
            h('div', {className: 'stunt-row'}, h('button', {type: 'button', onclick: () => choose(pad)}, 'Back to the keys')))
          : part('When you let go', select('Starts on', S.GRIDS, () => stunts.starts, v => { stunts.starts = v; on.save(); }), select('Ends on', S.GRIDS, () => stunts.ends, v => { stunts.ends = v; on.save(); }), h('p', {}, 'You land where the song would have been.')),
        part('Who it grabs', h('div', {className: 'stunt-chips'}, chip('Whole mix', whole, () => grab([])), project.channels.map(c => chip(c.name, k.to.includes(c.id), () => grab(k.to.includes(c.id) ? k.to.filter(id => id !== c.id) : [...k.to.filter(id => project.channel(id)), c.id])))),
          h('p', {}, whole ? 'Pick tracks, and the others play on.' : 'The other tracks play on.')),
        part('How strong', knobs(S.COMMON), at ? null : h('div', {className: 'stunt-row'}, toggle('Mouse sets it', () => stunts.mouse, v => { stunts.mouse = v; draw(); })), !at && stunts.mouse ? h('p', {}, 'While you hold a key, move up and down for the amount, sideways for the filter.') : null),
        ...at ? [] : [part('Keep it', h('div', {className: 'stunt-row'}, rec), h('div', {className: 'stunt-row'}, undo), h('p', {}, 'With Record on, each stunt becomes a block in Arrange. With it off, you only play.'))]);
      panel.scrollTop = scroll;
      look();
    }
    /* What changes by itself: which key is down, and what the keys do. */
    function look() {
      const now = player.current;
      keys.forEach((k, i) => {
        const {kind} = stunts.pads[i], {label, text, color, icon} = KINDS[kind], is = now?.i === i;
        if (k.kind !== kind) { k.kind = kind; k.name.textContent = label; k.text.textContent = text; k.pic.replaceChildren(drawn(icon)); k.el.style.setProperty('--stunt', color); k.el.setAttribute('aria-label', `${i + 1}: ${label}. ${text.replace('\n', ' ')}`); }
        k.el.classList.toggle('down', is); k.el.classList.toggle('chosen', !block && i === pad);
        k.el.setAttribute('aria-pressed', is);
        if (!is) k.bar.style.width = 0;
      });
      if (undo) undo.disabled = !player.canUndo;
      rec?.setAttribute('aria-pressed', player.keeps);
    }

    // ---------- the picture
    /* What the mix is probably like where it has not been heard yet, from the blocks on the tracks. */
    const probably = (a, b) => {
      const key = [project.revision, a, b].join();
      if (guess?.key === key) return guess.v;
      const n = Math.ceil((b - a) / BIN), v = new Float32Array(n);
      for (const c of project.channels) if (c.audible) {
        const level = DAW.gainOf(c.strip.volume) * .7;
        for (const k of c.clips) {
          if (k.mute || k.start > b || k.start + k.length < a) continue;
          if (k.kind === 'audio') {
            const item = project.pool.get(k.fileId), p = item?.peaks?.[0], rate = item?.buffer?.sampleRate ?? item?.buffer?.rate;
            if (p) for (let i = Math.max(0, Math.floor((k.start - a) / BIN)); i < n && a + i * BIN < k.start + k.length; i++) { const x = p.hi[Math.floor((a + i * BIN - k.start + k.offset) * rate / DAW.PEAK_BLOCK)] ?? 0; v[i] += (x * level) ** 2; }
          } else for (const m of k.notes) {
            const t = k.start + m.t - k.offset;
            if (m.t < k.offset - 1e-6 || m.t >= k.offset + k.length || t > b || t + m.d + .3 < a) continue;
            const x = m.vel / 127 * level * .5;
            for (let i = Math.max(0, Math.ceil((t - a) / BIN)); i < n && a + i * BIN < t + m.d + .3; i++) { const s = a + i * BIN - t; v[i] += (x * Math.exp(-s * 3.5) * (s > m.d ? Math.exp((m.d - s) * 12) : 1)) ** 2; }
          }
        }
      }
      guess = {key, v: v.map(Math.sqrt)};
      return guess.v;
    };
    let W = 0, H = 0, page = null, top = .5;
    new ResizeObserver(() => { const r = picture.getBoundingClientRect(), d = Math.min(2, devicePixelRatio || 1); W = r.width; H = r.height; canvas.width = W * d; canvas.height = H * d; g.setTransform(d, 0, 0, d, 0, 0); }).observe(picture);
    /* Two bars at a time, from an odd one. */
    const pageAt = t => { const {meter} = project, {bar} = meter.where(t + 1e-6), first = bar - bar % 2; return {from: meter.timeOf(first), to: meter.timeOf(first + 2)}; };
    const mix = (color, share) => `color-mix(in srgb,${color} ${share}%,#1c1a26)`;
    let pills = [];
    function paint() {
      if (!W) return;
      if (song !== project.id) { song = project.id; heard.length = 0; played = []; top = .5; }
      const at = transport.heard, chosen = stunts.get(block), {from: a, to: b} = page = pageAt(!transport.playing && chosen && at < chosen.start ? chosen.start : at), beat = project.beat;
      const L = 18, R = 18, X = t => L + (t - a) / (b - a) * (W - L - R), back = Math.max(0, a - 4 * beat), wide = b + 4 * beat - back, rough = probably(back, back + wide);
      const loud = t => { const k = Math.floor(t / BIN); return heard[k] ?? (rough[Math.floor((t - back) / BIN)] ?? 0) * share; };
      // drawn as high as there is room for. What has not been heard is only a guess, so it is brought to the same height
      const most = (from, n, get) => { let m = 0; for (let i = 0; i < n; i++) m = Math.max(m, get(from + i) ?? 0); return m; }, bins = Math.round((b - a) / BIN), known = most(Math.floor(a / BIN), bins, i => heard[i]), likely = most(Math.floor((a - back) / BIN), bins, i => rough[i]);
      if (known > .02) top = Math.max(known, top * .995);
      const share = likely > .01 ? top / likely : 1, high = v => Math.min(1, v / top);
      const tall = Math.max(18, Math.min(74, (H - 96) * .29)), yA = 42, yB = yA + tall, yD = H - 32, yC = yD - tall;
      g.clearRect(0, 0, W, H);
      g.textBaseline = 'middle';
      const words = (text, x, y, color, align = 'left', weight = 600) => { g.font = `${weight} 12.5px ${DAW.FONT}`; g.fillStyle = color; g.textAlign = align; g.fillText(text, x, y); };
      const box = (x, y, w, tall, r) => { g.beginPath(); g.roundRect(x, y, Math.max(0, w), tall, r); };
      const live = player.current ?? player.live.findLast(k => k.from <= engine.ctx.currentTime);
      const now = engine.ctx.currentTime - transport.lag;
      // what is written, and what is being played
      let list = stunts.heard.filter(k => k.start < b && k.start + k.length > a).map(k => ({...k, end: k.start + k.length}));
      if (live && now < live.to_ && now >= live.from - .3 && at >= live.at - .3) { list = list.filter(k => k.start < live.at - .01 || k.start > at); list.push({...live, start: live.at, end: Math.max(live.at + .01, at + .001), live: true, length: 0}); }
      if (!transport.playing) played = [];
      for (const k of played) if (k.start < b && k.end > a && Math.abs(now - k.clock - (at - k.end)) < .25) list = [...list.filter(o => o.live || o.start < k.start - .01 || o.end > k.end + .01), k]; // only until the song comes by there again
      const spots = list.sort((x, y) => !!(x.live || x.played) - !!(y.live || y.played) || x.start - y.start);
      const over = t => spots.findLast(k => k.start <= t && t < k.end);
      const phase = k => (k.start - project.meter.where(k.start + 1e-6).start) / beat;
      g.fillStyle = '#17161f';
      box(L, yA, W - L - R, tall, 5); g.fill(); box(L, yC, W - L - R, tall, 5); g.fill();
      // the grid
      for (const l of project.meter.lines(a, b, 4 / ((W - L - R) / (b - a)))) if (l.level) {
        g.fillStyle = l.level === 2 ? '#5b586c' : '#33313f';
        g.fillRect(X(l.t), yA, 1, tall); g.fillRect(X(l.t), yC, 1, tall);
        if (l.level === 2 && l.t < b - 1e-3) words(`Bar ${l.bar + 1}`, X(l.t), yA - 11, '#a19eb2', 'left', 500);
      }
      // from the song down to what is heard
      const band = (s0, s1, h0, h1, color, alpha) => {
        const m = (yB + yC) / 2, [p, q, u, v] = [s0, s1, h0, h1].map(t => clamp(X(t), L, W - R));
        g.globalAlpha = alpha; g.fillStyle = color;
        g.beginPath(); g.moveTo(p, yB); g.bezierCurveTo(p, m, u, m, u, yC); g.lineTo(v, yC); g.bezierCurveTo(v, m, q, m, q, yB); g.fill(); g.globalAlpha = 1;
      };
      let t = a;
      for (const k of [...spots.filter(k => !spots.some(o => o.live && !k.live && k.start >= o.start && k.end <= o.end))].sort((x, y) => x.start - y.start)) { if (k.start > t) band(t, k.start, t, k.start, '#8e8aa0', .13); t = Math.max(t, k.end); }
      if (t < b) band(t, b, t, b, '#8e8aa0', .13);
      pills = [];
      for (const k of spots) {
        const {color} = KINDS[k.kind], n = (k.end - k.start) / beat, ph = phase(k), src = (u, q) => S.where(k.kind, k.set, beat, u, ph, q);
        box(X(k.start) + .7, yC, X(Math.min(k.end, b)) - X(k.start) - 1.4, tall, 4); g.fillStyle = mix(color, 34); g.save(); g.beginPath(); g.rect(L, 0, W - L - R, H); g.clip(); box(X(k.start) + .7, yC, X(k.end) - X(k.start) - 1.4, tall, 4); g.fill(); g.restore();
        const cut = u => { if (u > 0 && u < n) { g.fillStyle = '#17161f'; const x = X(k.start + u * beat); if (x > L && x < W - R) g.fillRect(x - .7, yC, 1.4, tall); } };
        if (k.kind === 'gate') { const step = k.set.length; for (let i = Math.floor(ph / step); (i * step - ph) < n && i < 4000; i++) { const u0 = Math.max(0, i * step - ph), u1 = Math.min(n, (i + k.set.open) * step - ph); if (u1 > u0 && src(u0 + 1e-4).gain) band(k.start + u0 * beat, k.start + u1 * beat, k.start + u0 * beat, k.start + u1 * beat, color, .5); } }
        else if (k.kind === 'thin' || k.kind === 'drop') { const u1 = k.kind === 'drop' ? Math.min(n, k.set.length) : n; if (u1 > 0) band(k.start, k.start + u1 * beat, k.start, k.start + u1 * beat, color, .4); }
        else for (let u = 0, i = 0; u < n - 1e-6 && i < 500; i++) {
          const q = S.piece(k.kind, k.set, beat, u + 1e-6), u1 = Math.min(n, q.at + q.len), s0 = src(u + 1e-6, q), s1 = src(u1 - 1e-6, q);
          band(k.start + s0.from * beat, k.start + s1.from * beat, k.start + u * beat, k.start + u1 * beat, color, .16 + .3 * Math.min(1, s0.gain) * (k.kind === 'stutter' && i ? .8 : 1));
          cut(u); u = u1;
        }
        pills.push({k, x: (Math.max(L, X(k.start)) + Math.min(W - R, X(k.end))) / 2, color});
      }
      // how loud it is, as lines
      const strip = (y, value, tint) => {
        const by = new Map();
        for (let x = L + 2.5; x < W - R - 1; x += 4) {
          const t = a + (x - L) / (W - L - R) * (b - a), k = tint?.(t), color = k ? KINDS[k.kind].color : '#c9c7d4', v = Math.max(.02, high(value(t, k))) * (tall / 2 - 5);
          if (!by.has(color)) by.set(color, new Path2D());
          const p = by.get(color); p.moveTo(x, y - v); p.lineTo(x, y + v);
        }
        g.lineWidth = 2.2; g.lineCap = 'round';
        for (const [color, p] of by) { g.strokeStyle = color; g.stroke(p); }
      };
      strip((yA + yB) / 2, loud);
      strip((yC + yD) / 2, (t, k) => {
        if (!k) return loud(t);
        const {from, gain} = S.where(k.kind, k.set, beat, (t - k.start) / beat, phase(k)), wet = loud(k.start + from * beat) * gain, f = S.filtered(k.kind, k.set, (t - k.start) / beat);
        return (wet * k.set.amount + loud(t) * (1 - k.set.amount)) * (1 - .6 * Math.abs(f));
      }, over);
      // names
      for (const p of pills) {
        g.font = `700 12.5px ${DAW.FONT}`;
        const text = stunts.say(p.k), w = g.measureText(text).width + 18, y = (yB + yC) / 2, x = clamp(p.x - w / 2, L, W - R - w), room = X(p.k.end) - X(p.k.start);
        if (room < 26 && !p.k.live) { p.box = [X(p.k.start), yB, X(p.k.end), yD]; continue; }
        p.box = [Math.min(x, X(p.k.start)), yB, Math.max(x + w, X(p.k.end)), yD];
        box(x, y - 11, w, 22, 11); g.fillStyle = p.k.played ? '#17161c' : p.color; g.fill(); g.lineWidth = p.k.id === block ? 3 : 1.5; g.strokeStyle = p.k.id === block ? '#fff' : p.k.played ? p.color : '#17161c'; g.stroke();
        words(text, x + 9, y + .5, p.k.played ? p.color : '#17161c', 'left', 700); // hollow: it is not kept
      }
      // where the song is, and which bit is heard
      words('The song', L, 15, '#fff', 'left', 700); words('What you hear', L, H - 15, '#fff', 'left', 700);
      if (at >= a && at <= b) {
        const k = over(at), x = X(at), red = '#ff5a60', rod = (x, y0, y1, color, dash) => { g.strokeStyle = color; g.lineWidth = 2.2; g.setLineDash(dash ? [4, 4] : []); g.lineCap = 'butt'; g.beginPath(); g.moveTo(x, y0); g.lineTo(x, y1); g.stroke(); g.setLineDash([]); };
        const place = k && S.where(k.kind, k.set, beat, (at - k.start) / beat, phase(k)), src = k && k.start + place.from * beat, mute = k && !place.gain;
        rod(x, yC - 4, yD + 5, red);
        if (k && (mute || Math.abs(src - at) > .012)) {
          rod(x, yA - 5, yB, '#fff', true);
          const sx = X(src), room = x + 160 < W;
          words('The song runs on here', room ? x + 7 : x - 7, 15, '#fff', room ? 'left' : 'right');
          if (sx > L && !mute) { rod(sx, yA - 5, yB, red); if (sx - 7 > 190 && x - sx > -10) words('You hear this bit', sx - 7, 15, '#ff9a9e', 'right'); }
        } else rod(x, yA - 5, yB, red);
      }
      const held = player.current;
      if (held?.ride) words(`Amount ${Math.round(held.ride.at(-1)[1] * 100)}%, filter ${DAW.format({unit: 'tone'}, held.ride.at(-1)[2]).toLowerCase()}`, W - R, H - 15, '#fff', 'right');
      if (held) { const u = Math.max(0, (at - held.at) / beat), q = S.piece(held.kind, held.set, beat, u), len = q.len === Infinity ? held.set.length || 1 : q.len; keys[held.i].bar.style.width = clamp((u - q.at) / len, 0, 1) * 100 + '%'; }
    }
    canvas.addEventListener('pointermove', e => { canvas.style.cursor = find(e) ? 'pointer' : ''; });
    const find = e => { const r = canvas.getBoundingClientRect(), x = e.clientX - r.left, y = e.clientY - r.top; return pills.findLast(p => !p.k.live && !p.k.played && x >= p.box[0] && x <= p.box[2] && y >= p.box[1] && y <= p.box[3]); };
    canvas.addEventListener('pointerdown', e => { if (e.button) return; const p = find(e); choose(pad, p ? p.k.id : null); on.timeline.globals.stunts.choose(p ? [p.k.id] : []); });

    draw();
    return {
      el, panel, get color() { return KINDS[what().kind].color; },
      show(id) { player.arm(true); if (id && stunts.get(id)) { block = id; const k = stunts.get(id); if (!transport.playing) transport.seek(k.start); } trouble.hidden = player.able !== false; draw(); },
      hide() { player.letGo(); player.record(false); player.arm(false); },
      sync() {
        const key = JSON.stringify([project.id, project.channels.map(c => [c.id, c.name]), stunts.get(block) ?? null, stunts.pads, stunts.to, stunts.starts, stunts.ends, stunts.mouse]);
        if (key !== had && !panel.contains(document.activeElement?.closest('.dial'))) { had = key; draw(); } else look();
      },
      frame: paint,
      key(e, isDown) {
        const n = /^(?:Digit|Numpad)([1-8])$/.exec(e.code)?.[1];
        if (n) { if (e.altKey) return false; if (isDown) { if (!e.repeat) down(n - 1, e.shiftKey); } else up(n - 1); return true; }
        const by = {ArrowUp: 1, ArrowDown: -1}[e.key];
        if (!by || !isDown || e.altKey || e.target.closest?.('[role=slider],[role=radiogroup],[role=tablist]')) return false;
        const p = KINDS[what().kind].schema.find(p => p.id === 'length'), at = p.options.findIndex(o => o[0] === what().set.length), to = p.options[clamp(at + by, 0, p.options.length - 1)];
        if (to[0] !== what().set.length) { change('length', k => { k.set.length = to[0]; }); draw(); on.say(`${KINDS[what().kind].label}: ${p.label.toLowerCase()} ${to[1]}`); }
        return true;
      }
    };
  };
  DAW.Play.register({id: 'stunts', label: 'Stunts', color: '#a9bd45', make});
}
