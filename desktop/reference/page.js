'use strict';
/* What record.js runs inside the Chrome version. It uses the DAW as its window does, and changes nothing in it. */
{
  const RATE = 44100, PHRASE = 5; // seconds of each preset
  const send = async (path, bytes) => { const r = await fetch('/save?to=' + encodeURIComponent(path), {method: 'POST', body: bytes}); if (!r.ok) throw new Error(await r.text()); };
  const levels = ({left, right, rate, peak}) => {
    let sum = 0;
    for (const d of [left, right]) for (const x of d) sum += x * x;
    const dB = x => x > 1e-10 ? +(20 * Math.log10(x)).toFixed(2) : -200;
    return {seconds: +(left.length / rate).toFixed(4), peak: dB(peak), rms: dB(Math.sqrt(sum / 2 / Math.max(1, left.length)))};
  };
  /* Renders the open project and has record.js write it down. */
  const render = async (path, options) => {
    Math.seed(1);
    const {project} = DAW, mix = await DAW.renderMix(project, {rate: RATE, volume: project.volume ?? 1, ...options});
    await send(path, DAW.writeWav(mix, 32));
    return levels(mix);
  };
  const bytesOf = path => fetch(path).then(r => r.arrayBuffer());
  const quiet = () => {};
  /* An empty project without the pause before a render picks up what was there before. */
  const fresh = () => { Math.seed(7); DAW.project.edit(() => DAW.project.fresh('Reference')); DAW.project.bpm = 120; DAW.project.volume = 1; };

  // ---------- presets
  const strike = 'x...x...x...x...', beat = .5;
  const notes = list => list.map(([t, d, note, vel = 96]) => ({t, d, note, vel}));
  /* A chord, a run and a long low note, so that attack, release, high and low are all heard. */
  const TUNE = notes([[0, .9, 48, 100], [0, .9, 55, 80], [0, .9, 64, 90], [1, .2, 72], [1.25, .2, 76, 60], [1.5, .2, 79, 120], [1.75, .2, 84, 40], [2, 1.5, 36, 110], [2.5, .9, 67, 70]]);
  const DRUMS = [...strike.repeat(2)].flatMap((c, i) => [...c === 'x' ? [[i * .125, .1, i % 8 ? 38 : 36, 110]] : [], [i * .125, .05, i % 7 === 6 ? 46 : 42, i % 2 ? 60 : 90], ...i > 27 ? [[i * .125, .1, 45 + i % 3 * 2, 100]] : [], ...i === 0 ? [[0, 1, 49, 90]] : []]);
  const clipOf = list => ({id: 'phrase', kind: 'notes', name: 'Phrase', start: 0, offset: 0, length: 4, notes: list.toSorted((a, b) => a.t - b.t)});

  const names = C => C.presets.map(p => Array.isArray(p) ? p[0] : p.name);
  const file = (i, name) => `${String(i).padStart(3, '0')} ${name.replace(/[\/\\:*?"<>|]/g, '-')}`;

  window.Reference = {
    /* What there is to render: {effects: {type: [preset names]}, instruments: {…}, kits: […]}. */
    list: () => ({effects: Object.fromEntries(Object.values(DAW.effects).map(C => [C.type, names(C)])), instruments: Object.fromEntries(Object.values(DAW.types).filter(C => C.type !== 'drums').map(C => [C.type, names(C)])), kits: DAW.types.drums.kits}),

    /* The effect `type` with its preset number `i`, on the test sound. */
    async effect(type, i) {
      fresh();
      const {project} = DAW, preset = DAW.effects[type].presets[i], item = await project.pool.load('signal');
      const c = project.addChannel('audio', 'Sound');
      c.setEffects([]);
      c.clips = [{id: 'k', kind: 'audio', name: item.name, fileId: item.id, start: 0, offset: 0, length: item.buffer.duration}];
      c.addEffect(type).usePreset(preset);
      return render(`effects/${type}/${file(i, preset[0])}.wav`, {to: PHRASE});
    },
    /* The sound source `type` with its preset number `i`, playing the phrase. */
    async instrument(type, i) {
      fresh();
      const {project} = DAW, C = DAW.types[type], preset = C.presets[i], c = project.addChannel(type, 'Instrument');
      c.setEffects([]);
      c.source.loadPreset(preset);
      if (type === 'audio') { const x = await project.pool.load('signal'); c.source.setBuffer(await DAW.inMemory(x.buffer), x.name, x.id, {start: 0, end: 1}); }
      c.clips = [clipOf(preset.params?.program === 128 ? notes(DRUMS) : TUNE)];
      return render(`instruments/${type}/${file(i, preset.name)}.wav`, {to: PHRASE});
    },
    async kit(i) {
      fresh();
      const name = DAW.types.drums.kits[i], c = DAW.project.addChannel('drums', 'Drums');
      c.setEffects([]);
      c.source.loadKit(name);
      c.clips = [clipOf(notes(DRUMS))];
      return render(`instruments/drums/${file(i, name)}.wav`, {to: PHRASE});
    },
    /* Puts the test sound for effects into storage. */
    async signal() { await DAW.files.put('audio-signal', {buffer: await bytesOf('/made/signal.wav'), fileName: 'signal.wav'}); },

    // ---------- whole projects
    /* Gives all MIDI tracks the instruments of a file. */
    async bank(path) { DAW.midiBank.load(await bytesOf(path), 'bank.dls', false); },
    async open(path) { Math.seed(5); await DAW.openZip(DAW.project, new File([await bytesOf(path)], 'project.zip'), quiet); },
    /* One of the renders of a test project, see shared/test-projects.js. */
    async test(folder, {as, rate, from, to, buses, effects = false}) {
      const {project} = DAW, options = {from, to, rate, effects};
      if (!buses) return render(`${folder}/${as}.wav`, options);
      Math.seed(1);
      const out = {};
      await DAW.renderBuses(project, buses, async part => { await send(`${folder}/${as}-${part.id}.wav`, DAW.writeWav(part, 32)); out[part.id] = levels(part); }, {...options, volume: project.volume ?? 1});
      return out;
    },
    /* One of the made-up songs of songs.js: its project as a zip, and the mix. */
    async song(name) {
      Math.seed(11);
      const demo = DAW.demos.find(d => d.id === name);
      await (demo ? Songs.demo(DAW.project, demo) : Songs[name](DAW.project));
      const d = DAW.project.toJSON(), {blob, lost} = await DAW.saveZip(DAW.project, d, quiet);
      if (lost.length) throw new Error('Lost: ' + lost);
      await send(`songs/${name}/project.zip`, await blob.arrayBuffer());
      return {mix: await render(`songs/${name}/mix.wav`), dry: await render(`songs/${name}/without effects.wav`, {effects: false})};
    },

    /* A demo song as a project zip, in base64, with what the list says about it. */
    async demo(id) {
      Math.seed(13); Date.now = () => 1.8e12; // ids are made of both
      const {project} = DAW, demo = DAW.demos.find(d => d.id === id);
      await DAW.openDemo(project, demo);
      const {blob, lost} = await DAW.saveZip(project, project.toJSON(), quiet), bytes = new Uint8Array(await blob.arrayBuffer());
      if (lost.length) throw new Error('Lost: ' + lost);
      let zip = '';
      for (let i = 0; i < bytes.length; i += 32768) zip += String.fromCharCode(...bytes.subarray(i, i + 32768));
      return {id, name: demo.name, about: demo.about, bpm: demo.bpm, seconds: Math.round(Math.max(...project.channels.flatMap(c => c.clips.map(k => k.start + k.length)))), zip: btoa(zip)};
    },

    // ---------- the catalog
    /* Every sound source and effect with its settings and presets, as plain data. */
    catalog() {
      const setting = p => Object.fromEntries(Object.entries({...p, when: undefined, sometimes: p.when ? true : undefined}).filter(([, v]) => v !== undefined && typeof v !== 'function'));
      const EQ = DAW.effects.eq, D = DAW.types.drums;
      return {
        about: 'Every sound source and effect of the Chrome version with its settings and presets. Written by desktop/reference/record.js; do not edit. "sometimes" marks a setting that is only shown when others allow it.',
        project: DAW.Project.VERSION,
        strip: {defaults: DAW.STRIP, volume: DAW.VOLUME, send: DAW.SEND, pan: DAW.PAN}, block: {gain: DAW.Blocks.GAIN},
        sources: Object.fromEntries(Object.values(DAW.types).map(C => [C.type, {label: C.label, settings: C.schema.map(setting), presets: C.presets,
          ...C === DAW.types.midi && {standIns: Array.from({length: 128}, (_, i) => DAW.standInPatch(i)).map(p => Object.fromEntries(Object.entries(p).filter(([k, v]) => v !== DAW.synthDefaults[k])))},
          ...C.type === 'sampler' && {library: DAW.samplerLibrary},
          ...C === D && {knobs: {pad: DAW.drumKnobs.pad.map(setting), drop: DAW.drumKnobs.drop.map(setting), span: DAW.drumKnobs.span.map(setting)}},
          ...C === D && {kits: Object.fromEntries(D.kits.map(k => [k, D.inKit(k)])), sounds: D.sounds, names: D.NAMES}}])),
        effects: Object.fromEntries(Object.values(DAW.effects).map(C => [C.type, {label: C.label, ...C === EQ ? {bands: {flat: C.flat(), types: C.TYPES, places: C.PLACES, range: C.RANGE, duck: C.DUCK}, phases: C.PHASES} : {settings: C.schema.map(setting)}, presets: C.presets.map(([name, params, use]) => ({name, params, ...use && {use}}))}])),
        chains: new DAW.Chains().built.map(({mark, ...c}) => c),
        goal: (({MIN: min, CALM: calm, MAX: max, DEF: def, RANGES}) => ({min, calm, max, def, ranges: RANGES.map(([from, name, text, look]) => ({from, name, text, ...look && {look}}))}))(DAW.Goal)
      };
    }
  };
}
