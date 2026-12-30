'use strict';
/* The music of the demo songs. demos.js says how it is written. All of it was made for this app, 64 bars each. */
{
  const uneven = seed => () => { seed = seed + 0x6d2b79f5 | 0; let t = Math.imul(seed ^ seed >>> 15, 1 | seed); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
  const times = (n, list) => Array.from({length: n}, () => list).flat();
  const chords = text => text.split(/\s+/).filter(Boolean);
  const added = async (pool, buffer, name) => (await pool.add(DAW.encodeWav(buffer), name)).item;

  // ==================== Sodium Lights
  /* Night-time electro. The kick makes room for itself everywhere, the arpeggio opens up, and stunts lead into the big parts. */
  const sodium = {
    id: 'sodium', name: 'Sodium Lights', about: 'Synthwave: sequenced synths, sidechain, gated snare, lead guitar, stunts and stage lights', bpm: 118, bars: 64,
    chords: [...times(6, chords('Dm Bb F C')), ...times(2, chords('Gm Bb C A')), ...times(2, chords('Bb C Dm Dm Bb C F A7')), ...times(2, chords('Dm Bb F C')), ...chords('Bb C Dm Dm Bb C Dm Dm')],
    async sounds(pool, rate) {
      const ctx = new OfflineAudioContext(2, rate * 2.6, rate);
      DAW.drumHit(ctx, ctx.destination, 49, 120, 0); DAW.drumHit(ctx, ctx.destination, 51, 70, 0);
      const crash = await added(pool, await ctx.startRendering(), 'Crash.wav');
      return {crash, back: await pool.reverse(crash.id, 'Crash, reversed.wav')};
    },
    write(s, {crash, back}) {
      const drums = s.track('drums', 'Drums', 'Analog kit', {vol: -4});
      const four = {36: 'x...x...x...x...x...x...x...x...', 42: '..x...x...x...x...x...x...x...x.'};
      const groove = {36: 'x...x...x...x...x...x...x...x.o.', 38: '....x.......x.......x.......x...', 42: 'x.oxx.oxx.oxx.o.x.oxx.oxx.oxx.o.', 46: '..............x...............x.', 37: '...o..o....o......o..o....o.....'};
      const big = {36: 'x...x...x...x...x...x...x...x.x.', 38: '....X.......X.......X.......X...', 39: '....x.......x.......x.......x..o', 42: 'x.xox.xox.xox.x.x.xox.xox.xo2.2.', 46: '..x...x...x...x...x...x...x...x.', 56: '......o.....o..o......o....o....'};
      const last = {...big, 38: '....X.......X.......X...x.x.xx22', 45: '..........................x...x.', 50: '........................x...x...', 46: '..x...x...x...x...x...x.........'};
      drums.beat(5, 8, four, {name: 'Four'}).beat(9, 22, groove, {name: 'Groove'}).beat(23, 24, {...groove, 38: '....x.......x.......x...x..xx.xx'}, {name: 'Fill'})
        .beat(25, 28, {36: 'x...x...x...x...x...x...x...x...', 39: '....x.......x.......x.......x...', 42: 'x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.'}, {name: 'Build'})
        .beat(29, 30, {36: 'x...x...x...x...x...x...x...x...', 38: 'o...o...o...o...x.x.x.x.x.x.x.x.'}, {name: 'Roll'}).beat(31, 32, {36: 'x...x...x...x...x.x.x.x.........', 38: 'xxxxxxxxxxxxxxxx222222224444....'}, {name: 'Roll, faster'})
        .beat(33, 46, big, {name: 'Chorus'}).beat(47, 48, last, {name: 'Chorus, end'}).beat(53, 56, {42: '..x...x...x...x...x...x...x...x.', 37: '...o..o....o......o..o....o.....'}, {name: 'Ticks'})
        .beat(57, 62, big, {name: 'Chorus'}).beat(63, 64, {36: 'x...x...x.......X...............', 38: '....X.......x.xx................', 39: '....x...........................', 49: '................X...............'}, {name: 'Ending'});
      s.fx(drums.drum(38), ['space', 'Gated snare', {mix: .3}]);
      drums.drum(45, {pan: -.5}); drums.drum(50, {pan: .5});
      const kick = `${drums.id}/${drums.drum(36).pad.id}`;
      drums.fx(['eq', '', {1: {freq: 60, gain: 1.5}, 4: {freq: 420, gain: -2, q: 1}}], ['compressor', 'Drum punch', {mix: .6}]);

      const bass = s.track('synth', 'Bass', 'Ladder bass', {vol: -1.5});
      const run = '0 0 2 0 0 0 2 1 | 0 0 2 0 0 0 2 3 | 0 0 2 0 0 0 2 1 | 0 0 2 0 0 1 2 3';
      bass.over(9, 24, run, {lo: 28, root: true, gate: .7, vel: 92, name: 'Eighths'}).over(25, 32, '0 0 0 0 0 0 0 0', {lo: 28, root: true, gate: .6, vel: 88, name: 'Pedal'})
        .over(33, 48, '0 . 0 2 . 0 2 . 0 0 . 0 2 . 1 2', {lo: 28, root: true, step: .25, gate: .8, vel: 96, name: 'Sixteenths'})
        .over(57, 62, '0 . 0 2 . 0 2 . 0 0 . 0 2 . 1 2', {lo: 28, root: true, step: .25, gate: .8, vel: 96, name: 'Sixteenths'}).over(63, 64, '0 - - - 0 - - - | 0 - - - - - - -', {lo: 28, root: true, vel: 104, name: 'Ending'});
      bass.fx(['eq', '', {2: {freq: 62, q: .9, duck: 8, key: kick}, 5: {freq: 1400, gain: 1.5}}], ['saturation', 'Bass grit', {mix: .35}], ['phase', 'Mono lows']);

      const arp = s.track('synth', 'Arpeggio', 'Trance pluck', {vol: 4, sides: [-.8, .5]});
      arp.set({unison: 2}).over(1, 24, '0 2 4 3 1 3 5 4 2 4 6 5 3 5 4 2 | 0 2 4 3 1 3 5 4 6 5 4 3 5 4 2 1', {step: .25, lo: 60, vel: 78, gate: .7, name: 'Arpeggio'})
        .over(25, 32, '0 1 2 3 1 2 3 4 2 3 4 5 3 4 5 6', {step: .25, lo: 60, vel: 82, gate: .7, name: 'Climbing'}).over(33, 48, '3 5 4 6 5 3 4 2 3 5 4 6 5 7 6 4', {step: .25, lo: 60, vel: 76, gate: .7, name: 'High arpeggio'})
        .over(53, 62, '0 2 4 3 1 3 5 4 2 4 6 5 3 5 4 2', {step: .25, lo: 60, vel: 78, gate: .7, name: 'Arpeggio'});
      arp.fx(['eq', '', {0: {freq: 220, on: true}}], ['phaser', 'Pulse in eighths', {mix: .3}]);
      arp.auto('snd.synth.cutoff', [1, 0, 420], [9, 0, 3200], [24, 0, 2200], [25, 0, 900], [32, 3, 9000], [33, 0, 5200], [49, 0, 5200], [53, 0, 500], [57, 0, 5600], [62, 3, 2400]);

      const pad = s.track('synth', 'Pad', 'Warm strings', {vol: -6, sides: [-1, 1]});
      pad.set({unison: 2}).over(3, 32, '* - - - - - - -', {lo: 55, vel: 70, gate: 1, name: 'Pad'}).over(33, 48, '* - - - - - - -', {lo: 58, vel: 78, gate: 1, name: 'Pad, high'}).over(49, 62, '* - - - - - - -', {lo: 55, vel: 74, gate: 1, name: 'Pad'}).over(63, 64, '* - - - - - - - | . . . . . . . .', {lo: 55, gate: 1, block: 2, name: 'Last chord'});
      pad.fx(['eq', '', {0: {freq: 180, on: true}}], ['chorus', 'Widen the pad', {mix: .4}]);

      const stabs = s.track('additive', 'Stabs', 'Brass swell', {vol: -8, sides: [-.6, .6]});
      stabs.set({attack: .012, fAttack: .06, release: .18}).over(33, 48, '* - . * - . * - . . * . * - . . | * - . * - . * - . . . . * * . .', {step: .25, lo: 57, vel: 88, name: 'Stabs'}).over(57, 62, '* - . * - . * - . . * . * - . .', {step: .25, lo: 57, vel: 90, name: 'Stabs'}).over(63, 64, '* - - - . . . . | * - - - . . . .', {lo: 57, vel: 96, name: 'Ending'});
      stabs.fx(['graphic', 'Air', {amount: .7}]);

      const lead = s.track('synth', 'Lead', 'Wide saw lead', {vol: -3, sides: [-.7, .7]});
      const hook = 'd5 - - f5 - - d5 - | e5 - - g5 - - e5 - | f5 - - e5 d5 - a4 - | a4 - - - - - c5 d5 | d5 - - f5 - - g5 - | g5 - - e5 - - c5 - |';
      lead.set({unison: 4}).line(17, 'a4 - - f4 g4 - a4 - | bb4 - a4 - f4 - d4 - | c5 - - a4 g4 - f4 - | g4 - - - e4 - c4 - | a4 - - f4 g4 - a4 - | d5 - c5 - bb4 - f4 - | a4 - - c5 f5 - e5 - | e5 - d5 - c5 - - .', {vel: 80, name: 'Verse'})
        .line(33, `${hook} a5 - - g5 f5 - c5 - | c#5 - - - e5 - - .`, {vel: 92, name: 'Hook'}).line(41, `${hook} a5 - - g5 f5 - c5 - | c#5 - e5 - g5 - a5 -`, {vel: 96, name: 'Hook', bends: [[48, 3, 0], [48, 3.9, 2]]})
        .line(57, `${hook} f5 - - e5 d5 - a5 - | d5 - - - - - - -`, {vel: 100, name: 'Hook, last'});
      lead.fx(['eq', '', {0: {freq: 200, on: true}, 6: {gain: 1.5}}], ['compressor', 'Opto vocal']);

      const guitar = s.track('strings', 'Guitar', 'Muted electric', {vol: -6, sides: [-1, 1]});
      guitar.over(25, 32, '* * . * * . * *', {lo: 38, root: true, vel: 88, gate: .55, name: 'Chugs'}).over(33, 48, '* . * * . * * . | * . * * . * * *', {lo: 38, root: true, vel: 96, gate: .6, name: 'Chugs'}).over(57, 62, '* . * * . * * .', {lo: 38, root: true, vel: 98, gate: .6, name: 'Chugs'}).over(63, 64, '* - - - * - - - | * - - - - - - -', {lo: 38, root: true, vel: 110, name: 'Ending'});
      guitar.fx(['gate', 'High gain, no hum'], ['distortion', 'Tight and heavy'], ['eq', '', {0: {freq: 110, on: true}, 5: {freq: 2600, gain: -2}}], ['width', 'Guitar wall']);

      const solo = s.track('strings', 'Endless lead', 'Endless lead', {vol: -5, pan: .1});
      solo.line(49, 'd5 - - - - - e5 f5 | f5 - - - d5 - bb4 - | c5 - - - - - a4 c5 | g4 - - - - - c5 e5 | f5 - - - - - g5 a5 | bb5 - - - a5 - f5 - | a5 - g5 - f5 - c5 - | e5 - - - - - - .',
        {vel: 92, gate: 1, name: 'Solo', bends: [[49, 0, -1], [49, .5, 0], [51, 0, -1], [51, .4, 0], [53, 0, -1], [53, .5, 0], [56, 1.5, 0], [56, 3, 1]]});
      solo.fx(['distortion', 'Singing lead', {drive: 16}], ['eq', '', {0: {freq: 160, on: true}}]);

      const bells = s.track('additive', 'Bells', 'Glass bell', {vol: -7, sides: [-.9, .9]});
      bells.over(1, 8, '4 . . 2 . . 5 . | . . 3 . . 4 . .', {lo: 67, vel: 70, name: 'Bells'}).over(49, 56, '4 . . 2 . . 5 . | . . 3 . . 4 . .', {lo: 67, vel: 76, name: 'Bells'});
      const choir = s.track('additive', 'Choir', 'Choir', {vol: -10, sides: [-1, 1]});
      choir.set({unison: 2, c1From: ''}).over(49, 56, '* - - - - - - -', {lo: 57, vel: 78, gate: 1, name: 'Choir'});

      const rise = s.track('waveform', 'Riser', 'Surf', {vol: -20, sides: [-1, 1]});
      rise.set({shape: 'white', attack: .05, release: .1}).line(29, 'c4 - - - | - - - - | - - - - | - - - .', {step: 1, vel: 100, gate: 1, name: 'Riser'}).line(55, 'c4 - - - | - - - .', {step: 1, vel: 100, gate: 1, name: 'Riser'});
      rise.fx(['flanger', 'Four-bar rise', {mix: .6}], ['envelope', 'Classic wah pedal', {type: 'band', rest: 300, open: 9000, res: 8}]);
      rise.auto('fx.envelope.pedal', [29, 0, 0], [32, 3, 1], [55, 0, 0], [56, 3, 1]); rise.auto('volume', [29, 0, -24], [32, 3, 2], [55, 0, -22], [56, 3, 0]);

      const crashes = s.track('audio', 'Crashes', '', {vol: 1, sides: [-1, 1]}), beat = 60 / 118, tail = back.buffer.duration;
      for (const bar of [9, 33, 57]) crashes.sound(back, bar, -tail / beat, tail, {gain: -4, fadeIn: 1.2, bendIn: -.4});
      for (const [bar, gain] of [[9, -5], [33, 0], [41, -3], [49, -4], [57, 0]]) crashes.sound(crash, bar, 0, null, {gain, fadeOut: .8});

      const synths = s.bus('Synths', [arp, pad, stabs, choir]), band = s.bus('Leads', [lead, guitar, solo]);
      s.fx(synths, ['compressor', 'Pump', {threshold: -30, ratio: 4, release: .22}, kick]);
      s.fx(band, ['eq', '', {3: {freq: 330, gain: -1.5}, 2: {freq: 130, q: .8, duck: 4, key: kick}}], ['compressor', 'Smooth bus glue', {threshold: -16}]);
      const hall = s.room('space', 'Eighties hall', {duck: .3}, -3), echo = s.room('delay', 'Ping-pong eighths', {duck: .4, feedback: .42}, -4);
      drums.sends([[hall, -26]]); pad.sends([[hall, -12]]); stabs.sends([[hall, -14]]); choir.sends([[hall, -9]]); bells.sends([[hall, -6], [echo, -8]]); arp.sends([[echo, -14], [hall, -18]]); lead.sends([[echo, -13], [hall, -14]]); solo.sends([[echo, -9], [hall, -10]]); crashes.sends([[hall, -14]]);
      lead.auto(`send.${echo.id}`, [17, 0, -16], [24, 0, -16], [24, 2, -4], [32, 0, -16], [48, 0, -16], [48, 2, -3], [57, 0, -14]);

      s.stunt('gate', 31, 0, 4, {length: .25, pattern: 'gallop', open: .6}, [arp, pad]);
      s.stunt('stutter', 32, 0, 3, {length: .5, then: 'halving'}); s.stunt('drop', 32, 3, 1, {length: 0, tail: 1});
      s.stunt('thin', 55, 0, 8, {length: 8, filter: .55, edge: .3}, [drums, arp, pad]); s.stunt('brake', 64, 2, 2, {length: 2, tail: 2});
      s.fx(s.project.engine.main, ['eq', 'Mono low end'], ['compressor', 'Glue for the master', {threshold: -14}], ['maximizer', 'Electronic, hard and loud', {gain: 7}]);
      lights(s, [[1, '#2456ff', .3], [9, '#b13cff', .6], [25, '#ff8a00', .6], [33, '#ff3fa4', 1], [49, '#14c8ff', .4], [57, '#ff3fa4', 1]], [[1, 'Intro'], [9, 'Verse'], [25, 'Build'], [33, 'Chorus'], [49, 'Solo'], [57, 'Last chorus']], [33, 57]);
    }
  };
  /* Stage cues: a color for every part, its name on the sign, and lights that chase from some bars on. */
  const lights = (s, looks, signs, chases = []) => {
    const {cues} = s.project;
    for (const [bar, color, level] of looks) cues.add('light', s.time(bar), {do: 'look', to: [], color, level, fade: bar === 1 ? 4 : .4});
    for (const bar of chases) cues.add('light', s.time(bar, 4), {do: 'chase', to: [], color: '#ffffff', level: 1, every: .5});
    for (const [bar, text] of signs) cues.add('sign', s.time(bar), {text, color: '#ffb020', how: 'still', hold: 0});
    cues.add('light', s.time(65, -1), {do: 'off', to: [], fade: 3});
  };

  // ==================== Paper Lanterns
  /* Strings and hands, in three. The bridge is in four. */
  const lanterns = {
    id: 'lanterns', name: 'Paper Lanterns', about: 'Acoustic and cinematic, in 3/4 with a bridge in 4/4: koto, harp, sitar, cello, grand piano, hand drums', bpm: 92, bars: 64, meter: [[1, 3], [33, 4], [41, 3]],
    chords: chords(`Dm Dm Bbmaj7 Bbmaj7 Gm9 Gm9 Am7 Am7  Dm F Bbmaj7 C Dm F Gm7 Am7  Dm F Bbmaj7 C Dm F Gm7 Am7  Bbmaj7 C Dm Dm Gm7 Am7 Bbmaj7 C
      Gm9 C F Bbmaj7 Gm9 A7 Dm Dm  Dm F Bbmaj7 C Dm F Gm7 Am7  Dm F Bbmaj7 C Dm F Gm7 Am7  Bbmaj7 C Dm Dm Gm7 Am7 Dm Dm`),
    write(s) {
      const first = 'd5 - a4 - d5 e5 | f5 - e5 - c5 - | d5 - - a4 f4 - | e4 - g4 - c5 - | d5 - a4 - d5 e5 | f5 - a5 - f5 - | g5 - f5 - d5 - | e5 - - - c5 -';
      const second = 'a5 - - g5 f5 e5 | f5 - c5 - a4 - | bb4 - d5 - f5 - | e5 - - d5 c5 - | d5 - f5 - e5 d5 | c5 - a4 - f4 - | g4 - bb4 - d5 - | c5 - - - e5 -';
      const koto = s.track('strings', 'Koto', 'Koto', {vol: -2.5, pan: -.3});
      koto.line(9, first, {vel: 88, name: 'First theme'}).line(17, second, {vel: 90, name: 'Second theme'}).line(41, first, {vel: 94, name: 'First theme'}).line(49, second, {vel: 98, name: 'Second theme'}).line(61, 'd5 - a4 - f4 - | c5 - - g4 e4 - | d4 - - - - - | - - - - - -', {vel: 72, name: 'Farewell'});
      koto.fx(['compressor', 'Gentle', {threshold: -22}], ['delay', 'Doubled take', {mix: .18}]);
      koto.auto('pan', [9, 0, -.45], [17, 0, -.1], [24, 0, -.4], [41, 0, -.35], [49, 0, 0], [56, 0, -.35]);

      const harp = s.track('strings', 'Harp', 'Harp', {vol: -9, sides: [-.2, .9]});
      harp.set({along: 0, release: .7}).over(1, 32, '0 2 3 4 5 3 | 0 2 4 5 4 2', {lo: 48, vel: 70, gate: 1.3, name: 'Harp'}).over(33, 40, '0 1 2 3 4 5 6 7 6 5 4 3 5 4 3 2', {step: .25, lo: 48, vel: 66, gate: 1.6, name: 'Harp, in four'}).over(41, 56, '0 2 3 4 5 3 | 0 2 4 5 4 2', {lo: 48, vel: 76, gate: 1.3, name: 'Harp'}).over(57, 62, '0 2 3 4 5 3', {lo: 48, vel: 66, gate: 1.3, name: 'Harp'}).over(63, 64, '0 1 2 3 4 5 | 6 - - - - -', {lo: 50, vel: 62, gate: 2, name: 'Last run'});
      harp.fx(['graphic', 'Air', {amount: .6}]);

      const drone = s.track('strings', 'Tanpura', 'Tanpura', {vol: -16, sides: [-.8, .8]});
      drone.line(1, times(8, ['a3 - d4 - d4 d3']).join('|'), {vel: 70, gate: 2.4, name: 'Drone'}).line(57, times(7, ['a3 - d4 - d4 d3']).join('|') + '| d3 - - - - -', {vel: 66, gate: 2.4, name: 'Drone'});
      drone.auto('volume', [1, 0, -27], [3, 0, -2], [8, 0, -5], [57, 0, -11], [61, 0, -4]);

      const sitar = s.track('strings', 'Sitar', 'Sitar', {vol: 4, pan: .45});
      sitar.set({level: 1.5}).line(5, '. . . . a4 bb4 | d5 - - - bb4 a4 | c5 - - a4 g4 - | e4 - - - . .', {vel: 82, name: 'Call'}).line(25, 'f5 - - - d5 - | e5 - - - c5 - | d5 - a4 - f4 - | a4 - - - - - | bb4 - d5 - f5 - | e5 - c5 - a4 - | d5 - - - f5 - | g5 - - - - .', {vel: 88, name: 'Middle'})
        .line(57, 'd5 - - - f5 - | e5 - - - c5 - | d5 - - a4 f4 - | d4 - - - . .', {vel: 80, name: 'Answer', bends: [[60, 0, 0], [60, .2, .5], [60, .6, 0]]});
      sitar.fx(['eq', '', {0: {freq: 150, on: true}, 5: {freq: 3200, gain: -2.5, q: .8}}], ['ring', 'Tremolo', {mix: .22}]);

      const cello = s.track('strings', 'Cello', 'Cello', {vol: -10, pan: .2});
      cello.line(17, 'd3 - - - - - | f3 - - - - - | bb2 - - - d3 - | c3 - - - - - | d3 - - - - - | c3 - - - a2 - | bb2 - - - d3 - | e3 - - - c3 -', {vel: 74, gate: 1, name: 'Low line'})
        .line(25, 'd4 - - - f4 - | g4 - - - e4 - | a4 - - - - - | f4 - - - e4 d4 | bb3 - - - d4 - | c4 - - - e4 - | d4 - - - f4 - | g4 - - - - -', {vel: 88, gate: 1, name: 'Song'})
        .over(33, 40, '0 - - - - - 1 -', {root: true, lo: 43, vel: 78, gate: 1, name: 'Low line'}).line(41, 'd3 - - - a3 - | c4 - - - a3 - | d4 - - - bb3 - | c4 - - - g3 - | a3 - - - f3 - | c4 - - - - - | bb3 - - - g3 - | c4 - - - e4 -', {vel: 82, gate: 1, name: 'Under the theme'})
        .line(49, 'f4 - - - d4 - | c4 - - - a3 - | d4 - - - - - | e4 - - - g4 - | f4 - - - a4 - | a4 - - - f4 - | d4 - - - bb3 - | c4 - - - e4 -', {vel: 90, gate: 1, name: 'Under the theme'}).line(57, 'd4 - - - bb3 - | c4 - - - g3 - | a3 - - - - - | f3 - - - - - | bb3 - - - g3 - | a3 - - - c4 - | d3 - - - - - | - - - - - -', {vel: 74, gate: 1, name: 'Farewell'});
      cello.fx(['eq', '', {3: {freq: 240, gain: -2.5}}], ['compressor', 'Opto vocal']);

      const section = s.track('strings', 'String section', 'String section', {vol: -15, sides: [-1, 1]});
      section.set({strings: 2}).over(27, 40, '* - - - - - - -', {most: 3, lo: 57, vel: 72, gate: 1, name: 'Section'}).over(49, 58, '* - - - - -', {most: 3, lo: 60, vel: 82, gate: 1, name: 'Section'}).over(59, 64, '* - - - - -', {most: 3, lo: 57, vel: 66, gate: 1, name: 'Section'});
      section.auto('volume', [27, 0, -21], [33, 0, -10], [40, 3, -14], [49, 0, -12], [55, 0, -9], [59, 0, -12], [63, 0, -15], [64, 2, -40]);
      section.fx(['eq', 'Airy sides', {0: {freq: 160, on: true}}]);

      const piano = s.track('sampler', 'Grand piano', 'Soft grand', {vol: -7, sides: [-.7, .7]});
      piano.over(33, 40, '0 - 3 - * - 4 -', {lo: 53, vel: 66, name: 'Chords', pedal: true}).line(33, 'bb4 - - a4 g4 - d5 - | e5 - - d5 c5 - g4 - | a4 - - c5 f5 - e5 - | d5 - - - - - c5 bb4 | a4 - - bb4 d5 - g5 - | e5 - - c#5 a4 - e5 - | f5 - - e5 d5 - a4 - | d5 - - - - - - -', {vel: 92, name: 'Melody', pedal: true})
        .over(41, 58, '0 . * . . . | 0 . . * . .', {lo: 50, vel: 64, name: 'Off the beat', pedal: true}).over(61, 64, '* - - - - -', {lo: 57, vel: 56, name: 'Last chords', pedal: true});
      piano.fx(['phase', 'Wider, lows in the middle']);

      const violin = s.track('strings', 'Violin', 'Violin', {vol: -4, pan: .35});
      violin.line(37, 'd5 - - - g5 - bb5 - | a5 - - g5 e5 - c#5 - | d5 - - - f5 - a5 - | a5 - - - - - - .', {vel: 80, gate: 1, name: 'Duet'}).line(49, 'a5 - - - - - | c6 - - - a5 - | bb5 - - - d6 - | c6 - - - g5 - | f5 - - - a5 - | c6 - - - - - | bb5 - - - g5 - | a5 - - - c6 - | d6 - - - bb5 - | g5 - - - - -', {vel: 82, gate: 1, name: 'High line'});
      violin.fx(['eq', '', {5: {freq: 3400, gain: -2}, 0: {freq: 190, on: true}}]);

      const bass = s.track('strings', 'Upright bass', 'Upright bass', {vol: -5});
      bass.over(9, 32, '0 - - - 1 - | 0 - - - 1 .', {root: true, lo: 28, vel: 84, name: 'Bass'}).over(33, 40, '0 - - 0 1 - 2 1', {root: true, lo: 28, vel: 88, name: 'Bass, in four'}).over(41, 58, '0 - - 0 1 - | 0 - - - 2 1', {root: true, lo: 28, vel: 90, name: 'Bass'}).over(59, 63, '0 - - - - -', {root: true, lo: 28, vel: 70, name: 'Bass'});
      bass.fx(['compressor', 'Bass level']);

      const hands = s.track('drums', 'Hand drums', 'Percussion kit', {vol: -6});
      const soft = {36: 'x.....o.....x.......o...', 38: '....x...x.......x...x.x.', 39: '..o...o...o...o...o.....', 42: 'o.xoo.xoo.xoo.xoo.xoo.xo'}, full = {36: 'x.....x...o.x.....x.....', 38: '....x...x.......x...x.xo', 39: '..o..o....o...o..o......', 42: 'x.xox.xox.xox.xox.xox.xo', 45: '......x...........x...x.', 47: '..........x..........o..', 50: '...........x.......o...x'};
      hands.beat(9, 16, {36: 'x...........x...........', 42: 'o...o...o...o...o...o...'}, {steps: 12, name: 'Quiet'}).beat(17, 32, soft, {steps: 12, name: 'Soft'}).beat(33, 40, {36: 'x.....x.o.....o.x.....x.....x...', 38: '....x.....x.x.......x.....x.x.xo', 39: '..o....o......o...o....o........', 42: 'x.xox.xox.xox.xox.xox.xox.xox.xo', 47: '...............x..............x.'}, {name: 'In four'})
        .beat(41, 54, full, {steps: 12, name: 'Full'}).beat(55, 56, {...full, 45: '............x.x.x.x.xxxx', 50: '........xxxx............'}, {steps: 12, name: 'Fill'}).beat(57, 60, soft, {steps: 12, name: 'Soft'}).beat(61, 62, {36: 'x...........x...........'}, {steps: 12, name: 'Last'});
      hands.fx(['gate', 'Less spill'], ['compressor', 'Vari-Mu master', {mix: .5}]);

      const gong = s.track('additive', 'Gong', 'Temple gong', {vol: -4, sides: [-.5, .5]});
      for (const bar of [1, 9, 25, 41, 57]) gong.line(bar, 'd2 - - - - - | - - - - - - | - - - - - - | - - - - - -', {vel: 84, gate: 1, name: 'Gong'});
      const glass = s.track('strings', 'Glass bars', 'Glass bar', {vol: -5, sides: [-1, 1]});
      glass.over(1, 8, '. . 4 . . 5 | . 3 . . 6 .', {lo: 62, vel: 62, name: 'Glass'}).over(33, 40, '. . 4 . . 5 . . | . 3 . . 6 . . 4', {lo: 62, vel: 66, name: 'Glass'}).over(57, 63, '. . 4 . . 5 | . 3 . . 6 .', {lo: 62, vel: 58, name: 'Glass'});
      glass.fx(['delay', 'Tape echo', {mix: .35}]);
      const choir = s.track('synth', 'Choir of air', 'Choir of air', {vol: -11, sides: [-1, 1]});
      choir.set({unison: 2}).over(33, 40, '* - - - - - - -', {most: 3, lo: 60, vel: 72, gate: 1, name: 'Air'}).over(57, 64, '* - - - - -', {most: 3, lo: 60, vel: 72, gate: 1, name: 'Air'});
      choir.fx(['eq', '', {0: {freq: 250, on: true}}]);

      const strings = s.bus('Bowed', [cello, section, violin]);
      s.fx(strings, ['eq', '', {5: {freq: 2400, q: .8, duck: 3, key: koto.id}}]);
      const hall = s.room('space', 'Concert hall', {predelay: .03}, 0);
      for (const [part, a] of [[koto, -12], [harp, -11], [sitar, -10], [cello, -13], [section, -9], [violin, -9], [piano, -13], [hands, -16], [gong, -9], [glass, -7], [choir, -8], [drone, -16]]) part.sends([[hall, a]]);
      s.fx(s.project.engine.main, ['eq', 'Gentle master lift'], ['multiband', 'Gentle master'], ['maximizer', 'Acoustic and open', {gain: 7}]);
    }
  };

  // ==================== Low Tide
  /* Slow and dusty. Sixteenths swing, the tape drags, and the record stops now and then. */
  const loop = chords('Abmaj9 G7 Cm9 Bbm9|Eb9');
  const tide = {
    id: 'tide', name: 'Low Tide', about: 'Lo-fi hip-hop: lo-fi piano, Wurlitzer, upright bass, wah clavinet, vinyl crackle and tape stops', bpm: 80, bars: 64,
    chords: [...times(9, loop), ...chords('Fm9 Bb9 Ebmaj9 Cm9 Fm9 G7 Cm9 Cm9'), ...times(4, loop), ...chords('Abmaj9 G7 Cm9 Cm9')],
    async sounds(pool, rate) { // eight seconds of an old record: hiss, rumble and crackle
      const b = new AudioBuffer({numberOfChannels: 2, length: rate * 8, sampleRate: rate}), next = uneven(64);
      for (let c = 0; c < 2; c++) {
        const d = b.getChannelData(c);
        let low = 0, hum = 0;
        for (let i = 0; i < d.length; i++) { const x = next() * 2 - 1; low += .12 * (x - low); hum += .002 * (x - hum); d[i] = low * .05 + hum * .5; }
      }
      for (let k = 0; k < 190; k++) {
        const at = Math.floor(next() * (b.length - 400)), loud = .05 + .5 * next() ** 5, side = next(), long = 6 + next() * 40;
        for (let c = 0; c < 2; c++) { const d = b.getChannelData(c), g = loud * (c ? side : 1 - side) * 2; for (let i = 0; i < 300; i++) d[at + i] += g * Math.exp(-i / long) * Math.sin(i * (.5 + side)); }
      }
      return {vinyl: await added(pool, b, 'Old record.wav')};
    },
    write(s, {vinyl}) {
      const drums = s.track('drums', 'Drums', 'Mixed kit', {vol: -2}), swing = .55;
      drums.channel.source.params.swing = swing;
      const lazy = {36: 'x......x..x.....x......x.xx.....', 38: '....x..o....x..o....x..o....x...', 42: 'x.x.x.x.x.x.xox.x.x.x.x.x.x.x.x.', 46: '..............................x.', 54: '....o.......o.......o.......o...'};
      const hook = {36: 'x..o...x..x.....x..o...x.xx..o..', 38: '....x..o.o..x..o....x..o.o..x...', 42: 'x.xox.x.xox.x.xox.xox.x.xox.3.x.', 46: '......x...............x.........', 39: '............x...............x...', 54: '..o...o...o...o...o...o...o...o.'};
      const fill = {...lazy, 38: '....x..o....x..o....x..x.ox.x2x4', 45: '..........................x...x.', 50: '........................x...x...'};
      drums.beat(5, 18, lazy, {swing, name: 'Lazy'}).beat(19, 20, fill, {swing, name: 'Fill'}).beat(21, 34, hook, {swing, name: 'Hook'}).beat(35, 36, fill, {swing, name: 'Fill'}).beat(37, 42, {36: 'x.........x.....x.........x.....', 37: '....x.......x.......x.......x..o', 42: 'o.x.o.x.o.x.o.x.o.x.o.x.o.x.o.x.'}, {swing, name: 'Half awake'}).beat(43, 44, fill, {swing, name: 'Fill'})
        .beat(45, 58, hook, {swing, name: 'Hook'}).beat(59, 60, fill, {swing, name: 'Fill'}).beat(61, 62, lazy, {swing, name: 'Lazy'}).beat(63, 63, {36: 'x...............'}, {long: 1, name: 'Last'});
      drums.drum(36, {volume: 1}); drums.drum(42, {volume: -6}); drums.drum(54, {volume: -9});
      drums.channel.source.addPad({note: 37, name: 'Rim', kind: 'synth'}); { const src = drums.channel.source; src.loadPreset(src.library().find(p => p.name === 'Rim click')); src.pad(37).pan = -.25; src.now = src.pads[0].id; }
      s.fx(drums.drum(42), ['envelope', 'Snap', {mix: .6}]); s.fx(drums.drum(38), ['reverb', 'Small room', {mix: .18}]);
      drums.fx(['graphic', 'Warm'], ['compressor', 'FET drums', {mix: .5}]);

      const bass = s.track('strings', 'Upright bass', 'Upright bass', {vol: -1});
      const deep = 'ab1 - - . ab1 - eb2 - | g1 - - . g1 - b1 - | c2 - - . c2 - g1 - | bb1 - - f2 eb2 - - g1';
      for (const bar of [5, 9, 13, 17, 21, 25, 29, 33, 45, 49, 53, 57]) bass.line(bar, deep, {vel: 90, name: 'Bass'});
      bass.line(37, 'f1 - - - c2 - f2 - | bb1 - - - f2 - d2 - | eb2 - - - bb1 - eb2 - | c2 - - - g1 - bb1 - | f1 - - - c2 - ab1 - | g1 - - - d2 - b1 - | c2 - - - g1 - eb2 - | c2 - - - bb1 - - -', {vel: 84, name: 'Bridge'}).line(61, 'ab1 - - - - - eb2 - | g1 - - - - - b1 - | c2 - - - - - - - | - - - - - - - -', {vel: 78, name: 'Last'});
      bass.fx(['compressor', 'Bass level'], ['eq', '', {2: {freq: 75, duck: 5, key: drums.id}, 3: {freq: 250, gain: -2}}], ['phase', 'Mono lows']);

      const piano = s.track('sampler', 'Lo-fi piano', 'Worn tape', {vol: -7, sides: [-.6, .5]});
      piano.over(1, 36, '* - - . . * - . | * - - - . . * . | * - - . . * - . | * - - . * - - .', {most: 4, lo: 55, vel: 74, name: 'Chords'}).over(37, 44, '* - - - - - - -', {lo: 53, vel: 62, name: 'Long chords'}).over(45, 60, '* - - . . * - . | * - - - . . * . | * - - . . * - . | * - - . * - - .', {most: 4, lo: 55, vel: 78, name: 'Chords'}).over(61, 64, '* - - - - - - - | * - - - - - - - | * - - - - - - - | . . . . . . . .', {lo: 55, vel: 66, name: 'Last chords'});
      piano.fx(['eq', '', {0: {freq: 130, on: true}}], ['delay', 'Worn-out tape', {mix: .12}]);

      const wurli = s.track('sampler', 'Wurlitzer', 'Side-to-side tremolo', {vol: -3, sides: [-1, 1]});
      wurli.over(21, 36, '. . 4 . 3 . . 2 | . . 5 4 . . 3 . | . . 4 . 6 . 5 . | . 3 . 4 . . 2 .', {lo: 60, vel: 72, gate: 1.4, name: 'Answers'}).over(37, 44, '* - - - . 3 4 5', {lo: 58, vel: 70, name: 'Bridge'}).over(45, 60, '. . 4 . 3 . . 2 | . . 5 4 . . 3 . | . . 4 . 6 . 5 . | . 3 . 4 . . 2 .', {lo: 60, vel: 76, gate: 1.4, name: 'Answers'});
      wurli.fx(['phaser', 'Electric piano swirl', {mix: .3}]);

      const clav = s.track('strings', 'Clavinet', 'Clavinet', {vol: -1, pan: -.45});
      clav.over(13, 20, '. . . 3 . . 4 . . 3 . . 5 . 4 . | . . 4 . . 3 . . . . 5 . 4 3 . .', {step: .25, lo: 55, vel: 84, gate: .5, name: 'Clavinet'}).over(29, 36, '. . . 3 . . 4 . . 3 . . 5 . 4 . | . . 4 . . 3 . . . . 5 . 4 3 . .', {step: .25, lo: 55, vel: 88, gate: .5, name: 'Clavinet'}).over(45, 60, '. . . 3 . . 4 . . 3 . . 5 . 4 . | . . 4 . . 3 . . . . 5 . 4 3 . .', {step: .25, lo: 55, vel: 90, gate: .5, name: 'Clavinet'});
      clav.fx(['envelope', 'Clavinet quack', {mix: .85}], ['eq', '', {0: {freq: 220, on: true}}]);

      const flute = s.track('synth', 'Flute', 'Breathy flute', {vol: -11, pan: .12});
      const tune = 'c5 - eb5 - g5 - eb5 - | f5 - d5 - b4 - g4 - | eb5 - - d5 c5 - g4 - | f4 - ab4 - g4 - bb4 - | c5 - eb5 - g5 - bb5 - | g5 - f5 - d5 - b4 - | c5 - - - - d5 eb5 - | db5 - c5 - bb4 - g4 -';
      flute.line(21, tune, {vel: 84, name: 'Tune'}).line(29, tune, {vel: 86, name: 'Tune'}).line(45, tune, {vel: 90, name: 'Tune'})
        .line(53, 'eb5 - g5 bb5 g5 - eb5 c5 | d5 - f5 ab5 g5 - f5 d5 | g5 - eb5 c5 d5 - g5 - | f5 - db5 - bb4 - g4 - | c5 eb5 g5 - bb5 - g5 eb5 | f5 - ab5 g5 f5 d5 b4 - | c5 - - - g4 - c5 - | db5 - f5 - eb5 - - .', {vel: 92, name: 'Tune, let go'}).line(61, 'eb5 - - - c5 - - - | d5 - - - b4 - - - | c5 - - - - - - - | - - - - . . . .', {vel: 74, name: 'Last'});
      flute.fx(['eq', '', {0: {freq: 240, on: true}}], ['compressor', 'Vocal'], ['delay', 'Out of the vocal’s way', {mix: .22}]);

      const vibes = s.track('additive', 'Vibraphone', 'Vibraphone', {vol: -7, sides: [-.2, 1]});
      vibes.over(1, 4, '. . 4 . . 5 . . | . . 3 . 4 . . . | . . 5 . . 4 . . | . . 3 . . 4 . .', {lo: 60, vel: 72, gate: 1.6, name: 'Vibes'}).over(9, 20, '. . . . 4 . 5 . | . . . . . 3 . . | . . 6 . 5 . 4 . | . . . . 3 . . .', {lo: 60, vel: 70, gate: 1.6, name: 'Vibes'}).over(61, 64, '. . 4 . . 5 . . | . . 3 . 4 . . . | . . 5 . 6 . 7 . | 8 - - - - - - -', {lo: 60, vel: 68, gate: 1.6, name: 'Vibes'});
      vibes.fx(['ring', 'Tremolo', {mix: .4}]);

      const guitar = s.track('strings', 'Guitar', 'Clean electric', {vol: -4, pan: .4});
      guitar.line(37, 'ab4 - c5 - eb5 - g5 - | f5 - d5 - bb4 - - - | g4 - bb4 - d5 - f5 - | eb5 - - - - - d5 c5 | c5 - ab4 - f4 - c5 - | b4 - - d5 f5 - d5 - | eb5 - - - g5 - - - | - - - - . . . .', {vel: 88, name: 'Bridge', bends: [[38, 0, -.5], [38, .3, 0], [43, 2, -1], [43, 2.4, 0]]}).over(45, 60, '. . . . . . * . | . . * . . . . . ', {lo: 60, vel: 60, gate: .5, name: 'Chops'});
      guitar.fx(['chorus', 'Clean guitar']);

      const pad = s.track('synth', 'Tape pad', 'Unsteady tape', {vol: -18, sides: [-1, 1]});
      pad.over(21, 60, '* - - - - - - -', {most: 3, lo: 55, vel: 66, gate: 1, name: 'Pad'});
      pad.fx(['eq', '', {0: {freq: 200, on: true}, 7: {freq: 5000, on: true}}], ['flanger', 'Barely there']);
      pad.auto('volume', [21, 0, -22], [25, 0, -14], [37, 0, -10], [45, 0, -11], [57, 0, -11], [60, 3, -28]);

      const record = s.track('audio', 'Record', '', {vol: -15, sides: [-1, 1]}), end = s.time(65), one = vinyl.buffer.duration, over = .5;
      for (let t = 0, i = 0; t < end - 1; t += one - over, i++) record.sound(vinyl, 1, t / s.project.beat, Math.min(one, end - t), {...i ? {fadeIn: over} : {fadeIn: 2}, fadeOut: Math.min(over, end - t - .1)});
      record.fx(['gain', 'No rumble', {gain: 3}]);

      const music = s.bus('Tape', [piano, wurli, clav, vibes, pad, guitar]);
      s.fx(music, ['saturation', 'Warm tape', {drive: 9}], ['compressor', 'Gentle', {threshold: -26, ratio: 2.5}, drums.id], ['width', 'Firm center']);
      const plate = s.room('reverb', 'Small room', {decay: .9}, -2), dub = s.room('delay', 'Dub', {}, -4);
      piano.sends([[plate, -16]]); wurli.sends([[plate, -14], [dub, -20]]); flute.sends([[plate, -10], [dub, -16]]); vibes.sends([[plate, -10], [dub, -10]]); guitar.sends([[plate, -12], [dub, -14]]); drums.sends([[plate, -22]]); clav.sends([[dub, -18]]);
      flute.auto(`send.${dub.id}`, [21, 0, -20], [28, 2, -20], [28, 3, -5], [29, 0, -20], [36, 2, -5], [45, 0, -20], [52, 3, -6], [53, 0, -18], [60, 2, -5]);
      const {main} = s.project.engine;
      s.stunt('halve', 20, 2, 2, {length: 2, tape: true}); s.stunt('echo', 28, 3, 1, {length: .25}, [drums]); s.stunt('brake', 36, 2, 2, {length: 2, tail: 1}); s.stunt('backward', 44, 3, 1, {length: .5}, [piano, wurli]); s.stunt('stutter', 52, 3, 1, {length: .25, then: 'same'}, [drums]); s.stunt('brake', 60, 2, 2, {length: 2, tail: 1.5});
      s.fx(main, ['eq', '', {7: {freq: 13000, on: true}, 6: {gain: -1}}], ['compressor', 'Vari-Mu master'], ['maximizer', 'Balanced master', {gain: 7.5}]);
      s.auto(main, 'fx.eq.b7.freq', [1, 0, 1100], [4, 0, 2600], [5, 0, 13000], [60, 3, 13000], [64, 2, 1500]);
    }
  };

  // ==================== Snap Judgment
  /* The example the app has had from the start: its 16 bars open this song as they were, and 48 more go on from there. */
  const verse = chords('Am7 Fmaj7'), chorus = chords('Cmaj7 G Dm7 E7 Am7 Fmaj7 Fmaj7 Am7'), bridge = chords('Dm7 G7 Cmaj7 Fmaj7 Bm7b5 E7 Am7 Am7');
  const snapJudgment = {
    id: 'snap', name: 'Snap Judgment', about: 'Pop-funk: the first example, now four times as long, with organ solo, wah clavinet, brass and piano', bpm: 104, bars: 64,
    chords: [...times(4, verse), ...chorus, ...times(4, verse), ...chorus, ...times(2, bridge), ...times(2, chorus)],
    async sounds(pool, rate) { return {shaker: await added(pool, await DAW.testLoop(rate, 'shaker'), 'Shaker loop.wav'), snap: await added(pool, await DAW.testLoop(rate, 'snap'), 'Finger snap.wav')}; },
    write(s, {shaker, snap}) {
      const drums = s.track('drums', 'Drums', 'Mixed kit', {vol: -3}), swing = .25;
      const A = {36: 'x.....x.x.......x.....x.x..x....', 38: '....x.......x.......x.......x..o', 42: 'x.x.x.x.x.x.xo..x.x.x.x.x.x.x.x.', 46: '..............x.................'};
      const B = {...A, 42: 'x.xox.x.x.xox...x.xox.x3x.xox.4.', 39: '............x...............x...', 56: '..o.......o.......o.......o..o..'};
      const C = {36: 'x..x..x.x.......x..x..x.x.x.....', 38: '....x..o....x..o....x..o....x...', 42: 'xoxoxoxoxoxoxo..xoxoxoxoxoxoxo..', 46: '..............x...............x.', 39: '....x.......x.......x.......x...', 37: '.......x..x............x..x.....'};
      const F = {36: 'x.....x.x.......x.....x.x...x...', 38: '....x.......x.......x...x.xox2x4', 42: 'x.x.x.x.x.x.x...x.x.x.x.........', 46: '..............x.................', 50: '........................x.x.....', 45: '............................x.x.'};
      const H = {36: 'x.........x.....x.....x...x.....', 38: '........x...............x......o', 42: 'x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.3.', 54: '....x.......x.......x.......x...', 37: '......o.......o.......o.......o.'};
      const beats = (list, at) => { for (const [k, name] of list) { drums.beat(at, at + 1, k, {swing, name: `Drums ${name}`}); at += 2; } }, [a, b, c, f, h] = [[A, 'A'], [B, 'B'], [C, 'C'], [F, 'F'], [H, 'Half time']];
      beats([a, a, b, f, c, c, c, f, b, b, b, f, c, c, c, f, h, h, h, h, h, h, h, f, c, c, c, f, c, c, c], 1);
      drums.beat(63, 64, {36: 'x.....x.x.......X...............', 38: '....x.......x.x2................', 42: 'x.x.x.x.x.x.....................', 49: '................X...............'}, {swing, name: 'Ending'});
      {
        const src = drums.channel.source, sound = (note, name) => { src.now = src.pad(note).id; src.loadPreset(src.library().find(p => p.name === name)); };
        src.params.swing = swing;
        Object.assign(src.addPad({note: 37, name: 'Snap'}), {pan: .3, volume: -3}); src.setFile(src.pad(37), snap); src.pad(37).name = 'Snap';
        src.pad(56).kind = 'synth'; sound(56, 'Synth cowbell');
        Object.assign(src.pad(56), {name: 'Cowbell', volume: -12, pan: -.35}); Object.assign(src.pad(42), {pan: .2, volume: -2}); Object.assign(src.pad(46), {pan: .2, volume: -3}); src.pad(39).volume = -6;
        src.now = src.pads[0].id; src.apply();
      }
      s.fx(drums.drum(38), ['space', 'Drum room', {mix: .16}]);
      drums.fx(['eq', 'Snare snap', {}], ['compressor', 'Parallel crush', {mix: .25}]);

      const chordsOf = {A: '57+60+64+67 - - - - - . 57+60+64, | 53+57+60+64 - - - - - - .', B: '57+60+64+67 - - . 57+60+64+67, . 57+60+64+67 - | 53+57+60+64 - - . 53+57+60+64, . 55+59+62 -', C: '55+60+64+71 - - - - - . 55+60+64, | 55+59+62+69 - - - - - - .', D: '53+57+60+62 - - - - . 53+57+62, - | 52+57+59+62 - - - 52+56+59+62! - - -', E: '53+57+60+64 - - - - - - . | 57+60+64+71 - - - - - - .'};
      const run = {A: '69 72 76 72 79 76 72 76 | 69 72 77 72 81 77 72 77', B: '76 72 69 72 76 79 84 79 | 77 72 69 72 77 81 84 81', C: '72 76 79 76 84 79 76 79 | 71 74 79 74 83 79 74 79', D: '74 77 81 77 86 81 77 81 | 71 76 80 76 83 80 76 80', E: '69 72 77 81 84 81 77 72 | 69 76 81 88 - - - -'};
      const low = {A: '45! - . 45 . 52 - . | 41! - . 41 . 48 - -', B: '45! . 45 48 . 52 - . | 41! . 41 45 . 48 43! .', C: '48! - . 48 . 43 - . | 43! - . 43 . 47 - -', D: '38! - . 38 . 45 - . | 40! - . 40 . 44 - -', E: '41! - . 41 . 48 - . | 45! - - - - - - -'};
      const song = {A: '76 - - 79 83! - - - | 74 - - 71 74 - - .', B: '77 - 76 - 74 - - . | 76 - 80! - 83! - - -', C: '84! - - 83 79 - - 76 | 81! - - - - 79 76 -', D: '77 - 76 - 72 - - . | 81! - - - - - - -'};
      /* These were written as key numbers. `order` names what is played in each two bars, a point stands for nothing. */
      const keyed = (part, from, order, all, more) => { [...order].forEach((k, i) => { if (k !== '.') part.lay(from + 2 * i, from + 2 * i + 1, part.read(from + 2 * i, all[k].split('|'), .5, {gate: .93, ...more}, x => x.split('+').map(Number)), {block: 2, name: `${part.channel.name} ${k}`}); }); return part; };
      const keys = s.track('midi', 'Chords', 'Electric piano 1', {vol: -3, pan: -.35}), arp = s.track('waveform', 'Arpeggio', 'Saw pluck', {vol: -6, pan: .4}), bass = s.track('synth', 'Bass', 'Rubber bass', {vol: 1}), lead = s.track('synth', 'Lead', 'Solo square', {vol: -10, sides: [-.6, .6]});
      keyed(keys, 1, '.AABCDBEABABCDBE........CDBECDBE', chordsOf, {vel: 76}); keyed(arp, 1, '..ABCDAE..ABCDAE........CDAECDAE', run, {vel: 86, gate: .8}); keyed(bass, 1, 'AABACDBEBABACDBE........CDBECDBE', low, {vel: 88}); keyed(lead, 1, '....ABCD....ABCD........ABCDABCD', song, {vel: 90});
      bass.over(33, 48, '0 - . 0 1 - . 2 | 0 . 0 - 2 1 . 1', {root: true, lo: 33, vel: 92, name: 'Bass, bridge'});

      const clav = s.track('strings', 'Clavinet', 'Clavinet', {vol: -5, pan: .5});
      const pick = '3 . . 4 . . 3 . . 5 . 4 . 3 . . | . . 3 . 4 . . 5 . . 4 . 3 . 6 .';
      clav.over(17, 32, pick, {step: .25, lo: 52, vel: 92, gate: .5, name: 'Clavinet'}).over(49, 62, pick, {step: .25, lo: 52, vel: 94, gate: .5, name: 'Clavinet'});
      clav.fx(['envelope', 'Funky auto-wah'], ['eq', '', {0: {freq: 200, on: true}}]);

      const organ = s.track('synth', 'Organ', 'Drawbar organ', {vol: -9, sides: [-.8, .8]});
      organ.line(33, 'a4 - c5 d5 - f5 - d5 | b4 - d5 g5 - f5 d5 - | e5 - - g5 - e5 c5 - | a4 - c5 e5 - c5 a4 - | d5 - f5 a5 - f5 d5 - | g#5 - - f5 e5 - d5 b4 | c5 - - a4 - e5 - c5 | a4 - - - . . e5 g5 | a5 - - f5 d5 - f5 a5 | g5 - - d5 b4 - d5 g5 | e5 - g5 b5 - g5 e5 - | a5 - - e5 c5 - e5 a5 | b5 - a5 f5 - d5 f5 - | e5 - g#5 b5 - g#5 e5 - | a5 - - - c6 - b5 - | a5 - - - - - . .', {vel: 92, name: 'Solo'}).over(49, 56, '* - - - - - - -', {most: 3, lo: 57, vel: 58, gate: 1, name: 'Held'});
      organ.fx(['rotary', 'Fast organ', {drive: .35}]);
      organ.auto('fx.rotary.speed', [33, 0, 'slow'], [36, 2, 'fast'], [41, 0, 'slow'], [43, 0, 'fast'], [48, 2, 'slow'], [57, 0, 'fast']); organ.auto('volume', [33, 0, -11], [48, 3, -11], [49, 0, -20]);

      const piano = s.track('sampler', 'Piano', 'Bright pop grand', {vol: -11, sides: [-.8, .8]});
      piano.over(17, 24, '* . . * . . * .', {lo: 60, vel: 78, gate: .7, name: 'Piano'}).over(33, 48, '* - - . . * . . | . * . . * - . .', {lo: 57, vel: 80, gate: .9, name: 'Piano, bridge'}).over(49, 62, '* . . * . . * . | . * . * . . * *', {lo: 60, vel: 88, gate: .7, name: 'Piano'}).over(63, 64, '* . . * . . * . | * - - - - - - -', {lo: 60, vel: 92, name: 'Ending'});
      piano.fx(['eq', 'Make room for vocals'], ['gain', 'Neutral', {lowCut: 90}]);

      const brass = s.track('additive', 'Brass', 'Brass swell', {vol: -12, sides: [-.5, .7]});
      brass.set({unison: 1, attack: .02, fAttack: .08, release: .15}).over(29, 32, '. . . * . * - .', {lo: 60, vel: 84, most: 3, name: 'Brass'}).over(49, 62, '. . . * . * - . | * - - . . . * *', {lo: 60, vel: 90, most: 3, name: 'Brass'}).over(63, 64, '. . . * . * - . | * - - - . . . .', {lo: 60, vel: 100, name: 'Ending'});
      brass.fx(['compressor', 'Peak catcher'], ['saturation', 'Tube glow', {mix: .4}]);

      const strings = s.track('synth', 'Strings', 'Warm strings', {vol: -6, sides: [-1, 1]});
      strings.set({unison: 2}).over(33, 48, '* - - - - - - -', {most: 3, lo: 60, vel: 74, gate: 1, name: 'Strings'}).over(57, 62, '* - - - - - - -', {most: 3, lo: 64, vel: 78, gate: 1, name: 'Strings'});
      strings.fx(['eq', '', {0: {freq: 260, on: true}}], ['flanger', 'Slow sweep', {mix: .3}]);

      const shake = s.track('audio', 'Shaker', '', {vol: -7, pan: -.25});
      for (const bar of [5, 7, 9, 11, 13, 21, 23, 25, 27, 29, 33, 35, 37, 39, 41, 43, 45, 49, 51, 53, 55, 57, 59, 61]) shake.sound(shaker, bar, 0);
      const claps = s.track('midi', 'Hits', 'Orchestra hit', {vol: -10, sides: [-.6, .6]});
      claps.line(33, 'd4 . . . . . . .', {vel: 90, name: 'Hit'}).line(49, 'c4 . . . . . . .', {vel: 90, name: 'Hit'}).line(64, 'a3 . . . . . . .', {vel: 100, name: 'Hit'});

      // the effects at work: drums make room for themselves in the bass and chords
      bass.fx(['eq', '', {2: {freq: 70, q: 1, duck: 9, key: drums.id}}]); bass.channel.effects[0].show = drums.id;
      keys.fx(['compressor', 'Gentle', {threshold: -26}, drums.id]); lead.fx(['reverb', 'Vocal plate']);
      const both = s.bus('Keys', [keys, arp, piano, clav], 0), horns = s.bus('Backing', [organ, brass, strings]);
      s.fx(both, ['compressor', 'Smooth bus glue', {threshold: -14}]); s.fx(horns, ['graphic', 'Guitars make room', {amount: .5}], ['width', 'Backing voices to the sides', {all: .9}]);
      const echo = s.room('delay', 'Dotted eighths', {duck: .3}, -4), hall = s.room('reverb', 'Hall', {}, -4);
      lead.sends([[echo, -15]]); arp.sends([[echo, -16]]); organ.sends([[hall, -14]]); brass.sends([[hall, -13]]); strings.sends([[hall, -10]]); piano.sends([[hall, -18]]); claps.sends([[hall, -8]]);
      lead.auto(`send.${echo.id}`, [9, 0, -18], [16, 0, -18], [16, 1, -5], [25, 0, -18], [32, 0, -18], [32, 1, -5], [49, 0, -18], [62, 0, -14]);
      s.stunt('stutter', 32, 2, 2, {length: .5, then: 'halving'}, [drums]); s.stunt('thin', 47, 0, 8, {length: 8, filter: .5}); s.stunt('drop', 56, 3.5, .5, {length: 0, tail: 1});
      s.fx(s.project.engine.main, ['compressor', 'Glue for the master'], ['maximizer', 'Punchy master', {gain: 7.5}]);
    }
  };

  DAW.demos = [sodium, lanterns, tide, snapJudgment];
}
