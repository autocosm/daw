'use strict';
/* Light or dark. The window starts in the mode the computer is in, and follows it until the button is used; from then on
   the choice stays in this browser. There is no third setting (Mike's wish). Runs in the head, so that nothing shows in the wrong mode first.
   The mode is `data-mode` on the root, not `data-theme`, which claude.ai sets for itself around the page. See theme.css. */
{
  const KEY = 'daw-mode', root = document.documentElement, system = matchMedia('(prefers-color-scheme: dark)');
  let chosen = null;
  const read = () => { try { const v = localStorage.getItem(KEY); return v === 'light' || v === 'dark' ? v : null; } catch { return chosen; } };
  const button = () => document.getElementById('mode');
  const show = () => {
    const mode = chosen ?? (system.matches ? 'dark' : 'light');
    button()?.setAttribute('aria-label', `Switch to ${mode === 'dark' ? 'light' : 'dark'} mode`);
    if (root.dataset.mode === mode) return;
    root.dataset.mode = mode;
    // canvases read their colors when they draw, and these two draw only when something changed
    for (const view of [window.DAW?.timeline, window.DAW?.roll]) if (view) view.dirty = true;
  };
  chosen = read(); show();
  system.addEventListener('change', show);
  addEventListener('storage', e => { if (e.key === KEY) { chosen = read(); show(); } }); // changed in another window
  addEventListener('DOMContentLoaded', () => {
    show();
    button()?.addEventListener('click', () => {
      chosen = root.dataset.mode === 'dark' ? 'light' : 'dark';
      try { localStorage.setItem(KEY, chosen); } catch { /* storage blocked: it lasts until the window closes */ }
      show();
    });
  });
}
