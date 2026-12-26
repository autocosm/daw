'use strict';
/* What the installed desktop app adds: its window size and icon, and reading the Mac's
   instrument bank, and writing exports and projects to disk. Elsewhere it offers the install button and downloads. */
{
  const desk = DAW.desktop = {fs: false, onready: null};
  let api = null, begun;
  const started = new Promise(r => { begun = r; }); // `api` is known

  const icon = () => {
    const c = document.createElement('canvas'), g = c.getContext('2d');
    c.width = c.height = 256;
    g.beginPath(); g.roundRect(12, 12, 232, 232, 52); g.clip();
    g.fillStyle = '#1c1a26'; g.fillRect(0, 0, 256, 256);
    [['#79bcd1', 34, 150], ['#f2bd3a', 78, 122], ['#f0835f', 50, 96], ['#c3a0e0', 104, 112]].forEach(([paint, x, w], i) => {
      g.fillStyle = paint;
      g.beginPath(); g.roundRect(x, 44 + i * 44, w, 34, 8); g.fill();
    });
    g.fillStyle = '#fff'; g.fillRect(141, 26, 7, 204);
    return c.toDataURL('image/png');
  };

  /* Reads the bank behind macOS's General MIDI synth. The first call asks the person for access. */
  desk.readMacBank = async () => {
    const bytes = await api.fs.readFile(DAW.midiBank.path), copy = new Uint8Array(bytes); // our own buffer, whatever arrived
    return DAW.midiBank.load(copy.buffer, 'gs_instruments.dls');
  };

  /* ---------- saving a file
     The installed app writes to the Downloads folder. Elsewhere the page offers the file as a
     download, where Claude does not allow WAV or MIDI, so those go in a zip. */
  /* Whether this window can work with folders on the computer, and if not, what would help:
     'granted'; 'prompt', when the person has yet to be asked, which happens again after every update; 'denied', when they said no;
     'wait', when Claude cannot tell at the moment; 'open' or 'install', when only the installed app can; 'frame' in Claude's own
     window or page, where browsers never let a page ask where a file goes; 'none' when the page is open by itself. */
  desk.access = async () => {
    await Promise.race([started, new Promise(r => setTimeout(r, 4000))]);
    if (api?.fs) { const state = await api.permissions.state('full-access').catch(() => 'unavailable'); return state === 'unavailable' ? 'wait' : state; }
    const state = await api?.install?.state().catch(() => '');
    return !stuck && state === 'installed' && api.install.open ? 'open' : !stuck && state === 'available' ? 'install' : window !== window.top ? 'frame' : 'none';
  };
  let stuck = false; // the app cannot be installed or opened here, for example because the Mac is too old for it
  /* What asks where to save each file, in the words of this browser's settings. */
  desk.asking = () => {
    const ua = navigator.userAgent;
    if (/Electron/.test(ua)) return 'To choose a place each time, open this page in a browser such as Chrome and let it ask where to save downloads.';
    const [name, setting] = /Firefox/.test(ua) ? ['Firefox', '“Always ask you where to save files”, under General'] : /Edg\//.test(ua) ? ['Edge', '“Ask me what to do with each download”, under Downloads'] :
      /Chrome/.test(ua) ? ['Chrome', '“Ask where to save each file before downloading”, under Downloads'] : ['Safari', '“File download location: Ask for each download”, under General'];
    return `To choose a place each time, turn on ${setting}, in the settings of ${name}.`;
  };
  /* Does what `access` said would help. Call it from a click. */
  desk.help = async way => {
    if (way === 'denied') await api.permissions.manage();
    else if (way === 'prompt') await api.permissions.request(['full-access']);
    else if (way === 'open' || way === 'install') {
      const got = await api.install[way === 'open' ? 'open' : 'request']();
      if (got === 'failed' || got === 'unavailable') stuck = true;
    }
  };
  /* The browser's own window to choose where a file goes, for windows without access. Resolves a function that writes the file,
     false when the person closed it, or null where the browser does not allow it. Call it from a click, before slow work. */
  desk.pick = async (name, type) => {
    if (!window.showSaveFilePicker) return null;
    try {
      const file = await window.showSaveFilePicker({suggestedName: name, types: [type]});
      const write = async data => { const out = await file.createWritable(); await out.write(data); await out.close(); };
      return Object.assign(write, {file: file.name});
    } catch (e) { return e.name === 'AbortError' ? false : null; }
  };
  /* Asks for access if it is needed. Call this before slow work, so the question does not come after it. */
  desk.canSave = async () => {
    if (!api?.fs) return null;
    let state = await api.permissions.state('full-access').catch(() => 'unavailable');
    if (state === 'prompt') state = (await api.permissions.request(['full-access']).catch(() => ({})))['full-access'];
    return state === 'granted' ? 'downloads-folder' : null;
  };
  const HOME = '~/Downloads/';
  /* A name that nothing in Downloads has yet, so that no file is ever replaced. */
  const unused = async (stem, ext = '') => { let free = stem + ext; for (let i = 2; await api.fs.exists(HOME + free); i++) free = `${stem} ${i}${ext}`; return free; };
  /* Writes a file in pieces under a passing name, and then gives it its own. */
  const write = async (path, data) => {
    const {fs} = api, part = `${path}.${DAW.uid()}.part`, size = 8 << 20;
    try {
      await fs.writeFile(part, data.slice(0, size));
      for (let i = size; i < data.length; i += size) await fs.appendFile(part, data.slice(i, i + size));
      await fs.rename(part, path);
    } catch (e) {
      await fs.rm(part, {force: true}).catch(() => {});
      throw new Error(/^ENOSPC/.test(e.message) ? 'Your disk is full.' : `${path.split('/').pop()} could not be written. ${e.message}`);
    }
  };
  /* ---------- projects on disk (see project-file.js)
     Resolves {fs, read, write, choose, show}, or null where the app has no access to the disk. The first call asks for it. */
  desk.disk = async () => {
    if (!await desk.canSave()) return null;
    const {fs, shell, childProcess} = api, quote = s => `'${s.replace(/'/g, `'\\''`)}'`;
    /* A file as bytes. One too big to be read at once is cut into pieces in a temporary folder first. */
    const read = async path => {
      try { return await fs.readFile(path); } catch (e) { if (!/^EFBIG/.test(e.message)) throw e; }
      const full = await fs.realpath(path), {stdout} = await childProcess.exec('mktemp -d'), dir = stdout.trim();
      if (!dir.startsWith('/')) throw new Error(`${path.split('/').pop()} is too big to read.`);
      try {
        const cut = await childProcess.exec(`split -a 4 -b 4194304 ${quote(full)} ${quote(dir + '/p')}`);
        if (cut.code) throw new Error(`${path.split('/').pop()} could not be read. ${cut.stderr}`);
        const all = new Uint8Array((await fs.stat(full)).size);
        let at = 0;
        for (const {name} of (await fs.readdir(dir)).sort((a, b) => a.name < b.name ? -1 : 1)) { const part = await fs.readFile(`${dir}/${name}`); all.set(part, at); at += part.length; }
        if (at !== all.length) throw new Error(`${path.split('/').pop()} could not be read whole.`);
        return all;
      } finally { await fs.rm(dir, {recursive: true, force: true}).catch(() => {}); }
    };
    /* The Mac's own window to choose a folder. Resolves its path, or '' when closed. */
    const choose = async prompt => {
      const r = await childProcess.exec(`osascript -e 'activate' -e 'POSIX path of (choose folder with prompt "${prompt}")'`);
      if (r.code && !/-128/.test(r.stderr)) throw new Error('The window to choose a folder could not be opened.');
      return r.code ? '' : r.stdout.trim().replace(/(.)\/$/, '$1');
    };
    return {fs, read, write, choose, show: path => shell.showItemInFolder(path)};
  };
  const offer = desk.offer = async (name, data) => {
    if (window.claude?.use) {
      let downloads = null;
      try { downloads = await window.claude.use('downloads'); } catch { /* not offered here */ }
      if (!downloads) throw new Error('This window can’t save files. Open the installed app and allow it access to your computer.');
      try { await downloads.save({filename: name, data}); }
      catch (e) { throw new Error(e.code === 'declined' ? 'You chose not to save it.' : e.code === 'rate_limited' ? 'Claude is still asking about another file. Try again in a moment.' : `This window can’t save the file. ${e.message ?? ''}`); }
      return;
    }
    const a = document.createElement('a'); // opened straight from disk, for development
    a.href = URL.createObjectURL(data); a.download = name; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 60000);
  };
  /* Resolves {text, show}: what happened, and a way to show the file if there is one. */
  desk.save = async (name, data, place) => {
    if (place === 'downloads-folder') {
      const [, stem, ext] = name.match(/^(.*)(\.\w+)$/), free = await unused(stem, ext);
      await write(HOME + free, data);
      return {text: `Saved ${free} to your Downloads folder.`, show: () => api.shell.showItemInFolder(HOME + free)};
    }
    const zip = /\.(wav|mid)$/.test(name) && !!window.claude?.use, file = zip ? name.replace(/\w+$/, 'zip') : name;
    await offer(file, zip ? DAW.zip([{name, data}]) : new Blob([data]));
    return {text: zip ? `Saved ${file}, with the ${name.endsWith('.wav') ? 'WAV' : 'MIDI file'} inside.` : `Saved ${file}.`};
  };
  /* Several files that belong together: a new folder in Downloads, or one zip. `add` each file, then `close`, which resolves what `save` does. */
  desk.folder = async (name, place) => {
    const some = n => `${n} ${n === 1 ? 'file' : 'files'}`, list = [];
    if (place === 'downloads-folder') {
      let free = null;
      return {
        async add(file, data) {
          if (!free) { free = await unused(name); await api.fs.mkdir(HOME + free).catch(e => { throw new Error(`A folder could not be made in Downloads. ${e.message}`); }); }
          await write(`${HOME}${free}/${file}`, data);
          list.push(file);
        },
        close: async () => ({text: `Saved ${some(list.length)} to ${free} in your Downloads folder.`, show: () => api.shell.showItemInFolder(`${HOME}${free}/${list[0]}`)})
      };
    }
    return {
      async add(file, data) { list.push({name: file, data}); },
      async close() { await offer(`${name}.zip`, DAW.zip(list)); return {text: `Saved ${name}.zip, with ${some(list.length)} inside.`}; }
    };
  };

  // ---------- telling the person about something while they are elsewhere
  /* Asks once for leave to notify. Call it from a click. */
  desk.mayNotify = async () => {
    if (!api?.notification) return;
    try { if (await api.permissions.state('notifications') === 'prompt') await api.permissions.request(['notifications']); } catch { /* the notice in the window has to do */ }
  };
  desk.notify = async body => {
    if (!api?.notification || document.hasFocus()) return; // in front of them already
    try { if (await api.permissions.state('notifications') === 'granted') await api.notification.show({body: body.slice(0, 300)}); } catch { /* the same */ }
  };
  let badge = '';
  desk.badge = text => { if (text !== badge) { badge = text; api?.app?.dock.setBadge(text).catch(() => {}); } };

  const installButton = async () => {
    const b = document.getElementById('install'), install = api?.install;
    if (!install) return;
    const show = state => {
      if (state === 'opened' || state === 'canceled') return;
      const open = state === 'installed' && install.open;
      b.hidden = !(open || state === 'available');
      b.textContent = open ? 'Open the app' : 'Install as app';
      b.onclick = () => install[open ? 'open' : 'request']().then(show, () => {});
    };
    show(await install.state());
  };

  desk.start = async () => {
    try { api = await window.claude?.use?.('desktop'); } catch { api = null; }
    begun();
    if (!api) return;
    if (!api.window) { installButton().catch(() => {}); return; }
    api.app?.dock.setIcon(icon()).catch(() => {});
    // the same options every time: a change rebuilds the window
    api.window.setOptions({width: 1440, height: 900, minWidth: 960, minHeight: 680}).catch(() => {});
    if (!api.fs || await api.os?.platform().catch(() => '') !== 'darwin') return;
    const state = await api.permissions.state('full-access').catch(() => 'unavailable');
    desk.fs = state !== 'unavailable' && state !== 'denied';
    desk.onready?.();
    if (state === 'granted' && !DAW.midiBank.current) desk.readMacBank().catch(() => {});
  };
}
