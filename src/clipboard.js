'use strict';
/* Copying: blocks, and whole channels with everything on them. The clipboard itself is in app.js. */
{
  const {uid} = DAW;
  Object.assign(DAW.Project.prototype, {
    /* Whether a block can go on channel `c`: audio needs an Audio track, notes play on any. */
    takes(c, clip) { return !!c && c.type !== 'bus' && !c.frozen && (clip.kind === 'notes' || c.type === 'audio'); },
    /* Puts a copy of a block that came from channel `from` on channel `c`, at `start`. */
    place(clip, from, c, start) {
      const copy = {...structuredClone(clip), id: uid(), start: Math.max(0, start)};
      c.clips.push(copy);
      if (from !== c) this.adopt(copy, from, c);
      this.loadFiles(c);
      return copy;
    },
    /* A free name for a copy: "Bass" makes "Bass 2", and "Bass 2" makes "Bass 3". */
    nameAfter(name) {
      const [, stem, n] = name.match(/^(.*?)(?: (\d+))?$/s);
      for (let i = +(n ?? 1) + 1; ; i++) { const next = `${stem.slice(0, 36)} ${i}`; if (!this.channels.some(c => c.name === next)) return next; }
    },
    /* Adds a channel made from what channelJSON returned, with a color of its own. Its copy plays into the same bus, and has the same sends. */
    addCopy(saved, at) {
      const x = structuredClone(saved), c = this.addChannel(x.type, this.nameAfter(x.name), at), anew = k => ({...k, id: uid()});
      c.setEffects([]);
      const now = new Map(x.effects.map(({id, ...e}) => [id, c.addEffect(e.type, e)?.id])); // the copies have ids of their own
      for (const [type, data] of Object.entries(x.sources)) {
        for (const p of type === 'drums' ? data.pads ?? [] : []) for (const e of p.effects ?? []) for (const k of ['key', 'show']) if (e[k]?.startsWith?.(x.id + '/')) e[k] = c.id + e[k].slice(x.id.length); // a drum that listens to another one of its kit
        if (DAW.types[type]) c.setSource(type).fromJSON(data);
      }
      c.setSource(x.type);
      c.clips = x.clips.map(anew);
      c.frozen = x.frozen?.map(anew) ?? null;
      c.setStrip(x.strip);
      c.unfolded = !!x.unfolded;
      this.engine.send([c], x.to); // stays with the master if that bus is gone
      c.setSends((x.sends ?? []).filter(d => this.engine.bus(d.to)));
      c.setLanes(DAW.Lanes.clean(c, (x.lanes ?? []).map(l => { const [kind, id, ...rest] = l.id.split('.'); return kind === 'fx' ? {...l, id: [kind, now.get(id), ...rest].join('.')} : l; })));
      this.loadFiles(c);
      return c;
    }
  });
}
