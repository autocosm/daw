'use strict';
/* The picture for the Maximizer. On the left how far it turns up, to drag. In the middle the last seconds: how high the peaks came, with what was taken off in orange, the ceiling to drag, and the
   loudness against the goal. On the right one peak seen closely, with how it turns down before it (Look-ahead) and comes back after it (Release), both to drag. */
{
  const {h, clamp} = DAW, INK = '#c9c7d4', DIM = '#8f8aa8', UP = '#7ee0a1', TAKEN = '#ffb35c', LOOK = '#6fd3ff', BACK = '#e09bff';
  const TOP = 9, FLOOR = -36, Y0 = .1, Y1 = .9, LEFT = .075, FROM = .135, TO = .7, NEAR = .74, END = .985, STEP = 40; // decibels and where they are in the height; places across; milliseconds for a column
  const yOf = db => Y1 - (clamp(db, FLOOR, TOP) - FLOOR) / (TOP - FLOOR) * (Y1 - Y0), dbOf = y => FLOOR + (Y1 - y) / (Y1 - Y0) * (TOP - FLOOR), dB = x => 20 * Math.log10(Math.max(x, 1e-6));
  const minus = s => String(s).replace('-', '−'), LISTEN = 4500, LOUD = -10.5;

  DAW.effectViews.maximizer = DAW.knobView((effect, host) => {
    const C = effect.constructor, schema = id => C.schema.find(p => p.id === id), p = () => effect.params, show = id => DAW.format(schema(id), p()[id]), label = DAW.pictureLabel;
    const goal = host.goal ?? {get: () => effect.goal, set: v => { effect.goal = v; host.changed(); }}, goalOf = () => DAW.GOALS.find(([id]) => id === goal.get()) ?? DAW.GOALS[1];
    const note = h('p', {className: 'phase-note', role: 'status'}), out = new DAW.Ear(effect.ctx, effect.output);
    let marks = null, done = null, finding = null, told = '';
    const say = text => { note.textContent = told = text; };

    // ---------- Set to goal
    const pick = DAW.choice({id: 'goal', label: 'Goal', group: 'Maximizer', options: DAW.GOALS.map(([id, name, lufs]) => [id, `${name} ${minus(lufs)}`])}, () => goal.get(), v => { goal.set(v); advise(); });
    pick.hidden = !!host.goal; // the meters have it
    const button = h('button', {type: 'button', className: 'toggle', onclick: () => find()}, 'Set to goal');
    const same = h('button', {type: 'button', className: 'toggle', 'aria-pressed': false, 'aria-label': 'Same loudness: hear the limiting without the added volume. Exports stay loud', onclick: () => { effect.hearSame(!effect.same); sync(); }}, 'Same loudness');
    const lower = h('button', {type: 'button', className: 'toggle', hidden: true, onclick: () => { host.touch(); effect.set('ceiling', -2); done(); say('The ceiling is now −2 dB.'); advise(); }}, 'Ceiling −2 dB');
    /* Spotify asks for more room above a master that is this loud, because its files are made smaller. */
    const advise = () => { const loud = goalOf()[2] > LOUD && p().ceiling > -1.95; lower.hidden = !loud; if (loud && !told) note.textContent = 'Spotify advises a ceiling of −2 dB for masters this loud.'; else if (!told) note.textContent = ''; };
    async function find(stop = !!finding) {
      if (stop) { finding?.stop?.(); finding = null; button.setAttribute('aria-pressed', false); say('Stopped'); return; }
      const me = finding = {}, [, name, lufs] = goalOf();
      button.setAttribute('aria-pressed', true);
      const stopped = () => finding !== me, end = text => { if (stopped()) return; finding = null; button.setAttribute('aria-pressed', false); say(text); advise(); };
      const take = gain => { host.touch(); effect.set('gain', clamp(Math.round(gain * 10) / 10, schema('gain').min, schema('gain').max)); done(); };
      if (host.reach) { // over the whole song, without playing it
        say('Listening to the song');
        try {
          const got = await host.reach(effect, lufs, {stopped, progress: x => { if (!stopped()) say(`Listening to the song, ${Math.min(99, Math.round(x * 100))}%`); }});
          if (stopped() || !got) return;
          take(got.gain);
          end(`${got.short ? `The song reaches ${minus(got.lufs.toFixed(1))} LUFS, as loud as it goes without being crushed.` : `The song is now at ${minus(got.lufs.toFixed(1))} LUFS.`} The limiter takes off up to ${got.most.toFixed(1)} dB.${got.more ?? ''}`);
        } catch (e) { console.error(e); end('The song could not be measured. Try again.'); }
        return;
      }
      // in the mix, by ear: twice for a few seconds, since a limiter that works harder eats some of what is added
      const ears = [new DAW.Ear(effect.ctx, effect.input), new DAW.Ear(effect.ctx, effect.output)];
      let round = 0, heard = 0, sums = [0, 0], since = performance.now(), rest = 0;
      me.stop = () => { clearInterval(me.timer); for (const e of ears) e.close(); };
      say('Listening');
      me.timer = setInterval(() => {
        const [a, b] = ears.map(e => e.read()), ms = a.n / effect.ctx.sampleRate * 1000;
        if (rest > 0) { rest -= ms; return; }
        if (a.power > 1e-7) { sums[0] += a.power * ms; sums[1] += b.power * ms; heard += ms; say(`Listening, ${Math.min(99, Math.round((round + heard / LISTEN) * 50))}%`); }
        else if (!heard && performance.now() - since > 8000) { me.stop(); end('Nothing to hear yet. Play the loudest part first.'); return; }
        if (heard < LISTEN) return;
        const [i, o] = sums.map(s => DAW.lufs(s / heard));
        take(round ? p().gain + (lufs - o - (effect.same ? p().gain : 0)) * 1.15 : lufs - i);
        if (round++) { me.stop(); end(`What played is now about as loud as ${name}, ${minus(lufs)} LUFS. Play the loudest part while it listens for the best result.`); return; }
        heard = 0; sums = [0, 0]; rest = 400;
      }, 60);
    }

    // ---------- measuring
    const past = []; let col = null, most = 0, mostAt = 0;
    function measure() {
      const t = performance.now(), {n} = out.read();
      if (!n) return;
      const [taken, peak] = effect.used ? effect.now(Math.max(.02, n / effect.ctx.sampleRate)) : [0, -120];
      if (taken > most || t - mostAt > 6000) { most = taken; mostAt = t; }
      if (!col || t - col.t >= STEP) { if (col) { col.loud = out.loudness() + (effect.same ? p().gain : 0); past.push(col); } col = {t: t - t % STEP, taken: 0, peak: -120}; if (past.length > 1600) past.splice(0, 800); }
      col.taken = Math.max(col.taken, taken); col.peak = Math.max(col.peak, peak);
    }

    // ---------- one peak seen closely
    const PRE = .009, middle = NEAR + (END - NEAR) * .42, preX = s => middle - s / PRE * (middle - NEAR), relX = s => middle + (END - middle) * (.16 + .8 * Math.log(s / .01) / Math.log(100)), relOf = x => .01 * 100 ** clamp(((x - middle) / (END - middle) - .16) / .8, 0, 1);
    const HIGH = .22, LOW = .62;
    /* The gain around one peak, 1 for untouched: seconds from it, before in whole and after on the scale of Release. */
    let shape = {key: '', list: []};
    function curve() {
      const {ahead, release, kind} = p(), key = [ahead, release, kind].join();
      if (key === shape.key) return shape.list;
      const rate = 8000, at = Math.round(.02 * rate), n = at + Math.round(2.6 * rate), l = new Float32Array(n), r = new Float32Array(n), g = new Float32Array(n), x = new Float32Array(n), core = new DAW.Limiter(rate), late = DAW.Limiter.latency(rate);
      l[at] = r[at] = 2;
      core.set({ahead, release, link: 1, kind: C.schema[0].options.findIndex(o => o[0] === kind)});
      core.run(l, r, new Float32Array(n), x, g, null, n);
      const floor = Math.min(...g), v = i => clamp((1 - g[clamp(at + late + i, 0, n - 1)]) / Math.max(1e-6, 1 - floor), 0, 1), list = [];
      for (let k = 0; k <= 36; k++) { const s = PRE * (1 - k / 36); list.push([preX(s), v(-Math.round(s * rate))]); }
      for (let k = 0; k <= 48; k++) { const X = middle + (END - middle) * k / 48, s = k < 8 ? relOf(middle + (END - middle) * .16) * k / 8 : relOf(X); list.push([X, v(Math.round(s * rate))]); }
      shape = {key, list};
      return list;
    }

    const place = v => .5 - Math.sign(v) * (v > 0 ? v / 24 : -v / 24) * .4, unplace = y => clamp((.5 - y) / .4 * 24, -12, 24);
    function sync() { marks?.place(); pick.sync(); same.setAttribute('aria-pressed', effect.same); advise(); }
    return {
      five: true, // knobs in a row
      label: 'How far the song is turned up, what the limiter took off its peaks in the last seconds, and how it turns down around a peak',
      below: h('div', {className: 'phase-side'}, pick, h('div', {className: 'row'}, button, same, lower), note),
      mount(plot, changed) {
        done = changed;
        marks = DAW.points(effect, host, plot, () => { told = ''; done(); }, [
          {name: 'Loudness', hue: UP, keys: () => [null, 'gain'], at: () => [LEFT, place(p().gain)], to: (x, y) => { const v = unplace(y); return {gain: Math.abs(v) < .15 ? 0 : v}; }},
          {name: 'Ceiling', hue: TAKEN, keys: () => [null, 'ceiling'], at: () => [TO, yOf(p().ceiling)], to: (x, y) => ({ceiling: clamp(dbOf(y), -12, 0)})},
          {name: 'Look-ahead', hue: LOOK, keys: () => ['ahead', null], at: () => [preX(p().ahead), HIGH], to: x => ({ahead: clamp((middle - x) / (middle - NEAR) * PRE, 0, .008)})},
          {name: 'Release', hue: BACK, keys: () => ['release', null], at: () => [relX(p().release), HIGH + (LOW - HIGH) * .37], to: x => ({release: relOf(x)})}
        ]);
        plot.querySelectorAll('.band').forEach((b, i) => { if (i < 2) b.classList.add('cap'); });
        sync();
      },
      sync,
      close() { finding?.stop?.(); finding = null; out.close(); if (effect.same) effect.hearSame(false); },
      draw(g, W, H) {
        measure();
        const bright = effect.on ? 1 : .35, a = Math.round(FROM * W), b = Math.round(TO * W), foot = Y1 * H, C0 = p().ceiling, [, name, aim] = goalOf();
        g.globalAlpha = bright;
        // how far it turns up
        const kx = LEFT * W, ky = place(p().gain) * H, zero = place(0) * H;
        for (const v of [24, 18, 12, 6, 0, -6, -12]) { const y = Math.round(place(v) * H); g.fillStyle = v ? '#ffffff38' : '#ffffff90'; g.fillRect(kx - 11, y, v ? 5 : 8, 1); if (kx > 44) label(g, minus(v > 0 ? `+${v}` : v), kx - 15, y + 4, INK, 'right'); }
        g.fillStyle = '#ffffff20'; g.fillRect(kx - 2, place(24) * H, 4, (place(-12) - place(24)) * H); g.fillStyle = UP; g.fillRect(kx - 2, Math.min(ky, zero), 4, Math.abs(ky - zero));
        label(g, show('gain'), kx, H - 6, UP, 'center');
        // the last seconds
        g.fillStyle = '#ffffff0a'; g.fillRect(a, 0, b - a, H);
        for (const db of [0, -6, -12, -18, -24, -30]) { const y = Math.round(yOf(db) * H); g.fillStyle = db ? '#ffffff14' : '#ffffff40'; g.fillRect(a, y, b - a, 1); }
        const count = Math.floor((b - a) / 3), from = past.length - count;
        for (let i = Math.max(0, from); i < past.length; i++) {
          const c = past[i], x = b - (past.length - i) * 3, top = yOf(c.peak) * H, kept = yOf(c.peak - c.taken) * H;
          if (c.peak <= FLOOR) continue;
          g.fillStyle = '#a4a7bd90'; g.fillRect(x, kept, 2, foot - kept);
          if (c.taken > .05) { g.fillStyle = TAKEN; g.fillRect(x, top, 2, Math.max(1, kept - top)); }
        }
        for (const db of [0, -6, -12, -18, -24, -30]) label(g, minus(db), a + 5, yOf(db) * H - 3, INK);
        const goalY = Math.round(yOf(aim) * H) + .5;
        g.strokeStyle = UP + 'b0'; g.lineWidth = 1; g.setLineDash([2, 4]); g.beginPath(); g.moveTo(a, goalY); g.lineTo(b, goalY); g.stroke();
        const cy = Math.round(yOf(C0) * H) + .5;
        g.strokeStyle = TAKEN; g.lineWidth = 1.5; g.setLineDash([6, 4]); g.beginPath(); g.moveTo(a, cy); g.lineTo(b, cy); g.stroke(); g.setLineDash([]);
        g.strokeStyle = '#fff'; g.lineWidth = 2; g.beginPath();
        for (let i = Math.max(0, from); i < past.length; i++) { const v = past[i].loud; if (v > FLOOR) g.lineTo(b - (past.length - i) * 3 + 1, yOf(v) * H); }
        g.stroke();
        const now = past.at(-1), loud = now?.loud ?? -Infinity;
        label(g, loud > -70 ? `Last 3 s ${minus(loud.toFixed(1))} LUFS` : 'Loudness', a + 6, H - 6, '#fff');
        label(g, `${name} ${minus(aim)}`, b - 6, goalY - 5, UP, 'right');
        label(g, `Taken off ${(now?.taken ?? 0).toFixed(1)} dB${b - a > 170 ? `, most ${most.toFixed(1)}` : ''}`, a + 6, 14, TAKEN);
        if (b - a > 210) label(g, `Ceiling ${minus(C0.toFixed(1))} dB`, b - 6, H - 6, TAKEN, 'right');
        // one peak
        const list = curve(), X = NEAR * W, E = END * W, m = middle * W, hi = HIGH * H, lo = LOW * H;
        g.fillStyle = '#ffffff0a'; g.fillRect(X - 6, 0, E - X + 12, H);
        g.fillStyle = LOOK + '1c'; g.fillRect(preX(p().ahead) * W, hi, m - preX(p().ahead) * W, lo - hi);
        g.fillStyle = '#a4a7bd90'; g.fillRect(m - 2, lo, 4, foot - lo); g.fillStyle = TAKEN; g.fillRect(m - 2, hi, 4, lo - hi);
        g.fillStyle = '#ffffff30'; g.fillRect(X, hi, E - X, 1); g.fillRect(X, foot, E - X, 1);
        g.strokeStyle = '#fff'; g.lineWidth = 2.5; g.lineJoin = 'round'; g.beginPath(); for (const [x, v] of list) g.lineTo(x * W, hi + v * (lo - hi)); g.stroke();
        label(g, 'Around a peak', X, 14, INK);
        label(g, 'Before', X, H - 6, DIM); label(g, 'after', E, H - 6, DIM, 'right');
        label(g, p().ahead ? show('ahead') : 'None', clamp((preX(p().ahead) * W + m) / 2 - 2, X + 18, m - 20), foot - 8, LOOK, 'center'); label(g, show('release'), clamp(relX(p().release) * W, m + 26, E - 20), foot - 8, BACK, 'center');
        g.globalAlpha = 1;
      }
    };
  });
}
