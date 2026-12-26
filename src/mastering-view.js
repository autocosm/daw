'use strict';
/* The Mastering view (see mastering.js for what it does): the window that makes the bounce, the song as one wave with its ruler and loop,
   the chain as a row of tiles, and the editor of the chosen effect below, the same one as in the mix.
   It covers everything under the header, whose buttons work on the bounce meanwhile. */
{
  const {h, clamp} = DAW, $ = id => document.getElementById(id);
  const INK = '#c9c7d4', BRIGHT = '#fff', HUES = ['#ff8f7a', '#ffc24d', '#a5e36a', '#55dcc7', '#8fb8ff', '#e09bff']; // the bands' own colors, as in the Multiband's picture
  const minus = s => String(s).replace('-', '−'), dB = v => { const x = +v.toFixed(1); return `${x > 0 ? '+' : ''}${x ? minus(x.toFixed(1)) : 0} dB`; }, listed = list => new Intl.ListFormat('en').format(list);
  const clock = {format: at => new Intl.DateTimeFormat('en', {timeStyle: 'short'}).format(at).replace(/\s/, '\u00a0')}, day = new Intl.DateTimeFormat('en', {month: 'short', day: 'numeric'});
  const when = at => new Date(at).toDateString() === new Date().toDateString() ? `today, ${clock.format(at)}` : `${day.format(at)}, ${clock.format(at)}`;

  // ---------- the pictures on the tiles, 0 to 1 across and up
  const line = (g, W, H, fn, color = BRIGHT, width = 2) => { g.strokeStyle = color; g.lineWidth = width; g.beginPath(); for (let i = 0; i <= 48; i++) g.lineTo(i / 48 * W, H - clamp(fn(i / 48), 0, 1) * H); g.stroke(); };
  const bars = (g, W, H, list, color = BRIGHT) => { const w = W / list.length; g.fillStyle = color; list.forEach((v, i) => g.fillRect(i * w, H - v * H, Math.max(1.5, w * .55), Math.max(1, v * H))); };
  const HZ = x => 20 * 1000 ** x, X = f => Math.log(f / 20) / Math.log(1000), level = (db, reach) => .5 + db / reach / 2;
  const wave = (g, W, H, turns, depth = () => 1, ...a) => line(g, W, H, x => .5 + .42 * depth(x) * Math.sin(x * turns * 2 * Math.PI), ...a);
  const rest = (g, W, H) => { g.fillStyle = '#ffffff2e'; g.fillRect(0, H / 2, W, 1); };
  const GLYPHS = {
    eq: (g, W, H, e) => { rest(g, W, H); line(g, W, H, x => level(e.totalDb(HZ(x)), 14)); },
    graphic: (g, W, H, e) => { rest(g, W, H); const at = e.answer(); line(g, W, H, x => level(at(HZ(x)), 14)); },
    multiband: (g, W, H, e) => {
      const p = e.params, C = e.constructor;
      rest(g, W, H);
      for (const n of C.has(p)) { const [a, b] = C.ends(p, n), x = X(a) * W, now = p['gain' + n] + e.moving(n), y = level(now, 14); g.globalAlpha = p['on' + n] === 'on' ? .85 : .3; g.fillStyle = HUES[n - 1]; g.fillRect(x + 1, H * (1 - y), Math.max(2, X(b) * W - x - 2), H * y); }
      g.globalAlpha = 1;
    },
    compressor: (g, W, H, e) => { const f = e.curve(), S = Math.min(W, H * 1.5); line(g, S, H, x => x, '#ffffff40', 1); line(g, S, H, x => 1 + f(x * 42 - 42) / 42); },
    saturation: (g, W, H, e) => { const {kind, drive} = e.params, f = e.constructor.curve(kind, drive), k = e.constructor.balance(kind, drive), most = Math.max(...[-1, -.5, .5, 1].map(x => Math.abs(f(x) * k)), .01), S = Math.min(W, H * 1.7); line(g, S, H, x => x, '#ffffff40', 1); line(g, S, H, x => .5 + .47 * f(x * 2 - 1) * k / most); },
    distortion: (g, W, H, e) => wave(g, W, H, 2, x => Math.min(1, .86 / Math.max(.3, Math.abs(Math.sin(x * 4 * Math.PI))))),
    gain: (g, W, H, e) => { rest(g, W, H); const y = level(e.params.gain, 24); g.fillStyle = BRIGHT; g.fillRect(0, H * (1 - y) - 1, W * .5, 3); },
    width: (g, W, H, e) => { // the bands beside each other, as tall as they are wide
      const p = e.params, C = e.constructor, all = C.has(p);
      for (const n of all) { const [a, b] = C.ends(p, n), d = C.does(p, n), x = n === 1 ? 0 : X(a) * W, w = (n === all.length ? W : X(b) * W) - x - 1.5, c = H * (.5 + d.pan * .3), tall = Math.max(1, clamp((d.width + d.spread * .5) / 2, 0, 1) * H / 2); g.globalAlpha = p['on' + n] === 'on' ? .85 : .3; g.fillStyle = HUES[n - 1]; g.fillRect(x, c - tall, w, tall * 2); }
      g.globalAlpha = 1; g.fillStyle = '#ffffff70'; g.fillRect(0, H / 2 - .5, W, 1);
    },
    phase: (g, W, H) => { wave(g, W, H, 1.5, undefined, '#ffffff60'); line(g, W, H, x => .5 + .42 * Math.sin(x * 3 * Math.PI - 1.1)); },
    reverb: (g, W, H, e) => bars(g, W, H, Array.from({length: 22}, (_, i) => Math.exp(-i / (4 + 3 * e.params.decay)))),
    space: (g, W, H, e) => bars(g, W, H, Array.from({length: 22}, (_, i) => Math.exp(-i / (4 + 2.4 * e.params.decay)))),
    delay: (g, W, H) => bars(g, W, H, [1, .7, .49, .34, .24, .17]),
    ring: (g, W, H) => wave(g, W, H, 9, x => Math.sin(x * 2 * Math.PI)),
    rotary: (g, W, H) => wave(g, W, H, 7, x => .45 + .5 * Math.sin(x * 3 * Math.PI) ** 2),
    maximizer: (g, W, H, e) => { // the song cut off at the ceiling
      const top = .2, list = [.5, .8, 1.15, .7, .95, 1.3, .6, .85, 1.1, .75, 1.25, .65, .9, 1.2, .7, .55], w = W / list.length, up = (e.params.gain + 12) / 36;
      list.forEach((v, i) => { const x = (v * (.55 + up * .75)), y = Math.min(x, 1 - top), X = i * w; g.fillStyle = '#a4a7bd'; g.fillRect(X, H * (1 - y), w * .6, H * y); if (x > y) { g.fillStyle = '#ffb35c'; g.fillRect(X, Math.max(0, H * (1 - x)), w * .6, H * Math.min(x - y, top)); } });
      g.fillStyle = '#ffb35c'; g.fillRect(0, H * top, W, 1.5);
    }
  };
  for (const type of ['phaser', 'flanger', 'chorus']) GLYPHS[type] = (g, W, H) => { wave(g, W, H, 2); wave(g, W, H, 2.3, undefined, '#ffffff60'); };
  /* What an effect does right now, in a few letters. */
  const doing = (e, playing) => {
    if (!e.on) return 'Off';
    const {type} = e.constructor;
    if (type !== 'gain' && !playing) return ''; // nothing comes through
    if (type === 'width') return e.mono ? 'Mono' : e.listening ? `Band ${e.listening}` : '';
    if (type === 'compressor' || type === 'maximizer') return dB(Math.min(0, e.reduction));
    if (type === 'multiband') { const all = e.constructor.has(e.params).map(n => e.moving(n)); return dB(all.reduce((a, v) => Math.abs(v) > Math.abs(a) ? v : a, 0)); }
    return type === 'gain' ? dB(e.params.gain) : '';
  };

  /* host: {project, mastering, say, answer(dialog), snapping(), went(on), buttons(), cancel()}. `went` is called after a switch, `buttons` when undo or
     play may have changed, and `cancel` lets go of keys that are held. */
  DAW.masteringView = host => {
    const {mastering, project, say} = host, el = $('mastering'), box = $('bounce');
    const chain = () => mastering.stems.find(c => c.id === strip) ?? mastering.desk.chain, board = () => mastering.desk.project, transport = () => mastering.desk.transport;
    let strip = '', chosen = '', open = null, touched = {key: '', at: 0}, dirty = true, synced = 0;

    // ---------- the window that makes the bounce
    let printed = false, again = false, many = false, shares = {}; // `shares`: the id of a strip -> the id of the strip whose stem it goes into, or 'other'
    const [pick, repick] = ['Move to Mastering', 'Leave out'].map(text => DAW.choice({id: 'printed', label: 'Master effects', group: 'Bounce', options: [[false, text], [true, 'Keep in the bounce']]}, () => printed, v => { printed = v; explain(); })); // the first time, and later
    const {MOST} = mastering.constructor, files = DAW.choice({id: 'files', label: 'Bounce to', group: 'Bounce', options: [['one', 'One file'], ['stems', 'Stems']]}, () => many ? 'stems' : 'one', v => { many = v === 'stems'; explain(); }), table = h('ul', {id: 'bounce-stems'});
    $('bounce-options').append(files, table, pick, repick);
    /* About how much each strip can be heard, to tell which could share a stem: how long there is sound on it, by its level. */
    const weight = s => { const own = s.clips ? s.clips.concat(s.tape ?? []).reduce((sum, k) => sum + (k.length ?? 0), 0) : s.comers.reduce((sum, x) => sum + weight(x), 0); return own * DAW.gainOf(s.strip.volume) * (s.strip.mute ? 0 : 1); };
    const own = s => (shares[s.id] ?? s.id) === s.id;
    /* What the stems are now: [{id, name, strips, color}]. */
    function plan() {
      const groups = new Map();
      for (const s of mastering.tops) { const to = shares[s.id] ?? s.id; if (!groups.has(to)) groups.set(to, []); groups.get(to).push(s); }
      return [...groups].map(([id, list]) => ({id, strips: list.map(s => s.id), color: list.length === 1 || id !== 'other' ? list.find(s => s.id === id)?.color ?? null : null,
        name: id === 'other' ? 'Other' : list.length === 1 ? list[0].name : list.length === 2 ? `${list[0].name} + ${list[1].name}` : `${list.find(s => s.id === id)?.name ?? list[0].name} + ${list.length - 1}`}));
    }
    /* A stem for each strip, and one for the quietest together when there are more than fit. What was chosen before stays. */
    function share() {
      const {tops} = mastering, ids = new Set(tops.map(s => s.id)), had = project.mastering?.bounce.stems;
      shares = {};
      for (const {id, strips} of had ?? []) for (const x of strips) if (ids.has(x) && (id === 'other' || ids.has(id))) shares[x] = id;
      const loose = tops.filter(s => !shares[s.id]).sort((a, b) => weight(b) - weight(a));
      for (const s of loose) shares[s.id] = s.id;
      if (plan().length > MOST) for (const s of loose.slice().reverse()) { if (plan().length <= MOST) break; if (tops.every(x => x === s || shares[x.id] !== s.id)) shares[s.id] = 'other'; }
    }
    function rows() {
      const {tops} = mastering;
      table.replaceChildren(...tops.map(s => {
        const now = shares[s.id], led = tops.some(x => x !== s && shares[x.id] === s.id), dot = h('i'), inside = s.type === 'bus' ? listed(s.comers.map(x => x.name)) : '';
        dot.style.background = DAW.paint(s);
        const to = h('select', {'aria-label': `Stem for ${s.name}`, disabled: led, onchange: () => { shares[s.id] = to.value; explain(); }}, h('option', {value: s.id}, 'Own stem'), ...tops.filter(x => x !== s && own(x)).map(x => h('option', {value: x.id}, `With ${x.name}`)), h('option', {value: 'other'}, 'Other'));
        to.value = now;
        return h('li', {}, dot, h('b', {}, s.name), h('span', {}, inside), to);
      }));
    }
    function explain() {
      const {moving} = mastering, names = listed(moving.map(e => e.constructor.label)), one = moving.length === 1, foreign = moving.filter(e => e.heeds.length), stems = many ? plan() : [], over = stems.length > MOST;
      files.sync(); table.hidden = !many; if (many) rows();
      pick.hidden = !moving.length || again || many; repick.hidden = !moving.length || !again || many;
      const kept = !many && printed, tail = foreign.length ? ` ${listed(foreign.map(e => e.constructor.label))} ${foreign.length === 1 ? 'reacts' : 'react'} to a track, which Mastering does not have, so there ${foreign.length === 1 ? 'it reacts' : 'they react'} to the song itself.` : '';
      const more = !moving.length ? '' : again ? kept ? `${names} on the master of the mix ${one ? 'is' : 'are'} part of the bounce, ahead of your mastering chain.` : `${names} on the master of the mix ${one ? 'is' : 'are'} left out, since Mastering has a chain of its own.`
        : kept ? `${names} will be part of the bounce, and the mastering chain starts empty.` : `${names} ${one ? 'moves' : 'move'} to the mastering chain, where you can go on changing ${one ? 'it' : 'them'}. The mix keeps its own.${tail}`;
      $('bounce-more').textContent = more;
      $('bounce-go').textContent = many ? `Bounce ${stems.length} ${stems.length === 1 ? 'stem' : 'stems'}` : 'Bounce';
      $('bounce-go').disabled = over;
      const need = roomy(project.end + (many ? 12 : 3)) * (many ? stems.length : 1);
      note(over ? `There can be up to ${MOST} stems. Let some of these ${stems.length} share one.` : `${many ? 'With every stem at zero, together they are your mix. They take' : 'It takes'} about ${need < 10 ? need.toFixed(1) : Math.round(need)} MB of this browser’s storage and ${many ? 'stay' : 'stays'} out of saved project files, since ${many ? 'they' : 'it'} can be made again.${room !== null && need > room ? ` There are only ${Math.round(room)} MB left, so ${many ? 'some' : 'it'} would last only until you close the window.` : ''}`);
    }
    let room = null; // megabytes left, as far as the browser says
    const roomy = seconds => seconds * project.engine.ctx.sampleRate * 8 / 1e6;
    function ask(text) {
      again = !!project.mastering;
      printed = project.mastering?.bounce.printed ?? false;
      many = again ? !!project.mastering.bounce.stems : project.engine.buses.length > 0;
      if (mastering.tops.length < 2) many = false;
      files.hidden = mastering.tops.length < 2;
      share();
      navigator.storage?.estimate?.().then(({quota, usage}) => { room = (quota - usage) / 1e6; if (box.open && !mastering.job) explain(); }).catch(() => {});
      $('bounce-title').textContent = again ? 'Bounce the mix again' : 'Switch to Mastering';
      $('bounce-text').textContent = text ?? (again ? `The new bounce takes the place of the one from ${when(mastering.latest.at)}${project.mastering.earlier ? ' and the earlier one' : ''}. Your mastering chains stay as they are.` : 'The mix becomes one file, or a few stems you can still balance, and its tracks rest while you master it. Nothing in the mix changes.');
      pick.sync(); repick.sync(); explain(); drawJob();
      box.showModal();
    }
    const note = text => { $('bounce-note').textContent = text; };
    /* The window shows the bounce that is under way, or asks for one. */
    function drawJob() {
      const {job} = mastering, bar = $('bounce-bar');
      $('bounce-options').hidden = $('bounce-more').hidden = !!job; if (job) { $('bounce-title').textContent = job.update ? 'Update from the mix' : again ? 'Bounce the mix again' : 'Switch to Mastering'; $('bounce-text').textContent = job.update ? 'Your mastering settings stay as they are.' : ''; } $('bounce-go').hidden = !!job; $('bounce-on').hidden = bar.hidden = !job;
      $('bounce-close').textContent = job ? 'Stop' : 'Cancel';
      if (!job) return;
      bar.value = job.part;
      const doing = job.update ? 'Updating' : 'Bouncing the mix', spent = (performance.now() - job.begun) / 1000, left = spent / Math.max(job.part, .001) - spent;
      note(spent < 4 || job.part < .03 ? `${doing}…` : left > 90 ? `${doing}… About ${Math.round(left / 60)} minutes left.` : left > 8 ? `${doing}… About ${Math.ceil(left / 10) * 10} seconds left.` : `${doing}… Almost done.`);
    }
    let shown = '';
    mastering.onbounce = () => { drawJob(); const now = state(); if (now !== shown) { shown = now; host.buttons(); } };
    async function go(start = () => mastering.bounce(printed, many ? plan() : null), told = 'This is the new bounce.') {
      const renew = mastering.on;
      let got;
      drawJob();
      try { const run = start(); drawJob(); got = await run; }
      catch (e) { console.error(e); if (!box.open) box.showModal(); note(e.message || 'The mix could not be bounced.'); drawJob(); return; }
      if (!got) return;
      const lost = [got.missing ? `${got.missing} ${got.missing === 1 ? 'block was' : 'blocks were'} left out because the audio file is missing.` : '', got.silent?.length ? `${listed(got.silent)} ${got.silent.length === 1 ? 'is' : 'are'} silent and left out.` : '', got.stored ? '' : 'There was no room to store the bounce, so it lasts until you close the window.'].filter(Boolean).join(' ');
      const here = box.open;
      box.close();
      look();
      if (renew) say(`${told} ${lost}`);
      else if (here) { await enter(); if (lost) say(lost); }
      else say(`The bounce is ready. Choose Switch to Mastering in the project menu. ${lost}`);
    }
    $('bounce-form').addEventListener('submit', e => { e.preventDefault(); if (!mastering.job) go(); });
    const close = () => { if (mastering.job) { mastering.stop(); say('Stopped the bounce.'); } box.close(); };
    $('bounce-close').onclick = close;
    $('bounce-on').onclick = () => { box.close(); say('The bounce goes on in the background. It has the mix as it was when you started it.'); };
    box.addEventListener('cancel', e => { if (mastering.job) { e.preventDefault(); box.close(); } }); // Escape only hides it

    // ---------- bringing it up to date with the mix
    let news = null; // what has changed in the mix, as long as this is open. The mix can't change meanwhile
    const update = $('update');
    const stale = () => news?.filter(r => r.how !== 'same') ?? [];
    function look() {
      if (!mastering.on) { news = null; return; }
      news = mastering.news();
      const some = stale().length > 0, {earlier, back, bounce} = project.mastering, what = bounce.stems ? 'stems' : 'bounce';
      chip.hidden = !news || !some && !!back; chip.disabled = !some; chip.classList.toggle('some', some); chip.textContent = some ? 'Mix changed' : 'Up to date';
      ages.hidden = !earlier; ages.setAttribute('aria-label', `Which ${what} to hear`);
      for (const [i, b] of [...ages.children].entries()) b.setAttribute('aria-pressed', !!back === !!i);
      syncRows();
    }
    async function age(back) {
      if (!!project.mastering.back === back || mastering.job) return;
      if (!await mastering.swap()) { say('The earlier ones are not stored in this browser any more.'); return; }
      look();
      say(back ? `These are the ${project.mastering.bounce.stems ? 'stems' : 'bounce'} from ${when(project.mastering.bounce.at)}, with the chains you have now.` : `Back to the new ${project.mastering.bounce.stems ? 'stems' : 'bounce'}.`);
    }
    const ages = h('div', {className: 'join m-ages', role: 'group', hidden: true}, ...['New', 'Earlier'].map((text, i) => h('button', {type: 'button', className: 'toggle', onclick: () => age(!!i)}, text)));
    const chip = h('button', {type: 'button', className: 'm-chip', hidden: true, onclick: () => renew()});
    function renew() {
      const {stems} = mastering.latest, {MOST} = mastering.constructor, picked = new Set(stale().filter(r => !r.why.includes('Solo')).map(r => r.id)), rate = mastering.latest.rate, keep = $('update-keep');
      const draw = () => {
        const left = (stems ?? []).filter(s => !(picked.has(s.id) && news.find(r => r.id === s.id)?.how === 'gone')), other = left.some(s => s.id === 'other');
        let free = MOST - left.length;
        $('update-list').replaceChildren(...news.map(r => {
          const some = r.how !== 'same', full = r.how === 'new' && free <= 0 && !other, dot = h('i'), box = h('input', {type: 'checkbox', 'aria-label': `Update ${r.name}`, checked: some && !full && picked.has(r.id), disabled: full, hidden: !some, onchange: () => { if (box.checked) picked.add(r.id); else picked.delete(r.id); draw(); $('update-list').querySelector(`[data-id="${CSS.escape(r.id)}"] input`)?.focus(); }});
          if (full) picked.delete(r.id);
          const why = full ? `No room for a stem more. Bounce again to add it` : r.how === 'new' && free <= 0 ? 'New, goes into Other' : r.how === 'gone' ? r.why[0] ?? 'Silent now' : r.why.length > 2 ? `${r.why.slice(0, 2).join(', ')} and ${r.why.length - 2} more` : r.why.join(', ');
          if (r.how === 'new' && picked.has(r.id)) free--;
          const strip = project.engine.strips.find(s => s.id === (r.strips ?? stems?.find(s => s.id === r.id)?.strips ?? [])[0]);
          dot.style.background = strip && r.id !== 'other' ? DAW.paint(strip) : DAW.paint({type: 'bus'});
          return h('li', {'data-id': r.id}, h('label', {}, box, dot, h('b', {}, r.name), h('span', {}, why)), h('em', {className: some ? 'some' : ''}, {same: 'Up to date', changed: 'Changed', gone: 'Gone', new: 'New'}[r.how]));
        }));
        const n = picked.size, made = news.filter(r => picked.has(r.id) && r.how !== 'gone').length, need = roomy(project.end + (stems ? 12 : 3)) * made * rate / project.engine.ctx.sampleRate;
        $('update-go').disabled = !n; $('update-go').textContent = !stems ? 'Update the bounce' : `Update ${n} ${n === 1 ? 'stem' : 'stems'}`;
        $('update-note').textContent = made ? `${made === 1 ? 'The new file takes' : 'The new files take'} about ${need < 10 ? need.toFixed(1) : Math.round(need)} MB.${room !== null && need > room ? ` There are only ${Math.round(room)} MB left.` : ''}` : '';
      };
      $('update-text').textContent = `Your mastering settings stay as they are.${stems ? ' Only the stems you tick are made again.' : ''}`;
      $('update-kept').textContent = `Keep the earlier ${stems ? 'stems' : 'bounce'} to compare`;
      keep.checked = true;
      navigator.storage?.estimate?.().then(({quota, usage}) => { room = (quota - usage) / 1e6; if (update.open) draw(); }).catch(() => {});
      draw();
      update.onclose = () => {
        if (update.returnValue !== 'yes') return;
        const rows = news.filter(r => picked.has(r.id)), names = listed(rows.map(r => r.name));
        update.returnValue = '';
        $('bounce-go').hidden = true;
        box.showModal();
        go(() => mastering.update(rows, keep.checked), `Updated ${stems ? names : 'the bounce'}.${keep.checked ? ' New and Earlier beside the song switch between the two.' : ''}`);
      };
      update.returnValue = '';
      update.showModal();
    }
    $('update-no').onclick = () => update.close('');

    // ---------- the switch
    async function enter() {
      host.cancel();
      if (!project.mastering) { ask(); return false; }
      if (!await mastering.enter()) { ask('This project was mastered before, but its bounce is not stored in this browser, so it has to be made again. Your mastering settings are kept.'); return false; }
      const {desk} = mastering;
      desk.transport.onstate = host.buttons;
      desk.auto.onrefuse = (c, p) => { desk.auto.news.add(c); say(`${p.text} follows the automation that came from the mix. Remove that with Automation in the chain.`); };
      el.hidden = false;
      document.body.classList.add('mastered');
      strip = ''; shut = false;
      place(); stemRows(); draw(); loop.place(); meters.open(); look();
      host.went(true);
      say(stale().length ? 'The mix has changed since the bounce. Press Mix changed beside the song to update it.' : 'You are in Mastering. Switch to Mix in the project menu goes back.');
      return true;
    }
    function leave() {
      if (!mastering.on) return;
      quit(); closeEffect(); meters.close();
      mastering.leave();
      el.hidden = true;
      document.body.classList.remove('mastered');
      host.went(false);
    }
    /* What the project menu offers. */
    const items = () => mastering.job ? [{text: 'Show the bounce…', run: () => { drawJob(); box.showModal(); }}, mastering.on && {text: 'Switch to Mix', run: back}]
      : mastering.on ? [{text: 'Switch to Mix', run: back}, stale().length && {text: 'Update from the mix…', run: renew}, {text: 'Bounce the mix again…', run: () => ask()}, project.mastering.earlier && {text: `Delete the earlier ${project.mastering.bounce.stems ? 'stems' : 'bounce'}…`, run: settle}, {text: project.mastering.bounce.stems ? 'Delete the stems…' : 'Delete the bounce…', run: discard}] : [{text: 'Switch to Mastering', off: !project.end, run: enter}];
    async function settle() {
      const what = project.mastering.bounce.stems ? 'stems' : 'bounce';
      $('sure-title').textContent = `Are you sure you want to delete the earlier ${what}?`;
      $('sure-lost').textContent = `The new ${what} and your mastering settings stay. This can’t be undone.`;
      if (await host.answer($('sure')) !== 'yes') return;
      say(await mastering.settle() ? `Deleted the earlier ${what}.` : `The new ${what} are not stored in this browser any more, so the earlier ones stay.`);
      look();
    }
    async function discard() {
      const {stems} = project.mastering.bounce, what = stems ? 'stems' : 'bounce', mb = Math.round((mastering.keys.size - (stems ? 1 + !!project.mastering.earlier : 0)) * roomy(project.mastering.bounce.length / project.mastering.bounce.rate));
      $('sure-title').textContent = `Are you sure you want to delete the ${what}?`;
      $('sure-lost').textContent = `That frees about ${mb} MB. Your mastering settings are kept, and the mix can be bounced again. Export the master first if you have not.`;
      if (await host.answer($('sure')) !== 'yes') return;
      closeEffect(); meters.close(); const {mastering: m} = host; el.hidden = true; document.body.classList.remove('mastered'); m.discard(); host.went(false);
      say(`Deleted the ${what}. Switch to Mastering makes ${stems ? 'them' : 'it'} again.`);
    }
    const back = () => { leave(); say('You are back in the mix.'); };
    const state = () => mastering.job ? `Bouncing ${Math.round(mastering.job.part * 100)}%` : '';

    // ---------- the song
    const canvas = h('canvas'), ruler = h('canvas'), bounced = h('span'), head = h('div', {className: 'm-playhead'}, h('i')), band = h('div', {className: 'm-strip'}), range = h('div', {className: 'm-loop', hidden: true, tabIndex: 0, role: 'button'}, h('i', {className: 'edge l'}), h('span', {}, 'Loop'), h('i', {className: 'edge r'}));
    band.append(h('p', {}, 'Drag here to set a loop'), range);
    const waves = h('div', {className: 'm-waves'}), heads = h('div', {className: 'm-stems'}), fold = h('button', {type: 'button', className: 'm-fold', onclick: () => { shut = !shut; stemRows(); }}), full = h('button', {type: 'button', className: 'm-name', onclick: () => choose('')}, 'Full mix');
    let shut = false, lines = []; // the stems: folded away, and what there is of each
    const track = h('div', {className: 'm-wave', tabIndex: 0, role: 'slider', 'aria-label': 'Playhead', 'aria-valuemin': 0}, canvas), sheet = h('div', {className: 'm-sheet'}, band, h('div', {className: 'm-ruler'}, ruler), track, waves, head);
    const whose = h('h2'), count = h('span', {className: 'm-which'}), kept = h('div', {className: 'm-acts'}, h('button', {type: 'button', 'aria-label': 'Chain presets', onclick: () => presets.browse()}, 'Presets…'), h('button', {type: 'button', 'aria-label': 'Save the chain as a preset', onclick: () => presets.keep()}, 'Save…')), tiles = h('ol', {className: 'm-tiles'}), moves = h('button', {type: 'button', hidden: true, onclick: e => automation(e)}, 'Automation…'), drop = h('button', {type: 'button', onclick: () => remove(current())}, 'Delete'), view = h('div', {className: 'm-view', id: 'mastering-effect'});
    const meters = DAW.masterMeters({mastering, say});
    el.append(h('div', {className: 'm-song'}, h('div', {className: 'm-side'}, h('div', {className: 'm-head'}, h('div', {className: 'm-top'}, fold, full, chip), bounced, h('div', {className: 'm-acts'}, h('button', {type: 'button', onclick: () => ask()}, 'Bounce again…'), ages)), heads), sheet),
      h('div', {className: 'm-desk', 'data-type': 'master'}, h('div', {className: 'm-chain'}, h('div', {className: 'm-head'}, whose, count, kept, moves), tiles, h('div', {className: 'm-ends'}, drop)), view, meters.el, h('p', {id: 'mastering-log', role: 'status'})));
    /* It begins under the header, however many lines that has. */
    const place = () => { el.style.top = document.querySelector('header').offsetHeight + 'px'; dirty = true; };
    new ResizeObserver(() => { if (mastering.on) place(); }).observe(document.querySelector('header'));
    new ResizeObserver(() => { dirty = true; }).observe(sheet);
    const long = () => board().end || 1, pps = () => sheet.clientWidth / long();
    const timeAt = e => clamp((e.clientX - sheet.getBoundingClientRect().left) / pps(), 0, long());
    const snap = t => host.snapping() ? clamp(board().meter.snap(t, 10 / pps()), 0, long()) : t;

    function fitted(c) {
      const k = devicePixelRatio, W = c.clientWidth, H = c.clientHeight, w = Math.round(W * k), high = Math.round(H * k);
      if (c.width !== w || c.height !== high) { c.width = w; c.height = high; }
      const g = c.getContext('2d');
      g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, W, H);
      return [g, W, H];
    }
    const plainOf = c => project.mastering.bounce.stems?.find(s => s.id === c.id)?.color == null; // a bus, or several strips: gray, as in the Mixer
    function drawSong() {
      const css = getComputedStyle(el), of = name => css.getPropertyValue(name), p = pps(), l = board().loop;
      {
        const [g, W] = fitted(ruler), every = [1, 2, 5, 10, 15, 30, 60, 120, 300, 600].find(s => s * p >= 74) ?? 900;
        g.font = `500 11px ${DAW.FONT}`;
        g.fillStyle = of('--text');
        for (let t = 0; t * p < W; t += every) { g.fillRect(Math.round(t * p), 0, 1, 15); g.fillText(`${Math.floor(t / 60)}:${String(t % 60).padStart(2, '0')}`, t * p + 4, 11); }
        g.fillStyle = of('--soft');
        for (const x of board().meter.lines(0, long(), 40 / p)) if (x.level === 2) { g.fillRect(Math.round(x.t * p), 19, 1, 14); g.fillText(`${x.bar + 1}`, x.t * p + 4, 30); }
      }
      const wave = (canvas, peaks, share, tall, color, room) => {
        const [g, W, H] = fitted(canvas), n = peaks[0].hi.length * share, per = n / W, mid = H / 2, reach = mid - room;
        if (l.on && l.end > l.start) { g.globalAlpha = .16; g.fillStyle = of('--loop'); g.fillRect(l.start * p, 0, (l.end - l.start) * p, H); g.globalAlpha = 1; }
        g.fillStyle = color;
        for (let x = 0; x < W; x++) {
          let lo = 0, hi = 0;
          for (let i = Math.floor(x * per), e = Math.min(n, Math.max(i + 1, Math.floor((x + 1) * per))); i < e; i++) for (const c of peaks) { if (c.hi[i] > hi) hi = c.hi[i]; if (c.lo[i] < lo) lo = c.lo[i]; }
          g.fillRect(x, mid - hi / tall * reach, 1, Math.max(1, (hi - lo) / tall * reach));
        }
        return [g, W, H];
      };
      const tall = Math.max(1, mastering.top), [g, W, H] = wave(canvas, mastering.peaks, mastering.share, tall, of('--wave'), 6); // a bounce can go over the limit, since only the master volume comes after it
      if (!shut) for (const {c, canvas} of lines) { const f = board().pool.get(c.id); f.top ??= Math.max(.05, ...f.peaks.map(q => q.hi.reduce((a, v, i) => Math.max(a, v, -q.lo[i]), 0))); wave(canvas, f.peaks, mastering.share, f.top * 1.05, plainOf(c) ? of('--bus-wave') : DAW.paint(c), 3); }
      drawLoudness(g, W, H, of);
    }
    /* The loudness of the finished master over time, with the goal, and where the limiter works. */
    function drawLoudness(g, W, H, of) {
      const {stats} = mastering, at = v => H - 4 - clamp((v + 36) / 36, 0, 1) * (H - 10), goal = DAW.GOALS.find(([id]) => id === mastering.goal), low = H < 60;
      const dash = Math.round(at(goal[2])) + .5;
      g.strokeStyle = of('--goal'); g.lineWidth = 1; g.setLineDash([3, 4]); g.beginPath(); g.moveTo(0, dash); g.lineTo(W, dash); g.stroke(); g.setLineDash([]);
      g.font = `600 11px ${DAW.FONT}`; g.fillStyle = of('--goal'); g.textAlign = 'right';
      const name = `${goal[1]} ${minus(goal[2])}`; g.save(); g.lineWidth = 3; g.strokeStyle = of('--ground'); g.lineJoin = 'round'; g.strokeText(name, W - 6, dash - 4); g.fillText(name, W - 6, dash - 4); g.restore(); g.textAlign = 'left';
      if (!stats) return;
      const add = stats.fixed ? 20 * Math.log10(board().volume || 1e-6) : 0, {short, taken} = stats, p = pps(), each = 512 / project.mastering.bounce.rate;
      g.globalAlpha = mastering.stale ? .4 : 1;
      g.strokeStyle = of('--ground'); g.lineWidth = 5; g.lineJoin = 'round';
      const path = () => { g.beginPath(); short.forEach((v, i) => { if (i < 9) return; const t = (i + 1) * .1 - Math.min(1.5, (i + 1) * .05); g.lineTo(t * p, at(v + add)); }); g.stroke(); }; // in the middle of the seconds it is about
      path(); g.strokeStyle = of('--loud'); g.lineWidth = 2; path();
      g.fillStyle = of('--taken');
      for (let x = 0; x < W; x += 2) { let m = 0; for (let i = Math.floor(x / p / each), e = Math.max(i + 1, Math.floor((x + 2) / p / each)); i < e; i++) if (taken[i] > m) m = taken[i]; const d = -20 * Math.log10(1 - Math.min(.99, m)); if (d > .1) g.fillRect(x, 0, 2, Math.max(1, Math.min(low ? 8 : 18, d * 2))); }
      g.globalAlpha = 1;
    }
    /* Dragging along the ruler or the wave scrubs, as on the timeline. */
    for (const it of [ruler, track, waves, head.firstChild]) {
      let on = false, x0 = 0, moved = false;
      it.addEventListener('pointerdown', e => {
        if (e.button || DAW.forMenu(e)) return;
        it.setPointerCapture(e.pointerId);
        on = true; moved = false; x0 = e.clientX;
        transport().beginScrub();
        if (it !== head.firstChild) transport().scrubTo(timeAt(e), false);
        e.preventDefault(); document.activeElement?.blur?.();
      });
      it.addEventListener('pointermove', e => { if (!on || (!moved && Math.abs(e.clientX - x0) < 3)) return; moved = true; transport().scrubTo(timeAt(e)); });
      for (const n of ['pointerup', 'pointercancel']) it.addEventListener(n, () => { if (on) { on = false; transport().endScrub(); } });
    }
    track.addEventListener('keydown', e => {
      const by = {ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1, PageUp: 10, PageDown: -10}[e.key], to = by ? transport().heard + by * (e.shiftKey ? 5 : 1) : e.key === 'Home' ? 0 : e.key === 'End' ? long() : null;
      if (to === null || e.metaKey || e.ctrlKey) return;
      e.preventDefault(); e.stopPropagation(); transport().seek(clamp(to, 0, long()));
    });

    // ---------- the stems
    function choose(id) { if (strip === id) return; strip = id; chosen = ''; draw(); }
    /* One undo step, which knows whose level, mute or solo it was. */
    const turn = (c, change, key) => { const at = performance.now(), name = c.id + key; if (name !== touched.key || at - touched.at > 800) board().mark([], [c.id]); touched = {key: name, at}; c.setStrip(change); mastering.changed(); host.buttons(); };
    /* A trim: drag it up or down, or sideways; the arrow keys go by tenths, and a double-click puts it at zero. */
    function trim(c) {
      const P = {id: 'trim', label: 'Trim', def: 0, min: -DAW.TRIM_MOST, max: DAW.TRIM_MOST, unit: 'dB', bipolar: true}, text = h('span'), fill = h('i'), box = h('div', {className: 'm-trim', tabIndex: 0, role: 'slider', 'aria-label': `Trim of ${c.name}`, 'aria-valuemin': P.min, 'aria-valuemax': P.max}, fill, text);
      const get = () => c.strip.volume, set = v => { v = clamp(Math.round(v * 10) / 10, P.min, P.max); if (v !== get()) turn(c, {volume: v}, 'trim'); box.sync(); };
      box.sync = () => { const v = get(), x = v / P.max * 50; text.textContent = `${v > 0 ? '+' : ''}${minus(v.toFixed(1))}`; fill.style.left = 50 + Math.min(0, x) + '%'; fill.style.width = Math.abs(x) + '%'; box.setAttribute('aria-valuenow', v.toFixed(1)); box.setAttribute('aria-valuetext', DAW.format(P, v)); };
      let d = null;
      box.addEventListener('pointerdown', e => { if (e.button) return; box.setPointerCapture(e.pointerId); d = {x: e.clientX, y: e.clientY, v: get()}; });
      box.addEventListener('pointermove', e => { if (!d) return; d.v += ((e.clientX - d.x) - (e.clientY - d.y)) * (e.shiftKey ? .01 : .06); d.x = e.clientX; d.y = e.clientY; set(d.v); });
      for (const n of ['pointerup', 'pointercancel']) box.addEventListener(n, () => { d = null; });
      box.addEventListener('dblclick', () => set(0));
      box.addEventListener('keydown', e => { const by = {ArrowUp: .1, ArrowRight: .1, ArrowDown: -.1, ArrowLeft: -.1, PageUp: 1, PageDown: -1}[e.key], to = by ? get() + by : e.key === 'Home' ? P.min : e.key === 'End' ? P.max : null; if (to === null || e.metaKey || e.ctrlKey) return; e.preventDefault(); e.stopPropagation(); set(to); });
      box.sync();
      return box;
    }
    /* The reference: its wave has a time of its own, from end to end, and a click there says where it starts. */
    let refLine = null;
    function refRow(now) {
      const ref = mastering.reference, canvas = h('canvas', {className: 'm-refwave', tabIndex: 0, role: 'slider', 'aria-label': 'Where the reference starts', 'aria-valuemin': 0, 'aria-valuemax': Math.round(now.length)}), name = h('button', {type: 'button', className: 'm-name', onclick: () => { if (ref.reel) mastering.hear('reference'); else picker.click(); }}, now.name), about = h('span', {className: 'm-lufs'}), row = h('div', {className: 'm-stem m-ref', role: 'group', 'aria-label': `Reference: ${now.name}`}, h('i'), name, about, h('button', {type: 'button', className: 'more', 'aria-label': 'Choose a reference', 'aria-haspopup': 'menu', onclick: ev => references(ev.currentTarget)}));
      let down = false;
      const put = e => { const r = canvas.getBoundingClientRect(); ref.setMark((e.clientX - r.left) / r.width * now.length); };
      canvas.addEventListener('pointerdown', e => { e.stopPropagation(); if (e.button) return; e.preventDefault(); canvas.setPointerCapture(e.pointerId); down = true; const {left, width} = canvas.getBoundingClientRect(); now.mark = clamp((e.clientX - left) / width * now.length, 0, now.length - 1); drawn = -1; });
      canvas.addEventListener('pointermove', e => { if (down) { const {left, width} = canvas.getBoundingClientRect(); now.mark = clamp((e.clientX - left) / width * now.length, 0, now.length - 1); drawn = -1; } });
      canvas.addEventListener('pointerup', e => { if (down) { down = false; put(e); mastering.hear('reference'); } });
      canvas.addEventListener('keydown', e => { const by = {ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1, PageUp: 10, PageDown: -10}[e.key]; if (!by || e.metaKey || e.ctrlKey) return; e.preventDefault(); e.stopPropagation(); ref.setMark(now.mark + by); canvas.focus?.(); });
      let drawn = -1;
      const peaks = ref.reel?.peaks, line = {canvas, el: row,
        sync() { about.textContent = ref.busy || (ref.reel ? `${minus(now.lufs.toFixed(1))} LUFS` : 'Choose its file'); row.classList.toggle('now', mastering.hears === 'reference'); canvas.classList.toggle('now', mastering.hears === 'reference'); canvas.setAttribute('aria-valuenow', Math.round(now.mark)); canvas.setAttribute('aria-valuetext', DAW.clock(now.mark)); drawn = -1; },
        frame() {
          const at = ref.heard ?? -1, look = `${at < 0 ? -1 : Math.round(at / now.length * canvas.clientWidth)} ${now.mark} ${canvas.clientWidth}`;
          if (look === drawn) return;
          drawn = look;
          const [g, W, H] = fitted(canvas), css = getComputedStyle(canvas), color = css.getPropertyValue('--ref');
          if (!peaks) return;
          const per = peaks[0].hi.length / W; g.fillStyle = color; g.globalAlpha = .75;
          for (let x = 0; x < W; x++) { let m = 0; for (let i = Math.floor(x * per), e = Math.max(i + 1, Math.floor((x + 1) * per)); i < e; i++) for (const c of peaks) m = Math.max(m, c.hi[i] ?? 0, -(c.lo[i] ?? 0)); g.fillRect(x, H / 2 - m * (H / 2 - 3), 1, Math.max(1, m * (H - 6))); }
          g.globalAlpha = 1;
          const X = Math.round(now.mark / now.length * W); g.fillRect(X, 0, 2, H); g.beginPath(); g.moveTo(X, 0); g.lineTo(X + 9, 0); g.lineTo(X, 9); g.fill();
          if (at >= 0) { g.fillStyle = css.getPropertyValue('--head'); g.fillRect(Math.round(at / now.length * W), 0, 2, H); }
        }};
      line.sync();
      return line;
    }
    /* Makes the rows anew. */
    function stemRows() {
      const {stems} = mastering;
      if (strip && !stems.some(c => c.id === strip)) { strip = ''; chosen = ''; }
      const {now} = mastering.reference, many = stems.length + !!now;
      fold.hidden = !many; fold.setAttribute('aria-expanded', !shut); fold.setAttribute('aria-label', shut ? 'Show the rows below' : 'Hide the rows below');
      el.classList.toggle('stemmed', !!many); el.style.setProperty('--stems', shut ? 0 : many);
      lines = shut ? [] : stems.map(c => {
        const canvas = h('canvas'), flag = (key, letter, word) => h('button', {type: 'button', className: key, 'aria-label': `${word} ${c.name}`, onclick: () => { turn(c, {[key]: !c.strip[key]}, key + performance.now()); syncRows(); }}, letter);
        const mute = flag('mute', 'M', 'Mute'), solo = flag('solo', 'S', 'Solo'), fx = h('button', {type: 'button', className: 'fx', 'aria-label': `Effects on ${c.name}`, onclick: () => choose(c.id)}, 'FX'), name = h('button', {type: 'button', className: 'm-name', onclick: () => choose(c.id)}, c.name), dot = h('i'), level = trim(c);
        dot.style.background = plainOf(c) ? DAW.paint({type: 'bus'}) : DAW.paint(c);
        return {c, canvas, mute, solo, fx, name, level, el: h('div', {className: 'm-stem', role: 'group', 'aria-label': c.name}, dot, name, mute, solo, fx, level)};
      });
      refLine = now && !shut ? refRow(now) : null;
      heads.replaceChildren(...lines.map(x => x.el), ...refLine ? [refLine.el] : []); waves.replaceChildren(...lines.map(x => x.canvas), ...refLine ? [refLine.canvas] : []);
      syncRows();
      dirty = true;
    }
    function syncRows() {
      const any = mastering.stems.some(c => c.strip.solo);
      full.setAttribute('aria-pressed', !strip); full.disabled = !mastering.stems.length;
      for (const {c, el, canvas, mute, solo, fx, name, level} of lines) {
        const now = c.id === strip;
        mute.setAttribute('aria-pressed', c.strip.mute); solo.setAttribute('aria-pressed', c.strip.solo); fx.setAttribute('aria-pressed', now); name.setAttribute('aria-pressed', now);
        fx.classList.toggle('some', c.effects.some(e => e.on)); el.classList.toggle('now', now); canvas.classList.toggle('now', now); canvas.classList.toggle('quiet', c.strip.mute || any && !c.strip.solo);
        level.sync();
        const r = !project.mastering.back && news?.find(r => r.id === c.id && r.how !== 'same');
        el.classList.toggle('changed', !!r); el.setAttribute('aria-label', r ? `${c.name}, changed in the mix` : c.name);
      }
    }

    // ---------- the loop: drag for a new one, its middle to move it, an end to resize it; a click turns it on or off
    const loop = {
      place() {
        const l = board().loop, p = 100 / long();
        range.hidden = !(l.end > l.start);
        band.classList.toggle('free', range.hidden);
        range.style.left = l.start * p + '%'; range.style.width = (l.end - l.start) * p + '%';
        range.classList.toggle('on', l.on);
        range.setAttribute('aria-pressed', l.on); range.setAttribute('aria-label', `Loop from ${DAW.clock(l.start)} to ${DAW.clock(l.end)}`);
        dirty = true;
      },
      set(on) {
        const l = board().loop, {meter} = board(), t = transport();
        if (on && !(l.end > l.start)) { l.start = meter.where(t.heard).start; l.end = Math.min(long(), meter.timeOf(meter.barNear(l.start) + 4)); if (l.end - l.start < .1) l.start = 0; }
        l.on = on;
        if (t.playing) { if (on && t.position >= l.end) t.seek(l.start); else t.refresh(); }
        this.place(); mastering.keep(); host.buttons();
      }
    };
    let d = null;
    band.addEventListener('pointerdown', e => {
      if (e.button) return;
      band.setPointerCapture(e.pointerId);
      const l = board().loop, edge = e.target.closest('.edge');
      d = {part: edge?.classList[1] ?? (e.target.closest('.m-loop') ? 'body' : 'new'), x: e.clientX, from: snap(timeAt(e)), grab: timeAt(e) - l.start, start: l.start, end: l.end, on: l.on, moved: false};
      e.preventDefault();
    });
    band.addEventListener('pointermove', e => {
      if (!d || (!d.moved && Math.abs(e.clientX - d.x) < 3)) return;
      d.moved = true;
      const l = board().loop, t = snap(timeAt(e)), wide = d.end - d.start;
      if (d.part === 'new') Object.assign(l, {start: Math.min(d.from, t), end: Math.max(d.from, t), on: true});
      else if (d.part === 'body') { l.start = clamp(snap(timeAt(e) - d.grab), 0, long() - wide); l.end = l.start + wide; }
      else if (d.part === 'l') l.start = Math.min(t, d.end - .1);
      else l.end = Math.max(t, d.start + .1);
      loop.place();
    });
    const drag = () => {
      if (!d) return;
      const {moved, part, start, end, on} = d, l = board().loop;
      d = null;
      if (!moved) { if (part === 'body') loop.set(!l.on); return; }
      if (l.end - l.start < .1) Object.assign(l, {start, end, on});
      loop.set(l.on);
    };
    for (const n of ['pointerup', 'pointercancel']) band.addEventListener(n, drag);
    range.addEventListener('keydown', e => { if (e.key === 'Enter') { e.preventDefault(); loop.set(!board().loop.on); } });

    // ---------- the chain
    /* What the editors ask of the page, the same as in the mix. There are no tracks to react to here. */
    const desk = {
      touch(key = '') { const at = performance.now(); if (!key || key !== touched.key || at - touched.at > 800) { board().mark(); host.buttons(); } touched = {key, at}; },
      changed() { lamps(); mastering.changed(); },
      route: () => mastering.desk.engine.route(),
      tracks: () => [], track: () => undefined, say,
      field: {el: h('div'), can: false, on: false},
      /* For the Maximizer: the goal is that of the meters, and it is reached by measuring the whole song. Only at the end of the master's chain, where what it puts out is the master. */
      goal: {get: () => mastering.goal, set: v => { mastering.goal = v; dirty = true; open?.view.sync(); }},
      get reach() {
        if (strip || mastering.tail !== current()) return null;
        return aim;
      }
    };
    /* Turns the Maximizer up or down until the whole song is as loud as `lufs`, with the master volume at 0 dB. */
    async function aim(effect, lufs, how) {
      const loose = mastering.stats?.fixed ?? !mastering.desk.chain.lanes.some(l => l.id === 'volume'), was = board().volume, moves = Math.abs((was ?? 1) - 1) > .001 && loose;
      if (moves) mastering.setVolume(1, true);
      const got = await mastering.reach(effect, lufs, how).catch(e => { if (moves) mastering.setVolume(was, true); throw e; });
      if (!got && moves) mastering.setVolume(was, true);
      if (got && moves) { host.buttons(); got.more = ' The master volume is now at 0 dB, so that the ceiling holds.'; }
      return got;
    }
    const edit = fn => { touched.key = ''; board().edit(fn); };
    const names = () => chain().effects.map((e, _, all) => { const same = all.filter(x => x.constructor === e.constructor); return same.length > 1 ? `${e.constructor.label} ${same.indexOf(e) + 1}` : e.constructor.label; });
    const current = () => chain().effects.find(e => e.id === chosen) ?? chain().effects[0];
    const power = e => { desk.touch(); e.setOn(!e.on); desk.changed(); if (open?.effect === e) open.view.sync(); };
    const remove = e => { const name = names()[chain().effects.indexOf(e)], i = chain().effects.indexOf(e), next = chain().effects[i + 1] ?? chain().effects[i - 1]; chosen = next?.id ?? ''; edit(() => chain().setEffects(chain().effects.filter(x => x !== e))); say(`Deleted ${name}. Undo brings it back.`); };
    function move(from, to) {
      const l = [...chain().effects], last = e => e.constructor.last;
      if (to === from || to < 0 || to >= l.length) return;
      if (last(l[from]) && to < from || !last(l[from]) && l.slice(Math.min(from, to), to + 1).some(last)) { draw(); say('The Maximizer stays last, so that nothing gets over its ceiling.'); return; }
      const [e] = l.splice(from, 1);
      l.splice(to, 0, e);
      chosen = e.id;
      edit(() => chain().setEffects(l));
      say(`${e.constructor.label} is now ${to ? to === l.length - 1 ? 'last' : `after ${l[to - 1].constructor.label}` : 'first'} in the chain.`);
    }
    const menu = (ev, e) => {
      const i = chain().effects.indexOf(e), name = names()[i];
      DAW.menu(ev, [{text: 'On', on: e.on, run: () => power(e)}, '-', {text: 'Move left', off: !i, run: () => move(i, i - 1)}, {text: 'Move right', off: i === chain().effects.length - 1, run: () => move(i, i + 1)}, '-', {text: `Delete ${name}`, run: () => remove(e)}], name);
    };
    const add = ev => DAW.menu(ev, Object.values(DAW.effects).map(E => ({text: E.label, off: E.last && chain().effects.some(e => e.constructor === E), run: () => { edit(() => { chosen = chain().addEffect(E.type, undefined, E.first ? chain().effects.length - +!!chain().effects.at(-1)?.constructor.last : undefined).id; }); tiles.scrollLeft = 1e5; }})), 'Add an effect');
    /* The mix can hand over automation of its master. It plays on here, and this takes it off. */
    const automation = ev => {
      const {lanes} = chain(), lines = mastering.desk.auto.lines(chain());
      DAW.menu(ev, lanes.map(l => ({text: `Remove from ${lines.find(x => x.id === l.id)?.spec.text ?? 'a setting'}`, run: () => edit(() => chain().setLanes(chain().lanes.filter(x => x !== l)))})), 'Automation');
    };
    /* Puts a chain in place of the one on the master, as one undo step. `goal` is '' to leave the Maximizer as it was saved. */
    const presets = DAW.chainPresets({mastering, host, say, use: async (c, goal) => {
      const v = mastering.version, main = mastering.desk.chain, key = mastering.key(true);
      say(`Loading ${c.name}…`);
      const lufs = await mastering.plain(() => false).catch(() => NaN);
      if (!mastering.on || mastering.version !== v || mastering.key(true) !== key) return;
      const {effects, by} = presets.chains.fit(c, lufs, !goal), aims = goal && goal !== mastering.goal;
      choose('');
      edit(() => { main.setEffects([]); for (const e of effects) main.addEffect(e.type, e); });
      if (aims) mastering.goal = goal;
      chosen = chain().effects[0]?.id ?? ''; draw();
      const made = `Loaded ${c.name}.${by ? ` A Gain Stage turns the song ${by < 0 ? 'down' : 'up'} ${Math.abs(by).toFixed(1)} dB first, to the level the chain was made for.` : ''}${aims ? ` The goal is now ${DAW.GOALS.find(([id]) => id === goal)[1]}.` : ''} One Undo brings the old chain back.`;
      say(made);
      if (goal && mastering.tail?.on) await toGoal(made);
    }});
    presets.chains.onchange = () => { if (mastering.on && !el.hidden) draw(); };
    /* The name of the preset, as long as the chain is still the same. */
    const which = () => { const {effects} = chain(), text = !strip && presets.chains.match(effects)?.name || (effects.length ? `${effects.length} ${effects.length === 1 ? 'effect' : 'effects'}` : 'No effects yet'); if (count.textContent !== text) count.textContent = text; };
    let list = []; // the tiles: {effect, el, canvas, much}
    const hold = () => tiles.querySelector('.now .m-tile')?.focus({preventScroll: true});
    function draw() {
      const {effects} = chain(), effect = current(), title = names(), {bounce} = project.mastering, at = tiles.scrollLeft;
      chosen = effect?.id ?? '';
      bounced.textContent = `Bounced ${when(bounce.at)}${bounce.printed ? ', with the master effects' : ''}`;
      which();
      kept.hidden = !!strip;
      whose.textContent = strip ? chain().name : 'Master';
      syncRows();
      moves.hidden = !chain().lanes.length;
      drop.hidden = !effect; if (effect) drop.setAttribute('aria-label', `Delete ${title[effects.indexOf(effect)]}`);
      list = effects.map((e, i) => {
        const canvas = h('canvas'), much = h('span', {className: 'much'}), tile = h('button', {type: 'button', className: 'm-tile', 'aria-pressed': e === effect, onclick: () => { if (chosen !== e.id) { chosen = e.id; draw(); hold(); } }, onkeydown: ev => {
          const by = {ArrowLeft: -1, ArrowRight: 1}[ev.key];
          if (!by || ev.metaKey || ev.ctrlKey) return;
          ev.preventDefault();
          if (ev.altKey) move(i, i + by); else if (effects[i + by]) { chosen = effects[i + by].id; draw(); }
          hold();
        }}, h('b', {}, title[i]), canvas, much);
        const lamp = h('button', {type: 'button', className: 'm-power', 'aria-label': `${title[i]} on`, 'aria-pressed': e.on, onclick: () => power(e)});
        return {effect: e, el: h('li', {'data-effect': e.id, className: e === effect ? 'now' : '', oncontextmenu: ev => menu(ev, e)}, tile, lamp), canvas, much, tile, lamp};
      });
      const more = h('button', {type: 'button', className: 'm-add', 'aria-label': 'Add an effect', 'aria-haspopup': 'menu', onclick: add});
      more.append(DAW.icon('add'), ...effects.length ? [] : ['Add an effect']);
      tiles.replaceChildren(...list.map(x => x.el), h('li', {className: 'm-more'}, more));
      DAW.reorder(list.map(x => x.el), list.map(x => x.tile), tiles, (from, to) => { move(from, to); hold(); }, true);
      tiles.scrollLeft = at;
      tiles.querySelector('.now')?.scrollIntoView({block: 'nearest', inline: 'nearest'});
      lamps(); host.buttons();
      dirty = true;
      if (open?.effect === effect && effect) { open.view.sync(); return; }
      closeEffect();
      if (!effect) { view.replaceChildren(h('p', {className: 'none'}, strip ? `Add an effect to shape ${chain().name}.` : 'Add an effect to shape the whole song.')); return; }
      open = {effect, view: DAW.effectViews[effect.constructor.type](effect, desk)};
      view.replaceChildren(open.view.el);
    }
    function closeEffect() { open?.view.close(); open = null; view.replaceChildren(); }
    function lamps() { for (const x of list) { x.el.classList.toggle('off', !x.effect.on); x.lamp.setAttribute('aria-pressed', x.effect.on); } synced = 0; }
    function drawTiles(now) {
      if (now - synced < 50) return;
      synced = now;
      for (const {effect: e, canvas, much} of list) {
        const [g, W, H] = fitted(canvas);
        g.globalAlpha = 1; g.lineJoin = 'round';
        GLYPHS[e.constructor.type]?.(g, W, H, e);
        const text = doing(e, transport().playing);
        if (much.textContent !== text) much.textContent = text;
      }
    }
    mastering.onchange = () => { if (mastering.on && !el.hidden) { if (lines.length !== (shut ? 0 : mastering.stems.length) || lines.some((x, i) => x.c !== mastering.stems[i])) { stemRows(); draw(); } syncRows(); if (list.length !== chain().effects.length || list.some((x, i) => x.effect !== chain().effects[i]) || !!chain().lanes.length === moves.hidden) draw(); else { if (open) open.view.sync(); lamps(); which(); dirty = true; bounced.textContent = `Bounced ${when(project.mastering.bounce.at)}${project.mastering.bounce.printed ? ', with the master effects' : ''}`; } loop.place(); host.buttons(); } };

    // ---------- Before and After, in the ribbon
    const hear = what => mastering.hear(what);
    $('before').onclick = () => hear('before'); $('after').onclick = () => hear('after');
    const {reference: ref} = mastering, picker = h('input', {type: 'file', className: 'file', accept: 'audio/*,.wav,.mp3,.flac,.m4a,.aif,.aiff,.ogg', tabIndex: -1, 'aria-hidden': true, onchange: () => { const f = picker.files[0]; picker.value = ''; if (f) bring(f); }});
    el.append(picker);
    async function bring(file) {
      if (ref.busy) return;
      try { if (await ref.add(file)) { hear('reference'); say(`${ref.now.name} is the reference, as loud as your master. Click its wave to choose where it starts.`); } }
      catch (e) { console.warn(e); say(e.message || 'That file could not be used.'); }
    }
    /* The songs used last, and a file. */
    async function references(from) {
      const {left, bottom} = from.getBoundingClientRect(), list = await ref.list(), {now} = ref;
      DAW.menu({clientX: left, clientY: bottom, preventDefault() {}, stopPropagation() {}}, [...list.map(r => ({text: r.name, on: r.id === now?.id, run: async () => { if (r.id === now?.id && ref.reel) { hear('reference'); return; } if (await ref.use(r)) hear('reference'); else say(`${r.name} is not stored in this browser any more. Choose its file again.`); }})), list.length && '-', {text: 'Choose a file…', run: () => picker.click()}, now && {text: 'Remove the reference', run: () => { hear('after'); ref.remove(); say('Removed the reference. It stays in the list of the ones used last.'); }}].filter(Boolean), 'Reference');
    }
    $('reference').onclick = ev => { if (ref.reel) hear('reference'); else if (!ref.busy) references(ev.currentTarget); };
    $('reference').oncontextmenu = ev => { ev.preventDefault(); if (!ref.busy) references(ev.currentTarget); };
    ref.onchange = () => { if (!mastering.on) return; if (!ref.reel && mastering.hears === 'reference') hear('after'); stemRows(); mastering.onmatch(); };
    el.addEventListener('dragover', e => { if ([...e.dataTransfer.items].some(i => i.kind === 'file')) { e.preventDefault(); e.stopPropagation(); } });
    el.addEventListener('drop', e => { const f = [...e.dataTransfer.files].find(f => /^audio/.test(f.type) || /\.(wav|mp3|flac|m4a|aiff?|ogg)$/i.test(f.name)); if (f) { e.preventDefault(); e.stopPropagation(); bring(f); } });

    // ---------- the versions
    const versions = ['A', 'B', 'C'].map(id => h('button', {type: 'button', className: 'toggle', 'aria-label': `Version ${id}`, onclick: () => version(id), oncontextmenu: ev => DAW.menu(ev, ['A', 'B', 'C'].filter(x => x !== id).map(x => ({text: `Copy ${id} to ${x}`, off: !mastering.has(id), run: () => copy(id, x)})), `Version ${id}`)}, id));
    document.querySelector('.versions').append(...versions);
    function version(id) {
      if (id === mastering.version || !mastering.on) return;
      const fresh = !mastering.has(id), was = mastering.version;
      mastering.use(id);
      chosen = ''; touched.key = '';
      stemRows(); draw(); host.buttons();
      say(fresh ? `Version ${id} starts as a copy of ${was}. Change it, and go back and forth to compare.` : `This is version ${id}.`);
    }
    function copy(from, to) {
      const go = () => { mastering.copy(from, to); stemRows(); draw(); say(`Version ${to} is now a copy of ${from}.`); };
      if (!mastering.has(to)) { go(); return; }
      $('sure-title').textContent = `Are you sure you want to replace version ${to}?`;
      $('sure-lost').textContent = `It becomes a copy of version ${from}, and its own settings are lost.`;
      $('sure').querySelector('.main').textContent = 'Replace';
      host.answer($('sure')).then(a => { $('sure').querySelector('.main').textContent = 'Delete'; if (a === 'yes') go(); });
    }
    mastering.onmatch = () => {
      const {hears, match: {db}} = mastering;
      for (const id of ['before', 'after', 'reference']) $(id).setAttribute('aria-pressed', hears === id);
      for (const [i, b] of versions.entries()) { const id = 'ABC'[i]; b.setAttribute('aria-pressed', id === mastering.version); b.classList.toggle('empty', mastering.on && !mastering.has(id)); }
      if (!mastering.on) return;
      refLine?.sync();
      if (hears === 'reference') { const want = mastering.loud - ref.now.lufs, by = ref.lift(mastering.loud); meters.sync(); dirty = true; $('matched').textContent = want - by > .1 ? `Reference is ${(want - by).toFixed(1)} dB quieter, or it would distort` : Math.abs(by) < .05 ? 'Same loudness' : `Reference turned ${by < 0 ? 'down' : 'up'} ${Math.abs(by).toFixed(1)} dB to match`; return; }
      meters.sync(); dirty = true;
      const short = db - mastering.lift;
      $('matched').textContent = mastering.pending ? 'Matching loudness…' : Math.abs(db) < .05 ? 'Same loudness' : short > .1 ? `Before is ${short.toFixed(1)} dB quieter, or it would distort` : `After is ${Math.abs(db).toFixed(1)} dB ${db > 0 ? 'louder' : 'quieter'}, evened out`;
    };

    // ---------- asking Claude
    const wish = $('master-wish'), asker = $('master-ask');
    let job = null; // {status: 'working' or 'ready', share, plan, stop}
    const told = () => { asker.classList.toggle('ready', job?.status === 'ready'); $('master-ask-state').textContent = !job ? '' : job.status === 'ready' ? 'Ready' : `${Math.round(job.share * 100)}%`; };
    asker.onclick = () => {
      const {left, bottom} = asker.getBoundingClientRect(), menu = list => DAW.menu({clientX: left, clientY: bottom, preventDefault() {}, stopPropagation() {}}, list, 'Ask Claude');
      if (job?.status === 'working') menu([{text: 'Stop', run: () => { quit(); say('Stopped asking Claude.'); }}]);
      else if (job) menu([{text: 'Review the suggestions…', run: review}, {text: 'Ask again…', run: hope}]);
      else hope();
    };
    const quit = () => { job?.stop?.(); job = null; told(); };
    function hope() {
      $('wish-text').textContent = `Claude measures ${mastering.stems.length ? 'the song and its stems' : 'the song'} and suggests what to add or change for ${DAW.GOALS.find(([id]) => id === mastering.goal)[1]}. You tick what to keep.${ref.now?.bands ? ' The reference is measured too, as a direction.' : ''}`;
      $('wish-note').textContent = '';
      wish.showModal();
    }
    $('wish-close').onclick = () => wish.close();
    $('wish-form').addEventListener('submit', e => { e.preventDefault(); question($('wish-ask').value.trim()); });
    async function question(ask) {
      let claude = null;
      try { claude = await window.claude?.use?.('sample') ?? null; } catch (e) { $('wish-note').textContent = DAW.masterWriter.why(e); return; }
      if (!claude) { $('wish-note').textContent = 'Claude can’t be asked from this window. Open the DAW in Claude, signed in to your account.'; return; }
      wish.close();
      const {look, prompt, read, why} = DAW.masterWriter, control = new AbortController(), {signal} = control, me = {status: 'working', share: 0, stop: () => control.abort()}, step = v => { if (job === me) { me.share = v; told(); } };
      quit(); job = me; told();
      say('Claude is looking at the song. You can go on working.');
      try {
        const j = await look(mastering, ask, {stopped: () => signal.aborted || !mastering.on, progress: x => step(x * .55)});
        if (!j || signal.aborted) return;
        step(.58);
        const answer = await claude.json(prompt(j), {signal, cache: false, modelTier: 'complex', onText: ({text}) => step(.6 + .38 * (1 - Math.exp(-text.length / 2500)))});
        if (signal.aborted) return;
        j.plan = read(answer, j);
        j.plan.changes = j.plan.changes.filter(c => DAW.mixWriter.explain(board(), j, c, 0));
        Object.assign(me, {status: 'ready', j}); told();
        say(j.plan.changes.length ? `Claude suggests ${j.plan.changes.length} ${j.plan.changes.length === 1 ? 'change' : 'changes'}. Press Ask Claude to review them.` : 'Claude suggests no changes. Press Ask Claude to read why.');
      } catch (e) { if (job !== me || signal.aborted) return; console.warn(e); quit(); say(why(e)); }
    }
    async function review() {
      const {j} = job, {plan} = j;
      if (j.version !== mastering.version && mastering.has(j.version)) version(j.version); // it was about that one
      const lines = plan.changes.map(c => DAW.mixWriter.explain(board(), j, c, 0)), all = lines.flatMap((x, i) => x ? [i] : []), on = new Set(all), ticks = new Map(), groups = new Map(), lost = lines.length - all.length;
      const every = h('button', {type: 'button', onclick: () => { const fill = on.size < all.length; on.clear(); for (const i of all) { if (fill) on.add(i); ticks.get(i).checked = fill; } show(); }});
      const show = () => { every.textContent = on.size < all.length ? 'All' : 'None'; every.hidden = all.length < 2; $('mixing-go').hidden = !all.length; $('mixing-go').disabled = !on.size; $('mixing-no').textContent = all.length ? 'Cancel' : 'Close'; $('mixing-go').textContent = on.size === 1 ? 'Make this change' : `Make ${on.size ? `${on.size} ` : ''}changes`; };
      for (const i of all) {
        const {strip, text} = lines[i], {on: who, why} = plan.changes[i], tick = h('input', {type: 'checkbox', checked: true, onchange: () => { if (tick.checked) on.add(i); else on.delete(i); show(); }}), g = groups.get(who) ?? h('section', {}, h('h3', {}, strip));
        ticks.set(i, tick); groups.set(who, g);
        g.append(h('label', {}, tick, h('span', {}, text, ...why ? [h('small', {}, why)] : [])));
      }
      $('mixing-title').textContent = plan.title === 'Mix changes' ? 'Mastering chain' : plan.title; $('mixing-text').textContent = plan.summary;
      $('mixing-list').replaceChildren(...groups.values()); $('mixing-list').hidden = !all.length; $('mixing-all').replaceChildren(every);
      $('mixing-note').textContent = [lost ? `${lost} left out, because the chain has changed since.` : '', all.length && (all.some(i => plan.changes[i].effect === 'maximizer') || mastering.tail) ? 'Afterward the Maximizer is set to your goal.' : ''].filter(Boolean).join(' ');
      show();
      if (await host.answer($('mixing')) !== 'yes' || !on.size) return;
      const n = DAW.masterWriter.apply(mastering, j, [...on].sort((a, b) => a - b)), {tail} = mastering, made = `${n} ${n === 1 ? 'change' : 'changes'} made. One Undo takes ${n === 1 ? 'it' : 'them'} back.`;
      quit(); choose(''); chosen = chain().effects[0]?.id ?? ''; draw();
      say(made);
      if (tail?.on) await toGoal(made);
    }
    /* Has the Maximizer at the end bring the song to the goal, as part of the last undo step. `made` says what has just been done. */
    async function toGoal(made) {
      const {tail} = mastering;
      const [, name, lufs] = DAW.GOALS.find(([id]) => id === mastering.goal), key = mastering.key(true), v = mastering.version, same = () => mastering.on && mastering.version === v && mastering.tail === tail && mastering.key(true) === key;
      const got = await aim(tail, lufs, {stopped: () => !same(), progress: x => { if (same()) say(`${made} Setting the Maximizer to ${name}, ${Math.round(x * 100)}%`); }}).catch(e => { console.error(e); return null; });
      if (!got || !same()) return;
      tail.set('gain', got.gain); mastering.changed(); open?.view.sync(); lamps();
      say(`${made} The song is at ${minus(got.lufs.toFixed(1))} LUFS${got.short ? `, as loud as it goes without being crushed` : ''}.${got.more ?? ''}`);
    }

    // ---------- keys, and every frame
    /* Space and Undo are the app's own. These are the rest. */
    function key(e) {
      if (e.metaKey || e.ctrlKey) { if (e.key.toLowerCase() === 'l') { e.preventDefault(); if (!e.repeat) loop.set(!board().loop.on); } return; }
      if (e.altKey) return;
      if (e.code === 'KeyB') { e.preventDefault(); if (!e.repeat) hear(mastering.comparing ? 'after' : 'before'); }
      if (e.code === 'KeyR' && !e.shiftKey) { e.preventDefault(); if (!e.repeat && ref.reel) hear(mastering.hears === 'reference' ? 'after' : 'reference'); }
      if (/^(Digit|Numpad)[123]$/.test(e.code) && !e.shiftKey) { e.preventDefault(); if (!e.repeat) version('ABC'[e.code.at(-1) - 1]); }
      if ((e.key === 'Delete' || e.key === 'Backspace') && e.target.closest?.('.m-tile')) { e.preventDefault(); remove(current()); hold(); }
    }
    function frame(now) {
      const t = transport().heard, {auto} = mastering.desk;
      if (auto.news.size) { auto.news.clear(); open?.view.sync(); host.buttons(true); }
      if (dirty) { dirty = false; drawSong(); }
      refLine?.frame();
      head.style.transform = `translateX(${Math.min(t, long()) * pps()}px)`;
      track.setAttribute('aria-valuenow', Math.round(t)); track.setAttribute('aria-valuetext', DAW.clock(t));
      drawTiles(now);
      meters.frame();
      open?.view.frame();
    }
    const out = DAW.masterExporter({mastering, project, say, remember: host.remember});
    return {items, export: out, get state() { return state(); }, enter, leave, frame, key, setLoop: on => loop.set(on), redraw: () => { dirty = true; open?.view.sync(); }, stop: () => { if (mastering.job) { mastering.stop(); if (box.open) box.close(); } }};
  };
}
