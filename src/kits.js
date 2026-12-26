'use strict';
/* The drum kits somebody has saved, for every project in this browser. A kit is {name, pads}: what its drums sound like, see DrumSource.SOUNDS,
   and nothing of the project, such as the buses they play into. They are in DAW.files under 'kits', and the sound files they use are copied to
   'kit-sound-<id>', since the project they came from may go away. */
{
  const KEY = 'kits', soundKey = id => 'kit-sound-' + id;
  const filesOf = kits => new Set(kits.flatMap(k => k.pads).filter(p => p.kind === 'file').map(p => p.file?.fileId).filter(Boolean));

  DAW.Kits = class {
    constructor(pool) {
      this.pool = pool; this.list = []; this.onchange = null;
      this.ready = this.read();
    }
    /* Read again before every change: another tab may have saved a kit too. */
    async read() {
      const saved = await DAW.files.get(KEY);
      this.list = (Array.isArray(saved) ? saved : []).filter(k => typeof k?.name === 'string' && Array.isArray(k.pads) && k.pads.length);
      this.onchange?.();
    }
    get names() { return this.list.map(k => k.name); }
    find(name) { return this.list.find(k => k.name.toLowerCase() === name.toLowerCase()); }
    async write(list) {
      if (await DAW.files.put(KEY, list) === undefined) return false;
      const used = filesOf(list);
      for (const key of await DAW.files.keys() ?? []) if (key.startsWith(soundKey('')) && !used.has(key.slice(soundKey('').length))) await DAW.files.remove(key);
      this.list = list;
      this.onchange?.();
      return true;
    }
    /* Keeps the drums of `source` as a kit, in place of one with that name. Resolves to false when this browser stores nothing. */
    async save(name, source) {
      const {SOUNDS} = source.constructor, pads = source.pads.map(p => Object.fromEntries(SOUNDS.map(k => [k, structuredClone(p[k])])));
      await this.read();
      for (const id of filesOf([{pads}])) {
        if (await DAW.files.get(soundKey(id))) continue;
        const saved = await DAW.files.get('audio-' + id), held = saved?.buffer ? null : await this.pool.load(id);
        if (!saved?.buffer && !held?.buffer) continue; // missing here too
        const copy = saved?.buffer ? {buffer: saved.buffer, fileName: saved.fileName} : {buffer: DAW.encodeWav(await DAW.inMemory(held.buffer)), fileName: held.name};
        if (await DAW.files.put(soundKey(id), copy) === undefined) return false;
      }
      return this.write([...this.list.filter(k => k.name.toLowerCase() !== name.toLowerCase()), {name, pads}].sort((a, b) => a.name.localeCompare(b.name)));
    }
    /* The drums of a kit, for DrumSource.loadKit. Its sound files are in the project's pool by then. */
    async open(name) {
      const kit = this.find(name);
      if (!kit) return null;
      for (const id of filesOf([kit])) {
        if (await DAW.files.get('audio-' + id)) continue;
        const copy = await DAW.files.get(soundKey(id));
        if (copy) await DAW.files.put('audio-' + id, copy);
        if (this.pool.get(id)?.missing) this.pool.items.delete(id);
      }
      return structuredClone(kit.pads);
    }
    async remove(name) { await this.read(); return this.write(this.list.filter(k => k.name !== name)); }
  };
}
