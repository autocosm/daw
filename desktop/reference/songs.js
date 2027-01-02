'use strict';
/* Made-up songs that use most of the DAW at once: instruments, effects, buses, sends, automation. Each is a function that fills the open project. */
const Songs = {
  /* A demo song of the Chrome version, without its stunts, which the engine does not have yet. */
  async demo(project, demo) {
    await DAW.openDemo(project, demo);
    project.stunts.load();
    await Promise.all(project.clips.filter(k => k.fileId).map(k => project.pool.load(k.fileId)));
  },

  /* The beginning of the first one, up to its first stunt. */
  async example(project) {
    await DAW.openDemo(project, DAW.demos[0]);
    const end = project.beat * 4 * 20;
    for (const c of [...project.channels]) c.clips = c.clips.filter(k => k.start + k.length <= end + .01);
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

  /* Two microphones in one room, and what each of them picks up of the other, in mono and in stereo, which De-Bleed takes out with automation. And Envelope Filters in all their ways. */
  async spill(project) {
    const {add, fx, notes, roll} = Songs.tools(project, 'Spill', 120), rate = 44100, n = rate * 12;
    let seed = 11; const noise = () => (seed = seed * 16807 % 2147483647) / 1073741823.5 - 1;
    const make = async (name, sides, f) => { const b = new AudioBuffer({length: n, numberOfChannels: sides, sampleRate: rate}); for (let c = 0; c < sides; c++) f(b.getChannelData(c), c); return project.pool.make(name, name, b, () => DAW.writeWav({left: b.getChannelData(0), right: b.getChannelData(sides - 1), rate}, 32).buffer); };
    // the other microphone: hits with hiss and a tone in them, twice a second, and a voice of a few tones with pauses for this one
    const hits = [0, 1].map(c => { const d = new Float32Array(n); let low = 0; for (let i = 0; i < n; i++) { const t = i / rate, u = t * 2 % 1; low += .3 * (noise() - low); d[i] = (.5 * low + .1 * noise()) * Math.exp(-u * 7) + .2 * Math.exp(-u * 4) * Math.sin(2 * Math.PI * (c ? 330 : 220) * t); } return d; });
    const voice = Float32Array.from({length: n}, (_, i) => { const t = i / rate, on = t % 3 > 1.2 && t % 3 < 2.6 ? Math.min(1, (t % 3 - 1.2) * 20, (2.6 - t % 3) * 20) : 0; return on * .25 * [1, 2, 3, 5].reduce((s, k) => s + Math.sin(2 * Math.PI * 170 * k * t + .6 * Math.sin(2 * Math.PI * 5 * t)) / k, 0); });
    const path = [[205, .3], [411, -.12], [902, .08], [2310, .05], [4007, -.03]], spill = (from, k) => i => path.reduce((s, [d, g]) => s + g * k * (from[i - d] ?? 0), 0);
    const other = await make('hits', 1, d => d.set(hits[0])), wide = await make('wide', 2, (d, c) => d.set(hits[c]));
    const mic = await make('voice', 1, d => { const s = spill(hits[0], 1); for (let i = 0; i < n; i++) d[i] = voice[i] + s(i) + .001 * noise(); });
    const pair = await make('pair', 2, (d, c) => { const a = spill(hits[0], c ? .3 : .8), b = spill(hits[1], c ? .9 : .2); for (let i = 0; i < n; i++) d[i] = voice[i] * (c ? .7 : 1) + a(i) + b(i) + .001 * noise(); });
    const track = (name, item, strip) => { const c = project.addChannel('audio', name); c.setStrip(strip); c.clips = [{id: name, kind: 'audio', name, fileId: item.id, start: 0, offset: 0, length: 12}]; return c; };
    const one = track('Voice', mic, {volume: -6}), two = track('Hits', other, {volume: -60}), three = track('Pair', pair, {volume: -9}), four = track('Wide', wide, {volume: -12});
    const a = fx(one, 'debleed', 'Snare without the hi-hat'), b = fx(three, 'debleed', 'Two singers in one room'), c = fx(one, 'envelope', 'Say yeah');
    a.key = two.id; b.key = four.id; a.know(await a.learn(project)); b.know(await b.learn(project));
    one.setLanes([{id: `fx.${a.id}.duck`, points: [[0, 0], [4, 30], [9, 6]]}, {id: `fx.${a.id}.cancel`, points: [[0, 1], [6, .2], [12, 1]]}]);
    three.setLanes([{id: `fx.${b.id}.low`, points: [[2, 20], [5, 900], [9, 200]]}, {id: `fx.${b.id}.amount2`, points: [[3, 0], [8, 12]]}]);
    const beat = add('drums', 'Drums', null, {volume: -8}, notes(roll({36: 'x...x...x..xx...', 38: '....x.......x...'}, 6, .25)));
    const pad = add('synth', 'Pad', null, {volume: -14}, notes([[0, 8, 57], [0, 8, 60], [0, 8, 64], [8, 8, 55], [8, 8, 60], [8, 8, 64]])), bass = add('synth', 'Bass', 'Rubber bass', {volume: -8, stereo: false}, notes(Array.from({length: 48}, (_, i) => [i / 2, .45, [33, 33, 36, 31][i >> 3 & 3], i % 3 ? 70 : 110])));
    const opened = fx(pad, 'envelope', 'Opened by the drums'), wah = fx(bass, 'envelope', 'Classic wah pedal'), moved = fx(four, 'envelope', 'Wide shimmer'); opened.key = beat.id; moved.set('link', 'apart');
    pad.setLanes([{id: `fx.${opened.id}.start`, points: [[0, -50], [6, -20]]}, {id: `fx.${opened.id}.hold`, points: [[1, .02], [6, .3]]}, {id: `fx.${opened.id}.spread`, points: [[2, 0], [8, 1.5]]}]);
    bass.setLanes([{id: `fx.${wah.id}.pedal`, points: [[0, 0], [2, 1], [4, .2], [7, .9]]}, {id: `fx.${wah.id}.mode`, points: [[0, 'pedal'], [8, 'follow'], [10, 'trigger']]}, {id: `fx.${wah.id}.drive`, points: [[3, 0], [9, 24]]}]);
    four.setLanes([{id: `fx.${moved.id}.rate`, points: [[0, .5], [10, 6]]}, {id: `fx.${moved.id}.type`, points: [[0, 'peak'], [5, 'low'], [8, 'talk']]}]);
  },

  /* Strings of every kind and recorded pianos: strummed chords, slides, bends and the pedal, one note at a time, automation of what makes them up, and another
     recording for the same keys. */
  plucked(project) {
    const {add, fx, notes} = Songs.tools(project, 'Plucked', 96), chords = [[50, 57, 62, 66], [47, 54, 59, 62], [43, 55, 59, 67], [45, 52, 61, 64]];
    const strum = add('strings', 'Guitar', 'Steel-string guitar', {volume: -6, pan: -.3}, notes(chords.flatMap((c, i) => [0, 1.5, 2.5].flatMap(b => c.map(n => [i * 4 + b, 1.2, n, 70 + b * 14])))));
    strum.source.set('strum', .03);
    const cello = add('strings', 'Cello', 'Cello', {volume: -9}, notes([[0, 3.8, 50], [4, 3.8, 47], [8, 2, 55, 110], [10, 2, 54], [12, 4, 52]]));
    const sitar = add('strings', 'Sitar', 'Sitar', {volume: -9, pan: .4}, notes([[2, 1, 62], [3, 1, 66], [6, 2, 71], [9, .5, 69], [9.5, .5, 67], [10, 2, 66], [14, 2, 61]]));
    const keys = add('sampler', 'Lo-fi piano', 'Worn tape', {volume: -7}, notes(chords.flatMap((c, i) => c.map((n, k) => [i * 4 + k * .5, 3 - k * .5, n + 12, 60 + k * 15]))));
    const wurli = add('sampler', 'Wurlitzer', 'Side-to-side tremolo', {volume: -8}, notes(Array.from({length: 32}, (_, i) => [i / 2, .45, chords[i >> 3][i % 4] + 12 * (i % 3 === 0), 30 + i * 3 % 97])));
    strum.clips[0].ctl = {bend: [[0, 0], [1, 2], [1.6, 0]]}; keys.clips[0].ctl = {sustain: [[0, 1], [2.2, 0], [2.5, 1], [6, 0]], mod: [[3, 0], [5, 1]]};
    sitar.source.set('mono', true); sitar.source.set('glide', .1);
    strum.setLanes([{id: 'snd.strings.mute', points: [[0, 0], [4, .8], [6, 0]]}, {id: 'snd.strings.position', points: [[2, .1], [8, .4]]}]);
    cello.setLanes([{id: 'snd.strings.force', points: [[0, .3], [4, .9]]}, {id: 'snd.strings.bodySize', points: [[3, .8], [8, 1.6]]}]);
    keys.setLanes([{id: 'snd.sampler.cutoff', points: [[0, 900], [5, 12000]]}]); wurli.setLanes([{id: 'snd.sampler.tremolo', points: [[0, .1], [6, 1]]}, {id: 'snd.sampler.touch', points: [[0, -1], [8, 1]]}, {id: 'snd.sampler.endless', points: [[3, 0], [4, 1]]}]);
    fx(wurli, 'chorus', 'Gentle'); fx(strum, 'eq');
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
