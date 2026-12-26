'use strict';
/* Distortion: the crunch of guitar amps and pedals, for guitars and for anything else. Saturation is the gentle one; this one breaks things.
   Its editor is in distortion-view.js.

   What makes distortion sound like an instrument and not like a fault is mostly what happens around the bend, so the way through is that of an amp:

     tight, lean, focus  ->  drive, first bend  ->  a cut at both ends  ->  second bend  ->  low, mid, high, top  ->  gate  ->  cabinet and mic
     (what gets crunched)                                                  (what the crunch sounds like)

   - `tight` takes lows away before the bend, where they would turn everything to mud. `focus` pushes a range into it.
   - Voices with two bends do in each a part of the work, as the tubes of an amp do. The cut between them keeps the second from growling.
   - `lean` moves the wave off center, so that one half bends before the other. That adds even overtones.
   - `clean` keeps everything below a frequency out of it all: the lows go past it, as in rigs for the bass.
   - The gate listens to what comes in, and closes what goes out. The bends come 384 samples late, so it always opens in time.
   - A cabinet is seven filters. They glide from one cabinet to the next.

   Both bends run at four times the sample rate, which takes 192 samples each. A voice with one bend waits as long, so that nothing has to line up anew. */
{
  const REACH = 8, LATE = 192, FLAT = 20 * Math.log10(Math.SQRT1_2), OPEN = 20000, {clamp} = DAW;
  const knee = (x, p) => x / (1 + Math.abs(x) ** p) ** (1 / p); // straight, then flat at 1; a higher p turns the corner faster
  const tube = (x, off) => (Math.tanh(x + off) - Math.tanh(off)) / (1 - Math.tanh(off) ** 2); // gives way on one side first
  /* The voices. `bends`: the one or two curves. `push`: decibels in front of each, and `share`: how much of Drive goes to the first.
     `lean`: [Hz, dB], a low shelf before the bend. `air`: Hz, what is above stays out of it. `gap`: [low, high] Hz, the cut between the two. */
  const VOICES = {
    overdrive: {label: 'Overdrive', bends: [x => .9 * knee(x, 2) + .06 * x], push: [0], share: 1, lean: [600, -9], air: 9000, gap: [20, 6500]},
    crunch: {label: 'Crunch', bends: [x => tube(x, .35), x => knee(x, 4)], push: [0, 0], share: .6, lean: [200, -3], air: 11000, gap: [70, 8000]},
    lead: {label: 'Lead', bends: [x => tube(x, .45), x => Math.tanh(x)], push: [6, 6], share: .5, lean: [260, -7], air: 8500, gap: [140, 5200]},
    modern: {label: 'Modern', bends: [x => knee(x, 3), x => knee(x, 9)], push: [8, 8], share: .5, lean: [320, -14], air: 9500, gap: [220, 8500]},
    razor: {label: 'Razor', bends: [x => knee(x, 12)], push: [6], share: 1, lean: [300, -8], air: 7500, gap: [20, 9500]},
    fuzz: {label: 'Fuzz', bends: [x => (x < 0 ? .75 : 1) * knee(x / (x < 0 ? .75 : 1), 2.5), x => Math.sign(x) * (1 - Math.exp(-2.5 * Math.max(0, Math.abs(x) - .05)))], push: [6, 10], share: .6, lean: [150, 3], air: 6000, gap: [40, 3800]},
    octave: {label: 'Octave', bends: [x => Math.abs(knee(x, 3)) * 1.1 + .15 * x, x => knee(x, 5)], push: [4, 4], share: .5, lean: [250, -8], air: 7000, gap: [110, 7000]},
    torn: {label: 'Torn', bends: [x => Math.sign(x) * knee(Math.max(0, Math.abs(x) - .35) * 1.5, 6)], push: [2], share: 1, lean: [200, -2], air: 10000, gap: [20, 9000]},
    crush: {label: 'Crush', bends: [x => Math.round(knee(x, 6) * 5) / 5], push: [0], share: 1, lean: [200, 0], air: 14000, gap: [20, 16000]}
  };
  /* The cabinets: low cut, box, hollow, cone, edge (a bell each: [Hz, dB, Q]) and two high cuts.
     `loud`: by how many decibels it sounds louder than none. */
  const CABS = {
    none: {label: 'None'},
    radio: {label: 'Radio', loud: 3.7, cut: [340, 1.2], bells: [[700, 4, 1.2], [1100, -3, 2], [1900, 6, 1.6], [2700, 3, 3]], top: [3300, 3900]},
    combo: {label: '1×12', loud: 1.9, cut: [95, .9], bells: [[150, 3, 1.3], [450, -3, .8], [2200, 4, 1.2], [3700, 3, 2.2]], top: [5200, 6500]},
    twin: {label: '2×12', loud: 1.9, cut: [82, .9], bells: [[125, 3, 1.2], [400, -4, .8], [2600, 3, 1.1], [4300, 5, 2]], top: [6000, 7500]},
    stack: {label: '4×12', loud: 2.4, cut: [74, 1.1], bells: [[112, 5, 1.4], [420, -4, .9], [2300, 5, 1.1], [3600, 3, 2.4]], top: [4700, 6000]},
    bass: {label: '8×10', loud: 0.6, cut: [42, .9], bells: [[85, 3, 1.1], [500, -4, .8], [1300, 3, 1.2], [2800, 2, 1.8]], top: [4300, 5600]},
    full: {label: 'Full range', loud: 0.4, cut: [48, .7], bells: [[110, 1.5, 1], [600, -1.5, .7], [3000, 1.5, 1], [6500, 1.5, 1.4]], top: [11000, 14000]}
  };
  const hz = (id, label, def, min, max, more) => ({id, label, def, min, max, curve: 'log', unit: 'Hz', hidden: true, ...more}), db = (id, label, def = 0, most = 18) => ({id, label, def, min: -most, max: most, unit: 'dB', bipolar: true, hidden: true});

  const group = (name, list) => list.map(([title, settings]) => [title, settings, name]);

  DAW.registerEffect(class Distortion extends DAW.ParamEffect {
    static type = 'distortion';
    static label = 'Distortion';
    static short = 'Dist';
    static VOICES = VOICES;
    static CABS = CABS;
    static schema = [
      {id: 'voice', label: 'Voice', def: 'crunch', options: Object.entries(VOICES).map(([id, v]) => [id, v.label])},
      {id: 'cab', label: 'Cabinet', def: 'none', options: Object.entries(CABS).map(([id, c]) => [id, c.label])},
      {id: 'drive', label: 'Drive', def: 22, min: 0, max: 60, unit: 'dB'},
      {id: 'lean', label: 'Lean', def: 0, min: -1, max: 1, unit: '%', bipolar: true},
      {id: 'clean', label: 'Clean below', def: 20, min: 20, max: 600, curve: 'log', unit: 'Hz', none: 'Off'},
      {id: 'gate', label: 'Gate', def: -80, min: -80, max: -15, unit: 'dB', none: 'Off'},
      {id: 'mic', label: 'Mic', def: .3, min: 0, max: 1, unit: '%', none: 'Center', top: 'Edge', when: p => p.cab !== 'none'},
      hz('tight', 'Tight', 80, 20, 1000),
      hz('focusFreq', 'Focus frequency', 900, 150, 8000), db('focus', 'Focus'),
      hz('lowFreq', 'Low frequency', 140, 50, 500), db('low', 'Low'),
      hz('midFreq', 'Mid frequency', 700, 150, 6000), db('mid', 'Mid'), {id: 'midQ', label: 'Mid Q', def: .9, min: .3, max: 8, curve: 'log', unit: 'q', hidden: true},
      hz('highFreq', 'High frequency', 3200, 1000, 12000), db('high', 'High'),
      hz('top', 'Top', OPEN, 1500, OPEN, {top: 'Open'}),
      {id: 'level', label: 'Level', def: 0, min: -24, max: 12, unit: 'dB', bipolar: true},
      {id: 'mix', label: 'Mix', def: 1, min: 0, max: 1, unit: '%'}
    ];
    static presets = [ // [name, settings, for what]
      ['Plain crunch', {}],
      ...group('Rhythm guitar', [
        ['Edge of breakup', {voice: 'overdrive', cab: 'combo', drive: 14, tight: 70, mid: 2, high: 1.5, mic: .35, level: -1.5}],
        ['Classic crunch', {voice: 'crunch', cab: 'stack', drive: 24, tight: 95, focus: 3, focusFreq: 800, low: 1.5, mid: 2, midFreq: 650, high: 2, level: -5}],
        ['Tight and heavy', {voice: 'modern', cab: 'stack', drive: 28, tight: 150, focus: 5, focusFreq: 1100, lowFreq: 110, low: 3, midFreq: 480, mid: -5, high: 3, gate: -46, level: -5.5}],
        ['Wall of chords', {voice: 'crunch', cab: 'stack', drive: 36, tight: 110, focus: 2, low: 2, midFreq: 550, mid: -2, high: 1, mic: .45, level: -3.5}],
        ['Garage buzz', {voice: 'razor', cab: 'twin', drive: 24, tight: 120, focus: 4, focusFreq: 1400, mid: 2, midFreq: 900, top: 9000, level: -5}]
      ]),
      ...group('Lead guitar', [
        ['Blues solo', {voice: 'overdrive', cab: 'twin', drive: 26, lean: .15, tight: 110, focus: 3, focusFreq: 750, midFreq: 800, mid: 3, top: 8000, level: -3.5}],
        ['Singing lead', {voice: 'lead', cab: 'stack', drive: 30, tight: 170, focus: 5, focusFreq: 950, midFreq: 850, mid: 4, high: -1, mic: .4, level: -7}],
        ['Screaming lead', {voice: 'lead', cab: 'stack', drive: 42, tight: 220, focus: 7, focusFreq: 1600, midFreq: 1300, mid: 3, high: 3, mic: .2, gate: -52, level: -10}],
        ['Velvet fuzz', {voice: 'fuzz', cab: 'twin', drive: 26, focusFreq: 600, focus: 3, low: 2, mid: -3, midFreq: 900, top: 5500, mic: .5, level: -3}],
        ['Octave solo', {voice: 'octave', cab: 'combo', drive: 26, tight: 200, focus: 4, focusFreq: 1100, mid: 2, midFreq: 1500, top: 7000, level: -10}]
      ]),
      ...group('Bass', [
        ['Bass grit', {voice: 'crunch', cab: 'bass', drive: 22, clean: 150, focus: 3, focusFreq: 900, midFreq: 1000, mid: 3, level: -3}],
        ['Bass with teeth', {voice: 'razor', cab: 'bass', drive: 28, clean: 220, focus: 5, focusFreq: 1900, highFreq: 2600, high: 4, mic: .1, level: -4}],
        ['Growling synth bass', {voice: 'fuzz', cab: 'none', drive: 18, clean: 110, midFreq: 500, mid: -3, top: 6000, level: 1.5}],
        ['Lows stay, top roars', {voice: 'modern', cab: 'full', drive: 30, clean: 260, focus: 3, focusFreq: 1200, mid: 2, midFreq: 1600, mix: .85, level: -1.5}]
      ]),
      ...group('Keys', [
        ['Electric piano bark', {voice: 'crunch', cab: 'twin', drive: 16, lean: .3, tight: 50, high: 2, mix: .85, level: 3}],
        ['Organ growl', {voice: 'overdrive', cab: 'combo', drive: 24, lean: .4, tight: 60, midFreq: 900, mid: 3, mic: .5, level: 4.5}],
        ['Wall of synths', {voice: 'lead', cab: 'full', drive: 22, clean: 120, midFreq: 500, mid: -3, high: 2, mix: .7, level: 4}],
        ['Broken synth', {voice: 'crush', cab: 'full', drive: 16, clean: 90, top: 10000, level: -0.5}]
      ]),
      ...group('Drums', [
        ['Drum crunch', {voice: 'crunch', drive: 18, tight: 30, clean: 80, high: -2, mix: .5, level: 9}],
        ['Smashed room', {voice: 'razor', drive: 28, clean: 70, focus: 3, focusFreq: 2500, high: -3, top: 11000, mix: .35, level: 9}],
        ['Snare bite', {voice: 'modern', drive: 14, tight: 130, focus: 6, focusFreq: 2200, low: 2, lowFreq: 200, top: 12000, mix: .45, level: 7}],
        ['Torn loop', {voice: 'torn', drive: 14, clean: 90, high: -2, mix: .6, level: 7}],
        ['Pocket radio', {voice: 'crush', cab: 'radio', drive: 12, tight: 200, level: 9}]
      ]),
      ...group('Voice and more', [
        ['Gritty voice', {voice: 'overdrive', cab: 'none', drive: 24, tight: 180, focus: 4, focusFreq: 2000, top: 9000, mix: .4, level: 1}],
        ['Megaphone', {voice: 'razor', cab: 'radio', drive: 22, tight: 300, focus: 3, focusFreq: 1500, gate: -50, level: 1}],
        ['Dirt underneath', {voice: 'lead', cab: 'full', drive: 26, clean: 200, midFreq: 700, mid: -2, mix: .25, level: 1.5}],
        ['Scorched earth', {voice: 'fuzz', cab: 'stack', drive: 46, tight: 60, focus: 8, focusFreq: 1200, low: 4, mid: -6, midFreq: 600, high: 4, mic: .1, level: -1.5}]
      ])
    ];
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; }, wait = n => { const d = ctx.createDelay(.05); d.delayTime.value = n / ctx.sampleRate; return d; };
      const filter = (type, freq, q, db) => { const f = ctx.createBiquadFilter(); f.type = type; f.frequency.value = f.frequency.aimed = freq; f.Q.value = f.Q.aimed = q; f.gain.value = f.gain.aimed = db ?? 0; return f; };
      const bend = () => { const w = DAW.stereo(ctx.createWaveShaper()); w.oversample = '4x'; return w; }, row = list => list.reduce((a, b) => (a.connect(b), b));
      // before the bend. Both bends stay stereo: the browser starts them anew when a stereo sound ends, and with Lean that is a click
      this.tights = [filter('highpass', 40, FLAT), filter('highpass', 10, FLAT)];
      this.shelf = filter('lowshelf', 200, 0); this.focus = filter('peaking', 900, .8); this.air = filter('lowpass', 11000, FLAT);
      this.gain1 = gain(1 / REACH); this.bend1 = bend();
      this.off = ctx.createConstantSource(); this.off.offset.value = this.off.offset.aimed = 0; this.off.start();
      this.off.connect(this.bend1);
      this.gap = [filter('highpass', 70, FLAT), filter('lowpass', 8000, FLAT)];
      row([this.body, ...this.tights, this.shelf, this.focus, this.air, this.gain1, this.bend1, ...this.gap]);
      // the second bend, or a wait as long
      this.gain2 = gain(1 / REACH); this.bend2 = bend(); this.pass = wait(LATE); this.join = gain(1);
      this.gain2.connect(this.bend2);
      // after it
      this.block = filter('highpass', 18, FLAT); // what leans has its middle elsewhere
      this.low = filter('lowshelf', 140, 0); this.mid = filter('peaking', 700, .9); this.high = filter('highshelf', 3200, 0); this.top = filter('lowpass', OPEN, FLAT);
      this.gate = gain(1); this.even = gain(1); this.swap = gain(1); this.out = gain(1);
      row([this.join, this.block, this.low, this.mid, this.high, this.top, this.gate]);
      this.bare = gain(1); this.boxed = gain(0);
      this.box = [filter('highpass', 80, 0), ...[0, 1, 2, 3].map(() => filter('peaking', 1000, 1)), filter('lowpass', 6000, 0), filter('lowpass', 8000, FLAT)];
      row([...this.box, this.boxed, this.even]);
      row([this.gate, this.bare, this.even, this.swap, this.out, this.wet]);
      // what goes past it: clean lows, the dry part of Mix, and all of it when it is off
      const late = this.late = wait(2 * LATE);
      this.body.connect(late);
      this.under = [filter('lowpass', 20, FLAT), filter('lowpass', 20, FLAT)]; this.lows = gain(0);
      row([...this.under, this.lows, this.out]);
      this.through = gain(0); late.connect(this.through).connect(this.wet);
      const past = wait(2 * LATE);
      this.input.disconnect(this.dry); this.input.connect(past).connect(this.dry);
      this.parts = {two: false, box: false, lows: false}; // which of the side ways are connected
      this.look = this.glass({fftSize: 4096, smoothingTimeConstant: .75}, () => [this.wet], true);
      this.came = this.glass({fftSize: 4096, smoothingTimeConstant: .75}, () => [this.input]);
      this.felt = this.glass({fftSize: 1024}, () => [this.gain1], true); // the sound as it meets the bend
      this.apply();
    }
    // ---------- numbers
    /* The gains before the two bends. */
    static gains(p) { const v = VOICES[p.voice], [a, b = 0] = v.push; return [10 ** ((p.drive * v.share + a) / 20), 10 ** ((p.drive * (1 - v.share) + b) / 20)]; }
    static off(p) { return p.lean * .9; }
    /* What both bends make of a wave, given as a list of samples over whole turns, without the filters. */
    static bent(p, wave) {
      const {bends} = VOICES[p.voice], g = this.gains(p), off = this.off(p), level = list => { const m = list.reduce((a, b) => a + b, 0) / list.length; return list.map(x => x - m); };
      return bends.reduce((list, f, i) => level(list.map(x => f(clamp(x * g[i] + (i ? 0 : off), -REACH, REACH)))), wave);
    }
    /* Keeps a sound that dies away from medium loud about as loud as it was, whatever the drive. */
    static balance(p) {
      const wave = Array.from({length: 48}, (_, i) => { const a = (i + .5) / 24 * Math.PI; return .24 * Math.sin(a) + .1 * Math.sin(2 * a + 1); }), power = list => list.reduce((s, x) => s + x * x, 0);
      let was = 0, now = 0;
      for (const k of [1, .5, .25, .12]) { const w = wave.map(x => x * k); was += power(w); now += power(this.bent(p, w)); }
      return Math.sqrt(was / Math.max(1e-9, now));
    }
    /* The filters before the bend, after it, and of the cabinet, as [type, Hz, dB, Q in decibels for cuts]. */
    static before(p) { const v = VOICES[p.voice], cut = Math.max(p.tight, p.clean > 20 ? p.clean : 0); return [['highpass', cut, 0, FLAT], ['highpass', p.clean > 20 ? cut : 10, 0, FLAT], ['lowshelf', ...v.lean, 0], ['peaking', p.focusFreq, p.focus, .8], ['lowpass', p.voice === 'razor' ? v.air * 2 ** (-p.drive / 40) : v.air, 0, FLAT]]; }
    static after(p) { return [['lowshelf', p.lowFreq, p.low, 0], ['peaking', p.midFreq, p.mid, p.midQ], ['highshelf', p.highFreq, p.high, 0], ['lowpass', p.top, 0, FLAT]]; }
    static box(p) {
      const c = CABS[p.cab === 'none' ? 'combo' : p.cab], e = p.mic - .3, dB = q => 20 * Math.log10(q); // straight at the middle of the cone it is brighter, at its edge darker and fuller
      return [['highpass', c.cut[0], 0, dB(c.cut[1])], ...c.bells.map(([f, g, q], i) => ['peaking', f, g + [2, 0, -5, -9][i] * e, q]), ['lowpass', c.top[0] * 2 ** (-.9 * e), 0, -.5], ['lowpass', c.top[1] * 2 ** (-.9 * e), 0, FLAT]];
    }
    get latency() { return 2 * LATE / this.ctx.sampleRate; }
    get active() { return this.on && this.params.mix > 0; }
    get tail() { return .5; }
    get warmth() { return .05; }
    get shut() { return this.params.gate <= -80 ? 0 : this.gateNow ?? 0; }

    settle() { if (this.parts) this.apply(); super.settle(); }
    /* Connects a side way when it is needed, and takes it off a moment after it is not. */
    part(name, on, join, leave) {
      if (on && !this.parts[name]) { this.parts[name] = true; join(); }
      else if (!on && this.parts[name]) DAW.after(this.ctx, .4, () => { if (this.parts[name] && !this.wants[name]) { this.parts[name] = false; leave(); } });
    }
    apply() {
      if (!this.parts) return; // still being made
      const {ctx, params: p, moved} = this, C = this.constructor, voice = VOICES[p.voice], two = voice.bends.length > 1, boxed = p.cab !== 'none', low = p.clean > 20;
      this.wants = {two, box: boxed || !!moved?.has('cab'), lows: low || !!moved?.has('clean'), gate: p.gate > -80 || !!moved?.has('gate')};
      if (this.voice !== p.voice) { // the curves cannot glide, so it is quiet for a moment while they change
        const first = !this.voice, t = DAW.now(ctx);
        this.voice = p.voice;
        const change = () => {
          const v = VOICES[this.voice], n = v.bends.length;
          v.tables ??= v.bends.map(f => Float32Array.from({length: 32769}, (_, i) => f((i / 16384 - 1) * REACH)));
          this.bend1.curve = v.tables[0]; if (n > 1) this.bend2.curve = v.tables[1];
          if (n === this.count) return;
          if (this.count === 1) { this.gap[1].disconnect(this.pass); this.pass.disconnect(); }
          if (this.count === 2) { this.gap[1].disconnect(this.gain2); this.bend2.disconnect(); }
          this.count = n;
          if (n === 1) { this.gap[1].connect(this.pass); this.pass.connect(this.join); } else { this.gap[1].connect(this.gain2); this.bend2.connect(this.join); }
        };
        if (first || t - this.born < .05) change();
        else {
          const {gain} = this.swap;
          gain.cancelScheduledValues(t); gain.setTargetAtTime(0, t, .004); gain.setTargetAtTime(1, t + .045, .006);
          DAW.after(ctx, .025, change);
        }
      }
      this.part('box', this.wants.box, () => this.gate.connect(this.box[0]), () => this.gate.disconnect(this.box[0]));
      this.part('lows', this.wants.lows, () => this.late.connect(this.under[0]), () => this.late.disconnect(this.under[0]));
      const to = (param, v, soft) => { if (param.aimed !== v) DAW.aim(ctx, param, v, soft); };
      const set = (nodes, list) => list.forEach(([type, f, db, q], i) => { const n = nodes[i]; to(n.frequency, Math.min(f, ctx.sampleRate * .49)); if (type === 'peaking' || type.endsWith('shelf')) to(n.gain, db); if (!type.endsWith('shelf')) to(n.Q, q); });
      set([...this.tights, this.shelf, this.focus, this.air], C.before(p));
      set([this.low, this.mid, this.high, this.top], C.after(p));
      if (boxed) set(this.box, C.box(p));
      to(this.gap[0].frequency, voice.gap[0]); to(this.gap[1].frequency, Math.min(voice.gap[1], ctx.sampleRate * .49));
      const [a, b] = C.gains(p);
      to(this.gain1.gain, a / REACH); to(this.gain2.gain, b / REACH); to(this.off.offset, C.off(p) / REACH, .04);
      to(this.bare.gain, boxed ? 0 : 1); to(this.boxed.gain, boxed ? 10 ** (-CABS[p.cab].loud / 20) : 0);
      if (low) for (const f of this.under) to(f.frequency, Math.max(p.tight, p.clean));
      to(this.lows.gain, low ? 1 : 0);
      to(this.even.gain, C.balance(p)); to(this.out.gain, 10 ** (p.level / 20) * p.mix ** .75); to(this.through.gain, (1 - p.mix) ** .75); // between what keeps the clean lows even and what keeps the crunch as loud
      this.watch();
    }
    /* The gate: the browser's compressor tells how far the sound is over the threshold, and a step turns that into open or closed. */
    watch() {
      const {ctx, params: p} = this, on = this.wants.gate;
      if (on && !this.guard) {
        const f = new DAW.Follower(ctx), step = ctx.createWaveShaper(), smooth = ctx.createBiquadFilter(), zero = this.gate.gain;
        step.curve = Float32Array.from({length: 2049}, (_, i) => { const x = clamp((.94 - (i / 1024 - 1)) / .16, 0, 1); return x * x * (3 - 2 * x) - 1; }); // added to the gate's gain of 1
        smooth.type = 'lowpass'; smooth.frequency.value = 60; smooth.Q.value = -6;
        const amount = ctx.createGain(); amount.gain.value = amount.gain.aimed = 0;
        this.body.connect(f.input); f.output.connect(step).connect(smooth).connect(amount).connect(zero);
        this.guard = {f, amount, stop: () => { this.body.disconnect(f.input); f.dispose(); amount.disconnect(); }};
      } else if (!on && this.guard) { const g = this.guard; this.guard = null; DAW.aim(ctx, g.amount.gain, 0); DAW.after(ctx, .2, () => g.stop()); }
      if (!this.guard) return;
      this.guard.f.set({threshold: Math.max(-100, p.gate), ratio: 20, knee: 0, attack: .001, release: .09});
      DAW.aim(ctx, this.guard.amount.gain, p.gate > -80 ? 1 : 0);
    }
    dispose() { super.dispose(); this.guard?.stop(); this.off.stop(); this.off.disconnect(); }
    uses(id) { return id !== 'midQ' || this.params.mid !== 0; } // the picture's settings can all be automated
  });
}
