'use strict';
/* General MIDI names, plus stand-in sounds used until the Mac's own bank is loaded. */
{
  const F = {
    'Piano': 'Acoustic grand piano|Bright acoustic piano|Electric grand piano|Honky-tonk piano|Electric piano 1|Electric piano 2|Harpsichord|Clavinet',
    'Chromatic percussion': 'Celesta|Glockenspiel|Music box|Vibraphone|Marimba|Xylophone|Tubular bells|Dulcimer',
    'Organ': 'Drawbar organ|Percussive organ|Rock organ|Church organ|Reed organ|Accordion|Harmonica|Tango accordion',
    'Guitar': 'Nylon acoustic guitar|Steel acoustic guitar|Jazz electric guitar|Clean electric guitar|Muted electric guitar|Overdriven guitar|Distortion guitar|Guitar harmonics',
    'Bass': 'Acoustic bass|Fingered electric bass|Picked electric bass|Fretless bass|Slap bass 1|Slap bass 2|Synth bass 1|Synth bass 2',
    'Strings': 'Violin|Viola|Cello|Contrabass|Tremolo strings|Pizzicato strings|Orchestral harp|Timpani',
    'Ensemble': 'String ensemble 1|String ensemble 2|Synth strings 1|Synth strings 2|Choir aahs|Voice oohs|Synth voice|Orchestra hit',
    'Brass': 'Trumpet|Trombone|Tuba|Muted trumpet|French horn|Brass section|Synth brass 1|Synth brass 2',
    'Reed': 'Soprano sax|Alto sax|Tenor sax|Baritone sax|Oboe|English horn|Bassoon|Clarinet',
    'Pipe': 'Piccolo|Flute|Recorder|Pan flute|Blown bottle|Shakuhachi|Whistle|Ocarina',
    'Synth lead': 'Square lead|Sawtooth lead|Calliope lead|Chiff lead|Charang lead|Voice lead|Fifths lead|Bass and lead',
    'Synth pad': 'New age pad|Warm pad|Polysynth pad|Choir pad|Bowed pad|Metallic pad|Halo pad|Sweep pad',
    'Synth effects': 'Rain|Soundtrack|Crystal|Atmosphere|Brightness|Goblins|Echoes|Sci-fi',
    'World': 'Sitar|Banjo|Shamisen|Koto|Kalimba|Bagpipe|Fiddle|Shanai',
    'Percussive': 'Tinkle bell|Agogo|Steel drums|Woodblock|Taiko drum|Melodic tom|Synth drum|Reverse cymbal',
    'Sound effects': 'Guitar fret noise|Breath noise|Seashore|Bird tweet|Telephone ring|Helicopter|Applause|Gunshot'
  };
  DAW.gm = Object.entries(F).flatMap(([cat, names], f) => names.split('|').map((name, i) => ({cat, name, program: f * 8 + i})));
  DAW.gm.push({cat: 'Drums', name: 'Drum kit', program: 128});

  const hit = {sustain: 0, release: .3, attack: .002};
  const pluck = {oscAShape: 'sawtooth', cutoff: 900, fAmount: 2.6, fDecay: .25, fSustain: 0, fVel: .5, keyTrack: .6, decay: 1.6, ...hit};
  const bell = {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 1, oscBSemi: 10, fm: 1.2, cutoff: 14000, decay: 1.8, sustain: 0, release: 1.2};
  const hold = {sustain: .9, attack: .06, release: .18, lfoPitch: 6};
  const FAMILY = [
    {oscAShape: 'triangle', oscBShape: 'sawtooth', oscBLevel: .3, oscBFine: 3, cutoff: 1300, fAmount: 2, fDecay: .5, fSustain: .1, fVel: .7, keyTrack: .7, decay: 2.4, ...hit, release: .25},
    bell,
    {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 1, oscBLevel: .5, sub: .5, sustain: 1, attack: .008, release: .06, lfoPitch: 4, lfoRate: 6},
    pluck,
    {oscAShape: 'triangle', oscBLevel: .25, cutoff: 500, fAmount: 1.6, fDecay: .2, keyTrack: .5, decay: 1.4, sustain: .25, release: .1},
    {...hold, unison: 2, spread: 6, cutoff: 2600, attack: .09},
    {...hold, unison: 5, spread: 16, cutoff: 2300, attack: .22, release: .5},
    {...hold, cutoff: 800, fAmount: 2, fAttack: .06, fSustain: .7, attack: .03, lfoPitch: 3},
    {...hold, oscAShape: 'pulse', oscAWidth: .3, cutoff: 2200, attack: .04},
    {...hold, oscAShape: 'triangle', noise: .04, cutoff: 3500, attack: .05},
    {...hold, attack: .008, cutoff: 5000},
    {...hold, unison: 5, spread: 14, cutoff: 1500, attack: .7, release: 1.4},
    {...bell, unison: 3, attack: .05, decay: 3, release: 2, lfoAmp: .2, lfoRate: 3},
    {...pluck, oscAShape: 'pulse', oscAWidth: .15, cutoff: 1500},
    {...bell, oscBSemi: 5, decay: .5, release: .3},
    {oscALevel: 0, noise: .8, filterType: 'bandpass', cutoff: 1200, resonance: 6, attack: .2, sustain: .8, release: .6, keyTrack: 1}
  ];
  const ONE = {
    3: {oscBFine: 16, oscBShape: 'triangle', oscBLevel: .7}, 4: {oscAShape: 'sine', oscBShape: 'sine', oscBLevel: 0, fm: 1.1, cutoff: 6000, fAmount: 0}, 5: {oscAShape: 'sine', oscBShape: 'sine', oscBLevel: 0, oscBOct: 2, fm: .8, cutoff: 9000, fAmount: 0},
    6: {oscAShape: 'pulse', oscAWidth: .12, cutoff: 6000, fAmount: 0}, 7: {oscAShape: 'pulse', oscAWidth: .18, cutoff: 2500, decay: .7},
    11: {lfoAmp: .5, lfoRate: 5, fm: .4, oscBOct: 2, oscBSemi: 0, decay: 3}, 12: {fm: .5, oscBOct: 2, oscBSemi: 0, decay: .5}, 13: {oscBSemi: 7, decay: .25}, 14: {decay: 4, release: 3},
    19: {unison: 3, spread: 8, release: .5, oscBOct: 2}, 20: {oscAShape: 'pulse', oscAWidth: .3}, 21: {oscAShape: 'sawtooth', oscBShape: 'sawtooth', oscBFine: 9, oscBOct: 0, cutoff: 3000, sub: 0}, 22: {oscAShape: 'square', cutoff: 2500, sub: 0}, 23: {oscAShape: 'sawtooth', oscBShape: 'sawtooth', oscBFine: 12, oscBOct: 0, cutoff: 3000, sub: 0},
    24: {oscAShape: 'triangle', cutoff: 1400}, 28: {decay: .18}, 29: {sustain: .6, cutoff: 2600, unison: 2, spread: 5}, 30: {oscAShape: 'square', sustain: .8, cutoff: 3500, unison: 3, spread: 9}, 31: {oscAShape: 'sine', oscAOct: 1},
    35: {lfoPitch: 12, sustain: .6, attack: .03}, 38: {oscAShape: 'sawtooth', resonance: 8, fAmount: 3}, 39: {oscAShape: 'square', resonance: 4},
    44: {lfoAmp: .6, lfoRate: 9}, 45: {...pluck, decay: .3}, 46: {...pluck, oscAShape: 'triangle', decay: 2}, 47: {oscAShape: 'sine', noise: .05, attack: .002, decay: 1, sustain: 0, release: .8, unison: 1},
    52: {oscAShape: 'pulse', oscAWidth: .35, filterType: 'bandpass', cutoff: 900, resonance: 2}, 53: {oscAShape: 'triangle', cutoff: 900}, 54: {filterType: 'bandpass', cutoff: 1100}, 55: {attack: .003, decay: .4, sustain: 0},
    59: {filterType: 'bandpass', cutoff: 1800}, 71: {oscAShape: 'square', cutoff: 1800}, 78: {oscAShape: 'sine', noise: .01, lfoPitch: 14}, 79: {oscAShape: 'sine', noise: .01},
    80: {oscAShape: 'square'}, 82: {oscAShape: 'triangle', noise: .05}, 86: {oscBSemi: 7, oscBLevel: .7}, 88: {oscBOct: 1, oscBLevel: .3}, 95: {lfoRate: .2, lfoFilter: 1.6, resonance: 5},
    109: {...hold, oscAShape: 'pulse', oscAWidth: .15, cutoff: 3500}, 110: {...hold, oscAShape: 'sawtooth', cutoff: 2600}, 111: {...hold, oscAShape: 'pulse', cutoff: 3200},
    116: {oscAShape: 'sine', oscAOct: -1, fm: .3, decay: .8}, 119: {oscALevel: 0, fm: 0, noise: .8, attack: 1.4, decay: .05}, 122: {lfoRate: .2, lfoFilter: 1.4, attack: 1}, 123: {oscALevel: .7, noise: 0, oscAShape: 'sine', oscAOct: 3, lfoRate: 9, lfoPitch: 100, cutoff: 5000}, 124: {oscALevel: .7, noise: 0, oscAShape: 'square', oscAOct: 1, lfoShape: 'square', lfoRate: 14, lfoPitch: 100}, 125: {lfoShape: 'sawtooth', lfoRate: 11, lfoAmp: 1, cutoff: 400}, 127: {attack: .002, decay: .5, sustain: 0, cutoff: 700}
  };
  DAW.standInPatch = program => ({...DAW.synthDefaults, reverb: 0, ...FAMILY[program >> 3], ...ONE[program]});

  /* A synthesized drum hit on the General MIDI drum map. Returns a voice. */
  DAW.drumHit = (ctx, dest, note, velocity, t, cents = 0) => {
    const k = 2 ** (cents / 1200);
    const out = ctx.createGain(), stops = [];
    out.gain.value = .55 * (velocity / 127) ** 1.5;
    out.connect(dest);
    let end = t;
    const env = (peak, len) => {
      const g = ctx.createGain();
      g.gain.setValueAtTime(peak, t);
      g.gain.exponentialRampToValueAtTime(.0005, t + len);
      g.connect(out);
      end = Math.max(end, t + len);
      return g;
    };
    const tone = (from, to, drop, len, peak, type = 'sine') => {
      const o = ctx.createOscillator();
      o.type = type;
      o.frequency.setValueAtTime(from * k, t);
      o.frequency.exponentialRampToValueAtTime(to * k, t + drop);
      o.connect(env(peak, len)); o.start(t); o.stop(t + len); stops.push(o);
    };
    const hiss = (type, freq, q, len, peak) => {
      const s = ctx.createBufferSource(), f = ctx.createBiquadFilter();
      s.buffer = DAW.noiseBuffer(ctx); s.loop = true;
      f.type = type; f.frequency.value = Math.min(freq * k, ctx.sampleRate * .45); f.Q.value = q;
      s.connect(f).connect(env(peak, len)); s.start(t, DAW.chance(ctx, t, note)); s.stop(t + len); stops.push(s);
    };
    const tom = {41: 70, 43: 85, 45: 105, 47: 130, 48: 155, 50: 185}[note];
    if (note === 35 || note === 36) { tone(150, 46, .09, .42, 1.2); hiss('lowpass', 3000, 0, .015, .5); }
    else if (note === 38 || note === 40) { tone(220, 165, .05, .16, .6, 'triangle'); hiss('highpass', 1400, 0, .21, .8); }
    else if (note === 37) tone(1700, 1500, .02, .05, .6, 'triangle');
    else if (note === 39) hiss('bandpass', 1500, 1.5, .18, 1.6);
    else if (note === 42 || note === 44) hiss('highpass', 8000, 0, .06, .7);
    else if (note === 46) hiss('highpass', 7500, 0, .4, .6);
    else if ([49, 52, 55, 57].includes(note)) hiss('highpass', 5000, 0, 1.5, .7);
    else if ([51, 53, 59].includes(note)) { hiss('highpass', 8500, 0, .8, .3); tone(5200, 5200, .1, .5, .06, 'square'); }
    else if (tom) { tone(tom * 1.6, tom, .1, .45, 1); hiss('lowpass', 2000, 0, .03, .3); }
    else if (note === 54 || note === 69 || note === 70 || note === 82) hiss('highpass', 6500, 0, .1, .6);
    else if (note === 56) { tone(800, 800, .1, .25, .25, 'square'); tone(540, 540, .1, .25, .25, 'square'); }
    else { const f = 180 * 2 ** ((note % 24) / 12); tone(f * 1.2, f, .03, .2, .7); }
    const v = {drum: true, note,
      release() {}, // drums ring out whether or not the key is held
      kill(at) { out.gain.setTargetAtTime(0, at, .005); for (const s of stops) s.stop(at + .05); }};
    const last = ctx.createConstantSource(); last.start(t); last.stop(end + .02);
    last.onended = () => { out.disconnect(); v.onended?.(); };
    return v;
  };
}
