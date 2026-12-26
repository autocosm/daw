'use strict';
/* Additive synth: a sound put together from up to 32 harmonics, each with a level of its own. There is no filter, because nothing
   has to be taken away. Two such sets of levels, Tone A and Tone B, can be morphed into each other.

   A tone is a text of levels from 0 to 1, with spaces between. It is brought to an even loudness, so drawing changes the
   color and not the level.

   Most notes are a single oscillator that plays the finished sum (a periodic wave). More nodes are made only for what a finished
   sum can't do:
   - highs that fade, enter or brighten by themselves: the harmonics are split into six groups by height, or four with several voices, with a level each
   - a morph that moves: both tones sound, with a level each
   - stretch, where harmonics leave their places: a sine for each of the strongest ones
   The cables of routing.js do all the moving, also for the settings that have a knob. */
{
  const {clamp, mtof} = DAW, R = DAW.Routing, {secs, pct, P} = DAW.synthParts, COUNT = 32, LOUD = .35, STRETCH = 360; // cents an octave, at full stretch
  const GROUPS = [[1, 1], [2, 2], [3, 4], [5, 8], [9, 16], [17, 32]], FEW = [[1, 1], [2, 3], [4, 9], [10, 32]], WHOLE = [[1, COUNT]], middle = ([a, b]) => Math.sqrt(a * b);
  const SLOPE = 9, TOP = 18; // decibels an octave when brightness is moved all the way, and the most it lifts anything
  const SINES = [24, 24, 20, 16, 12]; // the most sines in a strand, by the number of strands

  // ---------- tones
  const tone = f => Array.from({length: COUNT}, (_, i) => clamp(f(i + 1), 0, 1));
  const only = levels => tone(n => levels[n] ?? 0);
  const peaks = (...list) => tone(n => list.reduce((sum, [at, wide, level]) => sum + level * Math.exp(-(((n - at) / wide) ** 2)), 0));
  const SHAPES = {
    'One sine': only({1: 1}), Saw: tone(n => 1 / n), Square: tone(n => n % 2 / n), Triangle: tone(n => n % 2 / n ** 2), Pulse: tone(n => Math.abs(Math.sin(n * Math.PI * .12)) / n / .37),
    Organ: only({1: 1, 2: .8, 3: .7, 4: .5, 6: .35, 8: .3}), Octaves: only({1: 1, 2: .7, 4: .5, 8: .35, 16: .25, 32: .15}), Bell: only({1: 1, 3: .5, 4: .25, 7: .45, 11: .3, 17: .18, 23: .1}),
    'All alike': tone(() => 1), Nasal: peaks([1, 1, .4], [7, 3, 1], [15, 3, .4]), Hollow: only({1: 1, 3: .7, 5: .15, 9: .3, 11: .2}), Glassy: only({1: 1, 5: .3, 8: .4, 13: .25, 21: .2, 29: .12})
  };
  const write = levels => { const out = levels.map(v => String(+v.toFixed(3))); while (out.length > 1 && out.at(-1) === '0') out.pop(); return out.join(' '); };
  const parsed = new Map();
  const read = text => {
    if (!parsed.has(text)) { if (parsed.size > 200) parsed.clear(); const list = text.split(' '); parsed.set(text, tone(n => +list[n - 1] || 0)); }
    return parsed.get(text);
  };
  /* The levels of one tone as they sound: cut off after `partials`, tilted, odd or even ones lowered, and made evenly loud.
     `lift` is brightness on top, from -1 to 1. Index 0 is harmonic 1. */
  const heard = (text, p, lift = 0) => {
    const out = read(text).map((v, i) => { const n = i + 1; return n > p.partials ? 0 : v * 10 ** ((p.tilt + lift * SLOPE) * Math.log2(n) / 20) * (n % 2 ? 1 + Math.min(0, p.odd) : 1 - Math.max(0, p.odd)); });
    const power = Math.sqrt(out.reduce((sum, v) => sum + v * v / 2, 0));
    return power > 1e-6 ? out.map(v => v / power) : out.fill(0);
  };
  const blend = (a, b, m) => a.map((v, i) => v + (b[i] - v) * m);
  const lifted = velocity => p => -p.velBright * (1 - Math.round(velocity / 8) * 8 / 127); // in steps, so that waves can be used again
  /* What a note plays, all of it at rest: {mix, A, B}. The panel draws the same. */
  const spectrum = (p, velocity = 127) => {
    const lift = lifted(Math.min(velocity, 127))(p), A = heard(p.toneA, p, lift), B = heard(p.toneB, p, lift);
    return {A, B, mix: blend(A, B, p.morph)};
  };

  /* The finished sums, kept for the next note that needs them. */
  const waves = new WeakMap();
  const waveOf = (ctx, levels, [from, to]) => {
    let made = waves.get(ctx);
    if (!made) waves.set(ctx, made = new Map());
    const imag = new Float32Array(COUNT + 1);
    for (let n = from; n <= to; n++) imag[n] = levels[n - 1];
    const key = Array.from(imag, v => v.toFixed(3)).join();
    if (!made.has(key)) {
      if (made.size > 300) for (const old of [...made.keys()].slice(0, 150)) made.delete(old);
      made.set(key, ctx.createPeriodicWave(new Float32Array(COUNT + 1), imag, {disableNormalization: true}));
    }
    return made.get(key);
  };
  const curve = f => Float32Array.from({length: 1025}, (_, i) => f(i / 512 - 1));
  const TO_B = curve(x => clamp(x, 0, 1)), TO_A = curve(x => 1 - clamp(x, 0, 1));
  const lifts = new Map([...GROUPS, ...FEW].map(g => [g, curve(x => 10 ** (Math.min(x * SLOPE * Math.log2(middle(g)), TOP) / 20))]));

  // ---------- a note
  class AdditiveVoice extends DAW.Note {
    constructor(ctx, dest, p, note, velocity, t, fromFreq) {
      super(ctx, dest, p, note);
      this.velocity = velocity; this.t = t;
      const start = p.glide > .001 && fromFreq ? fromFreq : this.freq, uses = (...ends) => R.uses(p, ...ends);
      this.addSource(this.lfo, t);
      this.moves = {morph: !!(p.fMorph || p.lfoMorph) || uses('morph'), bright: !!p.fBright || uses('bright'), stretch: uses('stretch')};
      this.sines = p.stretch > 0 || this.moves.stretch;
      const spread = this.moves.bright || p.damp > 0 || p.bloom > .01, n = clamp(Math.round(p.unison) || 1, 1, 4);
      this.groups = (spread ? n > 1 ? FEW : GROUPS : WHOLE).filter(g => g[0] <= p.partials);
      const signal = v => { const c = ctx.createConstantSource(); c.offset.value = v; this.addSource(c, t); return c; };
      const follow = (source, curve) => { const w = ctx.createWaveShaper(), g = ctx.createGain(); w.curve = curve; g.gain.value = 0; source.connect(w).connect(g.gain); return g; };
      if (this.moves.morph) this.morph = signal(p.morph);
      if (this.moves.bright) this.bright = signal(0);
      this.strands = []; // {o, group, tone, strand, n}: n is the harmonic when it is a sine
      const levels = spectrum(p, velocity), body = ctx.createGain(); // body: evenly loud with any number of strands
      body.gain.value = LOUD / Math.sqrt(n);
      body.connect(this.vca);
      this.groups.forEach((group, k) => {
        let end = body;
        const before = node => { node.connect(end); end = node; };
        if (p.damp > 0 || p.bloom > .01) before(this.shape(k, t));
        if (this.bright) before(follow(this.bright, lifts.get(group)));
        for (const tone of this.morph ? ['A', 'B'] : ['mix']) {
          let into = end;
          if (this.morph) { into = follow(this.morph, tone === 'A' ? TO_A : TO_B); into.connect(end); }
          for (let s = 0; s < n; s++) {
            const pos = n === 1 ? 0 : s / (n - 1) * 2 - 1;
            let side = into;
            if (n > 1) { side = ctx.createStereoPanner(); side.pan.value = pos * p.width; side.connect(into); }
            const add = (harmonic, connect) => {
              const o = ctx.createOscillator();
              connect(o);
              o.frequency.value = start * this.ratio * harmonic;
              this.addSource(o, t);
              this.strands.push({o, group, tone, pos, harmonic});
            };
            if (!this.sines) add(1, o => { o.setPeriodicWave(waveOf(ctx, levels[tone], group)); o.connect(side); });
            else for (const h of this.strongest(levels, n)) if (h >= group[0] && h <= group[1]) add(h, o => { o.level = ctx.createGain(); o.level.gain.value = levels[tone][h - 1]; o.connect(o.level).connect(side); });
          }
        }
      });
      if (p.noise > 0 || uses('noise')) {
        const s = ctx.createBufferSource(), band = this.band = ctx.createBiquadFilter();
        s.buffer = DAW.noiseBuffer(ctx, 'white'); s.loop = true;
        band.type = 'bandpass'; band.Q.value = .6; band.frequency.value = clamp(this.freq * 4, 200, 9000);
        this.gainN = ctx.createGain();
        s.connect(band).connect(this.gainN).connect(this.vca);
        this.addSource(s, t, DAW.chance(ctx, t, note) * 2);
      }
      this.tweak(p, true);
      if (start !== this.freq) this.glideTo(note, t);
      this.amp = new DAW.Env(this.vca.gain, {a: p.attack, d: p.decay, s: p.sustain, peak: .25 * (velocity / 127) ** 1.5}, t);
      this.cables = new R.Cables(this, note, velocity, t);
      this.pitches = this.strands.map(s => s.o.detune);
    }
    get ratio() { return 2 ** (this.p.oct + this.p.semi / 12); }
    /* The harmonics that get a sine when there is not room for all. */
    strongest({A, B, mix}, strands) {
      const by = this.morph ? A.map((v, i) => Math.max(v, B[i])) : mix, top = this.freq * this.ratio;
      return by.map((v, i) => [v, i + 1]).filter(([v, n]) => v > 1e-4 && top * n < 20000).sort((a, b) => b[0] - a[0]).slice(0, SINES[strands]).map(x => x[1]);
    }
    /* A level that lets high groups in later and lets them fade sooner, as in a struck or a bowed sound. */
    shape(k, t) {
      const {p, ctx} = this, g = ctx.createGain(), n = middle(this.groups[k]), late = p.bloom * Math.log2(n) / 5, begin = t + late * .3, full = t + Math.max(late, .002);
      if (late > .003) { g.gain.setValueAtTime(0, t); g.gain.setValueAtTime(0, begin); g.gain.linearRampToValueAtTime(1, full); }
      g.gain.setValueAtTime(1, full);
      const speed = p.damp ** 2 * (n - 1) * (this.freq / 262) ** .5; // a second
      if (speed > .001) g.gain.setTargetAtTime(0, full, 1 / speed);
      return g;
    }
    /* The knobs that are cables, see routing.js. */
    links(p) {
      const link = (slot, from, to, span = 1) => p[slot] ? [{slot, from, to, value: p[slot] * span}] : [];
      return [...link('lfoPitch', 'lfo1', 'pitch'), ...link('lfoAmp', 'lfo1', 'trem', .5), ...link('lfoMorph', 'lfo1', 'morph'), ...link('fMorph', 'env2', 'morph'), ...link('fBright', 'env2', 'bright')];
    }
    /* What cables can move, see routing.js. */
    get reaches() {
      const {strands} = this;
      return this.reached ??= {
        pitch: {span: 2400, to: () => strands.map(s => [s.o.detune, 1])},
        morph: {span: 1, to: () => this.morph ? [[this.morph.offset, 1]] : []},
        bright: {span: 1, to: () => this.bright ? [[this.bright.offset, 1]] : []},
        stretch: {span: 1, to: () => this.sines ? strands.filter(s => s.harmonic > 1).map(s => [s.o.detune, STRETCH * Math.log2(s.harmonic)]) : []},
        noise: {span: 1, to: () => this.gainN ? [[this.gainN.gain, 1]] : []},
        trem: {to: () => [[this.trem.gain, 1]]},
        ...this.common
      };
    }
    /* Apply live setting changes to a note that is already sounding. What needs other nodes waits for the next note. */
    tweak(p, first) {
      const {ctx} = this, old = this.p, to = (param, v) => first ? param.value = param.aimed = v : DAW.aim(ctx, param, v, .015, true);
      this.p = p;
      if (!first && ['toneA', 'toneB', 'partials', 'tilt', 'odd', 'morph', 'velBright'].some(id => p[id] !== old[id])) {
        const levels = spectrum(p, this.velocity);
        if (this.morph) to(this.morph.offset, p.morph);
        for (const {o, group, tone, harmonic} of this.strands) if (o.level) to(o.level.gain, levels[tone][harmonic - 1]); else { const wave = waveOf(ctx, levels[tone], group); DAW.at(ctx, () => o.setPeriodicWave(wave)); }
      }
      for (const {o, pos, harmonic} of this.strands) {
        to(o.detune, p.fine + pos * p.spread + (o.level ? p.stretch * STRETCH * Math.log2(harmonic) : 0));
        if (first) o.frequency.aimed = o.frequency.value; else to(o.frequency, this.freq * this.ratio * harmonic);
      }
      if (this.gainN) to(this.gainN.gain, p.noise);
      if (this.wave !== p.lfoShape) { const wave = this.wave = p.lfoShape; if (first) this.lfo.type = wave; else DAW.at(ctx, () => { this.lfo.type = wave; }); }
      to(this.lfo.frequency, p.lfoRate);
      to(this.trem.gain, 1 - p.lfoAmp / 2);
      if (!first) this.cables.set(p);
    }
    glideTo(note, t) {
      this.note = note;
      this.freq = mtof(note);
      for (const {o, harmonic} of this.strands) { o.frequency.cancelScheduledValues(t); o.frequency.setTargetAtTime(o.frequency.aimed = this.freq * this.ratio * harmonic, t, Math.max(this.p.glide, .001) / 4); }
      this.band?.frequency.setTargetAtTime(clamp(this.freq * 4, 200, 9000), t, .02);
      this.cables?.glide(note, t);
    }
  }
  DAW.AdditiveVoice = AdditiveVoice;

  // ---------- the source
  const Synth = DAW.types.synth, shared = id => Synth.schema.find(p => p.id === id), group = name => Synth.schema.filter(p => p.group === name);
  const bi = (id, label, group, short = label) => ({id, label, short, group, def: 0, min: -1, max: 1, unit: '%', bipolar: true});
  const SCHEMA = [
    {id: 'toneA', def: write(SHAPES.Saw), hidden: true}, {id: 'toneB', def: write(SHAPES.Square), hidden: true},
    pct('morph', 'Morph', 'Harmonics', 0, 1, 'A to B'),
    {id: 'partials', label: 'Harmonics', short: 'Count', group: 'Harmonics', def: 32, min: 1, max: COUNT, step: 1},
    {id: 'tilt', label: 'Tilt, dB per octave', short: 'Tilt', group: 'Harmonics', def: 0, min: -12, max: 6, unit: 'dB', bipolar: true},
    bi('odd', 'Odd only', 'Harmonics', 'Even/odd'),
    pct('stretch', 'Stretch', 'Harmonics', 0),
    pct('damp', 'Highs fade', 'Over time', 0, 1, 'Hi fade'), secs('bloom', 'Highs enter', 'Over time', .01, .01, 5, 'Hi enter'), pct('velBright', 'Velocity to brightness', 'Over time', .3, 1, 'Velocity'),
    bi('fMorph', 'Envelope 2 to morph', 'Over time', 'Morph'), bi('fBright', 'Envelope 2 to brightness', 'Over time', 'Bright'),
    {id: 'oct', label: 'Octave', group: 'Pitch and unison', def: 0, min: -3, max: 3, step: 1, bipolar: true},
    {id: 'semi', label: 'Semitones', short: 'Semi', group: 'Pitch and unison', def: 0, min: -12, max: 12, step: 1, bipolar: true},
    {id: 'fine', label: 'Fine', group: 'Pitch and unison', def: 0, min: -50, max: 50, step: 1, unit: 'ct', bipolar: true},
    {id: 'unison', label: 'Voices', group: 'Pitch and unison', def: 1, min: 1, max: 4, step: 1},
    ...['spread', 'width', 'noise'].map(id => ({...shared(id), group: 'Pitch and unison', ...id === 'noise' && {label: 'Breath'}})), 
    ...group('Envelope 2'), ...group('Volume envelope'),
    shared('lfoShape'), shared('lfoRate'), shared('lfoPitch'), pct('lfoMorph', 'To morph', 'LFO 1', 0), shared('lfoAmp'), ...R.LFO2,
    ...group('Effects'), ...group('Playing'), ...R.schema
  ];

  const t = (shape, f = v => v) => write(typeof shape === 'string' ? SHAPES[shape].map((v, i) => clamp(f(v, i + 1), 0, 1)) : shape), {cables, sequencer} = R;
  const PRESETS = [
    P('Keys', 'Drawbar organ', {toneA: t('Organ'), toneB: t(only({1: .8, 2: .3, 3: 1, 4: .3, 6: .6, 8: .7, 10: .3, 12: .3, 16: .3})), morph: .15, sustain: 1, attack: .004, release: .05, velBright: 0, lfoRate: 6.4, lfoPitch: 6, lfoAmp: .12, chorus: .5, drive: .12, reverb: .15, level: .9}),
    P('Keys', 'Vibraphone', {toneA: t(only({1: 1, 4: .28, 10: .08})), damp: .32, decay: 3.4, sustain: 0, release: 1.4, lfoRate: 5.2, lfoAmp: .4, reverb: .3, reverbSize: 2.4, level: 1.2}),
    P('Keys', 'Tine piano', {toneA: t(only({1: 1, 2: .35, 3: .12, 7: .14, 14: .1})), damp: .5, stretch: .05, velBright: .7, decay: 2.6, sustain: 0, release: .4, chorus: .3, reverb: .15, level: 1.2}),
    P('Struck', 'Marimba bar', {toneA: t(only({1: 1, 4: .4, 10: .2})), damp: .75, velBright: .6, decay: .75, sustain: 0, release: .35, reverb: .22, level: 1.35}),
    P('Struck', 'Glass bell', {toneA: t('Bell'), stretch: .42, damp: .22, decay: 4.5, sustain: 0, release: 3.5, reverb: .4, reverbSize: 4, level: 1.05}),
    P('Struck', 'Temple gong', {toneA: t('All alike', (v, n) => v / n ** .35), stretch: .8, oct: -1, bloom: 1.1, damp: .16, decay: 5, sustain: 0, release: 4.5, unison: 2, spread: 5, reverb: .45, reverbSize: 5.5, level: 1}),
    P('Struck', 'Harp', {toneA: t('Saw', (v, n) => v * Math.abs(Math.sin(n * .62)) * 1.4), damp: .48, velBright: .5, decay: 2.2, sustain: 0, release: 1.1, reverb: .3, reverbSize: 3, level: 1.25}),
    P('Bass', 'Hollow bass', {toneA: t('Hollow'), oct: -1, damp: .35, velBright: .5, decay: .9, sustain: .5, release: .12, mono: true, glide: .03, drive: .2, reverb: 0, level: 1}),
    P('Bass', 'Morphing bass', {toneA: t('One sine'), toneB: t('Nasal'), oct: -1, fMorph: .9, fDecay: .28, fSustain: .1, decay: .7, sustain: .7, release: .1, mono: true, glide: .04, drive: .3, reverb: 0, level: .95}),
    P('Lead', 'Clarinet', {toneA: t('Square', (v, n) => v * (n > 9 ? .45 : 1)), tilt: -2, attack: .05, decay: .3, sustain: .9, release: .14, noise: .02, lfoRate: 5, lfoPitch: 5, reverb: .25, level: 1.1}),
    P('Lead', 'Brass swell', {toneA: t('Saw', v => v ** .7), fBright: 1, tilt: -8, fAttack: .22, fDecay: .8, fSustain: .75, attack: .06, sustain: .9, release: .2, unison: 2, spread: 8, reverb: .25, level: 1}),
    P('Lead', 'Vowel lead', {toneA: t(peaks([1, 1, .5], [4, 1.6, 1], [6, 1.5, .7], [13, 2, .25])), toneB: t(peaks([1, 1, 1], [2, .8, .8], [11, 2, .5], [15, 2, .3])), lfoRate: .8, lfoMorph: .5, morph: .5, sustain: .9, release: .2, mono: true, glide: .08, delay: .2, reverb: .2, level: 1}),
    P('Pad', 'Slow morph', {toneA: t('Octaves'), toneB: t('Glassy'), morph: .5, lfoRate: .09, lfoMorph: .5, unison: 3, spread: 11, attack: 1.2, sustain: .9, release: 2.6, chorus: .4, reverb: .45, reverbSize: 4.5, level: .95}),
    P('Pad', 'Blooming strings', {toneA: t('Saw', (v, n) => v * (n % 5 ? 1 : .5)), tilt: -2.5, bloom: 1.8, unison: 3, spread: 13, attack: .4, sustain: .9, release: 1.3, lfoRate: 5, lfoPitch: 4, reverb: .4, reverbSize: 3.2, level: .95}),
    P('Pad', 'Choir', {toneA: t(peaks([1, 1, .8], [3, 1.3, 1], [5, 1.2, .5], [12, 2.5, .22])), toneB: t(peaks([1, 1, 1], [2, .8, .7], [9, 2, .4])), morph: .3, unison: 4, spread: 17, noise: .05, attack: .45, sustain: .95, release: 1.2, lfoRate: 4.8, lfoPitch: 6, ...cables('lfo2 morph .5'), lfo2Rate: .17, reverb: .5, reverbSize: 4, level: .95}),
    P('Patched', 'Bending metal', {toneA: t('Bell'), toneB: t('All alike', (v, n) => v / n), stretch: .25, sustain: .7, decay: 2, release: 1.6, attack: .02, fAttack: .6, fDecay: 2.4, fSustain: 0, reverb: .4, level: 1, ...cables('env2 stretch .75', 'velocity bright .4', 'random pan .5')}),
    P('Sequenced', 'Harmonic sequence', {toneA: t('One sine'), toneB: t('Pulse'), attack: .01, sustain: .9, release: .4, delay: .25, delayTime: .36, reverb: .25, level: 1, ...sequencer('m1', [0, .9, .2, .6, 0, 1, .4, .15], {note: '1/16'}), ...sequencer('m2', [0, 12, 0, 7, 0, 12, 19, 7], {note: '1/8', snap: 'notes'}), ...cables('m1 morph 1', 'm2 pitch 1')}),
    P('Sequenced', 'Pulsing glass', {toneA: t('Glassy'), toneB: t('Octaves'), unison: 2, spread: 7, attack: .05, sustain: 1, release: 1.4, reverb: .4, reverbSize: 3.5, delay: .2, level: 1.5, ...sequencer('m1', [0, -1, -.4, 0, -1, -.3, 0, -.6], {note: '1/8', shape: 'fall'}), ...cables('m1 volume 1', 'lfo2 morph .7', 'lfo2 pan .5'), lfo2Rate: .13}),
    P('Plain', 'One sine', {toneA: t('One sine'), sustain: 1, release: .15, velBright: 0, reverb: 0, level: 1}),
    P('Plain', 'Saw to square', {sustain: 1, release: .15, velBright: 0, reverb: 0, level: 1})
  ];

  class AdditiveSource extends Synth {
    static type = 'additive';
    static label = 'Additive';
    static about = 'Built from 32 harmonics with a level each: organs, bells, mallets, glassy and vowel-like pads, and sounds that morph between two tones.';
    static schema = SCHEMA;
    static presets = PRESETS;
    static LINKS = [['lfo1', 'pitch', 'lfoPitch'], ['lfo1', 'morph', 'lfoMorph'], ['lfo1', 'volume', 'lfoAmp'], ['env2', 'morph', 'fMorph'], ['env2', 'bright', 'fBright'], ['velocity', 'bright', 'velBright']];
    static SOURCES = R.SOURCES;
    static REACH = [['pitch', 'Pitch', 24, 'st'], ['morph', 'Morph', 1, '%'], ['bright', 'Brightness', 1, '%'], ['stretch', 'Stretch', 1, '%'], ['noise', 'Breath', 1, '%'], ['volume', 'Volume', 1, '%'], ['pan', 'Pan', 1, '%'], ['lfo1', 'Rate of LFO 1', 4, 'oct']];
    voice(...a) { return new AdditiveVoice(this.ctx, this.fx.input, this.patch, ...a); }
  }
  DAW.register(AdditiveSource);
  DAW.Harmonics = {COUNT, SHAPES, read, write, spectrum};
}
