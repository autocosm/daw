'use strict';
/* A second screen: the page opened with #stage at the end of its address. It shows the sign or the set list as the DAW that is open on
   another window or device of the same person says (see StageOut.show). The app itself does not start here, so it cannot touch the project. */
DAW.display = () => {
  const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
  let mode = 'pages', stage = null, room = null;
  try { mode = localStorage.getItem('daw-display') === 'sign' ? 'sign' : 'pages'; } catch { /* storage blocked */ }
  const main = el('main', {className: 'screen-main'}), wait = el('p', {className: 'screen-wait'}), note = el('span', {});
  const buttons = [['pages', 'Set list'], ['sign', 'Sign']].map(([v, text]) => el('button', {type: 'button', textContent: text, onclick: () => { mode = v; try { localStorage.setItem('daw-display', v); } catch { /* storage blocked */ } tell(); draw(); }, value: v}));
  const full = el('button', {type: 'button', textContent: 'Full screen', onclick: () => { document.documentElement.requestFullscreen?.().catch(() => { note.textContent = 'Full screen is not allowed here.'; }); awake(); }});
  const bar = el('nav', {}, ...buttons, full, note), page = el('div', {id: 'screen'}, main, bar);
  document.body.replaceChildren(page);
  document.title = 'Stage screen';
  const awake = () => navigator.wakeLock?.request('screen').catch(() => {}); // or a tablet goes dark between songs
  const tell = () => room?.presence({display: mode}).catch(() => {});
  const fit = (box, inner, most) => { // the largest size at which it fits
    const css = getComputedStyle(box), wide = box.clientWidth - parseFloat(css.paddingLeft) - parseFloat(css.paddingRight);
    let lo = 10, hi = most;
    for (let i = 0; i < 9; i++) { const s = (lo + hi) / 2; inner.style.fontSize = s + 'px'; if (inner.scrollWidth <= wide && inner.offsetHeight <= box.clientHeight) lo = s; else hi = s; }
    inner.style.fontSize = lo + 'px';
  };
  const draw = () => {
    for (const b of buttons) b.setAttribute('aria-pressed', b.value === mode);
    page.dataset.mode = mode;
    if (!stage) { wait.textContent = room === false ? 'This screen can’t connect. Open the link in a browser where you are signed in to Claude.' : 'Waiting for the DAW. Keep it open on your computer, signed in to the same Claude account.'; main.replaceChildren(wait); return; }
    if (mode === 'sign') {
      const s = stage.sign, text = el('div', {className: 'screen-sign', textContent: String(s?.text ?? '')});
      text.dataset.how = String(s?.how ?? 'still');
      text.style.color = /^#[0-9a-f]{6}$/i.test(s?.color) ? s.color : '#fff';
      main.replaceChildren(text);
      if (!s) return;
      if (s.how === 'scroll') { text.style.fontSize = main.clientHeight * .5 + 'px'; text.style.animationDuration = Math.max(4, (text.offsetWidth + main.clientWidth) / (main.clientWidth * .35)) + 's'; }
      else fit(main, text, main.clientHeight * .8);
      return;
    }
    const p = stage.page;
    if (!p) { wait.textContent = 'The set list has no pages yet. Write them in the DAW, under Stage, Set list.'; main.replaceChildren(wait); return; }
    const text = el('div', {className: 'screen-text', textContent: String(p.text ?? '')}), box = el('div', {className: 'screen-box'}, text);
    main.replaceChildren(el('header', {}, el('h1', {textContent: String(p.title || 'Untitled')}), el('span', {textContent: `${+p.n} of ${+p.of}`})), box, el('footer', {textContent: p.next ? `Next: ${p.next}` : ''}));
    fit(box, text, 64);
  };
  let was = '';
  const hear = ({peers}) => {
    const from = peers.filter(p => p.isMe && !p.sameTab && p.presence.stage).sort((a, b) => b.updatedAt - a.updatedAt)[0], now = JSON.stringify(from?.presence.stage ?? null);
    if (now === was) return;
    was = now; stage = from?.presence.stage ?? null;
    draw();
  };
  addEventListener('resize', draw);
  document.addEventListener('visibilitychange', () => { if (!document.hidden) awake(); });
  draw(); awake();
  (async () => {
    try { room = await window.claude?.use?.('room') || false; } catch { room = false; }
    if (room) { tell(); room.onPeers(hear, () => { room = false; stage = null; draw(); }); }
    draw();
  })();
};
