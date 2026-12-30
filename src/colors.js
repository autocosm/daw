'use strict';
/* Track colors: 18 hues by 4 lightnesses, laid out in OKLCH so that every hue in a row looks equally light.
   A color is one number, 18 x row + hue, saved with its channel. New channels take the hues in turn, see project.js.
   Buses take the hues of the darkest row in turn. Effects buses and the master are gray. */
{
  const HUES = 18, INK = '#17161c';
  const NAMES = ['Red', 'Orange', 'Amber', 'Gold', 'Yellow', 'Lime', 'Green', 'Emerald', 'Teal', 'Cyan', 'Sky', 'Azure', 'Blue', 'Indigo', 'Violet', 'Purple', 'Magenta', 'Pink'];
  /* L, and the strongest chroma to use: less where the screen cannot show it. */
  const ROWS = [['Light', .87, .1], ['Bright', .76, .15], ['Medium', .64, .18], ['Dark', .49, .18]];
  const ORDER = [1, 2, 0, 3]; // the rows that new channels go through, one round of the hues in each

  const linear = (L, C, H) => {
    const a = C * Math.cos(H * Math.PI / 180), b = C * Math.sin(H * Math.PI / 180);
    const l = (L + .3963377774 * a + .2158037573 * b) ** 3, m = (L - .1055613458 * a - .0638541728 * b) ** 3, s = (L - .0894841775 * a - 1.291485548 * b) ** 3;
    return [4.0767416621 * l - 3.3077115913 * m + .2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - .3413193965 * s, -.0041960863 * l - .7034186147 * m + 1.7076147010 * s];
  };
  /* The color as #rrggbb, with as much of the chroma as fits in sRGB. */
  const oklch = (L, C, H) => {
    let lo = 0, hi = C;
    const fits = c => linear(L, c, H).every(v => v > -.0005 && v < 1.0005);
    if (fits(C)) lo = C; else for (let i = 0; i < 20; i++) { const c = (lo + hi) / 2; if (fits(c)) lo = c; else hi = c; }
    return '#' + linear(L, lo, H).map(v => { v = Math.min(1, Math.max(0, v)); return Math.round(255 * (v <= .0031308 ? 12.92 * v : 1.055 * v ** (1 / 2.4) - .055)).toString(16).padStart(2, '0'); }).join('');
  };
  const PALETTE = ROWS.flatMap(([, L, C]) => NAMES.map((_, i) => oklch(L, C, 25 + 20 * i)));

  /* The color of the nth new channel. */
  DAW.nthColor = n => ORDER[Math.floor(n / HUES) % ORDER.length] * HUES + n % HUES;
  /* The color of the nth new bus, always from the dark row. */
  DAW.busColor = n => 3 * HUES + n % HUES;
  DAW.isColor = v => Number.isInteger(v) && v >= 0 && v < PALETTE.length;
  DAW.colorName = v => `${NAMES[v % HUES]}, ${ROWS[Math.floor(v / HUES)][0].toLowerCase()}`;
  /* The color of the nth drum of a machine that has the color `v`: all from the light row, one hue after the other, from the machine's own on. */
  DAW.drumColor = (v = 0, n) => (v + n) % HUES;
  const BUS = '#5b5e69', MASTER = '#c3c6d1';
  DAW.paint = s => PALETTE[s.color] ?? (s.type === 'bus' ? BUS : MASTER);
  /* Whether it is a bus without a color, as effects buses are. */
  const plain = s => s.type === 'bus' && !DAW.isColor(s.color);
  /* The same on the dark ground of the Field and the EQ, where the gray of an effects bus would sink. */
  DAW.glow = s => plain(s) ? '#a3a6b3' : DAW.paint(s);
  /* What to write with on a strip's paint. */
  DAW.inkOn = s => plain(s) || s.color >= 3 * HUES ? '#fff' : INK;
  /* Paints an element, and everything in it, in a strip's color. Effects buses and the master get theirs from the styles, where `data-dyed` tells them apart. */
  DAW.tint = (el, s) => {
    const own = PALETTE[s?.color], dark = own && DAW.inkOn(s) !== INK;
    el.toggleAttribute('data-dyed', !!own);
    for (const [key, v] of [['--paint', own], ['--on', own && (dark ? '#fff' : INK)], ['--off', own && (dark ? INK : '#fff')], ['--well', own && (dark ? '#17161c4d' : '#ffffff59')]]) if (v) el.style.setProperty(key, v); else el.style.removeProperty(key);
  };

  /* On a track with several instruments, each one's notes have their own ink. Past eight they repeat. */
  const TURNS = [25, 258, 155, 300, 62, 210, 345];
  const inks = (first, L, C) => [first, ...TURNS.map(H => oklch(L, C, H))], DEEP = inks(INK, .4, .16), DEEPER = inks(INK, .33, .14), PALE = inks('#fff', .88, .11);
  DAW.partInk = (i, s) => { const row = Math.floor((s?.color ?? 0) / HUES), set = row === 3 ? PALE : row === 2 ? DEEPER : DEEP; return set[i % set.length]; };

  /* The matrix to choose from: hues across, lightnesses down. The arrow keys move through it. */
  DAW.swatches = (now, pick) => {
    const cells = PALETTE.map((hex, i) => {
      const b = DAW.h('button', {type: 'button', role: 'radio', 'aria-label': DAW.colorName(i), 'aria-checked': i === now, tabIndex: i === (now ?? 0) ? 0 : -1, onclick: () => pick(i)});
      b.style.background = hex;
      return b;
    });
    return DAW.h('div', {className: 'swatches', role: 'radiogroup', 'aria-label': 'Track color', onkeydown: e => {
      const by = {ArrowRight: 1, ArrowLeft: -1, ArrowDown: HUES, ArrowUp: -HUES}[e.key], at = cells.indexOf(document.activeElement);
      if (!by || at < 0 || !cells[at + by]) return;
      e.preventDefault(); e.stopPropagation();
      cells[at + by].focus();
    }}, cells);
  };
}
