'use strict';
/* The editor for the EQ: a graph with a node for each band, and the selected band's controls. The cuts and shelves at either
   end show an icon. The bells and notches between them are numbered 1 to 4. A split one is still one band with one button and
   one kind, but it has a row of knobs for each side, and two nodes in the graph, such as 2.L and 2.R.
   In place of the curve it can show the Field of this one track, which edits the same nodes.
   An effect view is a function (effect, host) => {el, sync(), frame(), close()} where
   host.touch(key) comes before a change, so it can be undone, and host.changed() after it. */
{
  const {h, clamp} = DAW, EQ_LOW = 20, EQ_HIGH = 20000;
  const HUES = ['#ff7b7b', '#ffa552', '#ffd84d', '#a5e36a', '#55dcc7', '#74bdff', '#bba5ff', '#ff97d3'];
  HUES.push(...HUES.slice(2, 6)); // the second halves of split nodes
  const SPAN = Math.log(EQ_HIGH / EQ_LOW), xOf = f => Math.log(f / EQ_LOW) / SPAN, fOf = x => EQ_LOW * Math.exp(clamp(x, 0, 1) * SPAN);
  DAW.BAND_HUES = HUES;
  const view = {analyser: 'post', range: 12, quality: 'medium'}; // kept while the app is open
  const LETTER = {left: 'L', right: 'R', mid: 'M', side: 'S'}, LINES = {both: '#fff', left: '#6fd3ff', right: '#ff9a8f', mid: '#f4e9c8', side: '#d9a2ff'};

  DAW.effectViews.eq = (eq, host) => {
    const EQ = eq.constructor, {isCut, hasGain} = EQ, flat = EQ.flat();
    let pick = eq.pick >= 0 ? eq.pick : eq.bands.findIndex(b => b.on && (Math.abs(b.gain) > .01 || EQ.dips(b))), listening = false, stale = true, band = [], rows = [], shown = '';
    if (pick < 0) pick = 2; // a flat EQ opens on a bell
    eq.pick = pick; // the Field picks bands too
    const idle = b => !b.on || (hasGain(b) && Math.abs(b.gain) < .05 && !EQ.dips(b));
    const heard = b => eq.part === 'both' || b.place === 'both' || b.place === eq.part; // whether the part being looked at goes through it
    const typeName = b => EQ.TYPES.find(t => t[0] === b.type)[1];

    // ---------- pieces
    const canvas = h('canvas', {role: 'img'}), plot = h('div', {className: 'plot'}, canvas);
    const face = i => EQ.numbered(i) ? h('b', {}, String(eq.whole(i) - 1)) : DAW.icon(eq.bands[i].type);
    const both = i => eq.halved(i) ? [eq.whole(i), eq.whole(i) + 6] : [i]; // the bands of a node
    const nodes = eq.bands.map((_, i) => {
      const n = h('button', {type: 'button', className: 'band', onfocus: () => choose(i)}, face(i));
      n.style.setProperty('--hue', HUES[i]);
      plot.append(n);
      return n;
    });
    const chips = eq.bands.slice(0, 8).map((_, i) => {
      const c = h('button', {type: 'button', className: 'chip', onclick: () => { if (eq.whole(pick) !== i) choose(both(i).find(j => heard(eq.bands[j])) ?? i); }}, face(i));
      c.style.setProperty('--hue', HUES[i]);
      return c;
    });
    const preset = DAW.presetChoice(eq, host, () => { stale = true; sync(); });
    const other = DAW.keyChoice(eq, host, 'Show track', 'None', () => { stale = true; sync(); }, 'show');
    // what turns the picked node down; every node has its own
    const by = DAW.keyChoice({get key() { return eq.bands[pick].key; }, set key(key) {
      eq.setBand(pick, {key});
      if (key && !both(pick).some(i => eq.bands[i].duck)) for (const i of both(pick)) eq.setBand(i, {duck: 6}); // so that choosing a track is heard
      if (key) for (const i of both(pick)) eq.setBand(i, {on: true});
      if (key && !eq.show) eq.show = key; // seeing its peaks helps to aim the band
    }}, host, 'Duck when', 'No track', () => { stale = true; sync(); });
    const pickOne = (label, options, get, set) => { const c = DAW.choice({id: label, label, group: 'EQ', options}, get, v => { set(v); stale = true; place(); c.sync(); }); return c; };
    const analyser = pickOne('Analyzer', [['off', 'Off'], ['pre', 'Before'], ['post', 'After']], () => view.analyser, v => { view.analyser = v; });
    const range = pickOne('Range', [[6, '±6'], [12, '±12'], [24, '±24']], () => view.range, v => { view.range = v; });
    plot.prepend(canvas, h('div', {className: 'plot-tools'}, analyser, range)); // what only changes the picture is in the picture, under the nodes
    const part = DAW.choice({id: 'part', label: 'Part', group: 'EQ', options: [['both', 'All'], ...EQ.PLACES.slice(1).map(([v]) => [v, LETTER[v]])]}, () => eq.part, v => { eq.setPart(v); if (v !== 'both' && !heard(eq.bands[pick])) { const own = eq.bands.findIndex(b => b.on && b.place === v); pick = eq.pick = own >= 0 ? own : Math.max(0, eq.bands.findIndex(b => b.on && heard(b))); } stale = true; sync(); });
    const {field} = host, fieldOn = () => field.can && field.on;
    const look = pickOne('View', [['curve', 'Curve'], ['field', 'Field']], () => fieldOn() ? 'field' : 'curve', v => { field.on = v === 'field'; sync(); });
    part.querySelectorAll('button').forEach((b, i) => b.setAttribute('aria-label', i ? EQ.PLACES[i][1] : 'All'));
    const setLinear = v => { if (v === eq.linear) return; host.touch(); eq.setLinear(v); if (v) view.quality = v; host.changed(); sync(); };
    const phase = pickOne('Phase', [['natural', 'Natural'], ['linear', 'Linear']], () => eq.linear ? 'linear' : 'natural', v => setLinear(v === 'linear' ? eq.linear || view.quality : ''));
    const ms = v => Math.round(DAW.Fir.taps(v, eq.ctx.sampleRate) / 2 / eq.ctx.sampleRate * 1000);
    const quality = h('select', {'aria-label': 'Linear phase quality', onchange: () => { quality.blur(); setLinear(quality.value); }}, EQ.PHASES.slice(1).map(([v, t]) => h('option', {value: v}, `${t}, ${ms(v)} ms`)));
    const place_ = h('select', {'aria-label': 'What the band works on', className: 'place', onchange: () => {
      place_.blur();
      if (!EQ.numbered(pick)) { change({place: place_.value}, 'place' + performance.now()); return; }
      host.touch();
      pick = eq.pick = eq.split(pick, place_.value);
      if (!heard(eq.bands[pick])) eq.setPart('both');
      done();
    }});
    const output = DAW.knob({id: 'gain', group: 'EQ', label: 'Output', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true}, () => eq.gain, v => { host.touch('gain'); eq.setGain(v); done(); });
    const type = h('select', {'aria-label': 'Band type', onchange: () => { type.blur(); change({type: type.value}, 'type'); }}, EQ.TYPES.filter(([v]) => v === 'bell' || v === 'notch').map(([v, t]) => h('option', {value: v}, t))), title = h('strong', {className: 'which-band'});
    /* The On and Listen buttons of band which(), as an element with sync(). */
    const switches = (which, className) => {
      const power = h('button', {type: 'button', className: 'toggle', onclick: () => change({on: !eq.bands[which()].on}, 'on' + performance.now(), which())}, 'On');
      const listen = h('button', {type: 'button', className: 'toggle', onclick: () => { const i = which(), on = !(listening && pick === i); listening = on; choose(i); hear(); }}, 'Listen');
      return Object.assign(h('div', {className}, power, listen), {sync() {
        const i = which(), {on} = eq.bands[i], name = nameOf(i);
        power.textContent = on ? 'On' : 'Off';
        power.setAttribute('aria-pressed', on);
        power.setAttribute('aria-label', `${name} is ${on ? 'on' : 'off'}`);
        listen.setAttribute('aria-pressed', listening && pick === i);
        listen.setAttribute('aria-label', `Listen to ${name}`);
      }});
    };
    const nameOf = i => EQ.numbered(i) ? `Band ${eq.label(i)}` : eq.label(i);
    const main = switches(() => pick, 'switches');
    const knobs = h('div', {className: 'knobs'}), sides = h('div', {className: 'sides'});
    by.append(h('span'));
    const duckKnobs = h('div', {className: 'knobs'}), ducker = h('div', {className: 'ducker'}, by, duckKnobs);
    let ducks = [];
    const tip = h('p', {className: 'tip'});
    const el = h('div', {className: 'eq'},
      h('div', {className: 'tools'}, preset, look, phase, quality, part, other, tip),
      plot,
      h('div', {className: 'side'}, h('div', {className: 'chips', role: 'group', 'aria-label': 'Bands'}, chips),
        h('div', {className: 'row'}, title, type, place_, main), knobs, sides, ducker));

    // ---------- changes
    function done() { stale = true; host.changed(); sync(); }
    /* A band that was doing nothing joins the part being looked at. */
    function change(changes, key = 'band', i = pick) {
      host.touch(key + eq.whole(i));
      if (eq.part !== 'both' && !('place' in changes)) {
        if (eq.free(i)) { // a numbered node splits, and its half for that part goes on
          const half = eq.split(i, ['left', 'right'].includes(eq.part) ? 'left' : 'mid', false) + (eq.part === 'right' || eq.part === 'side' ? 6 : 0);
          if (pick === i) pick = eq.pick = half;
          i = half;
        } else if (!EQ.numbered(i) && idle(eq.bands[i])) changes = {...changes, place: eq.part};
      }
      eq.setBand(i, changes);
      done();
      return i; // the band that changed
    }
    function choose(i) { if (i === pick) return; pick = eq.pick = i; stale = true; if (listening) hear(); sync(); }
    function hear() { eq.listen(listening ? pick : -1); for (const s of [main, ...rows.map(r => r.switches)]) s.sync(); solo.place(); }
    const solo = DAW.soloMark(plot, {at: () => nodes[pick], others: () => nodes, on: () => listening, set: on => { listening = on; hear(); }, name: () => nameOf(pick),
      slide: (dx, key) => change({freq: fOf(xOf(eq.bands[pick].freq) + dx / plot.clientWidth), on: true}, key)});

    function sync() {
      if (eq.pick >= 0 && eq.pick !== pick) { pick = eq.pick; if (listening) hear(); }
      if (!eq.exists(pick)) pick = eq.pick = eq.whole(pick); // its node was made whole by an undo or a preset
      const b = eq.bands[pick], at = eq.whole(pick), two = eq.halved(pick), key = [at, b.type, two ? eq.bands[at].place : ''].join(), title_ = EQ.numbered(pick) ? String(at - 1) : eq.label(pick);
      if (shown !== key) { // the knobs a band has depend on its type
        shown = key;
        const knob = (i, p) => DAW.knob({group: nameOf(i), ...p}, () => eq.bands[i][p.id], v => { choose(i); change({[p.id]: v, on: true}, p.id + (i > 7 ? ' second' : ''), i); });
        const knobsOf = i => {
          const list = [knob(i, {id: 'freq', label: 'Frequency', def: flat[at].freq, min: 20, max: 20000, curve: 'log', unit: 'Hz'})];
          if (hasGain(b)) list.push(knob(i, {id: 'gain', label: 'Gain', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true}));
          if (!b.type.endsWith('shelf')) list.push(knob(i, {id: 'q', label: 'Q', def: isCut(b) ? .71 : 1, min: .1, max: 30, curve: 'log', unit: 'q'}));
          return list;
        };
        rows = [];
        if (two) { // a row for each side; the output is the whole EQ's, so it stands beside them
          rows = both(at).map(i => {
            const own = knobsOf(i), {place} = eq.bands[i], to = switches(() => i, 'switches');
            const name = h('button', {type: 'button', className: 'half-name', 'aria-label': EQ.PLACES.find(p => p[0] === place)[1], onclick: () => choose(i)}, LETTER[place]);
            name.style.setProperty('--line', LINES[place]); // the color of its curve
            return {i, name, knobs: own, switches: to, el: h('div', {className: 'half-row', role: 'group', 'aria-label': nameOf(i)}, name, h('div', {className: 'knobs'}, own), to)};
          });
          band = rows.flatMap(r => [...r.knobs, r.switches]);
          sides.replaceChildren(h('div', {}, rows.map(r => r.el)), output);
        } else {
          band = knobsOf(at);
          if (isCut(b)) band.push(DAW.choice({id: 'slope', label: 'Slope, dB per octave', group: title_, options: [[12, '12'], [24, '24'], [48, '48']]}, () => eq.bands[at].slope, v => change({slope: v, on: true}, 'slope')));
          knobs.replaceChildren(...band, output);
        }
        knobs.hidden = two; sides.hidden = !two; main.hidden = two;
        // turning this node down when another track plays
        const D = EQ.DUCK, way = (id, label, more) => DAW.knob({group: `Duck ${EQ.numbered(pick) ? 'band ' + title_ : title_}`, id, label, min: D[id][0], max: D[id][1], ...more}, () => eq.bands[at][id], v => { host.touch('duck' + id + at); eq.setBand(at, {[id]: v}); done(); });
        ducks = [...both(at).map(i => knob(i, {id: 'duck', label: two ? `Duck ${LETTER[eq.bands[i].place]} by` : 'Duck by', def: 0, min: 0, max: 24, unit: 'dB'})),
          way('threshold', 'Threshold', {def: -30, unit: 'dB'}), way('attack', 'Attack', {def: .005, curve: 'log', unit: 's'}), way('release', 'Release', {def: .12, curve: 'log', unit: 's'})];
        duckKnobs.replaceChildren(...ducks);
        duckKnobs.classList.toggle('many', two);
        place_.replaceChildren(...(EQ.numbered(pick) ? EQ.MODES : EQ.PLACES).map(([v, t]) => h('option', {value: v}, t)));
        title.textContent = title_;
      }
      for (const r of rows) { r.el.classList.toggle('picked', r.i === pick); r.el.classList.toggle('off', !eq.bands[r.i].on); r.name.setAttribute('aria-pressed', r.i === pick); }
      ducker.hidden = !hasGain(b) || !host.tracks().length;
      by.firstChild.data = `Duck ${EQ.numbered(pick) ? 'band ' + title_ : title_.toLowerCase()} when`;
      by.lastChild.textContent = host.track(b.key) ? 'plays' : '';
      duckKnobs.hidden = !host.track(b.key);
      for (const k of [main, ...band, output, ...ducks, other, by, preset, part]) k.sync();
      type.hidden = !EQ.numbered(pick); type.value = b.type; place_.value = EQ.numbered(pick) ? eq.bands[eq.whole(pick)].place : b.place;
      el.classList.toggle('bypassed', !eq.on);
      eq.bands.forEach((b, i) => {
        const own = EQ.numbered(i), text = `${own ? `Band ${eq.label(i)}, ` : ''}${typeName(b)}, ${b.place === 'both' ? '' : EQ.PLACES.find(p => p[0] === b.place)[1] + ' only, '}${b.on ? '' : 'off, '}${DAW.format({unit: 'Hz'}, b.freq)}${hasGain(b) ? ', ' + DAW.format({unit: 'dB', bipolar: true}, b.gain) : ''}`;
        for (const n of i < 8 ? [nodes[i], chips[i]] : [nodes[i]]) {
          const all = n === chips[i] ? both(i) : [i]; // one button stands for both halves
          n.hidden = !eq.exists(i);
          n.classList.toggle('off', all.every(j => !eq.bands[j].on));
          n.classList.toggle('picked', all.includes(pick));
          n.classList.toggle('apart', !all.some(j => heard(eq.bands[j])));
          if (own || b.place === 'both') delete n.dataset.place; else n.dataset.place = LETTER[b.place];
          n.setAttribute('aria-label', all.length > 1 ? `Band ${i - 1}, ${typeName(b)}, split into ${all.map(j => EQ.PLACES.find(p => p[0] === eq.bands[j].place)[1].toLowerCase()).join(' and ')}` : text);
        }
        if (own) nodes[i].firstChild.textContent = eq.label(i);
        nodes[i].classList.toggle('half', eq.halved(i));
        chips[i]?.setAttribute('aria-pressed', both(i).includes(pick));
      });
      canvas.setAttribute('aria-label', 'EQ curve and spectrum');
      const inField = fieldOn();
      look.hidden = !field.can;
      if (inField && field.el.parentNode !== el) plot.after(field.el);
      plot.hidden = inField; field.el.hidden = !inField;
      for (const x of [phase, part, other]) x.hidden = inField || x === other && !host.tracks().length;
      quality.hidden = inField || !eq.linear;
      if (eq.linear) quality.value = eq.linear;
      phase.sync();
      tip.textContent = inField ? 'Drag the sound to pan it and tilt its EQ, or drag a node' : eq.linear && eq.bands.some(b => b.on && EQ.dips(b)) ? 'Bands that duck keep natural phase' : 'Scroll for width, double-click to add';
      stale = true;
      place();
    }
    const yOf = db => .5 - db / view.range / 2 * .92;
    function place() {
      eq.bands.forEach((b, i) => {
        nodes[i].style.left = xOf(b.freq) * 100 + '%';
        nodes[i].style.top = clamp(yOf(hasGain(b) ? b.gain : 0), .03, .97) * 100 + '%';
        nodes[i].style.translate = '';
      });
      for (let i = 2; i < 6; i++) if (eq.exists(i + 6)) { // two halves in one spot stand side by side
        const [a, b] = [eq.bands[i], eq.bands[i + 6]], y = b => yOf(hasGain(b) ? b.gain : 0) * plot.clientHeight, x = (xOf(b.freq) - xOf(a.freq)) * plot.clientWidth;
        const by = Math.abs(y(a) - y(b)) < 22 ? Math.max(0, 32 - Math.abs(x)) / 2 : 0, way = x < 0 ? -1 : 1;
        nodes[i].style.translate = `${-by * way}px`; nodes[i + 6].style.translate = `${by * way}px`;
      }
      solo.place();
    }

    // ---------- working on the graph
    let d = null;
    plot.addEventListener('pointerdown', e => {
      const i = nodes.indexOf(e.target.closest('.band'));
      if (e.button || i < 0) return;
      plot.setPointerCapture(e.pointerId);
      nodes[i].focus({preventScroll: true});
      choose(i);
      const b = eq.bands[i];
      d = {i, x: e.clientX, y: e.clientY, at: xOf(b.freq), gain: b.gain, q: Math.log(b.q), key: 'drag' + performance.now(), moved: false};
      e.preventDefault();
    });
    plot.addEventListener('pointermove', e => {
      if (!d) return;
      const r = plot.getBoundingClientRect(), fine = e.shiftKey ? .15 : 1, dx = e.clientX - d.x, dy = d.y - e.clientY, b = eq.bands[d.i];
      if (!d.moved && Math.hypot(dx, dy) < 3) return;
      d.moved = true; d.x = e.clientX; d.y = e.clientY;
      if (e.altKey || !hasGain(b)) d.q = clamp(d.q + dy * .02 * fine, Math.log(.1), Math.log(30));
      else d.gain += dy / r.height * 2 * view.range / .92 * fine;
      if (!e.altKey) d.at += dx / r.width * fine;
      d.i = change({freq: fOf(d.at), gain: hasGain(b) ? clamp(d.gain, -24, 24) : b.gain, q: Math.exp(d.q), on: true}, d.key, d.i);
    });
    for (const n of ['pointerup', 'pointercancel']) plot.addEventListener(n, () => { d = null; });
    plot.addEventListener('dblclick', e => {
      if (e.target.closest('.plot-tools')) return;
      const i = nodes.indexOf(document.elementFromPoint(e.clientX, e.clientY)?.closest('.band'));
      if (i >= 0) { change(isCut(eq.bands[i]) ? {q: .71} : hasGain(eq.bands[i]) ? {gain: 0} : {q: 1}, 'reset' + performance.now(), i); return; }
      // the nearest band that is doing nothing moves here
      const r = plot.getBoundingClientRect(), at = (e.clientX - r.left) / r.width, gain = (.5 - (e.clientY - r.top) / r.height) * 2 * view.range / .92;
      const free = eq.bands.map((b, i) => ({b, i})).filter(({i}) => eq.free(i)).sort((x, y) => Math.abs(xOf(x.b.freq) - at) - Math.abs(xOf(y.b.freq) - at))[0];
      if (!free) { host.say('All four numbered bands are in use. Add a second EQ to the chain for more.'); return; }
      choose(free.i);
      nodes[change({type: 'bell', freq: fOf(at), gain: clamp(gain, -24, 24), q: 1, duck: 0, key: '', on: true}, 'add' + performance.now(), free.i)].focus({preventScroll: true});
    });
    plot.addEventListener('wheel', e => {
      const over = nodes.indexOf(e.target.closest('.band')), i = over < 0 ? pick : over, b = eq.bands[i];
      if (b.type.endsWith('shelf')) return; // shelves have one width
      e.preventDefault();
      choose(i);
      change({q: b.q * Math.exp((e.deltaY || e.deltaX) * (e.shiftKey ? .0006 : .003)), on: true}, 'wheel', i);
    }, {passive: false});
    plot.addEventListener('keydown', e => {
      const i = nodes.indexOf(e.target), b = eq.bands[i];
      if (i < 0 || e.metaKey || e.ctrlKey) return;
      const fine = e.shiftKey ? .2 : 1, side = {ArrowRight: 1, ArrowLeft: -1}[e.key], up = {ArrowUp: 1, ArrowDown: -1}[e.key];
      if (side) change({freq: b.freq * 2 ** (side * fine / 12), on: true}, 'key', i);
      else if (up) change(e.altKey || !hasGain(b) ? {q: b.q * 1.1 ** (up * fine), on: true} : {gain: b.gain + up * .5 * fine, on: true}, 'key', i);
      else if (e.key === 'Delete' || e.key === 'Backspace') change({on: false}, 'off' + performance.now(), i);
      else if (e.key === 'Enter') change({on: !b.on}, 'on' + performance.now(), i);
      else return;
      e.preventDefault(); e.stopPropagation();
    });

    // ---------- drawing
    let W = 0, H = 0, lines = [], own = [], theirs = null, bins = null, held = null;
    const curve = (db, step = 2) => { const p = new Path2D(); for (let x = 0; x <= W; x += step) p.lineTo(x, clamp(yOf(db(fOf(x / W))), -.1, 1.1) * H); return p; };
    function frame() {
      const k = devicePixelRatio, w = plot.clientWidth, hh = plot.clientHeight;
      if (!w || !hh) return;
      if (w !== W || hh !== H || canvas.width !== Math.round(w * k)) { W = w; H = hh; canvas.width = Math.round(W * k); canvas.height = Math.round(H * k); stale = true; solo.place(); }
      if (stale) {
        stale = false;
        // one curve, or one for each part once bands treat them differently
        const split = [...(eq.splits('left', 'right') ? ['left', 'right'] : []), ...(eq.splits('mid', 'side') ? ['mid', 'side'] : [])], pairs = {left: 'right', right: 'left', mid: 'side', side: 'mid'};
        const parts = eq.part === 'both' ? (split.length ? split : ['both']) : split.includes(eq.part) ? [pairs[eq.part], eq.part] : [eq.part];
        lines = parts.map(p => ({part: p, path: curve(f => eq.totalDb(f, null, p)), main: eq.part === 'both' || p === eq.part}));
        own = both(pick).filter(i => eq.bands[i].on).map(i => { const p = curve(f => eq.bandDb(i, f)); p.lineTo(W, yOf(0) * H); p.lineTo(0, yOf(0) * H); p.closePath(); return p; });
        const eqs = host.track(eq.show)?.effects.filter(e => e.constructor === EQ && e.active) ?? [];
        theirs = eqs.length ? curve(f => eqs.reduce((sum, e) => sum + e.totalDb(f), 0)) : null;
      }
      const g = canvas.getContext('2d');
      g.setTransform(k, 0, 0, k, 0, 0);
      g.clearRect(0, 0, W, H);
      const from = host.track(eq.show), paint = from && DAW.glow(from);
      if (view.analyser !== 'off') { spectrum(g, view.analyser === 'pre' ? eq.pre : eq.post); g.fillStyle = '#8f8aa84d'; g.fill(); }
      let top = null;
      if (from) { top = spectrum(g, eq.other, true); g.fillStyle = paint + '30'; g.fill(); g.strokeStyle = paint; g.lineWidth = 1.5; g.stroke(); }
      g.font = `500 11px ${DAW.FONT}`;
      for (const f of [30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000]) {
        const x = xOf(f) * W, main = /^[125]0*$/.test(f);
        g.fillStyle = main ? '#ffffff26' : '#ffffff12';
        g.fillRect(Math.round(x), 0, 1, H);
        if (main) { g.fillStyle = '#c9c7d4'; g.fillText(f >= 1000 ? f / 1000 + 'k' : f, x + 4, H - 6); }
      }
      const step = view.range / 2;
      for (let db = -view.range; db <= view.range; db += step) {
        const y = yOf(db) * H;
        g.fillStyle = db ? '#ffffff1c' : '#ffffff66';
        g.fillRect(0, Math.round(y), W, 1);
        g.fillStyle = '#c9c7d4';
        if (Math.abs(db) < view.range) g.fillText(db > 0 ? '+' + db : String(db).replace('-', '−'), 6, y - 4);
      }
      g.globalAlpha = eq.on ? 1 : .35;
      g.fillStyle = HUES[pick] + '55'; for (const shape of own) g.fill(shape);
      g.lineJoin = 'round';
      if (theirs) { g.strokeStyle = paint; g.lineWidth = 2; g.setLineDash([7, 5]); g.stroke(theirs); g.setLineDash([]); }
      // bands that duck: how far each may go, and the curve as it is right now
      const down = eq.bands.map((b, i) => eq.ducks(b) ? eq.duckDb(i) : 0);
      eq.bands.forEach((b, i) => {
        if (!eq.ducks(b)) return;
        const x = xOf(b.freq) * W, y = yOf(b.gain) * H, end = yOf(b.gain - b.duck) * H;
        g.fillStyle = HUES[i] + '66'; g.fillRect(x - 2, y, 4, end - y); g.fillRect(x - 9, end - 1, 18, 3);
        g.fillStyle = HUES[i]; g.beginPath(); g.arc(x, yOf(b.gain + down[i]) * H, 5, 0, 7); g.fill();
      });
      const moving = eq.on && down.some(d => d < -.05);
      const ends = eq.bands.filter((b, i) => eq.exists(i) && xOf(b.freq) * W > W - 40).map(b => clamp(yOf(hasGain(b) ? b.gain : 0), .03, .97) * H); // clear of the nodes there
      for (const {part, path, main} of lines) {
        const still = moving && main, on = g.globalAlpha;
        g.strokeStyle = LINES[part]; g.globalAlpha = on * (main ? still ? .4 : 1 : .4); g.lineWidth = still || !main ? 1.5 : 2.5;
        g.stroke(path);
        g.globalAlpha = on;
        if (still) { g.lineWidth = 2.5; g.stroke(curve(f => eq.totalDb(f, down, part), 5)); }
        if (part === 'both') continue;
        // its name, near the right end, or where there is room beside another's
        let y = clamp(yOf(eq.totalDb(fOf(1), null, part)) * H, 38, H - 26);
        while (ends.some(e => Math.abs(e - y) < 17)) y += 17;
        ends.push(y);
        g.globalAlpha = on * (main ? 1 : .55);
        g.fillStyle = LINES[part]; g.beginPath(); g.roundRect(W - 24, y - 8, 18, 16, 5); g.fill();
        g.fillStyle = '#1c1a26'; g.font = `700 11px ${DAW.FONT}`; g.textAlign = 'center'; g.fillText(LETTER[part], W - 15, y + 4); g.textAlign = 'left';
        g.globalAlpha = on;
      }
      g.globalAlpha = 1;
      if (top) {
        const side = top.x > W - 170 ? 'right' : 'left', label = `${from.name} peak, ${DAW.format({unit: 'Hz'}, fOf(top.x / W))}`;
        g.fillStyle = paint; g.beginPath(); g.arc(top.x, top.y, 4, 0, 7); g.fill();
        g.font = `600 11.5px ${DAW.FONT}`; g.textAlign = side;
        g.lineWidth = 4; g.strokeStyle = '#1c1a26'; const lx = top.x + (side === 'left' ? 9 : -9), ly = Math.max(40, top.y - 7);
        g.strokeText(label, lx, ly); g.fillText(label, lx, ly); g.textAlign = 'left';
      }
    }
    /* Lays the spectrum's outline in `g`, tilted 3 dB an octave so that evenly balanced music looks
       roughly level. With `hold`, peaks fall slowly, and the highest is returned as {x, y}. */
    function spectrum(g, node, hold) {
      const n = node.frequencyBinCount, hz = eq.ctx.sampleRate / 2 / n;
      if (bins?.length !== n) bins = new Float32Array(n);
      node.getFloatFrequencyData(bins);
      const cols = Math.ceil(W / 2) + 1;
      if (hold && held?.length !== cols) held = new Float32Array(cols).fill(-200);
      let best = null;
      g.beginPath(); g.moveTo(0, H);
      for (let i = 0; i < cols; i++) {
        const f0 = fOf(i * 2 / W), f1 = fOf((i * 2 + 2) / W), a = f0 / hz, b = f1 / hz;
        let db = -200;
        if (b - a < 1) { const j = Math.min(n - 2, Math.floor(a)), t = a - j; db = bins[j] * (1 - t) + bins[j + 1] * t; }
        else for (let j = Math.floor(a); j < Math.min(n, b); j++) if (bins[j] > db) db = bins[j];
        db = Number.isFinite(db) ? db + 3 * Math.log2(f0 / 1000) : -200;
        if (hold) db = held[i] = Math.max(db, held[i] - .25);
        const y = H * clamp((-12 - db) / 78, 0, 1);
        g.lineTo(i * 2, y);
        if (hold && db > -85 && (!best || y < best.y)) best = {x: i * 2, y};
      }
      g.lineTo(W, H); g.closePath();
      return best;
    }

    sync();
    return {el, sync, frame, get field() { return fieldOn(); }, close() { if (eq.part !== 'both') eq.setPart('both'); if (listening) { listening = false; hear(); } }};
  };
}
