'use strict';
/* The picture for the delay. On the left, time: the sound itself and then each echo, the left side above the middle and the
   right side below. A bar lights up as the sound that is playing comes round again. Points set time, level and feedback, and
   in Steps every bar is a slider with its pan underneath. On the right, how each repeat gets thinner and darker. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', SIDES = ['#6fd3ff', '#ff9a8f'], HUE = {time: '#ffd84d', feedback: '#ffa552', cut: '#a5e36a', high: '#d9a2ff'};
  const TONE = .27, LEFT = .035, TOP = Math.SQRT2; // the loudest one side gets
  const LOW = 20, SPAN = Math.log(1000), xOf = f => Math.log(f / LOW) / SPAN, fOf = x => LOW * Math.exp(clamp(x, 0, 1) * SPAN);
  const tall = v => Math.sqrt(Math.max(0, v) / TOP), loud = y => clamp(y, 0, 1) ** 2 * TOP; // stretched, so that quiet echoes can still be seen
  const HALF = .4, MID = .5, LEVELS = {base: .66, top: .1}, PANS = {mid: .81, half: .07}; // of the height

  DAW.effectViews.delay = DAW.knobView((effect, host) => {
    const C = effect.constructor, schema = id => C.schema.find(p => p.id === id), show = id => DAW.format(schema(id), effect.params[id]), label = DAW.pictureLabel;
    const wide = 1 - TONE, p = () => effect.params, tempo = () => p().sync === 'tempo' && p().mode !== 'slap', steps = () => p().mode === 'steps';
    let span = 0, held = false, marks = null, cells = null, rows = [], done = () => {}, plot = null;

    // ---------- time across
    /* How much time to show: about six repeats, in whole beats when it follows the tempo. It stays put while something is dragged. */
    const wanted = () => {
      const {mode} = p(), [a, b] = effect.times, beat = effect.clock.beat;
      if (mode === 'steps') return a * (Math.round(p().steps) + .5);
      if (mode === 'slap') return .25;
      const need = Math.max(a, b) * (mode === 'dual' ? 3.4 : 5.4), unit = tempo() ? beat : .25;
      return unit * 2 ** Math.max(tempo() ? -1 : 0, Math.ceil(Math.log2(need / unit)));
    };
    const at = t => (LEFT + t / span * (1 - LEFT)) * wide, back = x => Math.max(0, (x / wide - LEFT) / (1 - LEFT)) * span;
    /* The setting that comes nearest to a time, for `note` or `time` and their likes. */
    const setTime = (noteId, timeId, t) => {
      if (!tempo()) return {[timeId]: t};
      const list = schema(noteId).names, beat = effect.clock.beat, far = i => Math.abs(Math.log(C.NOTES[i][1] * beat / Math.max(t, 1e-3)));
      return {[noteId]: list.reduce((best, _, i) => far(i) < far(best) ? i : best, 0)};
    };
    const idOf = (noteId, timeId) => p().mode === 'slap' ? 'slap' : tempo() ? noteId : timeId;
    /* Whether an echo is drawn above or below: on its louder side. */
    const below = e => e && e.r > e.l + 1e-6;
    const wet = () => effect.levels_[1];
    const top = e => MID + (below(e) ? 1 : -1) * tall(Math.max(e.l, e.r) * wet()) * HALF;
    const echo = (n, train) => effect.echoes(1e9, 0).find(e => e.n === n && (e.train ?? train) === train);
    const mixFrom = (y, e) => { const v = loud((below(e) ? y - MID : MID - y) / HALF) / Math.max(e.l, e.r); return v >= 1 ? Math.max(.5, p().mix) : v / 2; };
    const first = n => { // the echoes a point stands on, from the times and levels alone
      const g = effect.feedback, [a, b] = effect.times, [near, far] = effect.sides, {mode} = p();
      if (n === 'right') return {t: b, l: far, r: near};
      const l = mode === 'dual' ? near : mode === 'pingpong' ? near * Math.SQRT2 : 1, r = mode === 'dual' ? far : mode === 'pingpong' ? far * Math.SQRT2 : 1;
      return n === 1 ? {t: a, l, r} : mode === 'pingpong' ? {t: 2 * a, l: r * g, r: l * g, full: Math.max(l, r)} : {t: 2 * a, l: l * g, r: r * g, full: Math.max(l, r)};
    };
    const upTo = e => { // where the second repeat's point is: at the end of its bar, on the side it is loudest
      const down = p().mode === 'pingpong' ? effect.sides[0] > effect.sides[1] + 1e-6 : p().mode === 'dual' && effect.sides[1] > effect.sides[0] + 1e-6;
      return {down, y: MID + (down ? 1 : -1) * tall(Math.max(e.l, e.r) * wet()) * HALF};
    };
    const list = [
      {name: 'Time and mix', hue: HUE.time, keys: () => [idOf('note', 'time'), 'mix'], at: () => { const e = first(1); return [at(e.t), top(e)]; },
        to: (x, y) => ({...p().mode === 'slap' ? {slap: back(x)} : setTime('note', 'time', back(x)), mix: mixFrom(y, first(1))}), when: () => !steps()},
      {name: 'Right time and mix', hue: HUE.time, keys: () => [idOf('noteR', 'timeR'), 'mix'], at: () => { const e = first('right'); return [at(e.t), top(e)]; },
        to: (x, y) => ({...setTime('noteR', 'timeR', back(x)), mix: mixFrom(y, first('right'))}), when: () => p().mode === 'dual'},
      {name: 'Feedback', hue: HUE.feedback, ring: true, keys: () => [idOf('note', 'time'), 'feedback'], at: () => { const e = first(2); return [at(e.t), upTo(e).y]; },
        to: (x, y) => { const e = first(2), {down} = upTo(e); return {...setTime('note', 'time', back(x) / 2), feedback: wet() > .001 ? loud((down ? y - MID : MID - y) / HALF) / wet() / e.full : p().feedback}; }, when: () => !steps() && p().mode !== 'slap'},
      {name: 'Low cut', hue: HUE.cut, keys: () => ['lowCut', null], at: () => [toneX(p().lowCut), toneY(-3)], to: x => ({lowCut: fromTone(x)})},
      {name: 'High cut', hue: HUE.high, keys: () => ['highCut', null], at: () => [toneX(p().highCut), toneY(-3)], to: x => ({highCut: fromTone(x)})}
    ];

    // ---------- the filters
    const pad = .1, toneX = f => wide + TONE * (pad / 2 + xOf(f) * (1 - pad)), fromTone = x => fOf(((x - wide) / TONE - pad / 2) / (1 - pad)), toneY = db => .24 - db / 48 * .62;

    // ---------- steps
    const stepX = i => at((i + 1) * effect.times[0]), stepW = () => (1 - LEFT) * wide * effect.times[0] / span;
    const put = (id, v, key) => { v = clamp(v, schema(id).min, schema(id).max); if (Math.abs(v - p()[id]) < 1e-9) return; host.touch(key); effect.set(id, v); done(); };
    function makeCells() {
      cells = h('div', {className: 'echo-steps', role: 'group', 'aria-label': 'Steps'});
      const slider = (i, what) => h('div', {className: 'echo-' + what, tabIndex: 0, role: 'slider', 'data-step': i, 'aria-label': `Step ${i + 1} ${what}`, 'aria-valuemin': schema(what + '1').min, 'aria-valuemax': schema(what + '1').max});
      rows = Array.from({length: C.STEPS}, (_, i) => [slider(i, 'level'), slider(i, 'pan')]);
      cells.append(...rows.flat());
      let d = null;
      const spot = e => { const r = plot.getBoundingClientRect(); return {x: (e.clientX - r.left) / r.width, y: (e.clientY - r.top) / r.height}; };
      const levelAt = y => clamp((LEVELS.base - y) / (LEVELS.base - LEVELS.top), 0, 1) ** 2, panAt = y => { const v = clamp((y - PANS.mid) / PANS.half, -1, 1); return Math.abs(v) < .12 ? 0 : v; };
      cells.addEventListener('pointerdown', e => {
        const el = e.target.closest('[data-step]');
        if (e.button || !el) return;
        el.focus({preventScroll: true});
        const pan = el.className === 'echo-pan', i = +el.dataset.step;
        cells.setPointerCapture(e.pointerId);
        d = {pan, i, had: p()['level' + (i + 1)], from: spot(e), y: e.clientY, x: e.clientX, moved: false, key: 'steps' + performance.now()};
        if (!pan && !d.had) { put('level' + (i + 1), Math.max(.04, levelAt(d.from.y)), d.key); d.fresh = true; } // an empty step starts where it is pressed
        e.preventDefault(); e.stopPropagation();
      });
      cells.addEventListener('pointermove', e => {
        if (!d) return;
        if (!d.moved && Math.hypot(e.clientX - d.x, e.clientY - d.y) < 3) return;
        d.moved = true;
        const {x, y} = spot(e), i = clamp(Math.round(back(x) / effect.times[0]) - 1, 0, Math.round(p().steps) - 1), a = d.last ?? d.i;
        for (let k = a === i ? i : a + Math.sign(i - a); ; k += Math.sign(i - a)) { put((d.pan ? 'pan' : 'level') + (k + 1), d.pan ? panAt(y) : levelAt(y), d.key); if (k === i) break; } // sideways it goes on over the others
        d.last = i;
        e.stopPropagation();
      });
      const up = () => { if (d && !d.moved && !d.pan && !d.fresh) put('level' + (d.i + 1), 0, d.key); d = null; }; // a click on a step that sounds turns it off
      for (const n of ['pointerup', 'pointercancel']) cells.addEventListener(n, up);
      cells.addEventListener('dblclick', e => { const el = document.elementFromPoint(e.clientX, e.clientY)?.closest('.echo-pan'); if (el) put('pan' + (+el.dataset.step + 1), 0, 'steps' + performance.now()); });
      cells.addEventListener('keydown', e => {
        const el = e.target.closest('[data-step]');
        if (!el || e.metaKey || e.ctrlKey) return;
        const i = +el.dataset.step, what = el.className.slice(5), id = what + (i + 1), n = Math.round(p().steps), way = {ArrowUp: 1, ArrowDown: -1}[e.key], side = {ArrowRight: 1, ArrowLeft: -1}[e.key];
        if (side) rows[clamp(i + side, 0, n - 1)][what === 'pan' ? 1 : 0].focus();
        else if (way) put(id, p()[id] + way * (what === 'pan' ? -.1 : .05), 'stepkey' + id);
        else if (e.key === 'Delete' || e.key === 'Backspace') put(id, 0, 'stepkey' + id);
        else return;
        e.preventDefault(); e.stopPropagation();
      });
      return cells;
    }

    function place() {
      marks?.place();
      if (!cells) return;
      cells.hidden = !steps();
      if (cells.hidden) return;
      const n = Math.round(p().steps), w = stepW();
      rows.forEach((pair, i) => pair.forEach((el, k) => {
        el.hidden = i >= n;
        if (el.hidden) return;
        const id = (k ? 'pan' : 'level') + (i + 1);
        el.style.left = (stepX(i) - w / 2) * 100 + '%'; el.style.width = w * 100 + '%';
        el.setAttribute('aria-valuenow', p()[id]); el.setAttribute('aria-valuetext', show(id));
      }));
    }

    // ---------- the sound that is playing
    const past = new Float32Array(1024), wave = new Float32Array(1024), SLICE = 1 / 60; // how loud it was, a sixtieth of a second at a time
    let newest = 0;
    const listen = () => {
      const node = effect.meter, now = Math.floor(effect.ctx.currentTime / SLICE);
      node.getFloatTimeDomainData(wave);
      let m = 0;
      for (const x of wave) { const a = Math.abs(x); if (a > m) m = a; }
      for (let i = Math.max(newest + 1, now - past.length + 1); i <= now; i++) past[i % past.length] = 0;
      if (now > newest) newest = now;
      past[now % past.length] = Math.max(past[now % past.length], m);
    };
    const heard = ago => { const i = Math.floor(effect.ctx.currentTime / SLICE - ago / SLICE); let m = 0; for (const k of [i - 1, i, i + 1]) if (k > newest - past.length + 2 && k <= newest && k >= 0) m = Math.max(m, past[k % past.length]); return m; };

    return {
      label: 'The echoes over time, and how each repeat changes in tone',
      mount(el, finish) {
        plot = el; done = finish;
        plot.addEventListener('pointerdown', e => { if (e.target.closest('.band')) held = true; }, true);
        for (const n of ['pointerup', 'pointercancel']) plot.addEventListener(n, () => { held = false; });
        plot.append(makeCells());
        span = wanted();
        marks = DAW.points(effect, host, plot, done, list);
      },
      sync() { place(); },
      draw(g, all, H) {
        const goal = wanted(), W = Math.round(all * wide), {mode, mix} = p(), bright = effect.on ? 1 : .35, [dry, send] = effect.levels_, on = steps();
        if (!held && Math.abs(goal / span - 1) > 1e-4) { span *= (goal / span) ** .22; if (Math.abs(goal / span - 1) < .004) span = goal; place(); }
        listen();
        const px = t => at(t) * all, live = m => clamp(Math.sqrt(m) * 1.3, 0, 1);
        // beats, or milliseconds
        g.font = `500 11px ${DAW.FONT}`;
        const beat = effect.clock.beat, unit = tempo() ? beat * [.25, .5, 1, 2, 4, 8, 16, 32].find(k => k * beat / span * W > 58) : [.02, .05, .1, .2, .25, .5, 1, 2, 5].find(k => k / span * W > 58) ?? 5;
        for (let k = 0; k * unit < span; k++) {
          const x = Math.round(px(k * unit)), n = k * unit / beat, name = !tempo() ? (k * unit < .9995 ? Math.round(k * unit * 1000) + ' ms' : +(k * unit).toFixed(2) + ' s') : n < 1 ? (n === .25 ? '¼' : n === .5 ? '½' : '¾') + ' beat' : `${+n.toFixed(2)} beat${n === 1 ? '' : 's'}`;
          g.fillStyle = '#ffffff17'; g.fillRect(x, 0, 1, H);
          if (k && x < W - 44) { g.fillStyle = INK; g.fillText(name, x + 4, H - 6); }
        }
        g.globalAlpha = bright;
        const thick = on ? clamp(stepW() * all * .5, 4, 22) : clamp(Math.min(...effect.times) / span * W * .3, 5, 14);
        const bar = (x, from, to, hue, glow, alpha) => { // from and to are heights
          const y = Math.min(from, to) * H, tallness = Math.max(1.5, Math.abs(to - from) * H);
          g.globalAlpha = bright * alpha; g.fillStyle = hue; g.beginPath(); g.roundRect(x - thick / 2, y, thick, tallness, Math.min(3, tallness / 2)); g.fill();
          if (glow > .02) { g.globalAlpha = bright * glow * .75; g.fillStyle = '#fff'; g.fill(); }
        };
        if (on) {
          const n = Math.round(p().steps), room = LEVELS.base - LEVELS.top;
          effect.taps.forEach((s, i) => {
            const x = px((i + 1) * effect.times[0]), w = stepW() * all;
            g.globalAlpha = bright; g.fillStyle = i % 4 === 3 ? '#ffffff14' : '#ffffff0b'; g.beginPath(); g.roundRect(x - w * .42, LEVELS.top * H, w * .84, room * H, 4); g.fill();
            g.beginPath(); g.roundRect(x - w * .42, (PANS.mid - PANS.half) * H, w * .84, 2 * PANS.half * H, 4); g.fill();
            g.fillStyle = '#ffffff40'; g.fillRect(x - w * .3, Math.round(PANS.mid * H), w * .6, 1);
            if (s.level > 0) {
              const t = (i + 1) * effect.times[0], hue = s.pan < -.01 ? SIDES[0] : s.pan > .01 ? SIDES[1] : HUE.time;
              bar(x, LEVELS.base, LEVELS.base - Math.sqrt(s.level) * room, hue, live(heard(t)) * s.level, .85);
              g.globalAlpha = bright; g.fillStyle = hue; g.beginPath(); g.arc(x, (PANS.mid + s.pan * PANS.half) * H, 4.5, 0, 7); g.fill();
            }
            g.globalAlpha = bright; g.fillStyle = INK; g.font = `600 10.5px ${DAW.FONT}`; g.textAlign = 'center'; if (w > 13) g.fillText(i + 1, x, (LEVELS.base + .055) * H); g.textAlign = 'left';
          });
          label(g, 'L', 5, (PANS.mid - PANS.half) * H + 8, SIDES[0]); label(g, 'R', 5, (PANS.mid + PANS.half) * H, SIDES[1]);
          const again = p().feedback > .004 ? `, then again at ${show('feedback')}` : '';
          label(g, `${n} steps of ${show(tempo() ? 'step' : 'stepTime')}${again}`, 9, 16, HUE.time);
        } else {
          g.fillStyle = '#ffffff55'; g.fillRect(0, Math.round(MID * H), W, 1);
          g.save(); g.beginPath(); g.rect(0, 0, W, H); g.clip();
          const x0 = px(0), plain = tall(dry) * HALF;
          bar(x0, MID - plain, MID + plain, '#ffffff', 0, .3); // the sound itself
          const lit = live(heard(0)) * plain; bar(x0, MID - lit, MID + lit, '#ffffff', 0, .85);
          for (const e of effect.echoes(span).reverse()) {
            const x = px(e.t), shine = live(heard(e.t)), fade = .45 + .45 / e.n;
            const gap = 1 / H;
            if (e.l * send > 1e-4) bar(x, MID - gap, MID - tall(e.l * send) * HALF, SIDES[0], shine * Math.min(1, e.l), fade);
            if (e.r * send > 1e-4) bar(x, MID + gap, MID + tall(e.r * send) * HALF, SIDES[1], shine * Math.min(1, e.r), fade);
          }
          g.restore();
          g.globalAlpha = bright;
          label(g, 'L', W - 18, MID * H - 7, SIDES[0]); label(g, 'R', W - 18, MID * H + 16, SIDES[1]);
          const say = (i, s) => { const [x, y] = list[i].at(), down = y > MID; label(g, s, Math.min(x * all + 13, W - 90), clamp(y * H + (down ? 16 : -8), 14, H - 22), list[i].hue); };
          say(0, `${show(idOf('note', 'time'))}, mix ${show('mix')}`);
          if (mode === 'dual') say(1, show(idOf('noteR', 'timeR')));
          if (mode !== 'slap') say(2, `Feedback ${show('feedback')}`);
        }
        // tone: each repeat goes through the filters once more
        g.globalAlpha = bright;
        g.fillStyle = '#ffffff0b'; g.fillRect(W, 0, all - W, H); g.fillStyle = '#ffffff30'; g.fillRect(W, 0, 1, H);
        g.save(); g.beginPath(); g.rect(W + 1, 0, all - W, H); g.clip();
        for (const f of [100, 1000, 10000]) { const x = toneX(f) * all; g.fillStyle = '#ffffff1e'; g.fillRect(Math.round(x), 0, 1, H); g.fillStyle = INK; g.font = `500 11px ${DAW.FONT}`; g.textAlign = 'center'; g.fillText(f < 1000 ? f : f / 1000 + 'k', x, H - 6); g.textAlign = 'left'; }
        const rounds = effect.feedback > .004 ? [8, 4, 2, 1] : [1];
        for (const n of rounds) {
          g.strokeStyle = '#fff'; g.globalAlpha = bright * [1, .55, 0, .33, 0, 0, 0, .2][n - 1]; g.lineWidth = n === 1 ? 2.5 : 1.5; g.lineJoin = 'round'; g.beginPath();
          for (let x = W; x <= all; x += 2) g.lineTo(x, Math.min(1.1, toneY(effect.toneDb(LOW * Math.exp(((x / all - wide) / TONE - pad / 2) / (1 - pad) * SPAN), n))) * H);
          g.stroke();
        }
        g.globalAlpha = bright;
        label(g, show('lowCut'), W + 9, 17, HUE.cut); label(g, show('highCut'), all - 9, 17, HUE.high, 'right');
        if (rounds.length > 1) label(g, 'Repeats 1, 2, 4 and 8', (W + all) / 2, H - 23, INK, 'center');
        g.restore();
        g.globalAlpha = 1;
      }
    };
  });
}
