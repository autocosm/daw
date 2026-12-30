'use strict';
/* The project's name in the header, its menu, and the windows to name, save and open projects. See project-file.js for the files. */
{
  const {h} = DAW, $ = id => document.getElementById(id), HOME = '~/Music/Homemade DAW', NONE = DAW.Project.UNNAMED;
  const baseOf = path => path.split('/').pop(), folderOf = path => path.slice(0, path.lastIndexOf('/')) || '/';
  const nice = path => path.replace(/^\/Users\/[^/]+(?=\/|$)/, '~');

  /* host: {project, mastering: {state, items()}, say, answer(dialog), rewind(), create({name, bpm, beats, unit, tracks: [{type, name}]}), opened(), save(), ui,
     kinds, songs()}. `kinds` are the types of the starter tracks, in order, and `songs()` is the song view, for starting from a request to Claude.
     Which file a project belongs to is kept by the project's id, so that Undo after New or Open also goes back to the right file. */
  DAW.projectView = host => {
    const {project, say, ui} = host, files = new Map(); // project id -> {path, print, demo}; no path for a zip, `demo` for a demo song that is not saved yet
    const spots = new Map(); // project id -> a function that writes the zip where the person chose, until the window closes
    let busy = '', timer;
    const {mastering} = host; // see mastering-view.js
    if (ui.file) files.set(ui.file.id, ui.file);
    const file = () => files.get(project.id), print = () => DAW.printOf(project.toJSON());
    const link = (id, path, mark, demo = false) => {
      files.set(id, {id, path, print: mark, ...demo && {demo}});
      if (path) { ui.recent = [path, ...(ui.recent ?? []).filter(p => p !== path)].slice(0, 20); }
      host.save();
    };
    const changed = () => { const f = file(); return f ? f.print !== print() : !!project.clips.length; };

    // ---------- the button in the header
    const name = h('b'), state = h('span'), button = $('project');
    button.append(name, state, DAW.icon('fold'));
    const draw = () => {
      const now = busy || mastering.state || (!changed() ? '' : file() ? 'Edited' : 'Not saved');
      name.textContent = project.name;
      state.textContent = now;
      button.setAttribute('aria-label', `Project: ${project.name}${now ? `, ${now}` : ''}`);
      ui.file = file();
    };
    const soon = () => { clearTimeout(timer); timer = setTimeout(draw, 250); };
    const tell = text => { say(text); };
    /* Runs one job at a time. Resolves false when it did not work, or when another is under way. */
    const job = async (what, fn) => {
      if (busy) { say('Still working on the last one. Try again in a moment.'); return false; }
      busy = what; draw();
      try { return await fn(); }
      catch (e) { console.error(e); await fail(e.message || 'Something went wrong.'); return false; }
      finally { busy = ''; draw(); }
    };
    const fail = async text => { $('trouble-text').textContent = text; await host.answer($('trouble')); };

    // ---------- where a project goes: a folder the person chose, or a zip where this window has no access to the disk
    const folders = way => way === 'granted' || way === 'prompt';
    const HELP = {denied: 'Allow access…', wait: 'Try again', open: 'Open the app', install: 'Install as app'};
    const WHY = {
      granted: 'It gets a folder of its own, with its sounds inside.',
      prompt: 'It gets a folder of its own, with its sounds inside. Claude will first ask to give this app access to your computer, which it needs to save there.',
      denied: 'To save in a folder you choose, this app needs access to your computer. Without it, the project can only be downloaded as a zip.',
      wait: 'This app can’t reach the folders on your computer right now, so the project can only be downloaded as a zip.',
      open: 'Only the installed app can save in a folder you choose. This window downloads a zip, which you can open in the app.',
      install: 'Only the installed app can save in a folder you choose. This window downloads a zip, which you can open in the app.',
      get frame() { return `The zip has the project’s sounds inside. ${DAW.desktop.asking()}`; },
      none: 'It is saved as a zip with its sounds inside.'
    };
    /* A button that does what would give access, or nothing when there is nothing to do. `done` gets the new state. */
    const helper = (way, done, trouble) => HELP[way] && h('button', {type: 'button', onclick: async () => {
      try { await DAW.desktop.help(way); done(await DAW.desktop.access()); } catch (e) { trouble(e.message); }
    }}, HELP[way]);

    // ---------- the window for a new project, for the first save, and for a project's options
    const SIGNS = ['4/4', '3/4', '2/4', '5/4', '6/8', '7/8', '12/8'];
    /* What a new project starts with: nothing, tracks picked from a list, or a song that Claude writes. The list begins with one track of
       every kind each time; the way to start is remembered, and so is a request until it is used. */
    let wish = '';
    const starts = sync => {
      const pick = (id, label, options, get, set) => DAW.choice({id, label, group: 'New project', options}, get, set), song = host.songs().set;
      const list = h('ul', {'aria-label': 'Starter tracks'}), add = h('button', {type: 'button', onclick: () => { row('synth'); number(); list.lastChild.scrollIntoView({block: 'nearest'}); list.lastChild.querySelector('select').focus(); }}, 'Add a track');
      const number = () => [...list.children].forEach((li, i) => {
        const name = li.querySelector('input');
        name.placeholder = `Channel ${i + 1}`; name.setAttribute('aria-label', `Name of track ${i + 1}`);
        li.querySelector('select').setAttribute('aria-label', `Sound of track ${i + 1}`); li.querySelector('.close').setAttribute('aria-label', `Leave out track ${i + 1}`);
      });
      const row = type => {
        const x = h('button', {type: 'button', className: 'close', onclick: () => { const next = li.nextSibling ?? li.previousSibling; li.remove(); number(); (next?.querySelector('.close') ?? add).focus(); }});
        x.append(DAW.icon('close'));
        const li = h('li', {}, h('select', {}, host.kinds.map(t => h('option', {value: t, selected: t === type}, DAW.types[t].label))), h('input', {maxLength: 40, spellcheck: false, autocomplete: 'off'}), x);
        list.append(li);
      };
      host.kinds.forEach(row); number();
      const ask = h('textarea', {id: 'project-ask', rows: 4, maxLength: 4000, value: wish, placeholder: 'A slow, smoky trip-hop song in a minor key with upright bass, brushed drums and a lonely trumpet', oninput: () => { wish = ask.value; }});
      ask.addEventListener('keydown', e => { if (e.key === 'Enter' && (e.metaKey || e.ctrlKey)) { e.preventDefault(); $('project-form').requestSubmit(); } });
      const at = {how: ['blank', 'tracks', 'claude'].includes(ui.start) ? ui.start : 'tracks'};
      const how = pick('how', 'Start with', [['blank', 'No tracks'], ['tracks', 'Starter tracks'], ['claude', 'Ask Claude']], () => at.how, v => { at.how = v; show(); if (v === 'claude') ask.focus(); });
      const parts = {
        tracks: [h('div', {className: 'tall'}, h('span', {}, 'Tracks'), h('div', {id: 'start-tracks'}, list, add))],
        claude: [h('label', {className: 'tall'}, h('span', {}, 'Describe it'), ask), pick('length', 'Length', host.songs().lengths, () => song.length, v => { song.length = v; }), pick('care', 'Thinking', host.songs().cares, () => song.care, v => { song.care = v; })]
      };
      const show = () => { for (const [k, rows] of Object.entries(parts)) for (const r of rows) r.hidden = k !== at.how; sync(at.how); };
      return {rows: [how, ...parts.tracks, ...parts.claude], show, ask, get: () => ({start: at.how, ask: ask.value.trim(),
        tracks: at.how === 'tracks' ? [...list.children].map(li => ({type: li.querySelector('select').value, name: li.querySelector('input').value.trim()})) : []})};
    };
    /* kind: 'new', 'save' or 'options'. Resolves what was filled in, or null. `check` can refuse it with a reason. */
    const ask = (kind, set, check = () => '') => new Promise(done => {
      const box = $('project-box'), form = $('project-form'), note = $('project-note');
      const title = h('input', {maxLength: 80, value: set.name, spellcheck: false, autocomplete: 'off', required: true, id: 'project-name'});
      const row = (label, ...kids) => h('label', {}, h('span', {}, label), ...kids), line = (label, ...kids) => h('div', {}, h('span', {}, label), ...kids);
      const bpm = h('input', {type: 'number', min: 20, max: 300, step: .01, value: set.bpm ?? 120, id: 'project-bpm'});
      const sign = h('select', {id: 'project-sign'}, SIGNS.map(s => h('option', {value: s}, s)));
      const place = line('In'), rows = [row('Name', title)];
      const pace = h('div', {}, h('span', {}, 'Tempo'), bpm, h('i', {}, 'Signature'), sign);
      bpm.setAttribute('aria-label', 'Tempo'); sign.setAttribute('aria-label', 'Signature');
      const start = kind === 'new' && starts(how => {
        const able = host.songs().able;
        pace.hidden = how === 'claude';
        $('project-go').disabled = how === 'claude' && able === false;
        note.textContent = how !== 'claude' ? 'Mixes you export are named after the project.' : able === false ? 'This window can’t reach Claude. Open the DAW from claude.ai while you are signed in there.'
          : 'Claude picks the tempo and signature, and names the project if you leave it Untitled. Uses your own Claude account and its usage limits.';
      });
      const where = way => {
        set.way = way;
        const text = h('output', {}, folders(way) ? nice(set.folder) : way === 'none' && window.showSaveFilePicker ? 'You choose next' : 'Your downloads, as a zip');
        const change = folders(way) && h('button', {type: 'button', onclick: async () => {
          try {
            const disk = await DAW.desktop.disk();
            if (!disk) { where(await DAW.desktop.access()); return; }
            const to = await disk.choose('Choose a folder for your projects');
            if (to) set.folder = to;
            where('granted');
          } catch (e) { note.textContent = e.message; }
        }}, 'Change…');
        place.replaceChildren(place.firstChild, text, ...[change || helper(way, where, text => { note.textContent = text; })].filter(Boolean));
        $('project-go').textContent = folders(way) || way === 'none' ? 'Save' : 'Download zip';
        note.textContent = WHY[way];
      };
      if (kind === 'new') rows.push(...start.rows, pace);
      if (kind === 'save') rows.push(place);
      if (kind === 'options') rows.push(line('Saved in', h('output', {}, set.path ? nice(set.path) : set.zip ? 'A zip file' : 'Not saved on your computer yet'), set.show && h('button', {type: 'button', onclick: set.show}, 'Show in folder')),
        line('', h('button', {type: 'button', onclick: () => { box.close(); set.move(); }}, set.path ? 'Save somewhere else…' : 'Choose where to save…')));
      $('project-title').textContent = {new: 'New project', save: 'Save the project', options: 'Project options'}[kind];
      $('project-go').textContent = {new: 'Create', save: 'Save', options: 'Done'}[kind];
      $('project-rows').replaceChildren(...rows);
      $('project-go').disabled = false;
      if (start) start.show(); else note.textContent = 'Mixes you export take this name. A saved project’s folder takes it at the next save.';
      if (kind === 'save') where(set.way);
      let out = null;
      form.onsubmit = async e => {
        e.preventDefault();
        const got = {...set, name: title.value.trim(), bpm: DAW.clamp(+bpm.value || 120, 20, 300), beats: +sign.value.split('/')[0], unit: +sign.value.split('/')[1], ...start && start.get()};
        if (got.start === 'claude' && !got.ask) { note.textContent = 'Describe the music you want.'; start.ask.focus(); return; }
        const wrong = got.name ? await check(got) : 'Give the project a name.';
        if (wrong) { note.textContent = wrong; title.focus(); return; }
        out = got; box.close();
      };
      $('project-cancel').onclick = () => box.close();
      box.addEventListener('close', () => done(out), {once: true});
      box.showModal();
      title.focus(); title.select();
    });

    // ---------- saving
    /* Resolves whether the project is now in a file. */
    const save = async (as = false) => {
      if (busy) { say('Still working on the last one. Try again in a moment.'); return false; }
      let way = await DAW.desktop.access(), path = file()?.path, disk = path && folders(way) ? await DAW.desktop.disk() : null, spot = as ? null : spots.get(project.id);
      const gone = disk && !await disk.fs.exists(`${path}/project.json`);
      if (gone) say(`${nice(path)} is no longer there, so choose where to save.`);
      if (!spot && (!disk || gone || as)) {
        if (path && !disk) way = await DAW.desktop.access(); // it was just refused
        const got = await ask('save', {name: project.name, folder: path && !gone ? folderOf(path) : ui.home ?? HOME, way}, async g => {
          if (folders(g.way)) {
            disk = await DAW.desktop.disk();
            if (!disk) return 'This app was not given access to your computer, so it can’t save there.';
            return await disk.fs.exists(`${g.folder}/${DAW.fileName(g.name, NONE)}`) ? 'There is already something with that name in this folder. Choose another name.' : '';
          }
          disk = null;
          spot = g.way === 'none' ? await DAW.desktop.pick(`${DAW.fileName(g.name, NONE)}.zip`, {description: 'Project', accept: {'application/zip': ['.zip']}}) : null;
          return spot === false ? 'Choose where to save it, or press Cancel.' : '';
        });
        if (!got) return false;
        project.name = got.name;
        if (disk) {
          path = `${got.folder}/${DAW.fileName(got.name, NONE)}`;
          if (got.folder !== HOME || ui.home) ui.home = got.folder;
        }
      }
      if (disk) {
        return job('Saving…', async () => {
          const {id} = project, d = project.toJSON(), want = `${folderOf(path)}/${DAW.fileName(d.name, NONE)}`;
          if (want !== path && await disk.fs.exists(path) && (want.toLowerCase() === path.toLowerCase() || !await disk.fs.exists(want))) { // renamed here since the last save
            await disk.fs.rename(path, want);
            ui.recent = ui.recent?.filter(p => p !== path);
            path = want;
            link(id, path, ''); // so that a failure below still knows where the folder went
          }
          const lost = await DAW.saveFolder(project, d, path, disk, tell);
          link(id, path, DAW.printOf(d));
          say(`Saved ${d.name} in ${nice(folderOf(path))}.${DAW.lostSounds(lost)}`);
          return true;
        });
      }
      return job('Saving…', async () => {
        const {id} = project, d = project.toJSON(), {blob, lost} = await DAW.saveZip(project, d, tell), zip = spot?.file ?? `${DAW.fileName(d.name, NONE)}.zip`;
        if (spot) { await spot(blob); spots.set(id, spot); } else await DAW.desktop.offer(zip, blob);
        link(id, '', DAW.printOf(d));
        say(`Saved ${zip}.${DAW.lostSounds(lost)}`);
        return true;
      });
    };
    /* Call before anything takes the project's place. Resolves whether to go on. */
    const leave = async () => {
      if (busy) { say('Still saving. Try again in a moment.'); return false; }
      if (!changed()) return true;
      $('leave-title').textContent = `Save ${project.name} first?`;
      $('leave-text').textContent = file()?.demo ? 'You have changed this demo song.' : file() ? 'It has changes since it was last saved.' : 'It has not been saved on your computer.';
      const a = await host.answer($('leave'));
      return a === 'yes' ? save() : a === 'drop';
    };

    // ---------- new and open
    const fresh = async () => {
      if (!await leave()) return;
      const got = await ask('new', {name: NONE, bpm: 120}, g => g.start === 'claude' && host.songs().able === undefined ? 'Still connecting to Claude. Try again in a moment.' : '');
      if (!got) return;
      ui.start = got.start;
      host.create(got);
      draw();
      if (got.start === 'claude') { wish = ''; host.songs().begin(got.ask); }
      say(`Started ${got.name}. ${got.start === 'claude' ? 'Claude is writing the music, and you can keep working meanwhile. ' : ''}Undo goes back to the project before.`);
    };
    const load = (get, path, demo) => job('Opening…', async () => {
      host.rewind();
      const lost = await get();
      host.opened();
      link(project.id, path, print(), demo);
      say(`Opened ${project.name}.${DAW.lostSounds(lost)}`);
      return true;
    });
    const openAt = (disk, path) => load(() => DAW.openFolder(project, path, disk, tell), path);
    const found = async disk => {
      const homes = [...new Set([HOME, ui.home ?? HOME])], at = new Set(ui.recent ?? []);
      for (const home of homes) for (const x of await disk.fs.readdir(home).catch(() => [])) if (x.isDirectory) at.add(`${home}/${x.name}`);
      const all = await Promise.all([...at].map(async path => { const s = await disk.fs.stat(`${path}/project.json`).catch(() => null); return s && {path, when: s.mtimeMs}; }));
      return all.filter(Boolean).sort((a, b) => b.when - a.when);
    };
    const openDemo = demo => load(async () => { tell(`Making ${demo.name}…`); await DAW.openDemo(project, demo); return 0; }, '', true);
    const long = d => { let beats = 0; for (let bar = 1; bar <= d.bars; bar++) beats += (d.meter ?? [[1, 4]]).findLast(m => m[0] <= bar)[1]; const s = Math.round(beats * 60 / d.bpm); return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`; };
    const day = new Intl.DateTimeFormat('en', {dateStyle: 'medium', timeStyle: 'short'});
    const open = async () => {
      if (!await leave()) return;
      const box = $('open-box'), disk = await DAW.desktop.disk(), way = disk ? 'granted' : await DAW.desktop.access(), all = disk ? await found(disk) : [];
      const go = fn => { box.close(); fn(); };
      $('open-list').replaceChildren(...all.map(x => h('li', {}, h('button', {type: 'button', onclick: () => go(() => openAt(disk, x.path))}, h('b', {}, baseOf(x.path)), h('span', {}, day.format(x.when)), h('small', {}, nice(folderOf(x.path)))))));
      $('open-demos').replaceChildren(...DAW.demos.map(d => h('li', {}, h('button', {type: 'button', onclick: () => go(() => openDemo(d))}, h('b', {}, d.name), h('span', {}, `${long(d)}, ${d.bpm} BPM`), h('small', {}, d.about)))));
      const aid = disk ? null : helper(way, now => { if (now !== way) { box.close(); open(); } }, text => { $('open-note').textContent = text; });
      $('open-help').replaceChildren(...aid ? [aid] : []);
      $('open-note').textContent = !disk ? `Choose a project zip that you saved before, or a demo song.${HELP[way] ? ` ${way === 'open' || way === 'install' ? 'Projects in folders open in the installed app.' : 'Projects in folders can’t be read until this app has access to your computer.'}` : ''}` : all.length ? '' : `There are no projects in ${nice(ui.home ?? HOME)} yet.`;
      $('open-folder').hidden = !disk;
      $('open-folder').onclick = async () => {
        try {
          const path = await disk.choose('Choose a project folder');
          if (!path) return;
          if (!await disk.fs.exists(`${path}/project.json`)) { $('open-note').textContent = `${baseOf(path)} is not a project folder. Choose the folder that has project.json in it.`; return; }
          go(() => openAt(disk, path));
        } catch (e) { $('open-note').textContent = e.message; }
      };
      $('open-zip').onchange = e => { const f = e.target.files[0]; e.target.value = ''; if (f) go(() => load(() => DAW.openZip(project, f, tell), '')); };
      box.showModal();
    };
    $('open-close').onclick = () => $('open-box').close();

    const show = path => DAW.desktop.disk().then(disk => disk?.show(`${path}/project.json`)).catch(e => say(e.message));
    const options = async () => {
      const path = file()?.path, got = await ask('options', {name: project.name, path, zip: !!file() && !file().demo, show: path && (() => show(path)), move: () => save(true)});
      if (!got || got.name === project.name) return;
      project.name = got.name;
      host.save(); draw();
      say(`This project is now called ${got.name}.`);
    };

    button.onclick = e => {
      const r = button.getBoundingClientRect(), path = file()?.path;
      DAW.menu({preventDefault() {}, stopPropagation() {}, target: button, clientX: r.left - 2, clientY: r.bottom}, [
        {text: 'New project…', run: fresh}, {text: 'Open…', key: '⌘O', run: open}, '-',
        {text: 'Save', key: '⌘S', run: () => save()}, {text: 'Save as…', key: '⇧⌘S', run: () => save(true)}, '-', ...mastering.items(), '-',
        {text: 'Project options…', run: options}, path && {text: 'Show in folder', run: () => show(path)}], 'Project');
    };
    draw();
    return {soon, draw, save, open, leave};
  };
}
