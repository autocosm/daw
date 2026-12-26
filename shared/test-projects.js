'use strict';
/* Made-up projects that the Chrome version and the desktop version must play alike. They are written here as data and made into
   project folders and zips by desktop/reference/record.js. Everything is built from numbers, so that nobody's music is in the
   repository, and the sounds are mostly noise: one sample too early or too late cannot hide in it.

   Each test is {name, about, sounds, project, renders, bank}:
     sounds    [{id, name, file, bytes}], or {id, name, pair} and {id, name, back} as in src/project-file.js
     project   what Project.toJSON gives
     bank      the bytes of an instrument file for the MIDI tracks, if it has one
     renders   [{as, rate, from, to, buses, effects, upto, most, about}]. Effects are left out unless `effects` is on.
               Only what comes before `upto` in the song is compared. `most` is how far the desktop version may be off: the largest difference
               of any sample. Left out, it is EXACT */

const RATE = 44100;
const EXACT = 1e-6; // full scale is 1. Adding up in 32 bits is off by about a tenth of this

// ---------- sounds
/* Random numbers that come out the same everywhere (mulberry32). */
const random = seed => () => { seed = seed + 0x6d2b79f5 | 0; let t = Math.imul(seed ^ seed >>> 15, 1 | seed); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
const noise = (seconds, seed, {rate = RATE, sides = 2, level = .3} = {}) => {
  const next = random(seed), n = Math.round(seconds * rate);
  return {rate, sides: Array.from({length: sides}, () => Float32Array.from({length: n}, () => (next() * 2 - 1) * level))};
};
/* A few tones with a slow swell, a little apart on both sides. Easier on the ears than noise. */
const chord = (seconds, notes, {rate = RATE, sides = 2, level = .4} = {}) => {
  const n = Math.round(seconds * rate);
  return {rate, sides: Array.from({length: sides}, (_, c) => Float32Array.from({length: n}, (_, i) => {
    const t = i / rate;
    return level / notes.length * (.7 + .3 * Math.sin(2 * Math.PI * .4 * t + c)) * notes.reduce((sum, note, k) => sum + Math.sin(2 * Math.PI * 440 * 2 ** ((note - 69) / 12) * t * (1 + c * .001) + k), 0);
  }))};
};
/* The same with silence in front. */
const after = (silence, sound) => ({...sound, sides: sound.sides.map(d => { const lead = Math.round(silence * sound.rate), out = new Float32Array(lead + d.length); out.set(d, lead); return out; })});

/* The same, dying away. */
const fading = sound => ({...sound, sides: sound.sides.map(d => d.map((x, i) => x * Math.exp(-9 * i / d.length)))});

/* WAV bytes. `bits` is 8, 16, 24 or 32, which is floating point. */
const wav = ({rate, sides}, bits = 24) => {
  const wide = sides.length, size = bits / 8, n = sides[0].length, out = Buffer.alloc(44 + n * wide * size);
  out.write('RIFF', 0); out.writeUInt32LE(36 + n * wide * size, 4); out.write('WAVEfmt ', 8); out.writeUInt32LE(16, 16);
  out.writeUInt16LE(bits === 32 ? 3 : 1, 20); out.writeUInt16LE(wide, 22); out.writeUInt32LE(rate, 24); out.writeUInt32LE(rate * wide * size, 28); out.writeUInt16LE(wide * size, 32); out.writeUInt16LE(bits, 34);
  out.write('data', 36); out.writeUInt32LE(n * wide * size, 40);
  let p = 44;
  const whole = (x, top) => Math.max(-top, Math.min(top - 1, Math.round(x * top)));
  for (let i = 0; i < n; i++) for (const d of sides) {
    if (bits === 32) out.writeFloatLE(d[i], p);
    else if (bits === 8) out.writeUInt8(128 + whole(d[i], 128), p);
    else out.writeIntLE(whole(d[i], 2 ** (bits - 1)), p, size);
    p += size;
  }
  return out;
};

/* A small DLS bank with instruments made of tones and noise. Each has `regions`: [{keys: [low, high], loud: [low, high], wave, root, fine,
   gain, loop: [start, length], art}], and `art` is what shapes it: [[source, what it moves, how much], ...] with the numbers of the format. */
const dls = (waves, instruments) => {
  const chunk = (id, ...parts) => { const data = Buffer.concat(parts), head = Buffer.alloc(8); head.write(id); head.writeUInt32LE(data.length, 4); return Buffer.concat([head, data, Buffer.alloc(data.length & 1)]); };
  const list = (id, ...parts) => chunk('LIST', Buffer.from(id), ...parts), u32 = (...n) => { const b = Buffer.alloc(n.length * 4); n.forEach((x, i) => b.writeUInt32LE(x >>> 0, i * 4)); return b; }, u16 = (...n) => { const b = Buffer.alloc(n.length * 2); n.forEach((x, i) => b.writeUInt16LE(x & 0xffff, i * 2)); return b; };
  const wsmp = ({root = 60, fine = 0, gain = 0, loop}) => chunk('wsmp', u32(20), u16(root, fine), u32(Math.round(gain * 655360), 0, loop ? 1 : 0), ...loop ? [u32(16, 0, ...loop)] : []);
  const art = all => all?.length ? [list('lar2', chunk('art2', u32(8, all.length), ...all.map(([src, dst, scale]) => Buffer.concat([u16(src, 0, dst, 0), u32(Math.round(scale * 65536))]))))] : [];
  const places = [], pool = [];
  let at = 4;
  for (const {sound, bits = 16, ...more} of waves) { const file = wav(sound, bits), wave = list('wave', chunk('fmt ', file.subarray(20, 36)), wsmp(more), chunk('data', file.subarray(44))); places.push(at - 4); pool.push(wave); at += wave.length; }
  const body = Buffer.concat([Buffer.from('DLS '), chunk('colh', u32(instruments.length)),
    list('lins', ...instruments.map(({drum, program = 0, regions, art: shared}) => list('ins ', chunk('insh', u32(regions.length, drum ? 0x80000000 : 0, program)),
      list('lrgn', ...regions.map(({keys = [0, 127], loud = [0, 127], wave, art: own, ...more}) => list('rgn2', chunk('rgnh', u16(...keys, ...loud, 0, 0)), ...'root' in more ? [wsmp(more)] : [], chunk('wlnk', u16(0, 0), u32(1, wave)), ...art(own)))), ...art(shared)))),
    chunk('ptbl', u32(8, places.length, ...places)), list('wvpl', ...pool)]), head = Buffer.alloc(8);
  head.write('RIFF'); head.writeUInt32LE(body.length, 4);
  return Buffer.concat([head, body]);
};

// ---------- projects
const STRIP = {volume: 0, pan: 0, left: -1, right: 1, stereo: true, split: false, trimL: 0, trimR: 0, base: 1, mute: false, solo: false};
const sound = (id, made, {bits = 24, name = id + '.wav'} = {}) => ({id, name, file: name, bytes: wav(made, bits)});
let count = 0;
const clip = (fileId, start, length, more = {}) => ({id: 'k' + ++count, kind: 'audio', name: fileId, fileId, start, offset: 0, length, ...more});
const channel = (id, clips, {strip, level = 1, ...more} = {}) => ({id, name: id, color: '#4f8ef7', to: '', type: 'audio', strip: {...STRIP, ...strip}, clips, frozen: null, effects: [], sources: {audio: {params: {mode: 'once', pitch: false, root: 60, start: 0, end: 1, transpose: 0, fadeIn: .003, fadeOut: .03, level}, preset: 'Whole file', fileId: ''}}, ...more});
const bus = (id, {strip, ...more} = {}) => ({id, name: id, to: '', strip: {...STRIP, ...strip}, effects: [], ...more});
const project = (name, channels, {buses = [], master = {effects: []}, volume = 1, bpm = 120, ...more} = {}) =>
  ({version: 24, id: 'test-' + name, name, volume, bpm, meter: [{id: 'm', bar: 0, beats: 4, unit: 4}], loop: {start: 0, end: 0, on: false}, dyed: channels.length, channels, buses, master, ...more});
const evenly = (a, b) => { const place = p => [Math.cos((p + 1) * Math.PI / 4), Math.sin((p + 1) * Math.PI / 4)], [ll, lr] = place(a), [rl, rr] = place(b); return Math.SQRT2 / Math.hypot(ll + rl, lr + rr); };
/* An equalizer that changes nothing. With `linear` it still makes the sound late. */
const flat = (id, linear) => ({id, type: 'eq', on: true, key: '', show: '', ...linear && {linear}, gain: 0, preset: 'Flat', bands: []});

/* An effect with one of its presets, and settings of its own. */
const {effects: catalog, sources} = require('./catalog.json');
const fx = (id, type, preset, {on = true, key = '', ...params} = {}) => {
  const {bands, presets} = catalog[type], p = presets.find(p => p.name === preset);
  if (!p) throw new Error(`${type} has no preset "${preset}"`);
  return type === 'eq' ? {...flat(id, params.linear), on, key, preset, bands: bands.flat.map((b, i) => ({...b, ...p.params[i], ...params[i]}))} : {id, type, on, key, preset, params: {...p.params, ...params}};
};
/* An instrument with one of its presets, and settings of its own. */
const sounding = (type, preset, params = {}) => {
  const {settings, presets} = sources[type], p = presets.find(p => p.name === preset);
  if (!p) throw new Error(`${type} has no preset "${preset}"`);
  return {params: {...Object.fromEntries(settings.map(x => [x.id, x.def])), ...p.params, ...params}, preset};
};
const kit = (name, turned = {}) => ({params: {level: 1, swing: 0}, preset: name, pads: sources.drums.kits[name].map((p, i) => ({...p, id: 'd' + i, ...turned[i]}))});
/* A track with an instrument. A note is [start, seconds, key, velocity, {bend, vol, v}]. */
const player = (id, type, source, notes, {block, ctl, clips, ...more} = {}) => {
  const c = channel(id, [], more), content = {name: id, notes: notes.map(([t, d, note, vel = 96, also]) => ({t, d, note, vel, ...also})), ...ctl && {ctl}};
  return {...c, type, sources: {[type]: source}, clips: clips ?? [{id: 'k' + ++count, kind: 'notes', start: 0, offset: 0, length: 4, ...content, ...block}]};
};

const tests = () => {
  const list = [];
  /* The Chrome version keeps sounds by their id from one project to the next, so an id is never used twice. */
  const add = (name, about, sounds, project, renders = [{}], bank) => {
    const own = id => id && `${name}-${id}`, blocks = c => [...c.clips ?? [], ...c.frozen ?? []].filter(k => k.fileId);
    for (const k of project.channels.flatMap(blocks)) k.fileId = own(k.fileId);
    for (const {sources: s} of project.channels) for (const x of [s.audio, ...(s.drums?.pads ?? []).map(p => p.file)]) if (x?.fileId) x.fileId = own(x.fileId);
    list.push({name, about, bank, sounds: sounds.map(s => ({...s, id: own(s.id), ...s.pair && {pair: s.pair.map(own)}, ...s.back && {back: own(s.back)}})), project, renders: renders.map(r => ({as: 'mix', rate: RATE, from: 0, to: null, most: EXACT, ...r}))});
  };

  add('one-block', 'One stereo file, a little into the song.', [sound('a', noise(2, 1))], project('one-block', [channel('One', [clip('a', .25, 2)])]));

  add('edges', 'How blocks begin and end: in the middle of a file, on silence, shorter than their edges, past the end of the file, one side only.',
    [sound('a', noise(2, 2)), sound('quiet', after(.01, noise(1, 3))), sound('mono', noise(1.5, 4, {sides: 1}))],
    project('edges', [
      channel('Middle', [clip('a', .1, .5, {offset: .7}), clip('a', .8, .004, {offset: .2}), clip('a', .9, .0007, {offset: .3}), clip('a', 1.2, .8, {offset: 1.5})]),
      channel('Silence', [clip('quiet', .5, .6), clip('quiet', 1.4, 1.01)]),
      channel('Mono', [clip('mono', .2, 1.5), clip('mono', 2.01234567, .4, {offset: .1234567})])]));

  add('fades', 'Fades of all shapes, gains, a crossfade and a muted block.',
    [sound('a', noise(3, 5)), sound('b', chord(3, [57, 60, 64]))],
    project('fades', [
      channel('Straight', [clip('a', 0, 1, {fadeIn: .3, fadeOut: .4}), clip('a', 1.1, 1, {offset: .5, fadeIn: .5, fadeOut: .5, gain: -6.5}), clip('a', 2.2, .5, {offset: 1, fadeIn: .002})]),
      channel('Bent', [clip('b', 0, 1.2, {fadeIn: .5, bendIn: .5, fadeOut: .6, bendOut: -.7}), clip('b', 1.3, 1.5, {offset: 1, fadeIn: .7, bendIn: -1, fadeOut: .2, bendOut: 1, gain: 4})]),
      channel('Crossed', [clip('a', .2, 1.3, {fadeOut: .5, bendOut: .5}), clip('b', 1, 1.4, {fadeIn: .5, bendIn: .5}), clip('a', .4, 1, {mute: true})], {strip: {volume: -4}})]));

  add('joins', 'One recording cut into pieces: where they go on into each other nothing may be heard of the cut.',
    [sound('a', noise(4, 6)), sound('b', chord(4, [45, 52, 61]))],
    project('joins', [
      channel('Whole', [clip('a', .5, 1, {offset: .25}), clip('a', 1.5, .75, {offset: 1.25}), clip('a', 2.25, 1, {offset: 2, fadeOut: .3})]),
      channel('Apart', [clip('b', .5, 1), clip('b', 1.5, 1, {offset: 1, gain: 2}), clip('b', 2.5, 1, {offset: 2, gain: 2}), clip('b', 3.5, .4, {offset: 3.1})])]));

  const places = [{stereo: false}, {stereo: false, pan: -1}, {stereo: false, pan: .35}, {left: -.5, right: .8}, {left: 1, right: -1}, {left: .2, right: .2}, {split: true, base: evenly(-1, 1), trimL: -3, trimR: 0}, {split: true, left: -.6, right: .1, base: evenly(-.6, .1), trimL: 0, trimR: -200}, {volume: -60}, {volume: 5.5}, {volume: -23.4, left: -1, right: -.2}];
  add('pan', 'Mono, stereo and split tracks at different places and levels, one after the other.', [sound('a', noise(.5, 7)), sound('mono', noise(.5, 8, {sides: 1}))],
    project('pan', places.flatMap((strip, i) => [channel(`Track ${i + 1}`, [clip('a', i * .3, .5)], {strip}), channel(`One side ${i + 1}`, [clip('mono', i * .3 + .1, .4)], {strip})]), {volume: .7}));

  const some = [sound('a', noise(2, 9)), sound('b', noise(2, 10)), sound('c', noise(2, 11, {sides: 1})), sound('d', chord(2, [50, 57, 66]))];
  /* Four tracks, a bus in a bus, and a bus that only gets what is sent to it. */
  const desk = (change = {}) => {
    const s = id => change[id] ?? {};
    return {channels: [
      channel('A', [clip('a', 0, 2)], {to: 'inner', strip: {volume: -3, left: -1, right: 0, ...s('A')}, sends: [{to: 'aux', level: -6, pre: false}]}),
      channel('B', [clip('b', .1, 1.8)], {to: 'outer', strip: {volume: -20, ...s('B')}, sends: [{to: 'aux', level: 0, pre: true}, {to: 'inner', level: -60, pre: false}]}),
      channel('C', [clip('c', .2, 1.7)], {strip: {stereo: false, pan: .5, ...s('C')}, sends: [{to: 'aux', level: 4.5, pre: false}]}),
      channel('D', [clip('d', .3, 1.6)], {to: 'gone', strip: s('D')})],
    buses: [
      bus('inner', {to: 'outer', strip: {volume: -2, left: -.4, right: .9, ...s('inner')}, sends: [{to: 'aux', level: -12, pre: false}]}),
      bus('outer', {strip: {volume: 1, ...s('outer')}}),
      bus('aux', {strip: {volume: -5, stereo: false, pan: -.3, ...s('aux')}})]};
  };
  const put = (name, about, change, renders) => { const {channels, buses} = desk(change); add(name, about, some, project(name, channels, {buses, volume: .5}), renders); };
  put('buses', 'Buses in buses, sends before and after the fader, and a bus that is not there.', {}, [{}, {as: 'buses', buses: ['outer', 'aux', 'rest']}, {as: 'part', from: .6, to: 1.5}]);
  put('mutes', 'A muted track, a muted bus.', {A: {mute: true}, outer: {mute: true}});
  put('solo-track', 'A soloed track that plays into two buses, beside a muted one.', {A: {solo: true}, B: {mute: true}});
  put('solo-bus', 'A soloed bus: everything on its way to it is heard through it.', {aux: {solo: true}, C: {mute: true}});
  put('solo-inner', 'A soloed bus inside a bus that is muted.', {inner: {solo: true}, outer: {mute: true}});

  const slopes = {most: 2e-6, about: 'Chrome counts its slopes in 32 bits'};
  add('automation', 'Volume, pan, sends, sides and the master moving through the song, with slopes, jumps and points close together.',
    [sound('a', noise(4, 12)), sound('b', noise(4, 13)), sound('c', noise(4, 14))],
    project('automation', [
      channel('Volume', [clip('a', 0, 4)], {lanes: [{id: 'volume', points: [[.2, -60], [1, 0], [1.5, 0], [1.5, -12], [2.2, 3], [2.205, -30], [3.3333, -3]]}, {id: 'send.echo', points: [[0, -60], [2, 6], [2, -20], [3, -20]]}], sends: [{to: 'echo', level: -60, pre: true}]}),
      channel('Pan', [clip('b', .013, 3.9)], {level: .8, lanes: [{id: 'left', points: [[0, -1], [1.7, 1]]}, {id: 'right', points: [[.5, 1], [.5, -1], [3, .5]]}, {id: 'snd.audio.level', points: [[.4, .8], [.9, .1], [1.4, 1.5]]}]}),
      channel('Sides', [clip('c', 0, 4)], {strip: {split: true}, lanes: [{id: 'trimL', points: [[0, 0], [1, -60], [2, -10]]}, {id: 'trimR', points: [[.777, -20], [1.777, 0]]}]}),
      channel('Mono', [clip('a', .5, 3)], {strip: {stereo: false}, lanes: [{id: 'pan', points: [[1, -1], [1.0101, .6], [2.5, 1], [2.5, -.2]]}]})],
    {buses: [bus('echo', {strip: {volume: -6}, lanes: [{id: 'volume', points: [[1, -6], [3, 0]]}]})], master: {effects: [], lanes: [{id: 'volume', points: [[3, 0], [4, -60]]}]}}),
    [slopes, {...slopes, as: 'part', from: 1.25, to: 2.75}]);

  const beat = 60 / 97.3;
  add('tempo', 'Blocks on the beats of an odd tempo, so that hardly any begins on a whole sample. A loop is on, which an export passes over.', [sound('hit', noise(.3, 15, {sides: 1})), sound('bar', chord(4 * beat, [48, 55, 63]))],
    project('tempo', [channel('Beat', Array.from({length: 16}, (_, i) => clip('hit', i * beat / 2, .25))), channel('Bars', [0, 1].map(i => clip('bar', i * 4 * beat, 4 * beat)))], {bpm: 97.3, loop: {start: 0, end: 4 * beat, on: true}}));

  add('long', 'A minute from storage: a long file that is played from several places at once.', [sound('tape', noise(62, 16), {bits: 16}), sound('hum', chord(35, [40, 47]))],
    project('long', [channel('Tape', [clip('tape', 0, 40), clip('tape', 40, 21.9, {offset: 40})]), channel('Again', [clip('tape', 3.3, 30, {offset: 12.345, gain: -6})], {strip: {volume: -3}}), channel('Hum', [clip('hum', 1, 34, {fadeIn: 3, fadeOut: 5})])], {volume: .8}),
    [{}, {as: 'part', from: 28.5, to: 33}]);

  add('many', 'Thirty-two tracks on eight buses, for working on several cores.', Array.from({length: 8}, (_, i) => sound('n' + i, noise(3, 20 + i, {level: .1}))),
    project('many', Array.from({length: 32}, (_, i) => channel(`T${i}`, [clip('n' + i % 8, i * .02, 2.2, {offset: i % 5 * .1})], {to: 'g' + i % 8, strip: {volume: -i / 4, left: -1 + i / 32, right: 1 - i / 64}, sends: [{to: 'g' + (i + 3) % 8, level: -9, pre: i % 2 > 0}]})),
      {buses: Array.from({length: 8}, (_, i) => bus('g' + i, {to: i > 5 ? '' : 'g' + (i % 2 + 6), strip: {volume: -i}}))}));

  add('made-of', 'Two files as the sides of one, a sound played backward, a frozen track, and a sound that is lost.',
    [sound('l', noise(1, 40, {sides: 1})), sound('r', noise(1.1, 41, {sides: 1})), sound('wide', after(.2, noise(1, 42))), {id: 'lr', name: 'lr.wav', pair: ['l', 'r']}, {id: 'half', name: 'half.wav', pair: ['wide', 'r']}, {id: 'turned', name: 'turned.wav', back: 'wide'}, {id: 'again', name: 'again.wav', back: 'lr'}, {id: 'lost', name: 'lost.wav', missing: true}],
    project('made-of', [channel('Pair', [clip('lr', 0, 1.1), clip('half', 1.2, 1.2)]), channel('Back', [clip('turned', .1, 1.2), clip('again', 1.4, 1, {offset: .05})]), channel('Lost', [clip('lost', 0, 2)]),
      channel('Frozen', [{id: 'n', kind: 'notes', name: 'Notes', start: 0, offset: 0, length: 1, notes: [{t: 0, d: .5, note: 60, vel: 100}]}], {type: 'waveform', frozen: [clip('wide', .3, 1.2)], sources: {}, strip: {volume: -4}})]));

  add('depths', 'Files with 8, 16, 24 and 32 bits.', [8, 16, 24, 32].map(bits => sound('b' + bits, noise(.8, 50 + bits), {bits})),
    project('depths', [8, 16, 24, 32].map((bits, i) => channel(`${bits} bits`, [clip('b' + bits, i, .8)]))));

  add('late', 'Tracks that are late, because of an equalizer with linear phase, line up with the others again. One of them goes over two buses.',
    [sound('a', noise(1.1, 60)), sound('b', noise(1.1, 61))],
    project('late', [channel('Late', [clip('a', .1, 1.5)], {effects: [flat('e1', 'medium')], sends: [{to: 'two', level: -6, pre: false}]}), channel('Later', [clip('b', .1, 1.5)], {to: 'one', effects: [flat('e2', 'low'), flat('e3', 'high')]}), channel('Not late', [clip('a', .1, 1.5)], {strip: {volume: -3}, sends: [{to: 'one', level: -3, pre: true}]})],
      {buses: [bus('one', {to: 'two', effects: [flat('e4', 'low')]}), bus('two')], master: {effects: [flat('e5', 'low')]}}));

  add('other-rates', 'Files at 48, 22.05 and 96 kHz in a song at 44.1 kHz, which have to be converted.', [48000, 22050, 96000].map(rate => sound('r' + rate, chord(1.5, [60, 64, 67, 72], {rate}))),
    project('other-rates', [48000, 22050, 96000].map((rate, i) => channel(`${rate}`, [clip('r' + rate, i * 1.6, 1.5)]))), [{most: 4e-3, about: 'Two converters are never quite the same'}]);

  add('at-96', 'The song itself at 96 kHz.', [sound('a', noise(1, 70, {rate: 96000}))], project('at-96', [channel('A', [clip('a', .1234, .7, {offset: .1, fadeIn: .1})], {strip: {left: -.3}, lanes: [{id: 'volume', points: [[0, -20], [.8, 0]]}]})]), [{rate: 96000}]);
  /* What effects do in songs. The sounds go on for longer than what is compared: when a sound is over, Chrome cuts off what some effects still
     hold of it or goes on in mono, and the desktop version does not. */
  const effects = {effects: true, to: 3.5, upto: 3.4, most: 1e-3, about: 'Chrome keeps what its filters remember in 32 bits, which adds a faint rumble below 20 Hz'};
  const three = [sound('a', chord(4, [45, 57, 64, 69])), sound('b', noise(4, 81, {level: .2})), sound('c', chord(4, [38, 50, 62, 66, 81], {sides: 1})), sound('hits', {rate: RATE, sides: [noise(4, 82, {level: .8}).sides[0].map((x, i) => x * Math.exp(-(i / RATE % .5) * 20))]})];
  add('effects', 'Effects one after the other on mono and stereo tracks, on buses, behind sends and on the master, some of them off.', three,
    project('effects', [
      channel('Stereo', [clip('a', 0, 4)], {effects: [fx('e1', 'compressor', 'Vocal'), fx('e2', 'chorus', 'Two wide voices'), fx('e3', 'eq', 'Vocal clarity')], sends: [{to: 'room', level: -6, pre: false}, {to: 'echo', level: -9, pre: true}]}),
      channel('Mono', [clip('c', 0, 4)], {to: 'group', strip: {stereo: false, pan: -.3, volume: -4}, effects: [fx('e4', 'saturation', 'Tube glow'), fx('e5', 'phaser', 'Four-stage pedal'), fx('e6', 'gain', 'Quiet recording')]}),
      channel('Off', [clip('b', 0, 4)], {to: 'group', strip: {volume: -8}, effects: [fx('e7', 'delay', 'Quarter notes', {on: false}), fx('e8', 'phase', 'Room mics, 10 feet closer', {on: false}), fx('e9', 'graphic', 'Smile')]}),
      channel('Nothing on', [clip('b', 0, 4, {gain: -6})], {effects: [flat('e10', 'low'), fx('e11', 'maximizer', 'Balanced master', {on: false})]})],
    {buses: [bus('group', {effects: [fx('g1', 'width', 'Gentle master'), fx('g2', 'multiband', 'Glue in four bands')], sends: [{to: 'room', level: -12, pre: false}]}),
      bus('room', {fx: true, effects: [fx('r1', 'reverb', 'Small room', {mix: 1})]}), bus('echo', {fx: true, strip: {volume: -5, left: -.8, right: .6}, effects: [fx('r2', 'delay', 'Quarter notes', {mix: 1}), fx('r3', 'space', 'Vocal chamber', {mix: .4})]})],
    master: {effects: [fx('m1', 'eq', 'Gentle master lift'), fx('m2', 'maximizer', 'Gentle master')]}, volume: .6}),
    [effects, {...effects, as: 'buses', buses: ['group', 'room', 'echo', 'rest']}, {...effects, as: 'part', from: 1.1}, {to: 3.5, as: 'dry'}]);

  add('listening', 'Effects that react to another track: one that is late, one that is muted, and one that is mono. (Two that react to each other are in EngineTests.cpp: Chrome picks for itself which of them hears the other a little late.)', three,
    project('listening', [
      channel('Hits', [clip('hits', 0, 4)], {strip: {stereo: false, volume: -6}, effects: [flat('h1', 'low')]}),
      channel('Pumped', [clip('a', 0, 4)], {effects: [fx('p1', 'compressor', 'Pump', {key: 'Hits', threshold: -30})]}),
      channel('Ducked', [clip('b', 0, 4)], {to: 'group', strip: {volume: -6}, effects: [fx('p2', 'eq', 'Flat', {3: {key: 'Hits', freq: 700, gain: 0, q: .8, duck: 12, threshold: -40, attack: .005, release: .1}})]}),
      channel('Silent', [clip('hits', .1, 3.9)], {strip: {mute: true}}),
      channel('To the silent one', [clip('c', 0, 4)], {strip: {volume: -9}, effects: [fx('p3', 'compressor', 'Gentle', {key: 'Silent', threshold: -35, ratio: 8})]}),
      channel('One', [clip('a', 0, 4, {gain: -8})], {strip: {left: -1, right: -.2}, effects: [fx('p4', 'compressor', 'FET drums', {threshold: -30})]}),
      channel('Two', [clip('hits', .25, 3.75)], {strip: {volume: -12}, effects: [fx('p5', 'compressor', 'Gentle', {key: 'One', threshold: -30})]})],
    {buses: [bus('group', {effects: [fx('g3', 'multiband', 'Kick and bass apart', {key: 'Hits'})]})], volume: .5}), [effects]);

  add('moving', 'Settings of effects that move through the song.', three,
    project('moving', [
      channel('Eq', [clip('b', 0, 4)], {strip: {volume: -12}, effects: [fx('v1', 'eq', 'Vocal clarity')], lanes: [{id: 'fx.v1.b5.freq', points: [[.2, 500], [2, 9000]]}, {id: 'fx.v1.b5.gain', points: [[0, 0], [1, 12], [2.5, -12]]}, {id: 'fx.v1.b0.slope', points: [[0, 24], [1.7, 48]]}, {id: 'fx.v1.gain', points: [[2, 0], [3, -6]]}]}),
      channel('Waves', [clip('a', 0, 4)], {strip: {volume: -9}, effects: [fx('v2', 'phaser', 'Slow drift'), fx('v3', 'flanger', 'Jet plane'), fx('v4', 'chorus', 'Lush six')], lanes: [{id: 'fx.v2.rate', points: [[0, .2], [2, 3]]}, {id: 'fx.v3.rate', points: [[.5, .08], [1.5, 1]]}, {id: 'fx.v3.feedback', points: [[0, 0], [3, .8]]}, {id: 'fx.v4.mix', points: [[1, .5], [1, 0], [2, 1]]}]}),
      channel('Squeezed', [clip('hits', 0, 4)], {strip: {stereo: false}, effects: [fx('v5', 'compressor', 'Drum punch'), fx('v6', 'saturation', 'Bass grit')], lanes: [{id: 'fx.v5.threshold', points: [[0, -10], [2, -45]]}, {id: 'fx.v5.ratio', points: [[1, 2], [2, 12]]}, {id: 'fx.v6.drive', points: [[0, 0], [3, 20]]}, {id: 'fx.v6.on', points: [[0, true], [1.2, false], [1.8, true]]}]}),
      channel('Echoes', [clip('c', 0, 4)], {to: 'group', strip: {volume: -9}, effects: [fx('v7', 'delay', 'Dotted eighths'), fx('v8', 'ring', 'Tremolo')], lanes: [{id: 'fx.v7.feedback', points: [[0, .1], [3, .7]]}, {id: 'fx.v7.mix', points: [[0, 0], [2, .6]]}, {id: 'fx.v8.freq', points: [[0, 2], [3, 40]]}]})],
    {buses: [bus('group', {effects: [fx('v9', 'space', 'Drum room'), fx('v10', 'width', 'Gentle master')], lanes: [{id: 'fx.v9.mix', points: [[0, 0], [2, 1]]}, {id: 'fx.v10.all', points: [[0, .5], [3, 1.5]]}]})],
    master: {effects: [fx('v11', 'multiband', 'Gentle master'), fx('v12', 'maximizer', 'Only catch peaks')], lanes: [{id: 'fx.v11.threshold2', points: [[0, -20], [2, -40]]}, {id: 'fx.v12.gain', points: [[1, 0], [3, 9]]}]}, volume: .7}),
    [effects, {...effects, as: 'part', from: 1.3}]);

  /* Notes, and what moves them. */
  const played = {effects: true, to: 4.5, most: 1e-3}, up = (n, step, first, each, long = each * .9, vel = 90) => Array.from({length: n}, (_, i) => [i * each, long, first + i * step, vel]);
  add('notes', 'Notes in blocks that begin inside of a note, end before it, are quieter, fade or are muted, on tracks with every kind of instrument.', [sound('c', chord(1, [60, 67], {sides: 1}))],
    project('notes', [
      player('Waveform', 'waveform', sounding('waveform', 'Triangle'), up(8, 2, 60, .5), {block: {start: .3, offset: .7, length: 2.05}}),
      player('Subtractive', 'synth', sounding('synth', 'Warm strings'), [[0, 3.5, 48], [.5, 3, 55], [1, 1, 64]], {block: {offset: .25, length: 2.5}, strip: {volume: -6}}),
      player('Additive', 'additive', sounding('additive', 'Vibraphone'), up(6, 3, 65, .6, 2), {block: {gain: -8}}),
      player('Muted', 'waveform', sounding('waveform', 'Square'), up(4, 1, 40, 1), {block: {mute: true}}),
      player('Audio', 'audio', {...sounding('audio', 'Whole file', {mode: 'hold', pitch: true, root: 60, fadeOut: .1}), fileId: 'c'}, [[0, .4, 60], [.5, 1.2, 67, 60], [1, .1, 55], [2, 2, 72]]),
      player('Midi', 'midi', {parts: [{id: 'a', ...sounding('midi', 'Acoustic grand piano')}, {id: 'b', ...sounding('midi', 'Drum kit', {level: .5})}], now: 'a'}, [[0, 1, 60, 90, {v: 'a'}], [0, .1, 36, 100, {v: 'b'}], [.5, .1, 38, 100, {v: 'b'}], [1, 1, 64], [1, .1, 42, 80, {v: 'b'}], [1.3, .1, 46, 80, {v: 'b'}], [1.5, .1, 44, 80, {v: 'b'}]]),
      player('Drums', 'drums', kit('Mixed kit', {1: {mute: true}, 2: {volume: -10, tune: 3}}), up(16, 1, 36, .125, .05), {strip: {volume: -6}})],
    {volume: .6}), [played, {...played, as: 'part', from: 1.15}, {...played, as: 'dry', effects: false}]);

  const wheels = {bend: [[.2, 0], [.8, 2], [1.2, 2], [1.5, -3], [2.2, 0]], mod: [[.5, 0], [1.5, 1], [3, .2]], sustain: [[.4, 1], [1.4, 0], [1.6, 1], [3.2, 0]]};
  add('steered', 'The sustain pedal, pitch bend, the mod wheel, and notes that have a bend and a volume of their own.', [sound('c', chord(1, [60, 67], {sides: 1}))],
    project('steered', [
      player('Waveform', 'waveform', sounding('waveform', 'Sine'), up(8, 2, 60, .4, .2), {ctl: wheels}),
      player('Subtractive', 'synth', sounding('synth', 'Solo square'), up(6, 5, 45, .6, .4), {ctl: wheels}),
      player('Cables', 'synth', sounding('synth', 'Dub siren', {c3From: 'wheel', c3To: 'cutoff', c3Amt: .7}), [[0, 1, 57], [1.5, 2, 60]], {ctl: wheels}),
      player('Additive', 'additive', sounding('additive', 'Choir'), [[0, 2.5, 60], [.7, 1, 64]], {ctl: {...wheels, sustain: []}}),
      player('Midi', 'midi', {parts: [{id: 'a', ...sounding('midi', 'Electric piano 1')}], now: 'a'}, up(5, 4, 52, .7, .3), {ctl: wheels}),
      player('Audio', 'audio', {...sounding('audio', 'Whole file', {mode: 'hold', pitch: true, root: 60}), fileId: 'c'}, up(3, 7, 60, 1, .5), {ctl: wheels}),
      player('Own', 'waveform', sounding('waveform', 'Sawtooth'), [[0, 1.5, 60, 90, {bend: [[0, 0], [.5, 2], [1, 0]], vol: [[0, 1], [.7, .2], [1.2, 1]]}], [2, 1, 67, 70, {bend: [[0, -1], [.3, 0]]}]], {ctl: {bend: [[0, 0], [1, 1]]}, strip: {volume: -9}})],
    {volume: .5}), [played, {...played, as: 'part', from: 1.45}]);

  add('turned', 'Settings of instruments that move through the song.', [sound('c', chord(1, [60, 67], {sides: 1}))],
    project('turned', [
      player('Waveform', 'waveform', sounding('waveform', 'Chip lead'), up(6, 3, 57, .6), {lanes: [{id: 'snd.waveform.width', points: [[0, .1], [3.1, .913]]}, {id: 'snd.waveform.level', points: [[0, 1], [1, .3], [2, 1.2]]}, {id: 'snd.waveform.release', points: [[0, .02], [2, .8]]}]}),
      player('Subtractive', 'synth', sounding('synth', 'Rubber bass'), up(8, 2, 33, .45), {lanes: [{id: 'snd.synth.cutoff', points: [[0, 200], [2, 4000], [3.5, 300]]}, {id: 'snd.synth.resonance', points: [[0, 1], [2, 14]]}, {id: 'snd.synth.drive', points: [[1, 0], [3, .817]]}, {id: 'snd.synth.glide', points: [[0, 0], [2, .2]]}]}),
      player('Pad', 'synth', sounding('synth', 'Warm strings'), [[0, 3.5, 57], [.3, 3, 64]], {strip: {volume: -6}, lanes: [{id: 'snd.synth.chorus', points: [[0, 0], [2, .8]]}, {id: 'snd.synth.reverb', points: [[.5, 0], [3, .6]]}, {id: 'snd.synth.lfoRate', points: [[0, .3], [3, 7]]}, {id: 'snd.synth.spread', points: [[1, 5], [2, 40]]}, {id: 'snd.synth.oscBLevel', points: [[0, 0], [2, 1]]}]}),
      player('Additive', 'additive', sounding('additive', 'Slow morph'), [[0, 3.5, 50], [1, 1, 62]], {lanes: [{id: 'snd.additive.tilt', points: [[0, -9], [2, 3]]}, {id: 'snd.additive.morph', points: [[0, 0], [3, 1]]}, {id: 'snd.additive.delay', points: [[1, 0], [2, .5]]}]}),
      player('Midi', 'midi', {parts: [{id: 'a', ...sounding('midi', 'Drawbar organ')}, {id: 'b', ...sounding('midi', 'Flute')}], now: 'a'}, [[0, 3, 60, 90, {v: 'a'}], [.5, 3, 67, 90, {v: 'b'}]], {lanes: [{id: 'snd.midi.a.level', points: [[0, 1], [2, .1]]}, {id: 'snd.midi.b.tune', points: [[1, 0], [2, 90]]}]}),
      player('Audio', 'audio', {...sounding('audio', 'Whole file', {mode: 'hold', pitch: true, root: 60}), fileId: 'c'}, up(4, 4, 60, .8), {lanes: [{id: 'snd.audio.level', points: [[0, 1], [2, .2]]}, {id: 'snd.audio.start', points: [[0, 0], [3, .5]]}]})],
    {volume: .5}), [played, {...played, as: 'part', from: 1.4, about: 'Chrome changes waves and curves up to 12 ms late, depending on where it begins'}]);

  const strikes = Array.from({length: 32}, (_, i) => [i * .125, .1, [36, 42, 38, 42, 36, 46, 38, 45][i % 8], i % 3 ? 100 : 60]);
  add('own-ways', 'Drums that play into buses of their own or send to them, with volumes that move, beside the machine they belong to, and a track of drums that is frozen.', [sound('a', noise(4, 91)), sound('hit', chord(.4, [72, 79], {level: .8}))],
    project('own-ways', [
      player('Drums', 'drums', kit('Analog kit', {0: {out: 'low'}, 1: {sends: [{to: 'room', level: -3, pre: false}], pan: -.5}, 3: {out: 'none', sends: [{to: 'room', level: -6, pre: true}]}, 4: {out: 'low', sends: [{to: 'room', level: -9, pre: false}], volume: -4}, 5: {kind: 'file', file: {fileId: 'hit', name: 'hit', start: .1, end: .9}, tune: -3}}), strikes, {
        strip: {volume: -5, pan: .3}, effects: [fx('o1', 'saturation', 'Tube glow')], sends: [{to: 'room', level: -20, pre: false}],
        lanes: [{id: 'snd.drums.d1.volume', points: [[0, -20], [2, 3]]}, {id: 'snd.drums.d1.send.room', points: [[1, -30], [3, 0]]}, {id: 'snd.drums.d0.volume', points: [[1, 0], [2, -12]]}, {id: 'snd.drums.d0.decay', points: [[0, 4], [3, .1]]}, {id: 'snd.drums.d1.synth.cutoff', points: [[0, 300], [3, 9000]]}, {id: 'snd.drums.d2.tune', points: [[0, 0], [3, 12]]}, {id: 'snd.drums.d5.file.start', points: [[1, 0], [3, .5]]}]}),
      player('Muted', 'drums', kit('Trap kit', {0: {out: 'low'}}), strikes, {strip: {mute: true}}),
      {...player('Frozen', 'drums', kit('Studio kit', {0: {out: 'low'}}), strikes), frozen: [clip('a', 0, 4)], strip: {...STRIP, volume: -20}}],
    {buses: [bus('low', {strip: {volume: -3}, effects: [fx('o2', 'compressor', 'Drum punch')]}), bus('room', {fx: true, effects: [fx('o3', 'reverb', 'Small room', {mix: 1})]})], volume: .6}),
    [played, {...played, as: 'part', from: 1.45}, {...played, as: 'buses', buses: ['low', 'room', 'rest']}]);

  /* The numbers that `art` is made of: what moves something, and what is moved. Times are 1200 for each doubling of a second. */
  const FIX = 0, LFO = 1, VEL = 2, KEY = 3, EG = 5, VIB = 9, GAIN = 1, PITCH = 3, PAN = 4, RATE_ = 0x104, WAIT = 0x105, ATTACK = 0x206, DECAY = 0x207, RELEASE = 0x209, SUSTAIN = 0x20a, HOLD = 0x20c, ATTACK2 = 0x30a, DECAY2 = 0x30b, SUSTAIN2 = 0x30e, CUTOFF = 0x500, RESONANCE = 0x501;
  add('bank', 'MIDI instruments from an instrument file, with loops, layers, filters, envelopes and vibrato, and one that the file lacks.', [],
    project('bank', [
      player('Keys', 'midi', {parts: [{id: 'a', ...sounding('midi', 'Acoustic grand piano')}], now: 'a'}, [[0, .5, 48, 40], [.5, .5, 60, 100], [1, 1, 64, 127], [2, .1, 90, 80], [2.2, 1, 67, 70]]),
      player('Strings', 'midi', {parts: [{id: 'a', ...sounding('midi', 'String ensemble 1', {vibrato: 20, tune: 15, attack: .1, release: 2})}], now: 'a'}, [[0, 2, 60], [.3, 1.2, 67], [2.5, 1, 55]], {ctl: {bend: [[.5, 0], [1, 2], [2, 0]], mod: [[1, 0], [2, 1]], sustain: [[1, 1], [1.8, 0]]}}),
      player('Drums', 'midi', {parts: [{id: 'a', ...sounding('midi', 'Drum kit')}], now: 'a'}, Array.from({length: 24}, (_, i) => [i * .15, .05, [36, 42, 38, 46][i % 4], 60 + i])),
      player('Machine', 'drums', kit('Studio kit'), Array.from({length: 12}, (_, i) => [i * .3 + .07, .05, [36, 42, 38, 46][i % 4], 100])),
      player('Not there', 'midi', {parts: [{id: 'a', ...sounding('midi', 'Flute')}], now: 'a'}, [[1, 1, 72]])],
    {volume: .6}), [played, {...played, as: 'part', from: .7}],
    dls([{sound: fading(chord(.5, [60], {sides: 1})), root: 60}, {sound: chord(.8, [60, 72], {sides: 1, rate: 22050}), bits: 8, root: 60, fine: 12, gain: -3, loop: [2000, 8000]}, {sound: fading(noise(.3, 95, {sides: 1, level: .7})), bits: 24, root: 60}, {sound: fading(noise(.4, 96, {sides: 2})), root: 60}], [
      {program: 0, regions: [{keys: [0, 71], loud: [0, 90], wave: 0, root: 60, gain: -6}, {keys: [0, 71], loud: [91, 127], wave: 1}, {keys: [60, 127], wave: 0, root: 60, fine: -20, art: [[FIX, PAN, 250], [FIX, CUTOFF, 8000], [FIX, RESONANCE, 60], [FIX, RELEASE, -1200]]}],
        art: [[FIX, DECAY, 1200], [FIX, SUSTAIN, 300], [FIX, RELEASE, -2400], [KEY, PITCH, 12800], [VEL, GAIN, -960], [FIX, PAN, -200]]},
      {program: 48, regions: [{wave: 1, root: 60, loop: [2000, 8000], art: [[FIX, ATTACK, -3000], [FIX, HOLD, -3600], [FIX, DECAY, 0], [FIX, SUSTAIN, 800], [FIX, RELEASE, -1200], [LFO, PITCH, 30], [FIX, RATE_, -700], [FIX, WAIT, -2400], [VIB, PITCH, 10], [FIX, CUTOFF, 7000], [EG, CUTOFF, 2400], [EG, PITCH, -100], [FIX, ATTACK2, -1200], [FIX, DECAY2, 1200], [FIX, SUSTAIN2, 400]]}]},
      {drum: true, regions: [{keys: [36, 36], wave: 0, root: 84}, {keys: [38, 38], wave: 3, root: 38, art: [[FIX, PAN, -300]]}, {keys: [42, 42], wave: 2, root: 42, art: [[FIX, DECAY, -3600], [FIX, SUSTAIN, 0]]}, {keys: [46, 46], wave: 2, root: 40}]}]));

  /* What older versions of the Chrome app have saved. */
  const band = (type, freq, gain, more) => ({type, freq, gain, q: type === 'bell' ? 1.4 : .8, slope: 24, duck: 0, on: true, ...more}), old = (id, bands, more) => ({id, type: 'eq', on: true, gain: 2, preset: '', bands, ...more});
  const thirds = (id, more) => ({id, type: 'width', on: true, key: '', preset: 'Wide', params: {low: .2, mid: 1.4, high: 1.8, lowSplit: 180, highSplit: 4200, all: 1.1, ...more}});
  add('older', 'Settings as they were saved before EQ bands had fixed kinds, before the Width effect had four bands, and before pan had two sides or tracks several instruments.', three,
    {...project('older', [
      channel('Eight of any kind', [clip('a', 0, 4)], {effects: [old('q1', [band('bell', 90, 5), band('lowcut', 60, 0), band('bell', 300, -6), band('highshelf', 7000, 4), band('bell', 900, 3), band('bell', 2500, -4), band('notch', 4000, 0), band('bell', 6000, 6)])]}),
      channel('Left and right', [clip('b', 0, 4)], {strip: {volume: -9}, effects: [old('q2', [band('bell', 200, 6, {place: 'left'}), band('bell', 260, -6, {place: 'right'}), band('bell', 1000, 5, {place: 'mid'}), band('bell', 3000, 8, {place: 'side'}), band('lowcut', 80, 0, {place: 'left'}), band('lowcut', 200, 0, {place: 'side'}), band('bell', 5000, 0), band('highcut', 9000, 0)])]}),
      channel('Listens', [clip('c', 0, 4)], {strip: {volume: -6}, effects: [old('q3', [band('bell', 400, 0, {duck: 10}), band('bell', 1500, 3), band('highshelf', 5000, 0, {duck: 6, threshold: -20})], {key: 'Hits', ducking: {threshold: -40, attack: .01, release: .2}})]}),
      channel('Hits', [clip('hits', 0, 4)], {strip: {volume: -12}}),
      channel('Wide', [clip('a', 0, 4)], {strip: {volume: -9}, effects: [thirds('w1'), thirds('w2', {all: .8})], lanes: [{id: 'fx.w2.low', points: [[0, 0], [2, 2]]}, {id: 'fx.w2.highSplit', points: [[1, 3000], [3, 9000]]}]}),
      {...channel('Spread', [clip('b', 0, 4)]), strip: {volume: -20, spread: .4, mute: false, solo: false}},
      {...player('One instrument', 'midi', {params: {program: 4, octave: 1, tune: 0, vibrato: 0, attack: 0, release: 1, tone: 6000, level: .7}, preset: 'Electric piano 1'}, up(6, 3, 48, .5)), lanes: undefined}]), version: 3},
    [effects]);

  return list;
};

module.exports = {tests, random, noise, chord, after, fading, wav, sound, dls, clip, channel, bus, project, flat, fx, sounding, kit, player, RATE, EXACT};
