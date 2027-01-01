'use strict';
/* The size of the whole interface: text, buttons and pictures together, from 75 to 150%. 100% is body text of 12 px, a notch below the
   13 px that the stylesheets are written in. The choice stays in this browser. Runs in the head, so that nothing shows in the wrong size first.

   It is CSS `zoom` on the body. Inside a zoomed element, offsetWidth and `style.left` count in the page's own pixels, but the browser
   reports the pointer, rectangles and the window in pixels of the screen. So those are turned into the page's pixels here, once, and
   the rest of the code never has to think about the zoom. In CSS, use --vw and --vh for shares of the window; the width and height in
   an @media rule are adjusted here too. */
{
  const KEY = 'daw-zoom', BASE = 12 / 13, STEPS = [75, 80, 85, 90, 95, 100, 105, 110, 120, 130, 140, 150], root = document.documentElement;
  let size = 100, zoom = BASE;

  // ---------- what the browser reports, in the page's pixels
  const patch = (on, name, turn) => {
    const was = on && Object.getOwnPropertyDescriptor(on, name);
    if (was?.get) Object.defineProperty(on, name, {...was, get() { return turn(was.get.call(this)); }});
  };
  const less = v => v / zoom;
  for (const name of ['clientX', 'clientY', 'x', 'y', 'pageX', 'pageY', 'offsetX', 'offsetY']) patch(MouseEvent.prototype, name, less);
  for (const name of ['innerWidth', 'innerHeight']) patch(window, name, less);
  patch(window, 'devicePixelRatio', v => v * zoom); // what canvases are drawn at, so that they stay sharp
  const screenRect = Element.prototype.getBoundingClientRect, at = Document.prototype.elementFromPoint;
  // before Chrome 128 a rectangle was in the element's own pixels already
  if ('currentCSSZoom' in Element.prototype) Element.prototype.getBoundingClientRect = function () {
    const r = screenRect.call(this);
    return new DOMRect(r.x / zoom, r.y / zoom, r.width / zoom, r.height / zoom);
  };
  Document.prototype.elementFromPoint = function (x, y) { return at.call(this, x * zoom, y * zoom); };

  // ---------- setting it
  /* Every @media rule with a width or height in it, and what it said at first. */
  let rules = null;
  const find = list => [...list].flatMap(r => [...(r instanceof CSSMediaRule && /\d+px/.test(r.media.mediaText) ? [[r, r.media.mediaText]] : []), ...(r.cssRules ? find(r.cssRules) : [])]);
  const sheets = () => [...document.styleSheets].flatMap(s => { try { return find(s.cssRules); } catch { return []; } }); // a font's sheet from elsewhere can't be read
  const apply = () => {
    zoom = BASE * size / 100;
    root.style.setProperty('--zoom', zoom);
    rules ??= sheets();
    for (const [rule, text] of rules) rule.media.mediaText = text.replace(/([\d.]+)px/g, (_, n) => `${+(n * zoom).toFixed(2)}px`);
  };
  const read = () => { let v = 0; try { v = +localStorage.getItem(KEY); } catch { /* storage blocked */ } return STEPS.includes(v) ? v : 100; };
  size = read(); apply();

  // ---------- the button and its window
  addEventListener('DOMContentLoaded', () => {
    const button = document.getElementById('zoom'), box = document.getElementById('zoom-box'), [smaller, reset, larger] = box.querySelectorAll('button');
    const show = () => {
      reset.textContent = `${size}%`;
      reset.setAttribute('aria-label', `${size}%, back to 100%`);
      smaller.disabled = size === STEPS[0]; larger.disabled = size === STEPS.at(-1);
    };
    const set = v => {
      if (v === size) return;
      size = v; apply(); show();
      dispatchEvent(new Event('resize')); // pictures are drawn again, sharp at the new size
    };
    const put = v => { set(v); try { localStorage.setItem(KEY, v); } catch { /* it lasts until the window closes */ } };
    const step = by => () => put(STEPS[STEPS.indexOf(size) + by] ?? size);
    smaller.addEventListener('click', step(-1)); larger.addEventListener('click', step(1)); reset.addEventListener('click', () => put(100));
    addEventListener('storage', e => { if (e.key === KEY) set(read()); }); // changed in another window
    // the window keeps its own size and place while it is open, so that + and − stay under the pointer
    box.addEventListener('toggle', e => {
      button.setAttribute('aria-expanded', e.newState === 'open');
      if (e.newState !== 'open') return;
      const r = button.getBoundingClientRect(), k = zoom / BASE;
      box.style.top = `${r.bottom * k + 6}px`;
      box.style.left = `${Math.max(8, Math.min(r.right * k, innerWidth * k - 8) - box.offsetWidth)}px`;
    });
    show();
  });
}
