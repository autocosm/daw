'use strict';
/* Which Claude account the DAW uses: a round button in the header, and the window it opens.

   A page always runs as the account that is signed in to claude.ai in this browser. It can ask who that is (the `user` capability),
   but has no way to sign in or out, so "Switch account" leads to claude.ai. Names and addresses are only shown, never stored. */
DAW.accountView = () => {
  const {h} = DAW, $ = id => document.getElementById(id), box = $('account'), open = $('account-open');
  let user = null, me = null, known = false, shown = null;
  /* A picture, or the first letter while there is none. */
  const face = size => {
    const f = h('span', {className: 'face', ariaHidden: 'true'}), letter = (me?.name || me?.email || '').trim()[0]?.toUpperCase();
    f.style.width = f.style.height = `${size}px`;
    if (/^#[0-9a-f]{3,8}$/i.test(me?.color ?? '')) f.style.background = me.color;
    f.textContent = letter ?? '?';
    if (/^(https:\/\/|data:image\/)/.test(me?.avatarUrl ?? '')) { const i = h('img', {alt: '', src: me.avatarUrl}); i.onload = () => f.replaceChildren(i); }
    return f;
  };
  const title = () => me ? me.name || me.email || 'Signed in to Claude' : known ? 'Not signed in to Claude' : 'Looking up your account…';
  const draw = () => {
    open.replaceChildren(face(24));
    open.setAttribute('aria-label', `Claude account: ${title()}`);
    $('account-who').replaceChildren(face(40), h('div', {}, h('b', {}, title()), h('p', {}, me ? me.name && me.email ? me.email : me.email ? '' : 'Claude did not share the email address.' : known ? 'Open the DAW from claude.ai while you are signed in there.' : '')));
    $('song-who').replaceChildren(face(20), h('span', {}, me ? me.email && me.name ? `${me.name}, ${me.email}` : title() : title()));
  };
  const look = async () => {
    try { user ??= await window.claude?.use?.('user') ?? null; const m = await user?.me(); me = m?.id ? m : null; } catch { me = null; }
    known = true;
    const now = JSON.stringify([me?.id, me?.name, me?.email, me?.avatarUrl]);
    if (now !== shown) { shown = now; draw(); }
  };
  open.onclick = $('song-account').onclick = () => { box.showModal(); look(); };
  draw(); look();
  addEventListener('focus', look); // back from claude.ai, perhaps as someone else
  return {look};
};
