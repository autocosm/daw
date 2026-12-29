'use strict';
/* The loudness to aim for: a number from -18 to -8 LUFS, in tenths. The Export window, the goal in Mastering, the Maximizer and the chain presets all use what is here.

   DAW.Goal has the ranges with their names and texts, and reads what was saved. DAW.goalSlider is the slider with the text under it, and DAW.goalButton a button that opens it
   where there is little room. The slider ends at -12 until its … button is clicked: louder than that is for those who mean it. */
{
  const {h, clamp} = DAW, MIN = -18, CALM = -12, MAX = -8, DEF = -14, STEP = 2; // CALM: where it ends at first. STEP: from mark to mark
  /* [where it begins, name, text, look]. A number on a border belongs to the louder one. */
  const RANGES = [
    [-18, 'Natural', 'The widest swing between quiet and loud. For classical, film music and solo instruments. Can sound quieter than other songs on streaming services.', ''],
    [-17, 'Open', 'Quiet parts stay quiet and loud parts loud. For acoustic music, folk and jazz. Apple Music plays at −16.', ''],
    [-15, 'Streaming', 'The usual choice for a release. Spotify, YouTube and Tidal play at −14.', ''],
    [-13, 'Full', 'Denser and more forward, with punch left. For pop, rock and hip-hop. Streaming services turn it down a little.', ''],
    [-11, 'Loud', 'Dense and up front. For DJ sets, CDs and downloads. Streaming services turn it down.', 'warm'],
    [-9, 'Smashed', 'Abandon all dynamics, ye who enter here. Your snare had a family. Streaming services will turn it down, and your mastering engineer will need a moment. If chaos is the point, welcome home.', 'hot']
  ];
  const OLD = {open: -16, stream: -14, loud: -10}; // names that were saved before it was a number
  const minus = s => String(s).replace('-', '−'), tidy = v => Math.round(clamp(v, MIN, MAX) * 10) / 10, rangeOf = v => RANGES.findLast(r => v >= r[0]) ?? RANGES[0];

  const Goal = DAW.Goal = {
    MIN, CALM, MAX, DEF, RANGES,
    /* A goal as it was saved, as a number, or `other` when it is none. */
    clean: (goal, other = DEF) => Number.isFinite(goal) ? tidy(goal) : Object.hasOwn(OLD, goal) ? OLD[goal] : other,
    name: v => rangeOf(v)[1],
    /* 'warm' or 'hot' where it warns, or ''. */
    look: v => rangeOf(v)[3],
    figure: v => minus(v.toFixed(1)),
    /* Such as "Full −12.6". */
    text: v => `${rangeOf(v)[1]} ${minus(+v.toFixed(1))}`,
    /* The most the limiter may take off on the way there, in decibels. Whoever asks for Smashed gets it. */
    most: v => rangeOf(v)[3] === 'hot' ? 24 : 12,
    /* What to say when a song ends up quieter than that. */
    least: v => rangeOf(v)[3] === 'hot' ? 'as loud as the limiter can make it' : 'as loud as it goes without being crushed'
  };

  /* The slider. `get` and `set` are for the goal. `sync()` shows it as it is, and `open()` does so as when it is first seen, without the louder part unless the goal is in it. */
  DAW.goalSlider = (get, set) => {
    const rail = h('div', {className: 'goal-rail'}), now = h('b', {className: 'goal-now', 'aria-hidden': 'true'}), name = h('b'), use = h('p');
    const input = h('input', {type: 'range', min: MIN, step: .1, 'aria-label': 'Loudness in LUFS', oninput: () => { set(tidy(+input.value)); sync(); }});
    const dots = h('span', {'aria-hidden': 'true'}), more = h('button', {type: 'button', 'aria-label': 'Show louder levels', onclick: () => { wide = true; build(); sync(); input.focus(); }}, dots);
    dots.append(h('i'), h('i'), h('i'));
    const el = h('div', {className: 'goal-slider'}, rail, h('div', {className: 'goal-say'}, name, use));
    let wide = false, built = null;
    const end = () => wide ? MAX : CALM, at = v => `${(v - MIN) / (end() - MIN) * 100}%`;
    /* The line in its colors, and the marks. A click on a number goes there. */
    function build() {
      if (built === wide) return;
      built = wide;
      input.max = end();
      const parts = [['', MIN, wide ? -11 : CALM], ...wide ? [['warm', -11, -9], ['hot', -9, MAX]] : []], marks = [];
      for (let v = MIN; v <= end(); v += STEP) {
        const mark = h('button', {type: 'button', className: `goal-mark ${Goal.look(v)}`, tabIndex: -1, 'aria-hidden': 'true', onclick: () => { set(v); sync(); input.focus(); }}, minus(v));
        mark.style.left = at(v); marks.push(mark);
      }
      rail.replaceChildren(...parts.map(([look, a, b]) => {
        const part = h('i', {className: `goal-part ${look}`}), full = h('i');
        part.style.left = at(a); part.style.width = `${(b - a) / (end() - MIN) * 100}%`; part.append(full);
        part.fill = v => { full.style.width = `${clamp((v - a) / (b - a), 0, 1) * 100}%`; };
        return part;
      }), ...marks, now, input, ...wide ? [] : [h('i', {className: 'goal-tail'}), more]);
      el.classList.toggle('few', !wide);
    }
    function sync() {
      const v = get();
      if (v > CALM) wide = true;
      build();
      const [, label, text, look] = rangeOf(v), figure = Goal.figure(v);
      input.value = v; input.setAttribute('aria-valuetext', `${figure} LUFS, ${label}`);
      now.textContent = figure; now.style.left = at(v);
      name.textContent = `${figure} LUFS · ${label}`; use.textContent = text;
      for (const part of rail.querySelectorAll('.goal-part')) part.fill(v);
      el.classList.toggle('warm', look === 'warm'); el.classList.toggle('hot', look === 'hot');
    }
    el.sync = sync;
    el.open = () => { wide = false; sync(); };
    el.open();
    return el;
  };

  /* A button with the goal on it, which opens the slider beside it. */
  DAW.goalButton = (get, set) => {
    const figure = h('b'), name = h('span'), button = h('button', {type: 'button', className: 'goal-button', 'aria-haspopup': 'dialog', 'aria-expanded': false}, figure, name);
    let box = null, slider = null;
    const shown = () => !!box?.matches(':popover-open');
    function place() {
      const r = button.getBoundingClientRect(), W = box.offsetWidth, H = box.offsetHeight, below = r.bottom + 6;
      box.style.left = `${clamp(r.right - W, 8, Math.max(8, innerWidth - W - 8))}px`;
      box.style.top = `${below + H <= innerHeight - 8 ? below : Math.max(8, r.top - H - 6)}px`;
    }
    button.onclick = () => {
      if (!box) {
        slider = DAW.goalSlider(get, v => { set(v); button.sync(); });
        box = h('div', {className: 'goal-box', popover: 'auto', role: 'dialog', 'aria-label': 'Loudness goal'}, slider);
        box.addEventListener('keydown', e => { if (e.key !== 'Escape' && !(e.code === 'Space' && e.target.type === 'range') && !e.metaKey && !e.ctrlKey) e.stopPropagation(); }); // Space still plays
        box.addEventListener('toggle', e => { button.setAttribute('aria-expanded', e.newState === 'open'); if (e.newState === 'open') addEventListener('resize', place); else { removeEventListener('resize', place); if (!button.isConnected) { box.remove(); box = null; } } });
      }
      const home = button.closest('dialog') ?? document.body; // outside an open window nothing can be clicked
      if (box.parentNode !== home) home.append(box);
      slider.open(); box.togglePopover(true); place();
      slider.querySelector('input').focus({preventScroll: true});
    };
    button.sync = () => {
      const v = get(), look = Goal.look(v);
      if (button.was === v) return;
      button.was = v;
      figure.textContent = Goal.figure(v); name.textContent = Goal.name(v);
      button.setAttribute('aria-label', `Goal: ${Goal.figure(v)} LUFS, ${Goal.name(v)}`);
      button.classList.toggle('warm', look === 'warm'); button.classList.toggle('hot', look === 'hot');
      if (shown()) slider.sync();
    };
    /* For whoever takes the button away. */
    button.close = () => { if (shown()) box.hidePopover(); box?.remove(); box = null; };
    button.sync();
    return button;
  };
}
