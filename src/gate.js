'use strict';
/* Noise Gate: opens for what is loud enough and closes again behind it. Its editor is in gate-view.js. Three ways to work:
   - gate: a switch. It opens when a peak goes over Threshold, stays open as long as peaks keep coming over the lower level it closes at, and Hold longer, and then closes.
   - expand: no switch. The further a sound is below Threshold, the more it is turned down, by Ratio.
   - duck: the gate the other way round. It turns the sound down while something else is loud.
   It never turns down by more than Range.

   How the switch is made of the browser's own parts:
   - `over` is 1 for every sample whose peak is over the threshold.
   - `held` counts those within the last moments, as long as Hold, so it is above 0 for that long after the last one. That is a filter whose answer is all ones.
   - What comes out goes back, 128 samples late, and turns the level up by as much as the closing level is below the threshold (Hysteresis).
   - A `DAW.Follower` makes the fade out of the switch: its attack is how it opens and its release how it closes, both even in decibels.
   - An attack that is too short for the detector comes from the switch itself (`quick`), which fades what the detector says to nothing until that has opened too.
   The sound itself goes through no filter. What is added to it is a copy that is turned to minus the part to be taken away, so that an open gate changes no sample. */
{
  const {clamp} = DAW, LOW = 20, HIGH = 20000, SILENT = 80, FLOOR = -90, OPEN = 100, FULL = OPEN * .95, ZOOM = 256, QUICK = .002; // decibels: a Range that means silence; where detection ends; the threshold and the reduction that stand for an open gate, see `turn`; how much the smallest gains are enlarged, since a table is too coarse for them; the shortest attack of the detector, in seconds
  const lin = db => 10 ** (db / 20), CUTS = [.5412, 1.3066]; // 24 decibels an octave
  const step = Float32Array.from({length: 8193}, (_, i) => Math.abs(i / 4096 - 1) >= .5 ? 1 : 0), some = Float32Array.from({length: 8193}, (_, i) => i / 4096 - 1 >= .4 ? 1 : 0);
  /* How much of a sound has to be added to it for so many decibels, given in parts of SILENT. The end is silence. */
  const raise = Float32Array.from({length: 8193}, (_, i) => { const x = i / 4096 - 1; return x < -.996 ? -1 : x >= 0 ? 0 : lin(x * SILENT) - 1; });
  /* Zero until just before 0, then a bend `k` wide, then straight up; and the same for coming close to a most. */
  const soft = (x, k) => x <= -k / 2 ? 0 : x >= k / 2 ? x : (x + k / 2) ** 2 / (2 * k), most = (y, m) => m - soft(m - y, m / 2);

  /* From the detector's gain, by way of how far the switch is open, to how much is taken away: 0 for nothing and -1 for all of Range. The very ends are cut
     off, so that open is open. `FAR` and `NEAR` together are the whole way, for a gate and for a ducker. */
  const at = (g, duck) => { const open = g <= 0 ? 1 : clamp((-20 * Math.log10(g) / FULL - .015) / .965, 0, 1); return -(duck ? open : 1 - open); };
  const FAR = [false, true].map(duck => Float32Array.from({length: 8193}, (_, i) => at(Math.max(1 / ZOOM, (i - 4096) / 4096), duck))), NEAR = [false, true].map(duck => Float32Array.from({length: 8193}, (_, i) => at((i - 4096) / 4096 / ZOOM, duck) - at(1 / ZOOM, duck)));

  class Gate extends DAW.ParamEffect {
    static type = 'gate';
    static label = 'Noise Gate';
    static short = 'Gate';
    static reacts = ['Other track', 'None'];
    static SILENT = SILENT;
    static OTHER = 'With another track'; // the presets that need one
    static schema = [
      {id: 'mode', label: 'Mode', def: 'gate', options: [['gate', 'Gate'], ['expand', 'Expander'], ['duck', 'Ducker']], hidden: true},
      {id: 'threshold', label: 'Threshold', def: -40, min: -80, max: 0, unit: 'dB'},
      {id: 'close', label: 'Hysteresis', short: 'Closes', def: 4, min: 0, max: 24, unit: 'dB'}, // closes that much below the threshold
      {id: 'ratio', label: 'Ratio', def: 2, min: 1.05, max: 20, curve: 'log', unit: ':1'},
      {id: 'range', label: 'Range', def: 40, min: 0, max: SILENT, unit: 'dB'},
      {id: 'knee', label: 'Knee', def: 6, min: 0, max: 24, unit: 'dB'},
      {id: 'attack', label: 'Attack', def: .001, min: .0001, max: .2, curve: 'log', unit: 's'},
      {id: 'hold', label: 'Hold', def: .04, min: .005, max: 1, curve: 'log', unit: 's'},
      {id: 'release', label: 'Release', def: .12, min: .005, max: 1.7, curve: 'log', unit: 's'},
      {id: 'low', label: 'Reacts from', short: 'From', def: LOW, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'}, // the frequencies it reacts to; 20 and 20000 leave an end open
      {id: 'high', label: 'Reacts up to', short: 'Up to', def: HIGH, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'},
      {id: 'ahead', label: 'Look-ahead', short: 'Ahead', def: 0, min: 0, max: .01, unit: 's', fixed: true},
      {id: 'link', label: 'Left and right', def: 'both', options: [['both', 'L and R together'], ['apart', 'L and R apart']], hidden: true},
      {id: 'output', label: 'Output', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true}
    ];
    static presets = [];
    constructor(ctx) {
      super(ctx);
      const gain = (v, channels = 0) => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; if (channels) { g.channelCount = channels; g.channelCountMode = 'explicit'; } return g; };
      const cut = type => CUTS.map(q => { const f = ctx.createBiquadFilter(); f.type = type; f.Q.value = 20 * Math.log10(q); f.channelCount = 2; f.channelCountMode = 'explicit'; return f; });
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit';
      this.past = new DAW.Wire(ctx, this.dry); // what goes past it has to come as late
      this.input.disconnect(this.dry); this.past.set(this.input);
      // the sound, and what is taken away from it, side by side
      this.late = ctx.createDelay(.1); this.trim = gain(1);
      const split = ctx.createChannelSplitter(2), join = ctx.createChannelMerger(2);
      this.body.connect(this.late).connect(this.trim).connect(this.wet);
      this.late.connect(split);
      /* What goes in here is how far each side is turned down, in decibels and parts of SILENT. */
      this.down = [0, 1].map(i => { const sum = gain(1), to = ctx.createWaveShaper(), g = ctx.createGain(); to.curve = raise; g.gain.value = 0; sum.connect(to).connect(g.gain); split.connect(g, i); g.connect(join, 0, i); return sum; });
      join.connect(this.trim);
      this.taken = gain(-1); join.connect(this.taken); // what is taken away, for hearing it
      // what it reacts to
      this.lows = cut('highpass'); this.highs = cut('lowpass'); this.hear = gain(1, 2);
      this.lows[0].connect(this.lows[1]).connect(this.highs[0]).connect(this.highs[1]).connect(this.hear);
      this.body.connect(this.lows[0]); this.keyed_ = false;
      this.lane = null; this.olds = new Set();
      this.probe = ctx.createGain(); this.probe.gain.value = 0; this.probeWire = new DAW.Wire(ctx, this.probe); // hearing what it reacts to, or what it takes away
      this.listening = '';
      const fine = {fftSize: 8192, smoothingTimeConstant: .8}, level = {fftSize: 2048};
      this.look = this.glass(fine, () => [this.hear]);
      this.inside = this.glass(level, () => [this.late], true); this.outside = this.glass(level, () => [this.trim], true); this.reacts = this.glass(level, () => [this.hear], true); this.turn_ = this.glass({fftSize: 32}, () => [this.down[0]], true);
      this.usePreset(this.constructor.presets[0]);
    }
    /* The expander's rule: {out(level), lo, hi, slope} in decibels, or null if it does nothing. */
    static law(p) {
      const s = p.ratio - 1, k = p.knee, T = p.threshold, R = p.range, far = Math.max(k / 2, 1.25 * R / s);
      if (R < .05) return null;
      return {slope: s, lo: Math.max(FLOOR, T - far), hi: Math.min(20, T + k / 2), out: L => -most(s * soft(T - L, k), R)};
    }
    static ends(p) { return p.low <= p.high ? [p.low, p.high] : [p.high, p.low]; }

    get switches() { return this.params.mode !== 'expand'; }
    get latency() { return Math.round(this.params.ahead * this.ctx.sampleRate) / this.ctx.sampleRate; } // whole samples, or the highs would suffer
    get tail() { return .1 + this.latency; }
    get active() { return this.on && (this.params.range > .05 || Math.abs(this.params.output) > .01) || !!this.listening; }
    get levels() { return this.listening ? [0, 0] : super.levels; }
    get using() { return !!this.listening || super.using; }
    get widens() { return this.params.link === 'apart'; }
    uses(id) { const {switches} = this; return id === 'close' || id === 'hold' ? switches : id === 'ratio' || id === 'knee' ? !switches : true; }
    keyed() { if (this.lane) this.apply(); }

    // ---------- sound
    shape() { return [this.params.mode, this.params.link].join(); }
    /* What works out how far to turn down, for both sides together or for each. The one before plays on until this one has found its level. */
    build() {
      const {ctx, params: p} = this, gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; }, shaper = curve => { const s = ctx.createWaveShaper(); s.curve = curve; return s; };
      const t = DAW.now(ctx), old = this.lane, apart = p.link === 'apart', now = this.lane = {shape: this.shape(), made: t, parts: [], rule: '', start: gain(1)};
      now.start.channelCount = 2; now.start.channelCountMode = 'explicit';
      const ears = ctx.createChannelSplitter(2);
      now.start.connect(ears);
      for (let i = 0; i < (apart ? 2 : 1); i++) {
        const part = {map: ctx.createWaveShaper(), near: null, cut: gain(1), depth: gain(1), fade: gain(1)};
        if (this.switches) {
          part.level = gain(0); part.over = shaper(step); part.count = gain(1); part.open = shaper(some); part.ones = null; part.next = null;
          part.back = ctx.createDelay(.1); part.back.delayTime.value = 128 / ctx.sampleRate; part.lift = gain(0);
          if (apart) ears.connect(part.level, i);
          else { now.start.connect(part.level); part.count.gain.value = 2; } // both sides come down to one, at half of each
          part.count.channelCount = 1; part.count.channelCountMode = 'explicit';
          part.level.connect(part.over).connect(part.count);
          part.held = gain(1); part.held.connect(part.open);
          part.open.connect(part.back).connect(part.lift).connect(part.level.gain);
          part.det = new DAW.Follower(ctx);
          part.open.connect(part.det.input);
          part.near = shaper(NEAR[+(p.mode === 'duck')]); part.map.curve = FAR[+(p.mode === 'duck')]; part.det.output.connect(gain(ZOOM)).connect(part.near).connect(part.cut);
          part.quick = ctx.createBiquadFilter(); part.quick.type = 'lowpass'; part.quick.Q.value = 20 * Math.log10(.5); part.skip = gain(0);
          part.open.connect(part.quick).connect(part.skip).connect(part.cut.gain);
        } else {
          part.low = gain(1); part.clip = shaper(new Float32Array([-1, 0, 1])); part.high = gain(1); // no louder than `hi`, or it would take long to come back from there
          part.low.connect(part.clip).connect(part.high);
          part.det = new DAW.Follower(ctx, false, [part.low, part.high]);
          if (apart) ears.connect(part.det.input, i); else now.start.connect(part.det.input);
        }
        part.det.output.connect(part.map).connect(part.cut).connect(part.depth).connect(part.fade);
        for (const k of apart ? [i] : [0, 1]) part.fade.connect(this.down[k]);
        now.parts.push(part);
      }
      this.hear.connect(now.start);
      this.turn(true);
      if (!old) return;
      if (t - this.born < .05) { this.drop(old); return; } // nothing has come through yet
      const at = t + .13;
      for (const [l, from, to] of [[now, 0, 1], [old, 1, 0]]) for (const {fade: {gain: g}} of l.parts) { g.cancelScheduledValues(t); g.setValueAtTime(from, t); g.setValueAtTime(from, at); g.linearRampToValueAtTime(to, at + .03); }
      this.olds.add(old);
      old.timer = DAW.after(ctx, .25, () => this.drop(old));
    }
    drop(l) { DAW.forget(l.timer); this.olds.delete(l); this.hear.disconnect(l.start); for (const x of l.parts) { if (x.next) DAW.forget(x.next); x.fade.disconnect(); x.det.dispose(); x.back?.disconnect(); } l.parts = []; }
    /* How long the gate stays open. The filter before goes on until the new one has heard as much, and only then comes the next. */
    hold(part, first = false) {
      if (part.next) return;
      const {ctx} = this, seconds = part.built = this.params.hold, n = Math.max(1, Math.round(seconds * ctx.sampleRate)), node = ctx.createConvolver(), buffer = ctx.createBuffer(1, n, ctx.sampleRate), old = part.ones;
      buffer.getChannelData(0).fill(1);
      node.normalize = false; node.buffer = buffer; node.channelCount = 1; node.channelCountMode = 'explicit';
      part.count.connect(node).connect(part.held); part.ones = node;
      if (first || !old) return;
      part.next = DAW.after(ctx, seconds + .01, () => { part.next = null; part.count.disconnect(old); old.disconnect(); if (part.built !== this.params.hold) this.hold(part); });
    }
    /* Hands the settings to what is there. */
    turn(first = false) {
      const {ctx, params: p, lane} = this, C = this.constructor, to = (param, v) => { if (first) param.value = param.aimed = v; else if (param.aimed !== v) DAW.aim(ctx, param, v); };
      if (this.switches) {
        const T = .5 / lin(p.threshold), duck = p.mode === 'duck';
        for (const x of lane.parts) {
          to(x.depth.gain, p.range / SILENT); to(x.level.gain, T); to(x.lift.gain, T * (lin(p.close) - 1));
          x.det.set({threshold: -OPEN, ratio: 20, knee: 0, attack: Math.max(QUICK, p.attack) / 2, release: C.closing(p.release)});
          to(x.quick.frequency, .93 / Math.min(QUICK, p.attack)); to(x.skip.gain, !duck && p.attack < QUICK ? -1 : 0);
          if (first) this.hold(x, true); else if (x.built !== p.hold) DAW.at(ctx, () => { if (x.built !== this.params.hold) this.hold(x); });
        }
        return;
      }
      const law = lane.law = C.law(p), s = law ? clamp(law.slope, .05, .95) : .5, lo = law?.lo ?? 0, hi = Math.max(lo + .5, law?.hi ?? 0), rule = [p.range, p.ratio, p.knee, lo - p.threshold, hi - p.threshold].map(v => v.toFixed(3)).join(), fresh = rule !== lane.rule;
      lane.rule = rule;
      const least = lin(-s * (hi - lo)) * .9, table = fresh && Float32Array.from({length: 8193}, (_, i) => { const g = (i - 4096) / 4096; return !law || g < least ? 0 : law.out(Math.min(hi, lo - 20 * Math.log10(g) / s)) / SILENT; });
      for (const x of lane.parts) {
        to(x.low.gain, lin(-hi)); to(x.high.gain, lin(hi));
        x.det.set({threshold: lo, ratio: 1 / (1 - s), knee: 0, attack: p.attack, release: p.release});
        if (fresh) DAW.at(ctx, () => { x.map.curve = table; });
      }
    }
    /* The release to ask of the detector for closing in so many seconds, measured. */
    static closing(seconds) { return Math.min(1, seconds / 1.75); }
    apply() {
      if (!this.probeWire) return; // still being made
      const p = this.params, {ctx} = this, top = ctx.sampleRate * .49, [low, high] = this.constructor.ends(p), other = !!this.keyNode;
      if (other !== this.keyed_) { // another track opens it, or it opens itself
        this.keyed_ = other;
        if (other) { this.body.disconnect(this.lows[0]); this.keyIn.connect(this.lows[0]); } else { this.keyIn.disconnect(this.lows[0]); this.body.connect(this.lows[0]); }
      }
      for (const f of this.lows) this.aim(f.frequency, low <= LOW ? 0 : low); // at the very ends a filter of the browser lets everything through as it is
      for (const f of this.highs) this.aim(f.frequency, high >= HIGH ? ctx.sampleRate / 2 : Math.min(high, top));
      if (this.lane?.shape !== this.shape() || this.leaps()) this.build(); else this.turn();
      this.aim(this.late.delayTime, this.latency); this.past.set(this.input, this.latency);
      this.aim(this.trim.gain, lin(p.output));
      super.settle();
    }
    /* Whether the expander's rule is about to change so much at once that it would click, unless it is built anew and faded over to. */
    leaps() {
      if (this.switches) return false;
      const law = this.constructor.law(this.params);
      for (let L = FLOOR; L <= 0; L += 6) if (Math.abs((law?.out(L) ?? 0) - (this.lane.law?.out(L) ?? 0)) > 3) return true;
      return false;
    }
    /* Several settings as one. */
    change(changes) {
      const was = {...this.params};
      Object.assign(this.params, changes); this.preset = '';
      this.apply(); this.turned(was);
    }
    /* Plays only what it reacts to ('key'), or what it takes away ('taken'); '' returns to normal. */
    listen(what) {
      this.listening = what;
      const from = what === 'key' ? this.hear : what ? this.taken : null, was = this.sensed ?? null;
      clearTimeout(this.quiet);
      if (from) { if (from !== was) { this.probeWire.set(from); this.sensed = from; } if (!was) this.probe.connect(this.output); }
      else if (was) this.quiet = setTimeout(() => { this.probeWire.set(null); this.probe.disconnect(); this.sensed = null; }, 300);
      this.probe.gain.setTargetAtTime(from ? 1 : 0, this.ctx.currentTime, .01);
      this.settle(); this.blend();
    }

    // ---------- what it does right now, for the picture
    /* How far it is turned down at this moment, in decibels, 0 or less. */
    get reduction() {
      if (!this.plugged) return 0;
      const a = this.now_ ??= new Float32Array(32);
      this.turn_.node.getFloatTimeDomainData(a);
      return clamp(a[31], -1, 0) * SILENT;
    }
    dispose() { super.dispose(); clearTimeout(this.quiet); for (const l of [this.lane, ...this.olds]) this.drop(l); this.probeWire.set(null); }
  }
  const group = (name, list) => list.map(p => [...p, name]);
  Gate.presets = [
    ['Clean up', {release: .2, range: 30}],
    ...group('Drums', [
      ['Kick, tight', {threshold: -20, close: 6, range: SILENT, attack: .0005, hold: .06, release: .12, high: 250, ahead: .002}],
      ['Snare without the hi-hat', {threshold: -20, close: 6, range: 30, attack: .0003, hold: .08, release: .16, low: 140, high: 1800, ahead: .002}],
      ['Toms that ring out', {threshold: -22, close: 12, range: 36, attack: .0005, hold: .18, release: .45, low: 60, high: 600, ahead: .002}],
      ['Less spill', {mode: 'expand', threshold: -30, ratio: 2, range: 14, knee: 8, attack: .001, release: .15}],
      ['Dry room', {threshold: -18, close: 4, range: SILENT, attack: .0005, hold: .05, release: .06, ahead: .001}],
      ['Gated reverb', {threshold: -26, close: 8, range: SILENT, attack: .001, hold: .22, release: .04}]
    ]),
    ...group('Voice', [
      ['Quiet between the lines', {mode: 'expand', threshold: -42, ratio: 2, range: 18, knee: 12, attack: .004, release: .3, low: 120, high: 6000, ahead: .005}],
      ['Softer breaths', {mode: 'expand', threshold: -30, ratio: 1.6, range: 8, knee: 10, attack: .003, release: .12, low: 150, high: 1500, ahead: .005}],
      ['Speech in a noisy room', {threshold: -38, close: 6, range: 24, attack: .003, hold: .25, release: .35, low: 150, high: 5000, ahead: .008}]
    ]),
    ...group('Guitar and bass', [
      ['High gain, no hum', {threshold: -46, close: 8, range: SILENT, attack: .001, hold: .05, release: .18, low: 100, ahead: .001}],
      ['Tight palm mutes', {threshold: -30, close: 6, range: SILENT, attack: .0005, hold: .03, release: .05, low: 80, ahead: .001}],
      ['Clean guitar, less hiss', {mode: 'expand', threshold: -48, ratio: 2, range: 20, knee: 12, attack: .003, release: .5}],
      ['Bass, no string noise', {mode: 'expand', threshold: -40, ratio: 2.5, range: 26, knee: 8, attack: .004, release: .25, high: 400, ahead: .003}]
    ]),
    ...group(Gate.OTHER, [
      ['Music under a voice', {mode: 'duck', threshold: -36, close: 6, range: 9, attack: .03, hold: .35, release: .7, low: 150, high: 6000}],
      ['Pump with the kick', {mode: 'duck', threshold: -24, close: 4, range: 14, attack: .002, hold: .03, release: .24, high: 200}],
      ['Bass makes room for the kick', {mode: 'duck', threshold: -24, close: 4, range: 5, attack: .002, hold: .04, release: .1, high: 160}],
      ['Chopped by the drums', {threshold: -30, close: 6, range: SILENT, attack: .001, hold: .06, release: .07}],
      ['Deep note under the kick', {threshold: -24, close: 8, range: SILENT, attack: .001, hold: .12, release: .22, high: 200}]
    ])
  ];
  DAW.registerEffect(Gate);
}
