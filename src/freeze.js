'use strict';
/* Freeze: records what a channel's notes sound like and plays the recording in place of the instruments, which then rest.
   It is taken before the effects, so those, the pan and the volume stay as they are and can still be changed.
   `channel.frozen` is a list of audio clips. Drums that go a way of their own are recorded one by one, and their clips say which it is
   (`pad`), so that they still go there. The notes stay where they are, but they cannot be edited until the channel is
   unfrozen. Accepting a freeze turns the recording into ordinary audio clips and lets go of the notes. */
{
  const {uid, clamp} = DAW, SILENT = 3e-5, MARK = 'ice-'; // MARK begins the ids of recordings
  /* Everything the sound of a channel's notes depends on. */
  const recipe = (project, c) => JSON.stringify([project.bpm, c.type, project.channelJSON(c).sources[c.type], c.clips.filter(k => k.kind === 'notes'), DAW.Lanes.of(c, `snd.${c.type}.`)]);

  Object.assign(DAW.Project.prototype, {
    canFreeze(c) { return c.type !== 'bus' && c.type !== 'audio' && !c.frozen && c.clips.some(k => k.kind === 'notes' && k.notes.length); },
    /* Records a channel, or with `pad` only that one of its drums. Resolves the clips for `frozen`, or null when stopped. Bars without sound are left out, so a
       track that plays now and then takes little memory, and so does one that sounds the same on both sides. */
    async record(c, {progress = () => {}, stopped = () => false, pad = null} = {}) {
      const {ctx} = this.engine, rate = ctx.sampleRate, all = this.toJSON(), clips = c.clips.filter(k => k.kind === 'notes'), was = recipe(this, c);
      const from = Math.min(...clips.map(k => k.start)), end = Math.max(...clips.map(k => k.start + k.length));
      const ears = [...this.engine.chains].flatMap(x => x.host === c ? [] : x.effects.flatMap(e => e.heeds.map(id => [x, c.kit.find(d => d.id === id)]))).find(x => x[1]);
      if (ears && !pad) throw new Error(`An effect on ${ears[0] === this.engine.main ? 'the master' : ears[0].name} listens to ${ears[1].name} alone. ${c.name} can't be frozen until it listens to all of ${c.name}, because a recording has the drums in one piece.`);
      const apart = pad ? [pad] : c.type === 'drums' ? c.source.pads.filter(p => p.out || p.sends.length) : [], takes = [], ALL = 'all';
      const own = DAW.DrumWays.to(all.channels.find(x => x.id === c.id), new Map(apart.map(p => [p.id, 'pad-' + p.id]))), buses = apart.length ? [ALL, ...apart.map(p => 'pad-' + p.id)] : [];
      if (pad) { const q = own.sources.drums.pads.find(p => p.id === pad.id); q.mute = false; q.solo = own.sources.drums.pads.some(p => p.solo); }
      const only = {...all, loop: null, buses: buses.map(id => ({id, name: id, to: '', strip: {}, effects: []})), master: {effects: []}, channels: [{...own, to: buses[0] ?? '', strip: {}, effects: [], sends: [], frozen: null, clips: structuredClone(clips), lanes: DAW.Lanes.of(c, 'snd.')}]};
      const what = {end, pool: this.pool, toJSON: () => only}, how = {from, rate, volume: 1, progress, stopped};
      const changed = () => { if (was !== recipe(this, c)) throw new Error(`${c.name} changed while it was being recorded, so it still plays its notes. Try again.`); };
      if (!apart.length) takes.push(await DAW.renderMix(what, how));
      else await DAW.renderBuses(what, pad ? buses.slice(1) : buses, async x => { takes.push({...x, pad: apart.find(p => 'pad-' + p.id === x.id)?.id}); }, how);
      if (stopped() || !this.channels.includes(c)) return null;
      changed();
      if (takes.every(x => x.peak < SILENT)) throw new Error(`${pad?.name ?? c.name} makes no sound, so there is nothing to record.`);
      const made = [];
      for (const x of takes) if (x.peak >= SILENT) made.push(...await this.cutUp(c, x, {clips, from, rate}));
      return stopped() || was !== recipe(this, c) ? null : made;
    },
    /* Makes clips of a recording. */
    async cutUp(c, {left, right, pad}, {clips, from, rate}) {
      const mono = left.every((x, i) => Math.abs(x - right[i]) < 1e-5), sides = mono ? [left] : [left, right], runs = [];
      for (let t = from, a = 0; a < left.length;) { // bar by bar
        const next = this.meter.barAfter(t + .001), b = Math.min(left.length, Math.round((next - from) * rate));
        let sound = false;
        for (const d of sides) for (let i = a; i < b && !sound; i++) sound = Math.abs(d[i]) > SILENT;
        if (sound) { if (runs.at(-1)?.b === a) runs.at(-1).b = b; else runs.push({t, a, b}); }
        t = next; a = Math.max(b, a + 1);
      }
      const made = [];
      for (const {t, a, b} of runs) {
        const parts = sides.map(d => d.slice(a, b)), buffer = new AudioBuffer({numberOfChannels: parts.length, length: b - a, sampleRate: rate});
        parts.forEach((d, i) => buffer.copyToChannel(d, i));
        const name = c.source.pads?.find(p => p.id === pad)?.name ?? clips.findLast(k => k.start <= t + .001 && k.start + k.length > t)?.name ?? c.name;
        const item = await this.pool.make(MARK + uid(), name, buffer, () => DAW.writeWav({left: parts[0], right: parts[1], rate}, 32).buffer);
        made.push({id: uid(), kind: 'audio', name, fileId: item.id, start: t, offset: 0, length: buffer.duration, ...pad && {pad}});
      }
      return made;
    },
    /* The three steps a person can take. Use them inside `edit`. */
    freeze(c, clips) { c.panic(); c.frozen = clips; },
    unfreeze(c) { c.frozen = null; },
    /* Returns the tracks there are then: drums that go a way of their own get one each. */
    accept(c) {
      const alone = [...new Set(c.frozen.map(k => k.pad).filter(Boolean))], frozen = c.frozen.filter(k => !k.pad), had = c.clips.filter(k => k.kind === 'audio');
      const more = alone.map(id => this.splitDrum(c, c.source.pads.find(p => p.id === id), c.frozen.filter(k => k.pad === id), true));
      if (!frozen.length && !had.length && more.length) { this.engine.removeChannel(c); return more; }
      c.frozen = null;
      c.clips = [...had, ...frozen];
      c.setLanes(c.lanes.filter(l => !l.id.startsWith('snd.'))); // it is in the recording
      const s = c.setSource('audio'), first = this.pool.get(frozen[0].fileId);
      if (!had.length) { s.set('level', 1); if (first?.buffer) s.setBuffer(first.buffer, first.name, first.id); }
      return [c, ...more];
    },
    /* Moves one drum of a machine to a track of its own, right below it, with the same sound: its notes and a machine with only this drum,
       or with `recording`, what `record` made of it, as audio. A drum that goes its own way takes that along. One that plays in the machine gets
       a copy of the machine's effects, pan, volume and sends. With `stays`, the machine keeps the drum. Returns the new track. */
    splitDrum(c, pad, recording = null, stays = false) {
      const x = structuredClone(this.channelJSON(c)), mine = `snd.drums.${pad.id}.`, own = p => ({...structuredClone(p), hue: undefined, out: '', sends: [], mute: false, solo: false}), plus = (a, b) => clamp(20 * Math.log10(DAW.gainOf(a) + DAW.gainOf(b) + 1e-9), -60, 6);
      const {drums} = x.sources, saved = drums.pads.find(p => p.id === pad.id), volume = pad.volume <= -60 ? 0 : pad.volume;
      // before the drum's fader is before the new track's, and the sound there has the drum's volume in it
      let sends = pad.sends.map(d => ({...d, level: clamp(d.level - (d.pre ? volume : pad.out ? -x.strip.volume : 0), -60, 6)}));
      if (pad.out) Object.assign(x, {to: pad.out, effects: [{type: 'eq'}], strip: {mute: x.strip.mute, solo: x.strip.solo}});
      else for (const d of x.sends ?? []) { const twin = sends.find(y => y.to === d.to); if (!twin) { sends.push(d); continue; } if (twin.pre !== d.pre) { twin.level += twin.pre ? -x.strip.volume : x.strip.volume; twin.pre = d.pre; } twin.level = plus(twin.level, d.level); }
      Object.assign(x, {sends, frozen: null, sources: {drums: {...drums, preset: '', pads: [own(saved)], now: pad.id}}});
      x.strip.mute ||= pad.mute;
      x.clips = x.clips.flatMap(k => { const notes = k.kind === 'notes' ? k.notes.filter(n => n.note === pad.note) : []; return notes.length ? [{...k, name: pad.name, notes}] : []; });
      x.lanes = (x.lanes ?? []).filter(l => l.id.startsWith('snd.') ? l.id === 'snd.drums.level' || (l.id.startsWith(mine) && !l.id.startsWith(mine + 'send.')) : !pad.out);
      const t = this.addCopy(x, this.channels.indexOf(c) + 1);
      t.name = this.channels.some(y => y !== t && y.name === pad.name) ? this.nameAfter(pad.name) : pad.name;
      if (!stays || recording) this.replace([{id: `${c.id}/${pad.id}`}], t); // what listened to the drum listens to its track
      if (recording) { t.frozen = recording.map(({pad, ...k}) => ({...k, id: uid()})); this.accept(t); }
      if (stays) return t;
      for (const k of c.clips) if (k.kind === 'notes') k.notes = k.notes.filter(n => n.note !== pad.note);
      c.source.setPads(c.source.pads.filter(p => p !== pad));
      c.setLanes(c.lanes.filter(l => !l.id.startsWith(mine)));
      return t;
    },
    /* How much memory a frozen channel's recording takes, in megabytes. Long ones stay in storage. */
    weight(c) { return (c.frozen ?? []).reduce((n, k) => { const b = this.pool.get(k.fileId)?.buffer; return n + (b instanceof AudioBuffer ? b.length * b.numberOfChannels * 4 : 0); }, 0) / 1e6; },
    /* Deletes stored recordings that the saved project does not mention: they belong to freezes that were undone. */
    async sweep(saved) {
      const text = JSON.stringify(saved);
      for (const key of await DAW.files.keys() ?? []) if (key.startsWith('audio-' + MARK) && !text.includes(key.slice(6))) await DAW.files.remove(key);
    }
  });
}
