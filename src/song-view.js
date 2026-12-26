'use strict';
/* The "Ask Claude" window, the notice when an answer is ready, and the windows that import music or show changes to the mix.
   The work goes on in src/songwriter.js while all of these are closed. */
{
  const {h} = DAW, $ = id => document.getElementById(id), some = (n, what) => `${n} ${what}${n === 1 ? '' : 's'}`;
  const {span, describe, place, writeMidi, soundName} = DAW.Songwriter, list = new Intl.ListFormat('en');

  /* `host`: {project, transport, set, save, say, answer, leave(), added(channels, quiet, fresh), chosen(), master}. `set` holds the choices and
     the draft, `chosen` gives the selected strips, and `master` {get, set} is the master fader in decibels. */
  const LENGTHS = [['loop', '8 bars'], ['short', 'About 1 minute'], ['full', 'About 3 minutes']], CARES = [['quick', 'Quicker'], ['deep', 'Deeper']];
  DAW.songView = host => {
    const {project, transport, say, answer} = host, writer = DAW.songwriter = new DAW.Songwriter(project, () => host.master.get());
    const set = Object.assign(host.set, {make: 'song', count: 1, fit: true, length: 'full', care: 'deep', auto: false, scope: 'all', apply: false, draft: '', ...host.set}), box = $('songs'), draft = $('song-ask');
    const pick = (id, label, options) => DAW.choice({id, label, group: 'Song', options}, () => set[id], v => { set[id] = v; host.save(); form(); });

    // ---------- the request
    const rows = {
      make: pick('make', 'Make', [['song', 'A whole song'], ['tracks', 'Tracks'], ['mix', 'Changes to the mix']]),
      scope: pick('scope', 'Work on', [['all', 'The whole mix'], ['chosen', 'Selected tracks']]),
      count: pick('count', 'How many', [1, 2, 3, 4, 5, 6, 7, 8].map(n => [n, `${n}`])),
      fit: pick('fit', 'To go with', [[true, 'This project'], [false, 'Nothing else']]),
      length: pick('length', 'Length', LENGTHS),
      care: pick('care', 'Thinking', CARES),
      auto: pick('auto', 'When ready', [[false, 'Tell me'], [true, 'Import into this project']]),
      apply: pick('apply', 'When ready', [[false, 'Show me first'], [true, 'Make the changes']])
    };
    $('song-options').append(...Object.values(rows));
    draft.value = set.draft;
    const fits = () => set.make === 'tracks' && set.fit && !!project.clips.length;
    function form() {
      const fit = fits(), at = fit ? span(project) : null;
      rows.count.hidden = set.make !== 'tracks';
      rows.fit.hidden = set.make !== 'tracks' || !project.clips.length;
      const mix = set.make === 'mix', chosen = host.chosen();
      rows.length.hidden = fit || mix;
      rows.auto.hidden = mix; rows.scope.hidden = rows.apply.hidden = !mix;
      $('song-go').textContent = mix ? 'Work on it' : 'Write it';
      for (const r of Object.values(rows)) r.sync();
      draft.placeholder = mix ? 'Make the vocal clearer without making it louder, and tighten up the low end' : set.make === 'song' ? 'A slow, smoky trip-hop song in a minor key with upright bass, brushed drums and a lonely trumpet' : 'A walking upright bass line and soft brushed drums';
      $('song-note').textContent = writer.able === false ? 'This window can’t reach Claude. Open the DAW from claude.ai while you are signed in there.'
        : writer.able === undefined ? 'Connecting to Claude…'
        : mix ? !project.clips.length ? 'There is nothing in this project to mix yet.' : `${set.scope === 'chosen' ? `For ${chosen.length > 3 ? some(chosen.length, 'track') : list.format(chosen.map(s => s.name))}. ` : ''}Claude can’t hear, so the DAW measures ${project.loop.on ? 'your loop range' : 'parts of the song'} and sends the numbers with your settings. It can change volume, pan, buses, EQ and effects.`
        : `${fit ? `For ${at.bars === 1 ? `bar ${at.bar + 1}` : `bars ${at.bar + 1} to ${at.bar + at.bars}`}${project.loop.on ? ', your loop range' : ''}. Claude reads the notes on your tracks there, but can’t hear audio. ` : ''}Uses your own Claude account and its usage limits.`;
      $('song-go').disabled = !writer.able || !draft.value.trim() || mix && !project.clips.length;
    }
    draft.addEventListener('input', () => { set.draft = draft.value; host.save(); form(); });
    draft.addEventListener('keydown', e => { if (e.key === 'Enter' && (e.metaKey || e.ctrlKey)) { e.preventDefault(); $('song-form').requestSubmit(); } });
    $('song-form').addEventListener('submit', async e => {
      e.preventDefault();
      const ask = draft.value.trim().slice(0, 4000);
      if (!ask || !writer.able) return;
      const fit = fits(), where = fit ? span(project) : {};
      const job = set.make === 'mix' ? {ask, make: 'mix', care: set.care, auto: set.apply, strips: set.scope === 'chosen' ? host.chosen().map(s => s.id) : null} : {ask, make: set.make, count: set.count, length: set.length, care: set.care, auto: set.auto, fit, ...where, ...(fit ? {context: describe(project, where)} : {})};
      draft.value = set.draft = ''; host.save(); form();
      await DAW.desktop.mayNotify(); // so that its question comes before Claude's
      writer.add(job);
      $('song-list').firstElementChild?.scrollIntoView({block: 'nearest'});
    });
    $('song-close').onclick = () => box.close();
    $('songs-open').onclick = () => { box.showModal(); draw(); draft.focus(); };

    // ---------- the requests so far
    const line = j => {
      const name = j.plan?.title ?? (j.ask.length > 70 ? j.ask.slice(0, 68).trimEnd() + '…' : j.ask), button = (label, run, main) => h('button', {type: 'button', className: main ? 'main' : '', onclick: run}, label);
      const mix = j.make === 'mix' && j.status === 'ready', song = j.status === 'ready' && !mix ? writer.song(j) : null, bits = [];
      let text;
      if (mix) text = `${j.plan.changes.length ? `${some(j.plan.changes.length, 'change')} to the mix.` : j.plan.summary || 'No changes.'}${j.taken ? ' Made.' : ''}`; else
      if (song) text = `${some(song.tracks.length, 'track')}, ${some(j.plan.sections.reduce((n, s) => n + s.bars, 0), 'bar')}, ${Math.round(song.bpm)} BPM, ${song.key}.${j.dropped.length ? ` ${list.format(j.dropped.map(i => j.plan.tracks[i].name))} could not be written.` : ''}${j.taken ? ' Imported.' : ''}`;
      else text = j.status === 'waiting' ? 'Waits for the one before it.' : j.status === 'working' ? `${writer.doing}…` : j.error;
      if (j.status === 'working') bits.push(h('progress', {max: 1, value: writer.share, 'aria-label': 'Writing'}));
      const remove = async () => {
        if (Object.keys(j.texts).length) {
          $('sure-title').textContent = `Are you sure you want to delete ${name}?`;
          $('sure-lost').textContent = j.taken ? j.make === 'mix' ? 'Changes you made stay in the project.' : 'Tracks you imported stay in the project.' : j.make === 'mix' ? 'You have not made its changes, and Undo can’t bring it back.' : 'You have not imported it, and Undo can’t bring it back.';
          if (await answer($('sure')) !== 'yes') return;
        }
        writer.remove(j);
      };
      const keys = mix ? [button(j.plan.changes.length ? 'Review…' : 'Read…', () => review(j), !j.taken)] : song ? [button('Import…', () => bring(j), !j.taken), button('Save .mid', () => file(j, song))] : j.status === 'stopped' ? [button('Go on', () => writer.resume(j), true)] : [button('Stop', () => writer.stop(j))];
      if (j.status === 'ready' || j.status === 'stopped') { const x = h('button', {type: 'button', className: 'close', 'aria-label': `Delete ${name}`, onclick: remove}); x.append(DAW.icon('close')); keys.push(x); }
      return h('li', {}, h('div', {}, h('b', {}, name), h('p', {}, text), ...bits), h('span', {}, keys));
    };
    /* In a project that was started from a request, and has nothing in it yet, the empty timeline tells how far the song is. */
    const pending = () => {
      const j = writer.jobs.find(j => j.home === project.id && !j.taken), box = $('empty-song');
      box.hidden = !j;
      if (!j) return;
      const [text, bar, key] = box.children, off = j.status === 'stopped', done = j.status === 'ready';
      text.textContent = off ? j.error : done ? `${j.plan.title} is ready.` : j.status === 'waiting' ? 'Claude starts on this song after the request before it.' : `${writer.doing}…`;
      bar.hidden = j.status !== 'working'; bar.value = writer.share;
      key.textContent = off ? 'Go on' : done ? 'Import…' : 'Stop';
      key.onclick = () => off ? writer.resume(j) : done ? bring(j) : writer.stop(j);
    };
    /* Writes a song for the project that is open, which was just started for it. */
    const begin = async ask => {
      const home = project.id;
      await DAW.desktop.mayNotify();
      writer.add({ask: ask.slice(0, 4000), make: 'song', count: 1, length: set.length, care: set.care, auto: false, fit: false, home});
    };
    let drawn = '';
    const draw = () => {
      const {jobs, busy} = writer, news = jobs.filter(j => j.status === 'ready' && !j.taken && (j.make !== 'mix' || j.plan.changes.length)), open = $('songs-open');
      open.classList.toggle('busy', !!busy); open.classList.toggle('news', !busy && !!news.length);
      open.style.setProperty('--done', Math.round(writer.share * 100) + '%');
      $('songs-state').textContent = busy ? `${Math.round(writer.share * 100)}%` : news.length ? `${news.length} ready` : '';
      if (!news.length) DAW.desktop.badge('');
      form(); pending();
      if (!box.open) { drawn = ''; return; }
      // while only the progress moves, the row stays, so that its buttons can be pressed
      const now = JSON.stringify([writer.doing, jobs.map(j => [j.id, j.status, j.plan?.title, j.taken, j.error, j.dropped])]);
      if (now === drawn) { const p = $('song-list').querySelector('progress'); if (p) p.value = writer.share; return; }
      drawn = now;
      $('song-list').replaceChildren(...jobs.map(line));
    };
    box.addEventListener('close', () => { drawn = ''; });
    writer.onchange = draw;

    async function file(j, song, picks) {
      try {
        const name = song.title.replace(/[\/\\:*?"<>|\x00-\x1f]/g, '-').replace(/^\.+/, '') || 'Song', saved = await DAW.desktop.save(`${name}.mid`, writeMidi(song, picks), await DAW.desktop.canSave());
        $('song-note').textContent = saved.text; say(saved.text);
      } catch (e) { $('song-note').textContent = e.message; }
    }

    // ---------- import
    const go = {into: 'here', at: 'start', plain: false};
    /* Asks which tracks, and where to, and puts them there. */
    async function bring(j) {
      hush();
      const song = writer.song(j), busy = !!project.clips.length, on = new Set(song.tracks.keys());
      go.into = j.fit || !busy || j.home === project.id || j.make === 'tracks' ? 'here' : 'new';
      go.at = j.fit ? 'fit' : busy ? 'end' : 'start';
      const choose = (id, label, options) => DAW.choice({id, label, group: 'Import', options}, () => go[id], v => { go[id] = v; show(); });
      const into = choose('into', 'Into', [['here', 'This project'], ['new', 'A new project']]);
      const at = choose('at', 'Starting at', [...j.fit ? [['fit', `Bar ${j.bar + 1}`]] : [], ['start', j.fit ? 'Bar 1' : 'The start'], ['playhead', 'The playhead'], ['end', 'After the last block']]);
      go.plain = false;
      const own = song.tracks.some(t => t.source && t.source !== 'midi'), plain = choose('plain', 'Sounds', [[false, 'As Claude chose'], [true, 'Plain MIDI tracks']]), sounds = song.tracks.map(() => h('span'));
      const boxes = song.tracks.map((t, i) => h('label', {}, h('input', {type: 'checkbox', checked: true, onchange: e => { if (e.target.checked) on.add(i); else on.delete(i); show(); }}), h('b', {}, t.name), sounds[i], h('small', {}, some(t.notes.length, 'note'))));
      const every = h('button', {type: 'button', onclick: () => { const all = on.size < boxes.length; boxes.forEach((b, i) => { b.firstChild.checked = all; if (all) on.add(i); else on.delete(i); }); show(); }});
      const show = () => {
        into.sync(); at.sync(); plain.sync();
        plain.hidden = !own;
        song.tracks.forEach((t, i) => { sounds[i].textContent = soundName(go.plain ? {program: t.program} : t); });
        into.hidden = !busy; at.hidden = !busy || go.into === 'new';
        every.textContent = on.size < boxes.length ? 'All' : 'None'; every.hidden = boxes.length < 2;
        $('bring-go').disabled = !on.size;
        $('bring-go').textContent = on.size && on.size < boxes.length ? `Import ${some(on.size, 'track')}` : 'Import';
        $('bring-note').textContent = busy && go.into === 'new' ? 'This takes the place of the project that is open now.'
          : busy && Math.abs(song.bpm - project.bpm) > .5 ? `Written at ${Math.round(song.bpm)} BPM. It will follow this project’s ${+project.bpm.toFixed(2)} BPM.` : '';
      };
      $('bring-title').textContent = `Import ${song.title}`;
      $('bring-tracks').replaceChildren(...boxes);
      $('bring-options').replaceChildren(plain, into, at);
      $('bring-all').replaceChildren(every);
      show();
      if (await answer($('bring')) !== 'yes' || !on.size) return;
      const fresh = go.into === 'new' && !!project.clips.length;
      if (fresh && !await host.leave()) return;
      put(j, song, [...on].sort((a, b) => a - b), fresh, go.at, false, go.plain);
      if (box.open) box.close();
    }
    /* `quiet` is an import nobody pressed a button for: it leaves the selection and the view alone. */
    function put(j, song, picks, fresh, at, quiet, plain) {
      if (fresh) { transport.pause(); transport.stop(); }
      const {meter} = project, playhead = meter.timeOf(meter.barNear(transport.heard));
      const made = project.edit(() => {
        if (fresh) project.fresh(song.title.slice(0, 80));
        else if (!project.clips.length && project.name === DAW.Project.UNNAMED) project.name = song.title.slice(0, 80);
        if (!project.clips.length) {
          project.bpm = song.bpm; meter.load([{bar: 0, beats: song.beats, unit: song.unit}]);
          at = 'start';
        }
        return place(project, song, picks, at === 'fit' ? meter.timeOf(j.bar) : at === 'playhead' ? playhead : at === 'end' ? meter.barAfter(project.end) : 0, plain);
      });
      j.taken++;
      writer.store(); hush(); draw();
      host.added(made, quiet, fresh);
      say(`Added ${some(made.length, 'track')} from ${song.title}. Undo takes ${made.length === 1 ? 'it' : 'them'} out again.`);
    }

    // ---------- changes to the mix
    const own = j => !j.project || j.project === project.id; // asked about the project that is open
    /* What changes `i` needs: the change that makes a new bus it is about. */
    const needs = (j, i) => { const c = j.plan.changes[i]; return j.plan.changes.flatMap((b, k) => k !== i && b.tracks && [c.on, c.to, c.key, ...c.tracks ?? [], ...c.bands?.map(b => b.set.key) ?? []].includes(b.on) ? [k] : []); };
    /* Lists the changes, track by track, and makes those that stay ticked. */
    async function review(j) {
      hush();
      const {plan} = j, able = own(j), said = plan.changes.map(c => able ? DAW.mixWriter.explain(project, j, c, host.master.get()) : null), on = new Set(said.flatMap((s, i) => s ? [i] : [])), rows = new Map(), groups = new Map();
      for (let i = 0; i < said.length; i++) if (needs(j, i).some(k => !on.has(k))) on.delete(i);
      const all = [...on];
      for (const i of all) {
        const tick = h('input', {type: 'checkbox', checked: true, onchange: () => { if (tick.checked) on.add(i); else on.delete(i); show(); }});
        rows.set(i, tick);
        const {strip, text} = said[i], {on: ref} = plan.changes[i], g = groups.get(ref) ?? h('section', {}, h('h3', {}, strip));
        groups.set(ref, g);
        g.append(h('label', {}, tick, h('span', {}, text, ...plan.changes[i].why ? [h('small', {}, plan.changes[i].why)] : [])));
      }
      const every = h('button', {type: 'button', onclick: () => { const fill = on.size < all.length; on.clear(); if (fill) for (const i of all) on.add(i); for (const [i, t] of rows) t.checked = fill; show(); }});
      const show = () => {
        for (const i of all) { const off = needs(j, i).some(k => !on.has(k)); if (off) { on.delete(i); rows.get(i).checked = false; } rows.get(i).disabled = off; }
        every.textContent = on.size < all.length ? 'All' : 'None'; every.hidden = all.length < 2;
        $('mixing-go').disabled = !on.size; $('mixing-go').hidden = !all.length;
        $('mixing-no').textContent = all.length ? 'Cancel' : 'Close';
        $('mixing-go').textContent = on.size === 1 ? 'Make this change' : `Make ${on.size || ''} changes`.replace('  ', ' ');
      };
      const lost = said.filter(s => s === null).length;
      $('mixing-title').textContent = plan.title;
      $('mixing-text').textContent = plan.summary;
      $('mixing-list').replaceChildren(...groups.values()); $('mixing-list').hidden = !all.length;
      $('mixing-all').replaceChildren(every);
      $('mixing-note').textContent = !able ? 'This was about another project. Open that one to make its changes.' : lost ? `${some(lost, 'change')} left out, because the project has changed since.` : '';
      show();
      if (await answer($('mixing')) !== 'yes' || !on.size) return;
      change(j, [...on].sort((a, b) => a - b));
      if (box.open) box.close();
    }
    /* Makes the changes, and shows a notice whose button switches between before and after. */
    function change(j, picks) {
      const n = DAW.mixWriter.apply(project, j, picks, host.master);
      j.taken++;
      writer.store(); draw(); host.save();
      const text = `${some(n, 'change')} made to the mix.`, {past, future} = project;
      let step = past.at(-1), back = false;
      const flip = h('button', {type: 'button', className: 'main', onclick: () => {
        if ((back ? future : past).at(-1) !== step) { hush(); say('You changed something else since. Use Undo in the header to go back step by step.'); return; }
        if (back) project.redo(); else project.undo();
        back = !back; step = (back ? project.future : project.past).at(-1);
        flip.textContent = back ? 'Redo' : 'Undo'; flip.closest('div#song-news').querySelector('p').textContent = back ? 'You hear the mix as it was before.' : text;
      }}, 'Undo');
      say(text);
      notice(j, text, flip, h('button', {type: 'button', onclick: hush}, 'Done'));
    }

    // ---------- the notice
    const hush = () => { $('song-news').hidden = true; };
    const notice = (j, text, ...keys) => {
      $('song-news').replaceChildren(h('div', {}, h('b', {}, j.plan.title), h('p', {}, text)), h('span', {}, keys));
      $('song-news').hidden = false;
    };
    /* Whether this is no time to change the project: in the middle of a recording, a drag or a question. */
    const later = j => { const wait = transport.recording || held || document.querySelector('dialog[open]:not(#songs)'); if (wait) setTimeout(() => { if (writer.job(j.id) && !j.taken) ready(j); }, 500); return wait; };
    const mixed = j => {
      const {title, changes} = j.plan, n = changes.length;
      if (j.auto && n && own(j)) {
        if (later(j)) return;
        const picks = changes.flatMap((c, i) => DAW.mixWriter.explain(project, j, c, host.master.get()) ? [i] : []);
        if (picks.length) { change(j, picks); DAW.desktop.notify(`${title}: ${some(picks.length, 'change')} made to the mix.`); return; }
      }
      const text = n ? `Ready to review: ${some(n, 'change')} to the mix.` : 'Claude suggests no changes.';
      DAW.desktop.notify(`${title}. ${text}`);
      if (n) DAW.desktop.badge(`${writer.jobs.filter(x => x.status === 'ready' && !x.taken).length}`);
      say(`${title}. ${text}`);
      notice(j, text, h('button', {type: 'button', onclick: hush}, 'Later'), h('button', {type: 'button', className: 'main', onclick: () => review(j)}, n ? 'Review…' : 'Read…'));
    };
    const ready = j => {
      if (j.make === 'mix') { mixed(j); return; }
      const song = writer.song(j), what = some(song.tracks.length, 'track');
      if (j.home === project.id && !project.clips.length) {
        if (later(j)) return;
        put(j, song, [...song.tracks.keys()], false, 'start', false);
        DAW.desktop.notify(`${song.title} is ready, and its ${what} ${song.tracks.length === 1 ? 'is' : 'are'} in your project.`);
        notice(j, `${what} added to ${project.name}.`, h('button', {type: 'button', onclick: hush}, 'OK'));
        return;
      }
      if (j.auto) {
        if (later(j)) return;
        put(j, song, [...song.tracks.keys()], false, j.fit ? 'fit' : 'end', true);
        DAW.desktop.notify(`${song.title} is ready, and its ${what} ${song.tracks.length === 1 ? 'is' : 'are'} in your project.`);
        notice(j, `${what} imported.`, h('button', {type: 'button', onclick: hush}, 'OK'));
        return;
      }
      DAW.desktop.notify(`${song.title} is ready to import: ${what}.`);
      DAW.desktop.badge(`${writer.jobs.filter(x => x.status === 'ready' && !x.taken).length}`);
      say(`${song.title} is ready to import.`);
      notice(j, `Ready to import: ${what}.`, h('button', {type: 'button', onclick: hush}, 'Later'), h('button', {type: 'button', className: 'main', onclick: () => bring(j)}, 'Import…'));
    };
    let held = false;
    addEventListener('pointerdown', () => { held = true; }, true);
    for (const n of ['pointerup', 'pointercancel', 'blur']) addEventListener(n, () => { held = false; }, true);
    writer.onready = ready;
    writer.open();
    form();
    return {draw: () => { form(); pending(); }, begin, set, lengths: LENGTHS, cares: CARES, get able() { return writer.able; }};
  };
}
