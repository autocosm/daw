'use strict';
/* Subtractive synth: bright waves, from which a filter takes away. Two oscillators, sub, noise, FM, unison, filter, two envelopes,
   two LFOs, patch cables (routing.js) and effects. Projects know it as `synth`, its name before the additive synth came. */
{
  const secs = (id, label, group, def, min = .001, max = 5, short = label) => ({id, label, short, group, def, min, max, curve: 'log', unit: 's'});
  const pct = (id, label, group, def, max = 1, short = label) => ({id, label, short, group, def, min: 0, max, unit: '%'});
  const WAVES = [['sine', 'Sine'], ['triangle', 'Triangle'], ['sawtooth', 'Saw'], ['square', 'Square'], ['pulse', 'Pulse']];
  const osc = (k, group, oct, level, shape) => [
    {id: `osc${k}Shape`, label: 'Shape', group, def: shape, options: WAVES, icons: true},
    {id: `osc${k}Oct`, label: 'Octave', group, def: oct, min: -3, max: 3, step: 1, bipolar: true},
    {id: `osc${k}Semi`, label: 'Semitones', short: 'Semi', group, def: 0, min: -12, max: 12, step: 1, bipolar: true},
    {id: `osc${k}Fine`, label: 'Fine', group, def: 0, min: -50, max: 50, step: 1, unit: 'ct', bipolar: true},
    {id: `osc${k}Width`, label: 'Pulse width', short: 'Width', group, def: .5, min: .05, max: .95, unit: '%', when: p => p[`osc${k}Shape`] === 'pulse'},
    pct(`osc${k}Level`, 'Level', group, level)
  ];
  const SCHEMA = [
    ...osc('A', 'Oscillator A', 0, .8, 'sawtooth'),
    ...osc('B', 'Oscillator B', 0, 0, 'sawtooth'),
    {id: 'unison', label: 'Voices', group: 'Mix and unison', def: 1, min: 1, max: 7, step: 1},
    {id: 'spread', label: 'Detune', group: 'Mix and unison', def: 12, min: 0, max: 60, unit: 'ct'},
    pct('width', 'Stereo', 'Mix and unison', .7),
    pct('sub', 'Sub', 'Mix and unison', 0),
    pct('noise', 'Noise', 'Mix and unison', 0),
    {id: 'fm', label: 'B bends A', group: 'Mix and unison', def: 0, min: 0, max: 8},
    {id: 'filterType', label: 'Type', group: 'Filter', def: 'lowpass', options: [['lowpass', 'Low-pass'], ['bandpass', 'Band'], ['highpass', 'High-pass']]},
    {id: 'slope', label: 'dB per octave', group: 'Filter', def: 12, options: [[12, '12'], [24, '24']], late: true},
    {id: 'cutoff', label: 'Cutoff', group: 'Filter', def: 6000, min: 30, max: 18000, curve: 'log', unit: 'Hz'},
    {id: 'resonance', label: 'Resonance', group: 'Filter', def: 1, min: 0, max: 24, unit: 'dB'},
    {id: 'fAmount', label: 'Envelope', short: 'Env', group: 'Filter', def: 0, min: -5, max: 5, unit: 'oct', bipolar: true},
    pct('keyTrack', 'Key follow', 'Filter', .3, 1, 'Key'),
    pct('fVel', 'Velocity', 'Filter', .3),
    secs('fAttack', 'Attack', 'Envelope 2', .005), secs('fDecay', 'Decay', 'Envelope 2', .4),
    pct('fSustain', 'Sustain', 'Envelope 2', .3), secs('fRelease', 'Release', 'Envelope 2', .3),
    secs('attack', 'Attack', 'Volume envelope', .005), secs('decay', 'Decay', 'Volume envelope', .4),
    pct('sustain', 'Sustain', 'Volume envelope', .7), secs('release', 'Release', 'Volume envelope', .25, .015, 8),
    {id: 'lfoShape', label: 'Shape', group: 'LFO 1', def: 'sine', options: [['sine', 'Sine'], ['triangle', 'Triangle'], ['square', 'Square'], ['sawtooth', 'Saw']], icons: true},
    {id: 'lfoRate', label: 'Rate', group: 'LFO 1', def: 5, min: .05, max: 20, curve: 'log', unit: 'Hz'},
    {id: 'lfoPitch', label: 'To pitch', group: 'LFO 1', def: 0, min: 0, max: 100, unit: 'ct'},
    {id: 'lfoFilter', label: 'To filter', group: 'LFO 1', def: 0, min: 0, max: 4, unit: 'oct'},
    pct('lfoAmp', 'To volume', 'LFO 1', 0, 1, 'To vol'),
    ...DAW.Routing.LFO2,
    pct('drive', 'Drive', 'Effects', 0), pct('chorus', 'Chorus', 'Effects', 0),
    pct('delay', 'Echo', 'Effects', 0), secs('delayTime', 'Echo time', 'Effects', .32, .03, 1.2, 'Time'), pct('feedback', 'Echo repeats', 'Effects', .35, .9, 'Repeats'),
    pct('reverb', 'Reverb', 'Effects', .1), secs('reverbSize', 'Reverb length', 'Effects', 1.8, .3, 7, 'Length'),
    {id: 'mono', label: 'Notes', group: 'Playing', def: false, options: [[false, 'Chords'], [true, 'Single']]},
    {id: 'glide', label: 'Glide', group: 'Playing', def: 0, min: 0, max: 1, unit: 's'},
    {id: 'level', label: 'Level', group: 'Playing', def: .8, min: 0, max: 1.5, unit: '%'},
    ...DAW.Routing.schema
  ];

  const P = (cat, name, params) => ({cat, name, params}), {cables, sequencer} = DAW.Routing;
  const PRESETS = [
    P('Keys', 'Soft electric piano', {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 0, fm: 1.1, cutoff: 5000, decay: 1.8, sustain: .12, release: .35, lfoAmp: .25, lfoRate: 4.6, chorus: .3, reverb: .18, level: 1.1}),
    P('Keys', 'Glass keys', {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 2, fm: 1.6, oscBLevel: .06, cutoff: 12000, decay: 1.4, sustain: 0, release: .9, reverb: .35, reverbSize: 3, level: 1.1}),
    P('Keys', 'Drawbar organ', {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 1, oscBSemi: 7, oscBLevel: .4, sub: .7, unison: 1, sustain: 1, release: .06, chorus: .5, lfoRate: 6.2, lfoPitch: 5, drive: .15, reverb: .15, level: .5}),
    P('Keys', 'Clavinet', {oscAShape: 'pulse', oscAWidth: .18, filterType: 'bandpass', cutoff: 1500, resonance: 3, fAmount: 1.4, fDecay: .15, decay: .7, sustain: 0, release: .05, reverb: .05, drive: .35, level: 1.4}),
    P('Bass', 'Round sub', {oscAShape: 'triangle', oscAOct: -1, sub: .6, cutoff: 500, keyTrack: .5, decay: .6, sustain: .8, release: .12, mono: true, glide: .04, reverb: 0, drive: .2, level: .6}),
    P('Bass', 'Acid line', {oscAOct: -1, cutoff: 240, resonance: 16, fAmount: 3.6, fDecay: .22, fSustain: 0, fVel: .7, decay: .4, sustain: .5, release: .06, mono: true, glide: .06, drive: .45, delay: .15, reverb: .04}),
    P('Bass', 'Rubber bass', {oscAShape: 'square', oscAOct: -1, oscBOct: -1, oscBFine: 9, oscBLevel: .5, cutoff: 350, resonance: 5, fAmount: 2.4, fDecay: .18, fSustain: .1, decay: .5, sustain: .4, release: .1, mono: true, reverb: .03}),
    P('Bass', 'Growl', {oscAOct: -1, oscBShape: 'square', oscBOct: -1, fm: 1.4, oscBLevel: .2, sub: .5, cutoff: 700, resonance: 6, lfoRate: 5.5, lfoFilter: 1.4, sustain: 1, release: .1, mono: true, drive: .6, reverb: .03, level: .7}),
    P('Lead', 'Wide saw lead', {unison: 7, spread: 22, width: .9, cutoff: 9000, sustain: .85, release: .3, delay: .22, reverb: .25, level: .85}),
    P('Lead', 'Solo square', {oscAShape: 'square', cutoff: 3800, fAmount: 1, sustain: .8, release: .15, mono: true, glide: .09, lfoPitch: 9, lfoRate: 5.4, delay: .25, reverb: .15, oscALevel: 1, level: 1.3}),
    P('Lead', 'Whistle', {oscAShape: 'sine', oscAOct: 1, noise: .015, attack: .05, sustain: .9, release: .2, mono: true, glide: .12, lfoPitch: 14, lfoRate: 5, reverb: .4, delay: .2, level: 1}),
    P('Lead', 'Metal bite', {oscBOct: 1, oscBSemi: 7, oscBShape: 'sawtooth', fm: 2.2, cutoff: 4200, resonance: 4, fAmount: 1.6, sustain: .7, mono: true, drive: .4, delay: .2, level: .7}),
    P('Pad', 'Warm strings', {unison: 5, spread: 16, oscBOct: -1, oscBLevel: .3, cutoff: 1900, attack: .7, sustain: .9, release: 1.4, fAmount: .8, fAttack: 1.2, fSustain: .7, chorus: .5, reverb: .4, reverbSize: 3.2, level: .8}),
    P('Pad', 'Slow tide', {oscAShape: 'triangle', unison: 4, spread: 18, oscBLevel: .3, oscBFine: -8, cutoff: 800, resonance: 3, lfoRate: .15, lfoFilter: 1.3, attack: 1.6, release: 3, sustain: .9, reverb: .55, reverbSize: 5.5, chorus: .4, level: 1}),
    P('Pad', 'Choir of air', {oscAShape: 'pulse', oscAWidth: .3, unison: 5, spread: 20, noise: .06, filterType: 'bandpass', cutoff: 1100, resonance: 3, attack: .5, sustain: .9, release: 1.2, lfoPitch: 6, lfoRate: 4.8, reverb: .5, reverbSize: 4, drive: .2, level: 1.4}),
    P('Pad', 'Frozen glass', {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 1, oscBSemi: 7, fm: .7, unison: 3, spread: 9, attack: 1, release: 3.5, sustain: .8, lfoAmp: .3, lfoRate: .4, reverb: .6, reverbSize: 6, delay: .2}),
    P('Pluck', 'Muted pluck', {cutoff: 500, fAmount: 3, fDecay: .13, fSustain: 0, decay: .35, sustain: 0, release: .2, delay: .25, reverb: .2, level: 1.1}),
    P('Pluck', 'Kalimba', {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 2, oscBSemi: 5, fm: .8, decay: .6, sustain: 0, release: .5, reverb: .25, level: 1.2}),
    P('Pluck', 'Trance pluck', {unison: 5, spread: 18, cutoff: 900, resonance: 4, fAmount: 3.2, fDecay: .2, fSustain: 0, decay: .5, sustain: 0, release: .4, delay: .35, delayTime: .36, reverb: .3}),
    P('Pluck', 'Bell tower', {oscAShape: 'sine', oscBShape: 'sine', oscBOct: 1, oscBSemi: 6, oscBFine: 12, fm: 2.6, decay: 3, sustain: 0, release: 2.5, reverb: .4, reverbSize: 4.5, level: .9}),
    P('Brass and wind', 'Analog brass', {unison: 3, spread: 9, cutoff: 700, fAmount: 2.3, fAttack: .09, fDecay: .5, fSustain: .6, attack: .04, sustain: .85, release: .18, reverb: .2}),
    P('Brass and wind', 'Breathy flute', {oscAShape: 'triangle', noise: .07, cutoff: 2600, attack: .07, sustain: .85, release: .15, lfoPitch: 7, lfoRate: 5.1, reverb: .3, level: 1.1}),
    P('Effects', 'Laser drop', {oscAShape: 'square', cutoff: 6000, resonance: 14, fAmount: -4.5, fDecay: .5, decay: .7, sustain: 0, lfoShape: 'sawtooth', lfoRate: 9, lfoPitch: 100, delay: .4, reverb: .2, level: .7}),
    P('Effects', 'Wind machine', {oscALevel: 0, noise: .9, filterType: 'bandpass', cutoff: 600, resonance: 12, keyTrack: 1, lfoRate: .2, lfoFilter: 1.5, attack: 1, release: 2, sustain: 1, reverb: .4, drive: .3, level: 1.4}),
    P('Patched', 'Breathing pulse', {oscAShape: 'pulse', oscAWidth: .5, unison: 3, spread: 10, cutoff: 3200, slope: 24, attack: .35, sustain: .9, release: 1.1, lfo2Rate: .45, chorus: .25, reverb: .35, reverbSize: 3, level: .8, ...cables('lfo2 width .85', 'velocity cutoff .3')}),
    P('Patched', 'Ladder bass', {oscAOct: -1, oscBShape: 'square', oscBOct: -2, oscBLevel: .5, cutoff: 260, slope: 24, resonance: 7, fAmount: 2.6, fDecay: .28, fSustain: .12, decay: .5, sustain: .6, release: .1, mono: true, glide: .03, drive: .25, reverb: 0, level: .9, ...cables('velocity resonance .45', 'velocity cutoff .35')}),
    P('Patched', 'Random steps', {oscBFine: 7, oscBLevel: .6, cutoff: 900, slope: 24, resonance: 11, attack: .01, sustain: .8, release: .5, lfo2Shape: 'steps', lfo2Rate: 7, delay: .25, delayTime: .28, reverb: .25, level: .7, ...cables('lfo2 cutoff .55', 'lfo2 pan .6')}),
    P('Patched', 'Torn metal', {oscAShape: 'triangle', oscBShape: 'sine', oscBOct: 1, oscBSemi: 5, cutoff: 1100, resonance: 9, decay: 1.4, sustain: .25, release: .6, reverb: .3, delay: .15, level: .9, ...cables('oscB cutoff .6', 'env2 fm .55', 'random pan .6')}),
    P('Patched', 'Dub siren', {oscAShape: 'square', oscAOct: 1, cutoff: 2600, attack: .02, sustain: 1, release: .3, mono: true, lfoShape: 'triangle', lfoRate: 3, lfoPitch: 100, lfo2Rate: .22, delay: .5, delayTime: .42, feedback: .6, reverb: .25, level: 1.2, ...cables('lfo2 lfo1 .75', 'lfo1 pitch .5')}),
    P('Patched', 'Scattered plucks', {oscAShape: 'pulse', oscAWidth: .3, cutoff: 700, slope: 24, resonance: 5, fAmount: 3, fDecay: .16, fSustain: 0, decay: .4, sustain: 0, release: .3, delay: .3, reverb: .3, level: 1.5, ...cables('random pan .9', 'random cutoff .4', 'velocity fm .3')}),
    P('Patched', 'Unsteady tape', {oscAShape: 'triangle', oscBOct: 1, oscBLevel: .25, cutoff: 2400, attack: .06, sustain: .85, release: .7, lfoRate: .7, lfo2Shape: 'triangle', lfo2Rate: 5.6, chorus: .3, reverb: .3, level: 1, ...cables('lfo1 pitch .07', 'lfo2 pitch .045', 'lfo1 volume .3', 'random pitch .06')}),
    P('Sequenced', 'Acid pattern', {oscAOct: -1, cutoff: 330, slope: 24, resonance: 12, keyTrack: .3, sustain: 1, decay: .4, release: .08, mono: true, glide: .02, drive: .4, delay: .18, delayTime: .36, reverb: .08, level: 1.3, ...sequencer('m1', [0, 0, 12, 0, 3, 0, 10, 12, 0, 0, 12, 7, 3, 0, 15, 10], {snap: 'notes'}), ...sequencer('m2', [.6, -.4, .9, -.2, .3, -.6, 1, 0, .5, -.4, .8, .1, .6, -.5, 1, .4], {shape: 'fall'}), ...sequencer('m3', [.2, -.3, .1, -.4, .1, -.4, .3, -.2], {shape: 'fall'}), ...cables('m1 pitch 1', 'm2 cutoff .62', 'm3 volume 1')}),
    P('Sequenced', 'Gated strings', {unison: 5, spread: 15, oscBOct: -1, oscBLevel: .35, cutoff: 2600, slope: 24, attack: .02, sustain: 1, release: .5, chorus: .4, reverb: .35, reverbSize: 2.6, delay: .15, level: .95, ...sequencer('m1', [.1, -1, -.1, .1, -1, -.1, .1, -1, .1, -1, -.1, .1, -1, .1, -.1, -1]), ...cables('m1 volume 1', 'lfo2 cutoff .4'), lfo2Rate: .11}),
    P('Sequenced', 'Bouncing arpeggio', {oscAShape: 'pulse', oscAWidth: .3, oscBOct: 1, oscBLevel: .3, cutoff: 1300, resonance: 5, sustain: 1, release: .4, delay: .35, delayTime: .36, reverb: .3, level: .85, ...sequencer('m1', [0, 7, 12, 16, 19, 16, 12, 7], {snap: 'notes'}), ...sequencer('m2', [.2, 0, .1, 0, .3, 0, .1, 0], {shape: 'fall'}), ...cables('m1 pitch 1', 'm2 volume 1', 'm2 cutoff .5', 'lfo2 pan .5'), lfo2Rate: .3})
  ];

  const impulses = new Map(), lengthOf = s => s.toFixed(1);
  function impulse(ctx, length) {
    const key = `${lengthOf(length)} ${ctx.sampleRate}`;
    if (!impulses.has(key)) {
      if (impulses.size > 15) impulses.delete(impulses.keys().next().value);
      let seed = 815; // the same noise every time, so that parts recorded at different times join
      const n = Math.ceil(ctx.sampleRate * length), buf = ctx.createBuffer(2, n, ctx.sampleRate);
      for (let c = 0; c < 2; c++) {
        const d = buf.getChannelData(c);
        let y = 0;
        for (let i = 0; i < n; i++) { // noise that fades by 60 dB and darkens as it goes
          const x = i / n;
          seed = seed * 16807 % 2147483647;
          y += (seed / 1073741823.5 - 1 - y) * (.75 - .6 * x);
          d[i] = y * 10 ** (-3 * x) * Math.min(1, i / 200);
        }
      }
      impulses.set(key, buf);
    }
    return impulses.get(key);
  }

  class Effects {
    constructor(ctx) {
      this.ctx = ctx;
      const g = v => { const n = ctx.createGain(); n.gain.value = v; return n; };
      this.input = g(1); this.output = g(1);
      this.shaper = ctx.createWaveShaper(); this.shaper.oversample = '2x';
      this.bus = g(1);
      this.input.connect(this.shaper).connect(this.bus).connect(this.output);
      this.swings = [];
    }
    /* The chorus, echo and reverb cost work even in silence, so each is made when it is first turned up. */
    makeChorus() {
      const {ctx} = this, g = v => { const n = ctx.createGain(); n.gain.value = v; return n; };
      this.chorus = g(0);
      for (const [pan, rate, time] of [[-.8, .53, .012], [.8, .71, .017]]) {
        const d = ctx.createDelay(.1), depth = g(.0025), p = ctx.createStereoPanner();
        d.delayTime.value = time; p.pan.value = pan;
        depth.connect(d.delayTime);
        this.bus.connect(d).connect(p).connect(this.chorus);
        this.swings.push({rate, depth});
      }
      this.idle = g(0); // unheard, but it keeps the waves running between notes, when the browser would skip the silent delays
      this.idle.connect(this.output);
      this.swing();
      this.chorus.connect(this.output);
    }
    /* Starts the waves of the chorus where they would be if they had always run. They stand still while the channel sleeps, and a
       recording may begin in the middle of the song, but parts recorded at different times have to join. */
    swing() {
      const {ctx} = this, t = ctx.currentTime;
      for (const s of this.swings) {
        s.wave?.disconnect();
        const l = s.wave = ctx.createOscillator(), turn = Math.PI * 2 * s.rate * ((ctx.songAt ?? 0) + t);
        l.frequency.value = s.rate;
        if (turn) l.setPeriodicWave(ctx.createPeriodicWave(new Float32Array([0, Math.sin(turn)]), new Float32Array([0, Math.cos(turn)]), {disableNormalization: true}));
        l.connect(s.depth); l.connect(this.idle); l.start(t);
      }
    }
    makeEcho() {
      const {ctx} = this, g = v => { const n = ctx.createGain(); n.gain.value = v; return n; };
      this.echo = ctx.createDelay(2); this.echoMix = g(0); this.echoBack = g(0);
      const dull = ctx.createBiquadFilter(); dull.frequency.value = 4200;
      this.bus.connect(this.echo); this.echo.connect(dull).connect(this.echoBack).connect(this.echo);
      this.echo.connect(this.echoMix).connect(this.output);
      if (this.verb) this.echoMix.connect(this.verb.input);
    }
    makeVerb() {
      this.verb = new DAW.Rooms(this.ctx, true); this.verbMix = this.ctx.createGain(); this.verbMix.gain.value = 0;
      this.bus.connect(this.verb.input); this.echoMix?.connect(this.verb.input);
      this.verb.output.connect(this.verbMix).connect(this.output);
    }
    apply(p, id) {
      const {ctx} = this, to = (param, v) => DAW.aim(ctx, param, v, .02);
      if (!id || id === 'drive') {
        if (p.drive <= 0) DAW.at(ctx, () => { this.shaper.curve = null; });
        else {
          const k = 1 + p.drive * 14, c = new Float32Array(1025);
          for (let i = 0; i < 1025; i++) c[i] = Math.tanh(k * (i / 512 - 1)) / k ** .55;
          DAW.at(ctx, () => { this.shaper.curve = c; });
        }
      }
      if (p.chorus > 0 && !this.chorus) this.makeChorus();
      if (p.delay > 0 && !this.echo) this.makeEcho();
      const fresh = p.reverb > 0 && !this.verb;
      if (fresh) this.makeVerb();
      if (this.chorus) to(this.chorus.gain, p.chorus * .8);
      if (this.echo) { to(this.echoMix.gain, p.delay); to(this.echoBack.gain, p.feedback); to(this.echo.delayTime, p.delayTime); }
      if (this.verb) to(this.verbMix.gain, p.reverb * 1.2);
      if (this.verb && (!id || fresh || id === 'reverbSize')) {
        const size = lengthOf(p.reverbSize), build = () => { if (this.size !== size) { this.size = size; this.verb.change(impulse(ctx, p.reverbSize)); } };
        clearTimeout(this.timer);
        if (ctx.ahead !== undefined) build(); else this.timer = setTimeout(build, id && !fresh ? 150 : 0);
      }
    }
  }

  class SynthSource extends DAW.SoundSource {
    static type = 'synth';
    static label = 'Subtractive';
    static about = 'Bright waves shaped by a filter: basses, leads, plucks, brass, strings, noise and moving pads. The all-round synth.';
    static schema = SCHEMA;
    static presets = PRESETS;
    static LINKS = [['lfo1', 'pitch', 'lfoPitch'], ['lfo1', 'cutoff', 'lfoFilter'], ['lfo1', 'volume', 'lfoAmp'], ['env2', 'cutoff', 'fAmount'], ['key', 'cutoff', 'keyTrack'], ['oscB', 'fm', 'fm']]; // connections that have a knob of their own
    static SOURCES = [...DAW.Routing.SOURCES, ['oscB', 'Oscillator B']];
    static REACH = [['pitch', 'Pitch', 24, 'st'], ['pitchB', 'Pitch of B', 24, 'st'], ['width', 'Pulse width', .45, '%'], ['levelA', 'Level of A', 1, '%'], ['levelB', 'Level of B', 1, '%'], ['fm', 'B bends A', 8, ''], ['noise', 'Noise', 1, '%'], ['cutoff', 'Cutoff', 6, 'oct'], ['resonance', 'Resonance', 24, 'dB'], ['volume', 'Volume', 1, '%'], ['pan', 'Pan', 1, '%'], ['lfo1', 'Rate of LFO 1', 4, 'oct']];
    static defaults() { return Object.fromEntries(this.schema.filter(p => !p.late).map(p => [p.id, p.def])); } // see routing.js about `late`
    constructor(ctx) {
      super(ctx);
      this.fx = new Effects(ctx);
      this.fx.output.connect(this.output);
      this.rack = new DAW.Routing.Rack(ctx);
      this.stack = []; // keys held in one-at-a-time mode, newest last
      this.curves = new Map(); // what the wheels do in the notes of those keys: key -> {wheels, t}
    }
    get tail() {
      const {delay, feedback, delayTime, reverb, reverbSize} = this.params;
      return .1 + (delay > 0 ? delayTime * (1 + Math.log(1e-4) / Math.log(DAW.clamp(feedback, 1e-4, .99))) : 0) + (reverb > 0 ? reverbSize * 1.5 + .2 : 0);
    }
    get(id) { return this.params[id] ?? this.constructor.schema.find(p => p.id === id)?.def; }
    get patch() { return {...this.params, noiseColor: 'white', noiseTrack: false, rack: this.rack}; }
    /* The engine calls this when the tempo changes. */
    follow() { if (this.voices.size) { const p = this.patch; for (const v of this.voices) v.tweak(p); } }
    apply(id) {
      super.apply(id);
      if (id === 'mono') this.panic();
      this.fx.apply(this.params, id);
      const p = this.patch;
      for (const v of this.voices) v.tweak(p);
    }
    /* The channel plays again after it slept. */
    woke() { this.fx.swing(); }
    voice(...a) { return new DAW.Voice(this.ctx, this.fx.input, this.patch, ...a); }
    startVoice(note, velocity, t) {
      const v = this.voice(note, velocity, t, this.lastFreq);
      this.lastFreq = DAW.mtof(note);
      return v;
    }
    noteOn(note, velocity = 100, t = this.soon, how) {
      if (!this.params.mono) return super.noteOn(note, velocity, t, how);
      const stack = [...this.stack.filter(n => n !== note), note];
      const [current] = this.held.values();
      if (current) { // slide the sounding note instead of starting another
        this.held.clear();
        this.held.set(note, current);
        current.glideTo(note, t);
        this.lean(current, t, how?.wheels);
        this.lastFreq = DAW.mtof(note);
      } else super.noteOn(note, velocity, t, how); // clears the note from this.stack first
      this.stack = stack;
      this.curves.set(note, {wheels: how?.wheels, t});
    }
    noteOff(note, t = this.soon, how) {
      if (!this.params.mono) return super.noteOff(note, t, how);
      this.stack = this.stack.filter(n => n !== note);
      const v = this.held.get(note);
      if (!v) return;
      const back = this.stack.at(-1);
      if (back === undefined) return super.noteOff(note, t, how);
      this.held.clear();
      this.held.set(back, v);
      v.glideTo(back, t);
      const {wheels, t: from} = this.curves.get(back) ?? {};
      this.lean(v, t, wheels && {bend: DAW.later(wheels.bend, t - from), mod: DAW.later(wheels.mod, t - from)});
      this.lastFreq = DAW.mtof(back);
    }
    panic() { this.stack = []; super.panic(); }
  }
  DAW.synthDefaults = {...SynthSource.defaults(), noiseColor: 'white', noiseTrack: false};
  DAW.register(SynthSource);
  DAW.SynthEffects = Effects;
  DAW.synthParts = {secs, pct, P};
}
