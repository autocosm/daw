'use strict';
/* Made-up songs that use most of the DAW at once: instruments, effects, buses, sends, automation. Each is a function that fills the open project. */
const Songs = {
  /* The song that the Example button of the Chrome version makes. */
  async example(project) {
    project.edit(() => project.fresh('Example'));
    const made = new Promise(done => { const look = () => project.name === 'Example' && project.channels.length > 5 && project.buses.length ? done() : setTimeout(look, 50); look(); });
    document.getElementById('example').click();
    await made;
    await Promise.all(project.clips.filter(k => k.fileId).map(k => project.pool.load(k.fileId)));
  },

  /* A slow song by a band: sampled instruments, a shared reverb and echo, volume and pan that move. */
  band(project) {
    const {add, fx, notes, roll} = Songs.tools(project, 'Slow band', 76);
    project.meter.load([{id: 'waltz', bar: 0, beats: 3, unit: 4}]);
    const bar = project.beat * 3, chords = [[50, 57, 62, 65], [46, 53, 58, 62], [53, 60, 65, 69], [48, 55, 60, 64]];
    const piano = add('midi', 'Piano', 'Grand piano', {volume: -4}, notes(chords.flatMap((c, i) => c.map((n, k) => [i * 3 + k * .5, 2.5 - k * .5, n, 70 + k * 6]))));
    const bass = add('midi', 'Bass', 'Fingered bass', {volume: -3, stereo: false}, notes(chords.map((c, i) => [i * 3, 2.6, c[0] - 12, 96])));
    const strings = add('midi', 'Strings', 'String ensemble', {volume: -10}, notes(chords.flatMap((c, i) => c.slice(1).map(n => [i * 3, 2.95, n + 12, 64]))));
    const kit = add('midi', 'Drums', 'Drum kit', {volume: -6}, notes(roll({36: 'x.....', 38: '..x.x.', 42: 'xxxxxx', 49: '......'}, 4, .5)));
    const lead = add('additive', 'Lead', null, {volume: -9, stereo: false, pan: .2}, notes([[0, 2, 74], [2, 1, 77], [3, 3, 74, 80], [6, 1.5, 72], [7.5, .5, 74], [8, 1, 77], [9, 2.8, 76, 110]]));
    for (const c of project.channels) c.clips = [0, 1].map(i => ({...structuredClone(c.clips[0]), id: `${c.name}${i}`, start: i * 4 * bar, length: 4 * bar}));
    const room = project.addEffectsBus('space', [piano, strings, kit]), echo = project.addEffectsBus('delay', [lead]);
    room.setStrip({volume: -4});
    lead.sendTo(echo.id).set({level: -8});
    fx(bass, 'compressor', 'Bass'); fx(kit, 'saturation', 'Tape'); fx(piano, 'chorus', 'Gentle');
    strings.setLanes([{id: 'volume', points: [[0, -40], [4 * bar, -9], [8 * bar, -14]]}, {id: `send.${room.id}`, points: [[0, -30], [6 * bar, -6]]}]);
    lead.setLanes([{id: 'pan', points: [[0, -.5], [3 * bar, .5], [3 * bar, 0], [8 * bar, .3]]}]);
    project.engine.main.setLanes([{id: 'volume', points: [[7 * bar, 0], [8 * bar, -18]]}]);
  },

  /* A loud electronic piece: drum machine, sequenced synths, tracks that duck, and a mastering chain. */
  machine(project) {
    const {add, fx, notes, roll} = Songs.tools(project, 'Machine', 128);
    const steps = roll({36: 'x...x...x...x...', 38: '....x.......x..x', 42: 'x.xxx.xxx.xxx.xx', 46: '..x...x...x...x.', 39: '....x.......x...'}, 4, .25);
    const beat = add('drums', 'Drums', null, {volume: -4}, notes(steps));
    const bass = add('synth', 'Bass', 'Rubber bass', {volume: -5, stereo: false}, notes(Array.from({length: 32}, (_, i) => [i / 2, .4, [33, 33, 36, 31][i >> 3] + (i % 4 === 3 ? 12 : 0), i % 2 ? 80 : 110])));
    const pad = add('synth', 'Pad', null, {volume: -12}, notes([[0, 8, 57], [0, 8, 60], [0, 8, 64], [8, 8, 55], [8, 8, 60], [8, 8, 64]]));
    const saw = add('waveform', 'Stabs', 'Saw pluck', {volume: -10, left: -.8, right: .6}, notes(Array.from({length: 24}, (_, i) => [i * 2 / 3, .3, [69, 72, 76, 79][i % 4], 90])));
    const duck = c => { const e = fx(c, 'compressor', 'Gentle'); e.key = beat.id; e.set('threshold', -30); return e; };
    duck(bass); duck(pad);
    fx(pad, 'phaser'); fx(saw, 'distortion'); fx(saw, 'delay');
    const all = project.addBus([bass, pad, saw], 'Synths'), wide = fx(all, 'width', 'Gentle master');
    all.setLanes([{id: `fx.${wide.id}.all`, points: [[0, .5], [4, 1.5]]}]);
    const {main} = project.engine;
    fx(main, 'multiband'); fx(main, 'maximizer', 'Gentle master');
  },

  /* What the songs above are made with. */
  tools(project, name, bpm) {
    project.edit(() => project.fresh(name));
    project.bpm = bpm; project.volume = 1;
    const {beat} = project, use = (list, name) => (name && list.find(p => (p.name ?? p[0]) === name)) ?? list[1] ?? list[0];
    return {
      add(type, name, preset, strip, list) {
        const c = project.addChannel(type, name), C = DAW.types[type];
        if (type !== 'drums') c.source.loadPreset(use(C.presets, preset));
        c.setStrip(strip);
        c.clips = [{id: name, kind: 'notes', name, start: 0, offset: 0, length: Math.max(...list.map(n => n.t + n.d)), notes: list}];
        return c;
      },
      fx(chain, type, preset) { const e = chain.addEffect(type); e.usePreset(use(e.constructor.presets, preset)); return e; },
      /* [[beat, beats, note, velocity], ...] */
      notes: list => list.map(([t, d, note, vel = 90]) => ({t: t * beat, d: d * beat, note, vel})).sort((a, b) => a.t - b.t),
      /* Rows of steps, `times` over. A step is `each` beats. */
      roll: (rows, times, each) => Object.entries(rows).flatMap(([note, row]) => Array.from({length: times}, (_, n) => [...row].flatMap((c, i) => c === 'x' ? [[(n * row.length + i) * each, each * .9, +note, i % 4 ? 80 : 108]] : [])).flat())
    };
  }
};
