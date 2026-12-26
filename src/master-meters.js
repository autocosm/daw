'use strict';
/* The meters beside the editor in Mastering: the goal, how loud the whole song is, and what is going on right now. They show the finished master, also while Before is heard, but what goes on right now is the reference while that is.
   The numbers for the whole song are worked out in the background after a change (see Mastering.measure); until then the old ones are dimmed. */
{
  const {h, clamp} = DAW, minus = (v, n = 1) => (Math.abs(v) < .5 / 10 ** n ? 0 : v).toFixed(n).replace('-', '−'), GOOD = '#8fe3a4', WARM = '#ffb35c', HOT = '#ff6b6b', INK = '#c9c7d4', COOL = '#8fd3f0';
  const FLOOR = -42, dB = x => 20 * Math.log10(Math.max(x, 1e-6));

  DAW.masterMeters = ({mastering, say}) => {
    const goal = h('select', {'aria-label': 'Goal', onchange: () => { goal.blur(); mastering.goal = goal.value; }}, DAW.GOALS.map(([id, name, lufs]) => h('option', {value: id}, `${name} ${minus(lufs, 0)}`)));
    const whole = h('b'), state = h('span', {className: 'state', role: 'status'}), canvas = h('canvas', {role: 'img', 'aria-label': 'Level of both sides, loudness against the goal, and how the sound is spread between left and right'});
    const row = name => { const value = h('dd'); return {value, el: h('div', {}, h('dt', {}, name), value)}; }, rows = {last: row('Last 3 seconds'), peak: row('True peak'), range: row('Range'), mono: row('Mono match'), limiter: row('Limiter')};
    const advice = h('p');
    const el = h('aside', {className: 'm-meters', 'aria-label': 'Loudness'}, h('label', {className: 'm-goal'}, 'Goal', goal), h('div', {className: 'm-whole'}, h('span', {}, 'Whole song'), h('div', {}, whole, h('small', {}, 'LUFS')), state), canvas, h('dl', {}, Object.values(rows).map(r => r.el)), advice);
    const put = (node, text) => { if (node.textContent !== text) node.textContent = text; };
    let ear = null, told = 0, mono = [0, 0, 0], levels = [FLOOR, FLOOR], dots = [], most = 0, wake = 0, other = false; // `other`: it listens to the reference

    /* The numbers for the whole song, with the master volume in them. */
    const total = () => { const {stats} = mastering; if (!stats) return null; const add = stats.fixed ? dB(mastering.desk.project.volume || 1e-6) : 0; return {...stats, lufs: stats.lufs + add, peakDb: dB(stats.peak) + add}; };
    /* What Spotify does with a song this loud: it plays everything at -14, and turns quiet songs up only as far as their peaks leave 1 dB. */
    function verdict({lufs, peakDb}) {
      const off = -14 - lufs, up = Math.min(off, -1 - peakDb);
      if (off < -.5) return `Spotify turns this song down by ${(-off).toFixed(1)} dB.${lufs > -13.5 && peakDb > -1.95 ? ' It advises peaks below −2 dB for masters this loud.' : ''}`;
      if (off <= .5) return 'Spotify leaves this song as loud as it is.';
      return up > .2 ? `Spotify turns this song up by ${up.toFixed(1)} dB.` : 'Spotify would turn this song up, but its peaks leave no room.';
    }
    function sync() {
      if (ear && other !== (mastering.hears === 'reference')) { open(); return; }
      goal.value = mastering.goal;
      const t = total(), {making, stale} = mastering, playing = mastering.desk?.transport.playing;
      el.classList.toggle('stale', !!t && stale); el.classList.toggle('empty', !t);
      if (!t) { put(whole, '–'); put(rows.peak.value, '–'); put(rows.range.value, '–'); put(advice, ''); }
      else {
        const quiet = !Number.isFinite(t.lufs);
        put(whole, quiet ? '−∞' : minus(t.lufs)); put(rows.peak.value, `${minus(t.peakDb)} dB`); put(rows.range.value, `${t.range.toFixed(1)} LU`);
        rows.peak.value.classList.toggle('hot', t.peakDb > .05);
        put(advice, quiet ? 'The song is silent.' : t.peakDb > .05 ? `Peaks go ${t.peakDb.toFixed(1)} dB over the limit and would distort. ${t.limited ? 'Turn the master volume down.' : 'Add the Maximizer to catch them.'}` : verdict(t));
      }
      if (stale) put(state, making ? making.part ? `Measuring, ${Math.round(making.part * 100)}%` : playing ? 'Measures when it stops' : 'Measuring' : 'Measuring');
      else if (t) { const [, , aim] = DAW.GOALS.find(([id]) => id === mastering.goal), off = t.lufs - aim; put(state, !Number.isFinite(off) ? '' : Math.abs(off) < .15 ? 'On the goal' : `${Math.abs(off).toFixed(1)} LU ${off > 0 ? 'over' : 'under'} the goal`); }
    }
    function open() { close(); const {desk} = mastering; other = mastering.hears === 'reference'; ear = new DAW.Ear(desk.ctx, other ? mastering.reference.out : desk.chain.tap); mono = [0, 0, 0]; levels = [FLOOR, FLOOR]; dots = []; most = 0; sync(); }
    function close() { ear?.close(); ear = null; }
    function frame() {
      if (!ear || !el.offsetParent) return;
      const {n, peak, left, right} = ear.read(), {desk} = mastering, last = desk.chain.effects.at(-1), loud = last?.same ? last.params.gain : 0, add = other ? 0 : dB(desk.engine.master.gain.value) + loud, k = 10 ** (add / 20), {playing} = desk.transport; // Same loudness is only for the ears
      if (n) {
        const keep = Math.exp(-n / desk.ctx.sampleRate / .8);
        let xy = 0, xx = 0, yy = 0;
        for (let i = left.length - n; i < left.length; i += 2) { const a = left[i], b = right[i]; xy += a * b; xx += a * a; yy += b * b; }
        mono = [mono[0] * keep + xy, mono[1] * keep + xx, mono[2] * keep + yy];
        levels = levels.map((v, c) => Math.max(dB(peak[c]) + add, v - n / desk.ctx.sampleRate * 24, FLOOR));
        const step = Math.max(1, Math.floor(n / 12));
        for (let i = left.length - n; i < left.length; i += step) dots.push([(right[i] - left[i]) * Math.SQRT1_2 * k, (left[i] + right[i]) * Math.SQRT1_2 * k]);
        dots = dots.slice(-260);
      }
      const off = last?.constructor.last && last.on ? last.now(.05)[0] : 0;
      most = playing ? Math.max(off, most * .985) : 0;
      const three = ear.loudness() + add, now = performance.now();
      if (now - told > 120) {
        told = now;
        put(rows.last.value, playing && Number.isFinite(three) && three > -70 ? `${minus(three)}` : '–');
        put(rows.mono.value, playing && mono[1] * mono[2] > 1e-10 ? minus(mono[0] / Math.sqrt(mono[1] * mono[2]), 2) : playing && mono[1] + mono[2] > 1e-6 ? '0.00' : '–');
        put(rows.limiter.value, other ? '–' : !last?.constructor.last ? 'None' : !last.on ? 'Off' : `${most > .05 ? '−' : ''}${most.toFixed(1)} dB`);
        if (!playing && now - wake > 1000) { wake = now; if (!n) dots = []; }
      }
      draw(three, playing);
    }
    function draw(three, playing) {
      const r = devicePixelRatio, W = canvas.clientWidth, H = canvas.clientHeight, g = canvas.getContext('2d'), [, , aim] = DAW.GOALS.find(([id]) => id === mastering.goal);
      if (canvas.width !== Math.round(W * r) || canvas.height !== Math.round(H * r)) { canvas.width = Math.round(W * r); canvas.height = Math.round(H * r); }
      g.setTransform(r, 0, 0, r, 0, 0); g.clearRect(0, 0, W, H);
      const top = 4, foot = H - 14, y = v => foot - clamp((v - FLOOR) / (3 - FLOOR), 0, 1) * (foot - top), bar = (x, w, v, color, name) => { g.fillStyle = '#ffffff1a'; g.fillRect(x, top, w, foot - top); g.fillStyle = color; g.fillRect(x, y(v), w, foot - y(v)); g.fillStyle = INK; g.font = `600 10.5px ${DAW.FONT}`; g.textAlign = 'center'; g.fillText(name, x + w / 2, H - 2); };
      levels.forEach((v, c) => { bar(c * 13, 10, v, '#a4a7bd', 'LR'[c]); if (v > 0) { g.fillStyle = HOT; g.fillRect(c * 13, y(v), 10, y(0) - y(v)); } });
      bar(31, 26, playing && Number.isFinite(three) ? Math.max(FLOOR, three) : FLOOR, three > aim + .5 ? WARM : GOOD, 'LUFS');
      const line = Math.round(y(aim)) + .5;
      g.strokeStyle = '#fff'; g.lineWidth = 1.5; g.beginPath(); g.moveTo(29, line); g.lineTo(63, line); g.stroke(); g.textAlign = 'left'; g.fillStyle = '#fff'; g.fillText(minus(aim, 0), 66, line + 4);
      // left and right as a cloud: upright is mono, lying down is out of phase
      const R = Math.min((foot - top) / 2, (W - 100) / 2), cx = W - R - 1, cy = (top + foot) / 2;
      g.strokeStyle = '#ffffff30'; g.lineWidth = 1; g.beginPath(); g.moveTo(cx - R, cy); g.lineTo(cx + R, cy); g.moveTo(cx, cy - R); g.lineTo(cx, cy + R); g.stroke();
      g.fillStyle = COOL;
      dots.forEach(([a, b], i) => { g.globalAlpha = .15 + .75 * i / dots.length; g.fillRect(cx + clamp(a, -1, 1) * R - .75, cy - clamp(b, -1, 1) * R - .75, 1.5, 1.5); });
      g.globalAlpha = 1;
    }
    return {el, open, close, sync, frame};
  };
}
