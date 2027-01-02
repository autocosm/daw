'use strict';
/* Made-up songs that use most of the DAW at once: instruments, effects, buses, sends, automation. Each is a function that fills the open project. */
const Songs = {
  /* The beginning of the first demo song of the Chrome version, up to its first stunt, without its strings,
     which the engine does not have yet. */
  async example(project) {
    await DAW.openDemo(project, DAW.demos[0]);
    const end = project.beat * 4 * 20;
    for (const c of [...project.channels]) if (c.type === 'strings') project.engine.removeChannel(c); else c.clips = c.clips.filter(k => k.start + k.length <= end + .01);
    project.stunts.load();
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

  /* Blocks of sound with gain lines: slopes, flat parts, points where a fade is, a cut in the middle of a slope, and crossfades. And noise gates in all their ways,
     one of them opened by another track, with automation. */
  async sloped(project) {
    const {add, fx, notes, roll} = Songs.tools(project, 'Sloped', 120), rate = 44100, n = rate * 6;
    const buffer = new AudioBuffer({length: n, numberOfChannels: 2, sampleRate: rate});
    for (let c = 0; c < 2; c++) { const d = buffer.getChannelData(c); let seed = 7 + c; for (let i = 0; i < n; i++) { seed = seed * 16807 % 2147483647; const t = i / rate, hit = Math.exp(-(t * 2 % 1) * 6); d[i] = .4 * hit * Math.sin(2 * Math.PI * (110 * (c + 1)) * t) + .1 * hit * (seed / 1073741823.5 - 1) + .002 * (seed / 1073741823.5 - 1); } }
    const item = await project.pool.make('sloped', 'Take', buffer, () => DAW.writeWav({left: buffer.getChannelData(0), right: buffer.getChannelData(1), rate}, 32).buffer);
    const track = name => { const c = project.addChannel('audio', name); c.setStrip({volume: -6}); return c; }, block = (id, start, offset, length, more) => ({id, kind: 'audio', name: id, fileId: item.id, start, offset, length, ...more});
    const one = track('One'), two = track('Two'), three = track('Three');
    one.clips = [
      block('up', 0, 0, 3, {gain: -12, curve: [[0, 0], [1, 18], [2, 18], [2.5, -12]]}),
      block('fades', 3.5, 1, 4, {gain: 3, curve: [[.5, 0], [1.4, -30], [3, 6], [6, -6]], fadeIn: 1, bendIn: .5, fadeOut: .8}),
      block('first', 8, 0, 1.5, {gain: -2, curve: [[1, 0], [2, 9]]}), block('second', 9.5, 1.5, 2, {gain: -2, curve: [[1, 0], [2, 9]]})
    ];
    two.clips = [block('a', .25, 0, 3, {curve: [[0, 0], [3, -18]], fadeOut: .5, bendOut: .5}), block('b', 2.75, 2, 3, {gain: 1, fadeIn: .5, bendIn: .5, curve: [[2, 0], [2.0005, -6], [4, 0]]}), block('c', 7, .5, 5, {})];
    three.clips = [block('d', 0, 0, 6, {}), block('e', 6, 0, 6, {})];
    const beat = add('drums', 'Drums', null, {volume: -4}, notes(roll({36: 'x...x...x..xx...', 38: '....x.......x...'}, 6, .25)));
    const g = fx(two, 'gate', 'Chopped by the drums'); g.key = beat.id;
    const apart = fx(three, 'gate', 'Less spill'); apart.set('link', 'apart');
    const moved = fx(one, 'gate', 'Snare without the hi-hat');
    one.setLanes([{id: `fx.${moved.id}.threshold`, points: [[0, -60], [4, -12], [8, -30]]}, {id: `fx.${moved.id}.hold`, points: [[1, .05], [6, .4]]}, {id: `fx.${moved.id}.range`, points: [[0, 60], [5, 10], [9, 40]]}]);
    three.setLanes([{id: `fx.${apart.id}.ratio`, points: [[0, 1.5], [6, 6]]}, {id: `fx.${apart.id}.mode`, points: [[0, 'expand'], [7, 'gate'], [9, 'duck']]}]);
  },

  /* A drum machine whose drums have effects of their own: some that take time, some that make stereo, one that listens to another drum, and one on a drum that
     plays into a bus. Other tracks listen to single drums, one of which is muted. Automation moves what belongs to a drum. */
  drums(project) {
    const {add, fx, notes, roll} = Songs.tools(project, 'Drums apart', 112);
    const beat = add('drums', 'Drums', null, {volume: -4, pan: .1}, notes(roll({36: 'x...x..xx...x...', 38: '....x.......x..x', 39: '....x.......x...', 42: 'x.xxx.xxx.xxx.xx', 46: '..x...x...x...x.', 45: '..........x..x..', 50: '.............x.x', 49: 'x...............', 56: '...x..x...x..x..'}, 4, .25)));
    beat.source.loadKit('Mixed kit');
    const drum = note => beat.kit.find(d => d.pad.note === note), lanes = [], lane = (note, e, id, points) => lanes.push({id: `snd.drums.${drum(note).pad.id}.${e ? `fx.${e.id}.` : ''}${id}`, points});
    fx(drum(36), 'compressor', 'Kick'); fx(drum(36), 'eq');
    fx(drum(38), 'saturation', 'Tape'); fx(drum(39), 'chorus', 'Gentle');
    const gate = fx(drum(42), 'gate', 'Chopped by the drums'); gate.key = drum(36).id;
    const echo = fx(drum(46), 'delay'); lane(46, echo, 'mix', [[0, .1], [6, .6]]);
    lane(45, null, 'pan', [[0, -.8], [8, .8]]); lane(50, null, 'volume', [[0, -20], [8, 0]]);
    drum(49).setStrip({mute: true});
    const bass = add('synth', 'Bass', 'Rubber bass', {volume: -6, stereo: false}, notes(Array.from({length: 32}, (_, i) => [i / 2, .45, [33, 33, 36, 31][i >> 3], 100])));
    const pad = add('synth', 'Pad', null, {volume: -14}, notes([[0, 8, 57], [0, 8, 60], [0, 8, 64], [8, 8, 55], [8, 8, 60], [8, 8, 64]]));
    const duck = (c, key) => { const e = fx(c, 'compressor', 'Gentle'); e.key = key; e.set('threshold', -36); return e; };
    duck(bass, drum(36).id); duck(pad, drum(49).id);
    const bell = project.addBus([], 'Bell'); drum(56).lead(bell.id); fx(drum(56), 'distortion'); fx(bell, 'phaser');
    const room = project.addEffectsBus('space', []); drum(38).setSends([{to: room.id, level: -10, pre: false}]); drum(36).setSends([{to: room.id, level: -24, pre: true}]);
    beat.setLanes(lanes);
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
