'use strict';
/* Made-up projects that the Chrome version and the desktop version must play alike. They are written here as data and made into
   project folders and zips by desktop/reference/record.js. Everything is built from numbers, so that nobody's music is in the
   repository, and the sounds are mostly noise: one sample too early or too late cannot hide in it.

   Each test is {name, about, sounds, project, renders}:
     sounds    [{id, name, file, bytes}], or {id, name, pair} and {id, name, back} as in src/project-file.js
     project   what Project.toJSON gives
     renders   [{as, rate, from, to, buses, most, about}]. `most` is how far the desktop version may be off: the largest difference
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
/* The same with silence at the end. The Chrome version plays the last moment of a stereo sound in mono on a track that is held back,
   since a DelayNode turns what is still in it into mono as soon as nothing comes in. The desktop version does not. */
const before = (silence, sound) => ({...sound, sides: sound.sides.map(d => { const out = new Float32Array(d.length + Math.round(silence * sound.rate)); out.set(d); return out; })});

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

const tests = () => {
  const list = [];
  /* The Chrome version keeps sounds by their id from one project to the next, so an id is never used twice. */
  const add = (name, about, sounds, project, renders = [{}]) => {
    const own = id => id && `${name}-${id}`, blocks = c => [...c.clips ?? [], ...c.frozen ?? []].filter(k => k.fileId);
    for (const k of project.channels.flatMap(blocks)) k.fileId = own(k.fileId);
    list.push({name, about, sounds: sounds.map(s => ({...s, id: own(s.id), ...s.pair && {pair: s.pair.map(own)}, ...s.back && {back: own(s.back)}})), project, renders: renders.map(r => ({as: 'mix', rate: RATE, from: 0, to: null, most: EXACT, ...r}))});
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
    [sound('a', before(.9, noise(1.1, 60))), sound('b', before(.9, noise(1.1, 61)))], // quiet at the end: see `before`
    project('late', [channel('Late', [clip('a', .1, 1.5)], {effects: [flat('e1', 'medium')], sends: [{to: 'two', level: -6, pre: false}]}), channel('Later', [clip('b', .1, 1.5)], {to: 'one', effects: [flat('e2', 'low'), flat('e3', 'high')]}), channel('Not late', [clip('a', .1, 1.5)], {strip: {volume: -3}, sends: [{to: 'one', level: -3, pre: true}]})],
      {buses: [bus('one', {to: 'two', effects: [flat('e4', 'low')]}), bus('two')], master: {effects: [flat('e5', 'low')]}}));

  add('other-rates', 'Files at 48, 22.05 and 96 kHz in a song at 44.1 kHz, which have to be converted.', [48000, 22050, 96000].map(rate => sound('r' + rate, chord(1.5, [60, 64, 67, 72], {rate}))),
    project('other-rates', [48000, 22050, 96000].map((rate, i) => channel(`${rate}`, [clip('r' + rate, i * 1.6, 1.5)]))), [{most: 4e-3, about: 'Two converters are never quite the same'}]);

  add('at-96', 'The song itself at 96 kHz.', [sound('a', noise(1, 70, {rate: 96000}))], project('at-96', [channel('A', [clip('a', .1234, .7, {offset: .1, fadeIn: .1})], {strip: {left: -.3}, lanes: [{id: 'volume', points: [[0, -20], [.8, 0]]}]})]), [{rate: 96000}]);
  return list;
};

module.exports = {tests, random, noise, chord, after, before, wav, sound, clip, channel, bus, project, flat, RATE, EXACT};
