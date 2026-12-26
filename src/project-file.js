'use strict';
/* A project as files. On the Mac it is a folder:
     My song/project.json     {app, format, name, saved, files: [{id, name, file}], project}, with `project` as Project.toJSON gives it
     My song/Audio/           the sounds it uses, under their own names
   In a browser it is a zip of that folder. Either can be opened in either place.
   A stereo sound made of two files is {id, name, pair: [id, id]}, and a sound played backward {id, name, back: id}. A sound that was already lost is {id, name, missing: true}. */
{
  const FORMAT = 1, INDEX = 'project.json', SOUNDS = 'Audio';
  const list = n => new Intl.ListFormat('en').format(n);

  /* A short print of everything a file would hold, to tell whether anything has changed since it was saved. */
  DAW.printOf = d => {
    const text = JSON.stringify({...d, id: 0});
    let a = 0xdeadbeef, b = 0x41c6ce57;
    for (let i = 0; i < text.length; i++) { const c = text.charCodeAt(i); a = Math.imul(a ^ c, 2654435761); b = Math.imul(b ^ c, 1597334677); }
    return `${text.length}-${(a >>> 0).toString(36)}-${(b >>> 0).toString(36)}`;
  };

  const keyOf = id => id.startsWith('clip-') ? id : 'audio-' + id; // clip-N: files saved by the first version
  /* The ids of the sounds a saved project names. A pair's two halves are not among them. */
  const named = d => new Set(d.channels.flatMap(c => [...(c.clips ?? []).filter(k => k.kind === 'audio').map(k => k.fileId), ...(c.frozen ?? []).map(k => k.fileId),
    c.sources?.audio?.fileId, ...(c.sources?.drums?.pads ?? []).map(p => p.file?.fileId)]).filter(Boolean));
  /* Every sound of a project, halves included: id -> {name, pair, size, bytes()}, or {name, missing}. Sounds are read one at a time, when asked for. */
  const gather = async (project, d) => {
    const all = new Map(), todo = [...named(d)];
    for (const id of todo) {
      if (all.has(id)) continue;
      const saved = await DAW.files.get(keyOf(id)), held = project.pool.get(id);
      if (saved?.pair) { all.set(id, {name: saved.fileName, pair: saved.pair}); todo.push(...saved.pair); }
      else if (saved?.back) { all.set(id, {name: saved.fileName, back: saved.back}); todo.push(saved.back); }
      else if (saved?.buffer) all.set(id, {name: saved.fileName, size: saved.buffer.byteLength, bytes: async () => new Uint8Array((await DAW.files.get(keyOf(id))).buffer)});
      else if (held?.buffer) { // storage had no room for it
        const b = held.buffer, wide = b.numberOfChannels > 1;
        all.set(id, {name: held.name.replace(/\.\w{2,4}$/, '') + '.wav', size: 44 + b.length * (wide ? 8 : 4), bytes: async () => { const s = await DAW.inMemory(b); return DAW.writeWav({left: s.getChannelData(0), right: wide ? s.getChannelData(1) : null, rate: s.sampleRate}, 32); }});
      } else all.set(id, {name: held?.name || 'A sound', missing: true});
    }
    return all;
  };
  const soundName = name => { const [, stem, ext] = name.match(/^(.*?)(\.\w{2,4})?$/s); return [DAW.fileName(stem, 'Sound'), ext ?? '.wav']; };

  /* Writes a project through `to`: {before (the last index saved there, or null), taken (names in use), size(file), put(path, bytes)}.
     A sound that is already there is left alone, so that saving again only writes what is new. Returns the names of lost sounds. */
  const write = async (project, d, to, tell) => {
    const all = await gather(project, d), used = new Set(to.taken.map(x => x.toLowerCase())), files = [], lost = [];
    // first-version ids are only unique on one computer
    const fresh = id => id.startsWith('clip-') ? `${id.replace('clip-', 'c')}-${project.id}` : id;
    let n = 0;
    for (const [id, x] of all) {
      n++;
      const entry = {id: fresh(id), name: x.name};
      files.push(entry);
      if (x.missing) { entry.missing = true; lost.push(x.name); continue; }
      if (x.pair) { entry.pair = x.pair.map(fresh); continue; }
      if (x.back) { entry.back = fresh(x.back); continue; }
      const had = to.before?.files?.find(f => f.id === entry.id)?.file;
      if (had && await to.size(`${SOUNDS}/${had}`) === x.size) { entry.file = had; continue; }
      const [stem, ext] = soundName(x.name);
      let file = stem + ext;
      for (let i = 2; used.has(file.toLowerCase()); i++) file = `${stem} ${i}${ext}`;
      used.add(file.toLowerCase());
      tell(`Saving sound ${n} of ${all.size}…`);
      await to.put(`${SOUNDS}/${file}`, await x.bytes());
      entry.file = file;
    }
    const inside = JSON.parse(JSON.stringify(d).replace(/"fileId":"(clip-\d+)"/g, (_, id) => `"fileId":"${fresh(id)}"`));
    delete inside.id;
    await to.put(INDEX, new TextEncoder().encode(JSON.stringify({app: 'Homemade DAW', format: FORMAT, name: d.name, saved: new Date().toISOString(), files, project: inside})));
    return lost;
  };

  DAW.saveFolder = async (project, d, path, disk, tell) => {
    const {fs} = disk;
    await fs.mkdir(`${path}/${SOUNDS}`, {recursive: true});
    const before = await fs.readFile(`${path}/${INDEX}`, 'utf8').then(JSON.parse).catch(() => null);
    return write(project, d, {before, taken: (await fs.readdir(`${path}/${SOUNDS}`)).map(x => x.name),
      size: f => fs.stat(`${path}/${f}`).then(s => s.size, () => -1), put: (f, data) => disk.write(`${path}/${f}`, data)}, tell);
  };
  /* The project as {blob, lost}, a zip. */
  DAW.saveZip = async (project, d, tell) => {
    const files = [], top = DAW.fileName(d.name, 'Untitled');
    let size = 0;
    const lost = await write(project, d, {before: null, taken: [], size: async () => -1, put: async (f, data) => {
      if ((size += data.length) > 4e9) throw new Error('This project is over 4 GB, which is too big for a zip. The installed app saves it as a folder.');
      files.push({name: `${top}/${f}`, data});
    }}, tell);
    return {blob: DAW.zip(files), lost};
  };

  /* Reads zips, including one the Finder made: resolves a function from a name to its bytes, with `names`. */
  const readZip = async file => {
    const view = async (a, b) => new DataView(await file.slice(a, b).arrayBuffer()), from = Math.max(0, file.size - 65557), tail = await view(from, file.size);
    let e = tail.byteLength - 22;
    while (e >= 0 && tail.getUint32(e, true) !== 0x06054b50) e--;
    if (e < 0) throw new Error('This is not a zip file.');
    const at = tail.getUint32(e + 16, true), dir = await view(at, at + tail.getUint32(e + 12, true)), map = new Map();
    for (let p = 0; p + 46 <= dir.byteLength && dir.getUint32(p, true) === 0x02014b50;) {
      const n = dir.getUint16(p + 28, true), name = new TextDecoder().decode(new Uint8Array(dir.buffer, p + 46, n));
      map.set(name.normalize('NFC'), {how: dir.getUint16(p + 10, true), size: dir.getUint32(p + 20, true), at: dir.getUint32(p + 42, true)});
      p += 46 + n + dir.getUint16(p + 30, true) + dir.getUint16(p + 32, true);
    }
    const read = async name => {
      const x = map.get(name.normalize('NFC'));
      if (!x) throw new Error('ENOENT');
      const head = await view(x.at, x.at + 30), start = x.at + 30 + head.getUint16(26, true) + head.getUint16(28, true), part = file.slice(start, start + x.size);
      return new Uint8Array(await (x.how ? new Response(part.stream().pipeThrough(new DecompressionStream('deflate-raw'))) : part).arrayBuffer());
    };
    return Object.assign(read, {names: [...map.keys()]});
  };

  const parse = bytes => {
    let index = null;
    try { index = JSON.parse(new TextDecoder().decode(bytes)); } catch { /* said below */ }
    if (index?.app !== 'Homemade DAW' || !Array.isArray(index.project?.channels) || !Array.isArray(index.files)) throw new Error('This is not a Homemade DAW project.');
    if (index.format > FORMAT || index.project.version > DAW.Project.VERSION) throw new Error('This project was saved by a newer version of the app. Update the app to open it.');
    return index;
  };
  /* Opens a folder or a zip: brings its sounds into the app and puts it in place of the open project, as one undo step. Resolves the names of lost sounds. */
  const open = async (project, read, name, tell) => {
    const index = parse(await read(INDEX)), lost = [], have = new Set(await DAW.files.keys() ?? []);
    let n = 0;
    const made = f => f.back ? 2 : f.pair ? 1 : 0; // what is made of others comes last, once those are in
    for (const f of index.files.toSorted((a, b) => made(a) - made(b))) {
      n++;
      const id = String(f.id), fileName = String(f.name);
      if (project.pool.get(id)?.missing) project.pool.items.delete(id);
      if (have.has('audio-' + id) || project.pool.get(id)?.buffer) continue;
      if (f.pair) {
        if (await DAW.files.put('audio-' + id, {pair: f.pair.map(String), fileName, disk: true}) === undefined) {
          const [l, r] = await Promise.all(f.pair.map(x => project.pool.load(String(x))));
          if (l.buffer && r.buffer) project.pool.hold(id, fileName, DAW.joinSides(await DAW.inMemory(l.buffer), await DAW.inMemory(r.buffer)));
        }
        continue;
      }
      if (f.back) {
        if (await DAW.files.put('audio-' + id, {back: String(f.back), fileName, disk: true}) === undefined) { const x = await project.pool.load(String(f.back)); if (x.buffer) project.pool.hold(id, fileName, DAW.backward(await DAW.inMemory(x.buffer))); }
        continue;
      }
      if (f.missing || !f.file || /[\/\\]/.test(f.file)) { lost.push(fileName); continue; }
      tell(`Opening sound ${n} of ${index.files.length}…`);
      let bytes;
      try { bytes = await read(`${SOUNDS}/${f.file}`); }
      catch (e) { if (!/^ENOENT/.test(e.message)) throw e; lost.push(fileName); continue; }
      const buffer = bytes.slice().buffer;
      // `disk`: there is a copy in the project's folder, so ours may go once another project is open (see sweepSounds)
      if (await DAW.files.put('audio-' + id, {buffer, fileName, disk: true}) === undefined) await project.pool.decode(id, buffer, fileName).catch(() => lost.push(fileName));
    }
    const d = {...index.project, name: name(index)};
    delete d.id;
    project.swap(d);
    await Promise.all([...named(d)].map(id => project.pool.load(id)));
    return lost;
  };
  DAW.openFolder = (project, path, disk, tell) => {
    const base = path.split('/').pop();
    // the folder's name wins when somebody renamed it in the Finder
    return open(project, f => disk.read(`${path}/${f}`), x => DAW.fileName(String(x.name), 'Untitled').normalize('NFC') === base.normalize('NFC') ? String(x.name) : base, tell);
  };
  DAW.openZip = async (project, file, tell) => {
    const read = await readZip(file), index = read.names.filter(n => (n === INDEX || n.endsWith('/' + INDEX)) && !n.startsWith('__MACOSX')).sort((a, b) => a.length - b.length)[0];
    if (!index) throw new Error('There is no project in this zip.');
    return open(project, f => read(index.slice(0, -INDEX.length) + f), x => String(x.name), tell);
  };
  /* Clears out copies of sounds that came from project folders and that the open project does not use. `others` is text that may name more. */
  DAW.sweepSounds = async (project, d, others) => {
    const keep = await gather(project, d);
    for (const key of await DAW.files.keys() ?? []) {
      const id = key.slice(6);
      if (key.startsWith('audio-') && !keep.has(id) && !others.includes(id) && (await DAW.files.get(key))?.disk) await DAW.files.remove(key);
    }
  };
  DAW.lostSounds = names => names.length ? ` ${names.length === 1 ? `${names[0]} is missing` : `${names.length} sounds are missing: ${list(names.slice(0, 4))}${names.length > 4 ? ' and more' : ''}`}.` : '';
}
