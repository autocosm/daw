'use strict';
/* String Model: guitars, basses, bowed strings, pianos, sitars and strings that nobody could build. The string itself is in string-core.js. Here are its
   settings, its presets, what a note is made of, and what all notes of a track share: the body, and strings that nobody plays but that ring along.

   Bodies and those extra strings answer in the same way to everything, so each is worked out once, as a short recording of its answer to a click, and the sound
   is convolved with it (what is called commuted synthesis when it is done before the string).

   Every instrument (`kind`) has controls of its own. The ones of the others are not shown and do nothing. */
{
  const {clamp, mtof} = DAW, R = DAW.Routing, {secs, pct, P} = DAW.synthParts, LOUD = .2;
  const NAMES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];

  // ---------- bodies
  /* `modes`: the lowest resonances as [Hz, seconds until they are 60 dB down, level]. `many`: the crowd above them, as [from, to, how many, seconds, level by Hz]. */
  const hill = (at, wide, base) => f => base + Math.exp(-((Math.log2(f / at) / wide) ** 2));
  const BODIES = {
    guitar: {label: 'Guitar', modes: [[102, .34, 1], [204, .24, 1.1], [286, .16, .6], [392, .14, .5], [540, .1, .4]], many: [600, 7500, 60, .11, f => .42 * (700 / f) ** .45]},
    jumbo: {label: 'Large guitar', modes: [[88, .4, 1.15], [172, .28, 1.1], [235, .2, .8], [340, .15, .5]], many: [420, 9500, 70, .12, f => .4 * (700 / f) ** .28]},
    violin: {label: 'Violin', modes: [[274, .12, .9], [452, .09, 1], [540, .09, 1.1], [820, .06, .5]], many: [950, 9000, 60, .045, f => .5 * hill(2600, .9, .35)(f)]},
    cello: {label: 'Cello', modes: [[98, .2, .9], [184, .16, 1.1], [219, .16, 1], [345, .1, .6]], many: [420, 6000, 60, .07, f => .45 * hill(1300, 1.1, .3)(f)]},
    piano: {label: 'Piano', modes: [[62, .4, .5], [96, .4, .7], [141, .36, .7], [187, .3, .7]], many: [220, 8000, 90, .24, f => .42 * (900 / f) ** .4]},
    banjo: {label: 'Banjo', modes: [[295, .16, .9], [470, .15, 1], [640, .14, .9], [860, .12, .9], [1130, .1, .7]], many: [1300, 8000, 40, .06, f => .5 * hill(2400, 1.2, .3)(f)]},
    gourd: {label: 'Gourd', modes: [[128, .2, .8], [262, .16, 1], [505, .12, 1], [890, .09, .9], [1480, .07, .8]], many: [1700, 8000, 40, .06, f => .42 * (1700 / f) ** .3]},
    harp: {label: 'Harp', modes: [[142, .3, .8], [246, .24, 1], [395, .18, .8], [620, .14, .6]], many: [760, 7000, 50, .13, f => .4 * (900 / f) ** .5]},
    metal: {label: 'Metal bowl', modes: [[188, 1.6, 1], [317, 1.4, .9], [512, 1.2, .8], [829, 1, .7], [1290, .8, .6], [1977, .6, .5]], many: [2300, 9000, 24, .4, f => .25]}
  };
  const TUNINGS = {fifths: [0, 7, 12, 19, 24, 31], octaves: [0, 12, 24, 36], major: [0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 19], minor: [0, 2, 3, 5, 7, 8, 10, 12, 14, 15, 19], raga: [0, 1, 4, 5, 7, 8, 11, 12, 13, 16, 19], all: Array.from({length: 13}, (_, i) => i)};
  const luck = seed => () => (seed = seed * 16807 % 2147483647) / 2147483647;
  /* All resonances of a body, as [Hz, seconds, level]. */
  const modesOf = (kind, size, ring) => {
    const {modes, many: [from, to, n, long, level]} = BODIES[kind], rnd = luck(97), out = modes.map(([f, t, g]) => [f / size, t * ring, g * .5]);
    for (let i = 0; i < n; i++) { const f = from * (to / from) ** ((i + rnd() * .9) / n); out.push([f / size, long * ring * (from / f) ** .35, level(f) * (.55 + .9 * rnd()) * (rnd() > .5 ? 1 : -1)]); }
    return out;
  };
  const made = new Map();
  const keep = (key, make) => { if (!made.has(key)) { if (made.size > 16) made.delete(made.keys().next().value); made.set(key, make()); } return made.get(key); };
  const even = buffer => { // as loud as what goes in, if that had all frequencies alike
    let sum = 0;
    for (const c of [0, 1]) for (const x of buffer.getChannelData(c)) sum += x * x / 2;
    const g = 1 / Math.sqrt(sum || 1);
    for (const c of [0, 1]) { const d = buffer.getChannelData(c); for (let i = 0; i < d.length; i++) d[i] *= g; }
    return buffer;
  };
  const bodyBuffer = (ctx, kind, size, ring) => keep(['body', kind, size, ring, ctx.sampleRate].join(), () => {
    const rate = ctx.sampleRate, modes = modesOf(kind, size, ring).filter(m => m[0] < rate * .45), n = Math.ceil(rate * clamp(Math.max(...modes.map(m => m[1])) * .8, .05, 3)), b = ctx.createBuffer(2, n, rate), rnd = luck(5);
    for (const [i, [f, t, g]] of modes.entries()) for (const c of [0, 1]) {
      const d = b.getChannelData(c), w = 2 * Math.PI * f / rate, k = 10 ** (-3 / t / rate), a = 2 * k * Math.cos(w), kk = k * k, turn = i > 3 ? (rnd() - .5) * 2.2 : 0; // the crowd is not the same on both sides
      let y1 = Math.sin(turn - w) / k, y2 = Math.sin(turn - 2 * w) / kk;
      for (let j = 0, m = Math.min(n, Math.ceil(t * 1.3 * rate)); j < m; j++) { const y = a * y1 - kk * y2; y2 = y1; y1 = y; d[j] += y * g * Math.sqrt(f / 300) ** .6; }
    }
    for (const c of [0, 1]) { const d = b.getChannelData(c); for (let j = 0; j < 200 && j < n; j++) d[n - 1 - j] *= j / 200; }
    return even(b);
  });
  /* Strings that nobody plays: what they answer to a click. */
  const SYMP = 5;
  const alongBuffer = (ctx, tuning, root) => keep(['along', tuning, root, ctx.sampleRate].join(), () => {
    const rate = ctx.sampleRate, n = rate * SYMP, b = ctx.createBuffer(2, n, rate), steps = TUNINGS[tuning];
    steps.forEach((step, i) => {
      const total = rate / mtof(48 + root + step), side = steps.length > 1 ? i / (steps.length - 1) : .5, [L, Rr] = [Math.cos(side * Math.PI / 2), Math.sin(side * Math.PI / 2)], left = b.getChannelData(0), right = b.getChannelData(1);
      const whole = Math.floor(total - 1), frac = total - .5 - whole, line = new Float32Array(whole), k = (1 - frac) / (1 + frac), fall = 10 ** (-3 * total / rate / 4.2);
      let old = 0, x1 = 0, y1 = 0;
      for (let j = 0; j < n; j++) {
        const at = j % whole, x = line[at], y = k * (x - y1) + x1; // fractional part of the delay
        x1 = x; y1 = y;
        const soft = (y + old) / 2; old = y;
        line[at] = soft * fall + (j < 6 ? .4 : 0);
        left[j] += x * L; right[j] += x * Rr;
      }
    });
    for (const c of [0, 1]) { const d = b.getChannelData(c); for (let j = 0; j < 4000; j++) d[n - 1 - j] *= j / 4000; }
    return even(b);
  });
  /* How much a body lifts each of `list`, frequencies, in decibels. For the picture. */
  const bodyCurve = (kind, size, ring, list) => {
    if (!BODIES[kind]) return list.map(() => 0);
    const modes = modesOf(kind, size, ring);
    return list.map(f => { let sum = 0; for (const [m, t, g] of modes) { const wide = Math.max(2.2 / t, m * .03); sum += (g * Math.sqrt(m / 300) ** .6) ** 2 / (1 + ((f - m) / wide) ** 2); } return 10 * Math.log10(sum + 1e-4); });
  };
  /* What all notes of a track go through: the body, and beside it the strings that ring along. */
  class Box {
    constructor(ctx, out) {
      const gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
      Object.assign(this, {ctx, input: gain(1), dry: gain(1), wet: gain(0), along: gain(0), out});
      this.input.connect(this.dry).connect(out);
    }
    room(name, into) { const r = this[name] = new DAW.Rooms(this.ctx, false); this.input.connect(r.input); r.output.connect(into); into.connect(this.out); return r; }
    apply(p, id) {
      const {ctx} = this, to = (param, v) => DAW.aim(ctx, param, v, .02), has = p.body !== 'none' && p.bodyMix > 0, rings = p.along > 0;
      if (has && !this.body) this.room('body', this.wet);
      if (rings && !this.strings) this.room('strings', this.along);
      const mix = p.body === 'none' ? 0 : p.bodyMix;
      to(this.dry.gain, 1 - .85 * mix); to(this.wet.gain, mix * 1.1); to(this.along.gain, p.along * .5);
      const want = [has ? [p.body, +p.bodySize.toFixed(2), +p.bodyRing.toFixed(2)] : null, rings ? [p.alongTune, p.alongRoot] : null], key = want.map(String).join('|');
      if (key === this.key) return;
      this.key = key;
      const build = () => { const [a, b] = want; if (a && String(a) !== this.hasBody) { this.hasBody = String(a); this.body.change(bodyBuffer(ctx, ...a)); } if (b && String(b) !== this.hasStrings) { this.hasStrings = String(b); this.strings.change(alongBuffer(ctx, ...b)); } };
      clearTimeout(this.timer);
      if (ctx.ahead !== undefined || !id || id === 'body') build(); else this.timer = setTimeout(build, 90); // until a knob rests
    }
  }

  // ---------- settings
  const only = kind => p => p.kind === kind, bi = (id, label, group, def, most, unit, short = label) => ({id, label, short, group, def, min: -most, max: most, unit, bipolar: true});
  const KINDS = {fretted: 'Fretted', bowed: 'Bowed', keys: 'Keys', sitar: 'Sitar', raw: 'Raw'}, EXCITERS = {pluck: 'Pluck', hammer: 'Hammer', bow: 'Bow', magnet: 'Magnet', noise: 'Noise'};
  const list = names => Object.entries(names), {synth: Synth} = DAW.types, shared = (id, more) => ({...Synth.schema.find(p => p.id === id), ...more}), group = name => Synth.schema.filter(p => p.group === name);
  const PITCH = 'Strings of a note', OWN = 'Instrument';
  const SCHEMA = [
    {id: 'kind', label: 'Instrument', group: OWN, def: 'fretted', options: list(KINDS)},
    pct('mute', 'Palm mute', OWN, 0), pct('slap', 'Fret slap', OWN, 0),
    {id: 'harmonic', label: 'Touch harmonic', short: 'Harmonic', group: OWN, def: 0, min: 0, max: 4, step: 1, names: ['Open', '12th fret', '7th fret', '5th fret', '4th fret']},
    {id: 'strum', label: 'Strum', group: OWN, def: 0, min: 0, max: .08, unit: 's'},
    {id: 'vibDepth', label: 'Vibrato', group: OWN, def: 14, min: 0, max: 80, unit: 'ct'},
    {id: 'vibRate', label: 'Vibrato rate', short: 'Vib. rate', group: OWN, def: 5.4, min: 1, max: 10, unit: 'Hz'},
    {id: 'vibDelay', label: 'Vibrato enters', short: 'Vib. enters', group: OWN, def: .35, min: 0, max: 2, unit: 's'},
    {id: 'tremolo', label: 'Bow strokes a second', short: 'Tremolo', group: OWN, def: 0, min: 0, max: 16, unit: 'Hz'},
    pct('knock', 'Key knock', OWN, .15), pct('lift', 'Key release', OWN, .1), {id: 'bounce', label: 'Hammer bounces', short: 'Bounces', group: OWN, def: 0, min: 0, max: 20, unit: 'Hz'},
    pct('buzz', 'Bridge buzz', OWN, .6), {id: 'slide', label: 'Slide in from', group: OWN, def: 0, min: -7, max: 7, step: 1, unit: 'st', bipolar: true}, secs('slideTime', 'Slide time', OWN, .18, .02, 1.5),
    pct('drum', 'String to drum', OWN, 0, 1, 'To drum'),
    {id: 'exciter', label: 'Played with', group: 'Playing the string', def: 'pluck', options: list(EXCITERS)},
    {id: 'position', label: 'Position', group: 'Playing the string', def: .13, min: .02, max: .5, unit: '%'},
    pct('force', 'Force', 'Playing the string', .5), pct('hardness', 'Hardness', 'Playing the string', .6), pct('velTone', 'Velocity to hardness', 'Playing the string', .35, 1, 'Velocity'), pct('scrape', 'Scrape', 'Playing the string', .1),
    {id: 'ring', label: 'Ring', group: 'String', def: 4, min: .05, max: 40, curve: 'log', unit: 's'}, pct('damp', 'Damping', 'String', .35), pct('stiff', 'Stiffness', 'String', .1), pct('tension', 'Tension', 'String', .1), pct('keyRing', 'Higher keys ring shorter', 'String', .5, 1, 'Key'),
    {id: 'strings', label: 'Strings', group: PITCH, def: 1, min: 1, max: 4, step: 1},
    {id: 'pair', label: 'Every second string', group: PITCH, def: 'same', options: [['same', 'Unison'], ['octave', 'Octave up']]},
    {id: 'spread', label: 'Detune', group: PITCH, def: 4, min: 0, max: 40, unit: 'ct'}, shared('width', {group: PITCH, def: .5}), pct('couple', 'Shared bridge', PITCH, .3, 1, 'Bridge'),
    {id: 'oct', label: 'Octave', group: PITCH, def: 0, min: -3, max: 3, step: 1, bipolar: true}, {id: 'semi', label: 'Semitones', short: 'Semi', group: PITCH, def: 0, min: -12, max: 12, step: 1, bipolar: true}, {id: 'fine', label: 'Fine', group: PITCH, def: 0, min: -50, max: 50, step: 1, unit: 'ct', bipolar: true},
    {id: 'listen', label: 'Heard at', group: 'Body', def: 'bridge', options: [['bridge', 'Bridge'], ['pickup', 'Pickup']]},
    {id: 'pickup', label: 'Pickup position', short: 'Pickup', group: 'Body', def: .1, min: .02, max: .5, unit: '%', when: p => p.listen === 'pickup'},
    {id: 'body', label: 'Body', group: 'Body', def: 'guitar', options: [['none', 'None'], ...list(BODIES).map(([k, b]) => [k, b.label])]},
    pct('bodyMix', 'Body amount', 'Body', .6, 1, 'Amount'), {id: 'bodySize', label: 'Body size', short: 'Size', group: 'Body', def: 1, min: .4, max: 2.5, curve: 'log', unit: '×'}, {id: 'bodyRing', label: 'Body ring', short: 'Ring', group: 'Body', def: 1, min: .3, max: 4, curve: 'log', unit: '×'},
    pct('along', 'Strings ringing along', 'Ringing along', 0, 1, 'Amount'),
    {id: 'alongTune', label: 'Tuned to', group: 'Ringing along', def: 'fifths', options: [['fifths', 'Fifths'], ['octaves', 'Octaves'], ['major', 'Major'], ['minor', 'Minor'], ['raga', 'Raga'], ['all', 'All keys']]},
    {id: 'alongRoot', label: 'Root', group: 'Ringing along', def: 0, min: 0, max: 11, step: 1, names: NAMES},
    ...group('Envelope 2'),
    shared('attack', {def: .001}), shared('decay', {def: 1}), shared('sustain', {def: 1}), shared('release', {def: .25}),
    shared('lfoShape'), shared('lfoRate'), shared('lfoPitch'), shared('lfoAmp'), ...R.LFO2,
    ...group('Effects'), ...group('Playing'), ...R.schema
  ];
  const own = {fretted: ['mute', 'slap', 'harmonic', 'strum'], bowed: ['vibDepth', 'vibRate', 'vibDelay', 'tremolo'], keys: ['knock', 'lift', 'bounce'], sitar: ['buzz', 'slide', 'slideTime'], raw: ['drum']};
  for (const [kind, ids] of Object.entries(own)) for (const p of SCHEMA) if (ids.includes(p.id)) p.when = only(kind);

  // ---------- a note
  const LIVE = ['position', 'force', 'scrape', 'ring', 'keyRing', 'damp', 'stiff', 'tension', 'spread', 'couple', 'release', 'pickup', 'mute', 'slap', 'vibDepth', 'vibRate', 'vibDelay', 'tremolo', 'knock', 'bounce', 'lift', 'buzz', 'slide', 'slideTime', 'drum'];
  class StringNote extends DAW.Note {
    constructor(ctx, dest, p, note, velocity, t, fromFreq) {
      super(ctx, dest, p, note);
      this.t = t;
      const start = p.glide > .001 && fromFreq ? fromFreq : this.freq, held = p.exciter === 'bow' || p.exciter === 'magnet', from = Math.min(start, this.freq) * this.ratio;
      this.addSource(this.lfo, t);
      this.start = {exciter: p.exciter, kind: p.kind, strings: p.strings, octave: p.pair === 'octave', width: p.width, hardness: p.hardness, velTone: p.velTone, harmonic: p.harmonic, listen: p.listen, velocity: clamp(velocity / 127, .01, 1), seed: DAW.chance(ctx, t, note), low: Math.max(8, from / (p.mono ? 8 : 2.5)), rise: p.attack};
      const quick = {a: p.exciter === 'bow' ? .002 : p.attack, d: p.decay, s: p.sustain, peak: LOUD}, early = quick.a > .003 ? 0 : .0022; // open by the time the pick lets go
      if (DAW.strings.state(ctx)) {
        this.node = DAW.strings.node(ctx, this.start);
        this.params = Object.fromEntries(this.node.parameters);
        this.node.connect(this.vca);
        this.params.gate.setValueAtTime(1, t);
        this.pitches = [this.params.detune];
        this.params.freq.value = this.params.freq.aimed = start * this.ratio;
      } else { // worked out beforehand: knobs then wait for the next note
        const s = this.whole = ctx.createBufferSource();
        s.buffer = DAW.strings.buffer(ctx, this.start, {...Object.fromEntries(LIVE.map(id => [id, p[id]])), freq: this.freq * this.ratio, detune: 0}, held ? 10 : clamp(p.ring * 1.2, 1, 10));
        s.connect(this.vca);
        this.addSource(s, t);
        this.pitches = [s.detune];
        this.made = this.freq;
      }
      this.tweak(p, true);
      if (start !== this.freq) this.glideTo(note, t);
      this.amp = new DAW.Env(this.vca.gain, quick, Math.max(0, t - early));
      this.cables = new R.Cables(this, note, velocity, t);
    }
    get ratio() { return 2 ** (this.p.oct + this.p.semi / 12); }
    links(p) { return [...p.lfoPitch ? [{slot: 'lfoPitch', from: 'lfo1', to: 'pitch', value: p.lfoPitch}] : [], ...p.lfoAmp ? [{slot: 'lfoAmp', from: 'lfo1', to: 'trem', value: p.lfoAmp / 2}] : []]; }
    get reaches() {
      const at = (id, span) => ({span, to: () => this.params ? [[this.params[id], 1]] : []});
      return this.reached ??= {
        pitch: {span: 2400, to: () => this.pitches.map(p => [p, 1])},
        position: at('position', .4), force: at('force', 1), damp: at('damp', 1), stiff: at('stiff', 1), pickup: at('pickup', .4), own: at({fretted: 'mute', bowed: 'tremolo', keys: 'bounce', sitar: 'buzz', raw: 'drum'}[this.start.kind], {bowed: 16, keys: 20}[this.start.kind] ?? 1),
        trem: {to: () => [[this.trem.gain, 1]]}, ...this.common
      };
    }
    tweak(p, first) {
      const {ctx, params} = this, to = (param, v) => first ? param.value = param.aimed = v : DAW.aim(ctx, param, v, .015, true);
      this.p = p;
      if (params) {
        for (const id of LIVE) to(params[id], p[id]);
        if (!first) to(params.freq, this.freq * this.ratio);
      }
      to(this.pitches[0], p.fine);
      if (this.wave !== p.lfoShape) { const wave = this.wave = p.lfoShape; if (first) this.lfo.type = wave; else DAW.at(ctx, () => { this.lfo.type = wave; }); }
      to(this.lfo.frequency, p.lfoRate);
      to(this.trem.gain, 1 - p.lfoAmp / 2);
      if (!first) this.cables.set(p);
    }
    glideTo(note, t) {
      this.note = note; this.freq = mtof(note);
      const tau = Math.max(this.p.glide, .001) / 4, param = this.params?.freq ?? this.whole.playbackRate, v = this.params ? this.freq * this.ratio : this.freq / this.made;
      param.cancelScheduledValues(t);
      param.setTargetAtTime(param.aimed = v, t, tau);
      this.cables?.glide(note, t);
    }
    finish(t, r) {
      super.finish(t, r);
      const {gate} = this.params ?? {};
      if (!gate) return;
      gate.cancelScheduledValues(t);
      gate.setValueAtTime(0, t); gate.setValueAtTime(-1, this.over);
    }
    /* Asks for the shape of the string as it swings, `place` from 0 to 1 into a swing. It comes to `got`. */
    look(place, got) { if (this.node) { this.node.port.onmessage = e => got(e.data); this.node.port.postMessage(place); } }
  }

  // ---------- presets
  const {cables, sequencer} = R, fx = {reverb: .14};
  const pluck = more => ({...fx, ...more}), bow = more => ({kind: 'bowed', exciter: 'bow', body: 'violin', bodyMix: .75, position: .11, force: .5, ring: 1, damp: .5, keyRing: .3, stiff: 0, tension: 0, scrape: .25, attack: .09, release: .22, reverb: .25, reverbSize: 2.4, ...more}), keys = more => ({kind: 'keys', exciter: 'hammer', body: 'piano', scrape: 0, tension: 0, ...more});
  const PRESETS = [
    P('Guitar', 'Nylon guitar', pluck({level: .84, level: .64, hardness: .34, damp: .5, ring: 3.2, stiff: .04, position: .2, scrape: .06, body: 'guitar', bodyMix: .7})),
    P('Guitar', 'Steel-string guitar', pluck({level: .82, level: .65, hardness: .78, damp: .26, ring: 7, stiff: .16, position: .14, scrape: .2, body: 'jumbo', bodyMix: .62, strum: .012})),
    P('Guitar', 'Twelve-string', pluck({level: .86, level: .67, hardness: .8, damp: .24, ring: 6, stiff: .14, position: .12, scrape: .16, strings: 2, pair: 'octave', spread: 7, couple: .15, body: 'jumbo', bodyMix: .55, strum: .014, chorus: .1})),
    P('Guitar', 'Clean electric', pluck({level: .83, level: .51, hardness: .66, damp: .25, ring: 8, stiff: .12, position: .16, listen: 'pickup', pickup: .24, body: 'none', scrape: .06, chorus: .15, reverb: .2})),
    P('Guitar', 'Muted electric', pluck({level: .7, level: .81, hardness: .72, damp: .28, ring: 5, position: .08, mute: .62, listen: 'pickup', pickup: .07, body: 'none', drive: .35, scrape: .18, reverb: .08})),
    P('Guitar', 'Touch harmonics', pluck({level: .84, level: .92, harmonic: 1, hardness: .85, damp: .2, ring: 11, position: .09, body: 'jumbo', bodyMix: .45, reverb: .32, reverbSize: 3.4})),
    P('Guitar', 'Endless lead', pluck({level: .59, level: .32, exciter: 'magnet', force: .7, damp: .3, ring: 9, position: .3, listen: 'pickup', pickup: .16, body: 'none', drive: .55, mono: true, glide: .07, release: .35, delay: .22, lfoRate: 5.3, ...cables('wheel pitch .15'), reverb: .22})),
    P('Guitar', 'Banjo', pluck({level: .84, level: 1.5, hardness: .92, damp: .36, ring: 1.5, stiff: .12, position: .08, body: 'banjo', bodyMix: .8, scrape: .16, tension: .2, reverb: .07})),
    P('Guitar', 'Mandolin', pluck({level: .81, level: 1.24, hardness: .86, damp: .33, ring: 2, stiff: .1, position: .12, strings: 2, spread: 6, body: 'guitar', bodySize: .55, scrape: .22, reverb: .12})),
    P('Bass', 'Finger bass', pluck({level: .71, level: .4, hardness: .4, damp: .4, ring: 7, stiff: .16, position: .17, oct: -1, listen: 'pickup', pickup: .2, body: 'none', scrape: .04, drive: .12, reverb: 0, release: .1})),
    P('Bass', 'Slap bass', pluck({level: .83, level: 1.11, hardness: .95, damp: .22, ring: 7, stiff: .2, position: .32, force: .85, slap: .72, tension: .3, oct: -1, listen: 'pickup', pickup: .11, body: 'none', scrape: .1, reverb: .03, release: .08})),
    P('Bass', 'Upright bass', pluck({level: .81, level: .62, hardness: .22, damp: .56, ring: 2.6, stiff: .1, position: .26, oct: -1, tension: .25, body: 'cello', bodySize: 1.55, bodyRing: .6, bodyMix: .55, scrape: .05, reverb: .1, release: .14})),
    P('Bowed', 'Violin', bow({level: .64, level: .57, position: .1})),
    P('Bowed', 'Cello', bow({level: .94, level: .38, body: 'cello', oct: -1, position: .12, damp: .46, ring: 1.4, vibDepth: 11, vibRate: 4.9, attack: .12, release: .3})),
    P('Bowed', 'String section', bow({level: .81, level: .49, strings: 4, spread: 16, width: .95, couple: 0, force: .4, attack: .28, release: .55, vibDepth: 9, scrape: .4, chorus: .25, reverb: .4, reverbSize: 3.4})),
    P('Bowed', 'Tremolo strings', bow({level: .71, level: .99, strings: 3, spread: 14, width: .9, couple: 0, tremolo: 11, position: .07, force: .42, scrape: .5, attack: .04, release: .3, reverb: .35, reverbSize: 3})),
    P('Bowed', 'Glassy bow on the bridge', bow({level: .8, level: .51, position: .035, force: .22, scrape: .7, damp: .3, ring: 2.5, vibDepth: 5, attack: .4, release: .9, reverb: .45, reverbSize: 4.5})),
    P('Keys', 'Upright piano', keys({level: 1.31, level: .37, strings: 3, spread: 2.2, couple: .45, hardness: .52, velTone: .6, damp: .3, ring: 9, keyRing: .6, stiff: .22, position: .12, bodyMix: .55, knock: .22, release: .18, along: .1, alongTune: 'all', reverb: .12})),
    P('Keys', 'Harpsichord', {level: .88, level: .92, ...keys({exciter: 'pluck', strings: 2, pair: 'octave', spread: 2, couple: .1, hardness: .97, velTone: 0, damp: .22, ring: 5, stiff: .12, position: .12, body: 'harp', bodyMix: .5, knock: .12, lift: .5, release: .09, reverb: .2})}),
    P('Keys', 'Clavinet', keys({level: .88, level: .54, hardness: .9, damp: .3, ring: 5, stiff: .14, position: .06, listen: 'pickup', pickup: .19, body: 'none', knock: .08, lift: .35, tension: .25, release: .05, drive: .3, reverb: .04})),
    P('Keys', 'Hammered dulcimer', keys({level: 1.39, level: .87, strings: 3, spread: 7, couple: .2, hardness: .8, damp: .27, ring: 6, stiff: .16, position: .1, body: 'harp', bodyMix: .5, bounce: 8.5, knock: .1, release: 1.6, reverb: .3, reverbSize: 2.8})),
    P('World', 'Sitar', {level: .83, level: 1.09, ...fx, kind: 'sitar', buzz: .75, slide: 0, hardness: .92, damp: .16, ring: 7, position: .07, stiff: .05, tension: .3, body: 'gourd', bodyMix: .55, along: .4, alongTune: 'raga', release: .5, ...cables('wheel pitch .3')}),
    P('World', 'Tanpura', {level: .9, level: .53, ...fx, kind: 'sitar', buzz: 1, hardness: .3, damp: .1, ring: 14, keyRing: .3, position: .3, body: 'gourd', bodySize: 1.4, bodyMix: .5, along: .3, alongTune: 'octaves', strings: 2, spread: 3, couple: 0, release: 3, reverb: .22}),
    P('World', 'Koto', pluck({level: .83, level: 1.3, hardness: .95, damp: .3, ring: 3.4, stiff: .06, position: .06, tension: .55, body: 'harp', bodySize: .9, bodyMix: .55, scrape: .14, release: .7, reverb: .22})),
    P('World', 'Harp', pluck({level: .82, level: .73, hardness: .42, damp: .36, ring: 6, stiff: .03, position: .4, body: 'harp', bodyMix: .6, scrape: 0, release: 2.4, reverb: .32, reverbSize: 3, along: .08, alongTune: 'major'})),
    P('World', 'Hurdy-gurdy', bow({level: .82, level: .68, kind: 'sitar', buzz: .4, strings: 2, spread: 5, couple: 0, force: .7, position: .09, scrape: .35, ring: 2, damp: .38, body: 'gourd', bodyMix: .55, along: .22, alongTune: 'fifths', attack: .06, release: .15})),
    P('Raw', 'Karplus-Strong 1983', {level: .63, level: 1.15, kind: 'raw', exciter: 'noise', position: .5, hardness: 1, velTone: .3, damp: .47, ring: 6, stiff: 0, tension: 0, body: 'none', reverb: 0}),
    P('Raw', 'Karplus-Strong drum', {level: .63, level: 1.17, kind: 'raw', exciter: 'noise', drum: 1, position: .5, hardness: 1, damp: .42, ring: 1.4, keyRing: 0, stiff: 0, body: 'none', oct: -1, reverb: .08}),
    P('Raw', 'Bridge cable', {level: 1.26, level: 1.47, kind: 'raw', exciter: 'hammer', hardness: .95, position: .04, damp: .06, ring: 24, keyRing: .1, stiff: .95, oct: -2, tension: .5, strings: 2, spread: 9, body: 'metal', bodySize: 1.6, bodyMix: .3, release: 5, reverb: .4, reverbSize: 6}),
    P('Raw', 'Glass bar', {level: 1.33, level: 1.5, kind: 'raw', exciter: 'hammer', hardness: .8, position: .22, damp: .16, ring: 7, stiff: .8, oct: 1, body: 'metal', bodySize: .5, bodyMix: .2, release: 2, reverb: .35, reverbSize: 3.5}),
    P('Patched', 'Wandering pick', pluck({level: .75, level: .71, hardness: .8, damp: .24, ring: 6, position: .2, strings: 2, spread: 6, body: 'jumbo', bodyMix: .5, lfo2Rate: .13, delay: .28, delayTime: .36, reverb: .25, ...cables('random position .85', 'lfo2 damp -.4', 'random pan .7', 'velocity force .5')})),
    P('Patched', 'Bow that leans in', bow({level: 1.09, level: .35, body: 'cello', oct: -1, force: .15, position: .16, attack: .3, release: .8, fAttack: 1.8, fDecay: 2, fSustain: .7, reverb: .4, reverbSize: 4, ...cables('env2 force .85', 'env2 position -.45', 'lfo2 pan .4'), lfo2Rate: .2})),
    P('Sequenced', 'Self-playing kora', pluck({level: .81, level: .76, exciter: 'magnet', force: .6, hardness: .7, damp: .3, ring: 5, position: .22, body: 'gourd', bodyMix: .5, release: .8, delay: .25, delayTime: .36, reverb: .3, ...sequencer('m1', [0, 7, 12, 16, 19, 12, 24, 7], {snap: 'notes'}), ...sequencer('m2', [.2, -.1, .1, -.2, .3, -.1, .2, 0], {shape: 'fall'}), ...cables('m1 pitch 1', 'm2 volume 1', 'lfo2 pan .5'), lfo2Rate: .21}))
  ];

  class StringSource extends Synth {
    static type = 'strings';
    static label = 'String Model';
    static short = 'Strings';
    static about = 'Vibrating strings worked out by physics, not samples: guitars, basses, solo and section bowed strings, piano, harpsichord, clavinet, sitar, koto, harp. Plucked and struck notes ring and fade by themselves; Bow and Magnet sustain while the note is held.';
    static schema = SCHEMA;
    static presets = PRESETS;
    static LINKS = [['lfo1', 'pitch', 'lfoPitch'], ['lfo1', 'volume', 'lfoAmp'], ['velocity', 'force', 'velTone']];
    static SOURCES = R.SOURCES;
    static REACH = [['pitch', 'Pitch', 24, 'st'], ['position', 'Position', .4, '%'], ['force', 'Force', 1, '%'], ['damp', 'Damping', 1, '%'], ['stiff', 'Stiffness', 1, '%'], ['pickup', 'Pickup', .4, '%'], ['own', 'Instrument', 1, '%'], ['volume', 'Volume', 1, '%'], ['pan', 'Pan', 1, '%'], ['lfo1', 'Rate of LFO 1', 4, 'oct']];
    static OWN = own; static KINDS = KINDS;
    constructor(ctx) {
      super(ctx);
      this.box = new Box(ctx, this.fx.input);
      this.chord = {t: -1, n: 0};
      DAW.strings.load(ctx);
    }
    get tail() { const p = this.params; return super.tail + (p.body === 'none' ? 0 : .5 * p.bodyRing * p.bodySize) + (p.along > 0 ? SYMP : 0); }
    apply(id) { super.apply(id); this.box?.apply(this.params, id); }
    voice(note, velocity, t, from) {
      const p = this.patch;
      if (p.kind === 'fretted' && p.strum > 0 && !p.mono) { // the notes of a chord one after the other
        const {chord} = this;
        if (Math.abs(t - chord.t) < .004) chord.n++; else { chord.t = t; chord.n = 0; }
        t += Math.min(chord.n, 7) * p.strum;
      }
      return new StringNote(this.ctx, this.box.input, p, note, velocity, t, from);
    }
  }
  DAW.register(StringSource);
  Object.assign(DAW, {StringNote, StringBox: Box, stringBody: {BODIES, TUNINGS, curve: bodyCurve, buffer: bodyBuffer, along: alongBuffer}});
}
