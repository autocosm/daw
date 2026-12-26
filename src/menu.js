'use strict';
/* Right-click menus. DAW.menu(event, items) opens one at the pointer. An item is one of:
     {text, key, run, off, on}   a command: `key` is its shortcut, `off` grays it out, and `on` ticks it or not. With `icon` it has a
                                 picture, and `letter` is a key that chooses it while the menu is open
     {colors: now, pick(color)}  the color matrix
     '-'                         a line, dropped where it would be first, last or doubled
   Anything falsy is left out, so a menu can be written as one list with conditions in it.
   One click with the right button opens a menu, and it stays until a click chooses from it or lands outside, or until Escape. It looks
   after that by itself, because an automatic popover that opens on a right-click is closed by the older Chromes as soon as the button is let go of. */
{
  const {h} = DAW, MAC = /Mac/.test(navigator.platform);
  /* Whether a press asks for a menu: the right button, or on a Mac also Control and a click. */
  DAW.forMenu = e => e.button === 2 || (MAC && e.ctrlKey && !e.button);
  /* Whether a press adds to a selection: Command on a Mac, Control elsewhere. */
  DAW.adds = e => e.metaKey || (e.ctrlKey && !MAC);
  /* The kind of computer, for the few words that depend on it: 'mac', 'windows' or ''. */
  DAW.system = MAC ? 'mac' : /Win/.test(navigator.platform) ? 'windows' : '';
  /* A text with shortcuts in it, written with a Mac's signs, in the words of the keyboard at hand. */
  const keys = DAW.keys = text => MAC ? text : text.replace('⇧⌘', 'Ctrl+Shift+').replace('⇧', 'Shift+').replace('⌘', 'Ctrl+').replace('⌫', 'Delete');
  let box = null, back = null, stray = false; // stray: this press has closed a menu, and does nothing else

  const shown = () => !!box?.matches(':popover-open'), shut = () => { if (shown()) box.hidePopover(); };
  /* A press outside the menu closes it. With the left button that is all it does; the right one may open the next menu. */
  addEventListener('pointerdown', e => {
    stray = false;
    if (!shown() || box.contains(e.target)) return;
    shut();
    if (e.button || e.ctrlKey && MAC) return;
    stray = true;
    e.preventDefault(); e.stopImmediatePropagation();
  }, true);
  for (const n of ['pointerup', 'mousedown', 'mouseup', 'click']) addEventListener(n, e => {
    if (!stray || !e.isTrusted) return;
    e.preventDefault(); e.stopImmediatePropagation();
    if (n === 'pointerup') setTimeout(() => { stray = false; }, 30); // its click comes first
  }, true);
  addEventListener('wheel', e => { if (shown() && !box.contains(e.target)) shut(); }, {capture: true, passive: true});
  for (const n of ['blur', 'resize']) addEventListener(n, e => { if (e.target === window) shut(); });
  DAW.menu = (e, items, label = 'Commands') => {
    e.preventDefault(); e.stopPropagation();
    shut();
    if (!box) {
      box = h('div', {className: 'menu', role: 'menu', popover: 'manual', tabIndex: -1});
      document.body.append(box);
      box.addEventListener('contextmenu', x => x.preventDefault());
      box.addEventListener('keydown', x => {
        x.stopPropagation(); // the rest of the app does not hear keys meant for the menu
        if (x.key === 'Escape') { x.preventDefault(); shut(); return; }
        const quick = !x.metaKey && !x.ctrlKey && !x.altKey && [...box.querySelectorAll('.command[data-letter]:not(:disabled)')].find(b => b.dataset.letter === x.key.toUpperCase());
        if (quick) { x.preventDefault(); quick.click(); return; }
        const list = [...box.querySelectorAll('.command:not(:disabled),.swatches [tabindex="0"]')], at = list.indexOf(document.activeElement);
        const to = {ArrowDown: at + 1, ArrowUp: at < 0 ? list.length - 1 : at - 1, Home: 0, End: list.length - 1}[x.key];
        if (to !== undefined) { x.preventDefault(); list.at(to % list.length)?.focus(); }
        if (x.key === 'Tab') x.preventDefault();
      });
      box.addEventListener('toggle', x => { if (x.newState === 'closed' && back?.isConnected && (box.contains(document.activeElement) || document.activeElement === document.body)) back.focus({preventScroll: true}); });
    }
    const list = items.filter(Boolean).filter((x, i, all) => x !== '-' || (i && i < all.length - 1 && all[i - 1] !== '-'));
    const act = run => () => { shut(); run(); };
    box.setAttribute('aria-label', label);
    box.replaceChildren(...list.map(x => x === '-' ? h('hr') : 'colors' in x ? DAW.swatches(x.colors, c => { shut(); x.pick(c); })
      : h('button', {type: 'button', className: 'command', role: x.on === undefined ? 'menuitem' : 'menuitemcheckbox', disabled: !!x.off, onclick: act(x.run), ...x.letter && {'data-letter': x.letter}, ...(x.on === undefined ? {} : {'aria-checked': x.on})},
        x.icon ? DAW.icon(x.icon) : null, h('span', {}, x.text), x.key || x.letter ? h('kbd', {}, x.key ? keys(x.key) : x.letter) : null)));
    back = document.activeElement;
    box.showPopover();
    let {clientX: x, clientY: y} = e;
    if (!x && !y) { const r = e.target.getBoundingClientRect(); x = r.left + 12; y = r.top + 12; } // asked for from the keyboard
    const {offsetWidth: w, offsetHeight: high} = box;
    box.style.left = Math.max(4, Math.min(x + 2, innerWidth - w - 4)) + 'px';
    box.style.top = Math.max(4, y + high + 4 > innerHeight ? Math.min(y, innerHeight - 4) - high : y) + 'px';
    box.focus({preventScroll: true});
  };
}
