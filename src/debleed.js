'use strict';
/* De-Bleed: takes the sound of another microphone out of this one. It works in two steps, and both must have learned first how the other microphone's sound arrives here (see `learn`, and debleed-learn.js).

   1. Cancel makes the bleed out of the other track's sound, as late, as colored and with the same reflections as it is in here, and takes that away. What this microphone picked up by itself stays as it is.
   2. Duck turns down, frequency by frequency, what is left: sound that comes from everywhere at once never arrives the same way twice, so no filter can make it. See debleed-core.js.

       in ── wait ──────────── + ── [Duck] ── Output ── out
                               │      │
       other track ── filter ── −     │
                 └─ wait ─────────────┘

   Both tracks can be recorded before this: the other track may even be muted, since it is heard before its volume and its mute. The sound comes out `latency` late, and everything else waits for it.
   debleed-view.js has the picture. */
{
  const {clamp} = DAW, L = DAW.Debleed, LOW = 20, HIGH = 20000, MOST = 40, LONGEST = 120, OTHER = 'other', EASE = .002; // seconds of a song it learns from; what fades in before and out after the filter
  const lin = db => 10 ** (db / 20);
  const point = (n, f) => [
    {id: 'freq' + n, label: `Point ${n} frequency`, short: 'Frequency', def: f, min: LOW, max: HIGH, curve: 'log', unit: 'Hz', hidden: true},
    {id: 'amount' + n, label: `Point ${n} amount`, short: 'Amount', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true, hidden: true},
    {id: 'width' + n, label: `Point ${n} width`, short: 'Width', def: 1, min: .3, max: 4, curve: 'log', unit: 'oct', hidden: true}
  ];

  class Debleed extends DAW.ParamEffect {
    static type = 'debleed';
    static label = 'De-Bleed';
    static reacts = ['Take out', 'Choose a track'];
    static MOST = MOST;
    static POINTS = [1, 2, 3];
    static schema = [
      {id: 'cancel', label: 'Cancel', def: 1, min: 0, max: 1, unit: '%', none: 'Off'},
      {id: 'length', label: 'Length', def: .08, min: .003, max: .15, curve: 'log', unit: 's', fixed: true},
      {id: 'duck', label: 'Duck', def: 12, min: 0, max: MOST, unit: 'dB', none: 'Off'},
      {id: 'sense', label: 'Sensitivity', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true},
      {id: 'smooth', label: 'Smoothing', def: .7, min: 0, max: 1, unit: '%'},
      {id: 'release', label: 'Release', def: .08, min: .005, max: 1, curve: 'log', unit: 's'},
      {id: 'tail', label: 'Tail', def: .05, min: 0, max: 1, unit: 's', none: 'None'},
      {id: 'low', label: 'From', def: LOW, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'},
      {id: 'high', label: 'Up to', def: HIGH, min: LOW, max: HIGH, curve: 'log', unit: 'Hz'},
      {id: 'output', label: 'Output', def: 0, min: -24, max: 24, unit: 'dB', bipolar: true},
      {id: 'detail', label: 'Detail', def: 'fine', options: [['fine', 'Fine'], ['fast', 'Fast']], fixed: true},
      ...point(1, 200), ...point(2, 1200), ...point(3, 6000)
    ];
    learned = null;    // see debleed-learn.js
    learnedKey = '';   // the track it was learned from
    listening = '';    // '', 'taken', or 'point1' to 'point3': what is taken away, all of it or around one point. Only for listening, so it is not saved, like `aside`
    aside = false;     // the sound goes past it, to compare
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; }, both = n => DAW.stereo(n), rate = ctx.sampleRate;
      both(this.body);
      this.pre = Math.round(L.EARLY * rate) / rate;
      this.raw = both(gain(1)); // as it came in, and as late as it goes out
      this.past = new DAW.Wire(ctx, this.raw);
      this.input.disconnect(this.dry); this.raw.connect(this.dry);
      this.waits = both(ctx.createDelay(.1)); this.waits.delayTime.value = this.pre;
      this.meet = both(gain(1)); this.body.connect(this.waits).connect(this.meet);
      this.fir = new DAW.Fir(ctx, 8192 * (rate > 64000 ? 2 : 1));
      this.less = gain(0); this.keyIn.connect(this.fir.input); this.fir.output.connect(this.less).connect(this.meet);
      this.other = both(ctx.createDelay(1)); this.other.delayTime.value = this.pre; this.keyIn.connect(this.other);
      this.level = both(gain(1)); this.voice = gain(1); this.level.connect(this.voice).connect(this.wet);
      this.set_ = this.steady().map(v => { const c = ctx.createConstantSource(); c.offset.value = c.offset.aimed = v; c.start(); return c; });
      // what is taken away, for listening
      this.taken = gain(1); this.away = gain(-1); this.raw.connect(this.taken); this.near = [0, 1].map(() => { const f = ctx.createBiquadFilter(); f.type = 'bandpass'; return f; });
      this.probe = both(gain(0)); this.probeWire = new DAW.Wire(ctx, this.probe); this.near[0].connect(this.near[1]);
      const look = {fftSize: 4096, smoothingTimeConstant: .75};
      this.looks = {own: this.glass(look, () => [this.raw]), other: this.glass(look, () => [this.other]), out: this.glass(look, () => [this.ducked], true)};
      if (DAW.ducker.state(ctx) === null) DAW.ducker.load(ctx).then(() => { if (!this.gone) { this.build(); this.apply(); this.settle(); } });
      else this.build();
      this.usePreset(this.constructor.presets[0]);
    }
    /* The settings that go along with the sound, in the order debleed-core.js wants them. */
    steady() { const p = this.params; return [p.duck, p.sense, p.smooth, p.release, p.tail, p.cancel, Math.min(p.low, p.high), Math.max(p.low, p.high), ...[1, 2, 3].flatMap(n => [p['freq' + n], p['amount' + n], p['width' + n]])]; }
    /* Makes the second step. Again when Detail changes, since that is another way of working. */
    build() {
      const {ctx, params: p} = this, old = this.unit, own = ctx.createChannelSplitter(2), far = ctx.createChannelSplitter(2), join = ctx.createChannelMerger(DAW.ducker.CHANNELS), fade = ctx.createGain(), profile = this.profile();
      const unit = this.unit = {detail: p.detail, join, own, far, fade, told: JSON.stringify(profile), ...DAW.ducker.node(ctx, p.detail === 'fast', profile)};
      this.ducked ??= DAW.stereo(ctx.createGain());
      for (const c of [0, 1]) { own.connect(join, c, c); far.connect(join, c, c + 2); }
      this.meet.connect(own); this.other.connect(far);
      this.set_.forEach((s, i) => s.connect(join, 0, i + 4));
      join.connect(unit.node); unit.node.connect(fade).connect(this.ducked);
      if (!old) { this.ducked.connect(this.level); this.ducked.connect(this.away); this.looks.out.move(); return; }
      const t = DAW.now(ctx), at = t + this.latency + .05;
      fade.gain.value = 0; fade.gain.setValueAtTime(0, at); fade.gain.linearRampToValueAtTime(1, at + .03);
      old.fade.gain.setValueAtTime(1, at); old.fade.gain.linearRampToValueAtTime(0, at + .03);
      DAW.after(ctx, this.latency + .2, () => this.drop(old));
    }
    drop(u) { u.stop(); this.meet.disconnect(u.own); this.other.disconnect(u.far); this.set_.forEach(s => s.disconnect(u.join)); u.fade.disconnect(); }

    /* Whether it knows how the track it listens to arrives here. */
    get ready() { return !!this.learned && !!this.key && this.learnedKey === this.key; }
    get latency() { return this.key ? this.pre + DAW.ducker.latency(this.ctx) : 0; }
    get sooner() { return this.latency; }
    get active() { const p = this.params; return this.on && !!this.unit && !!this.keyNode && this.ready && (p.cancel > 0 || p.duck > 0 || p.output !== 0 || !!this.listening); }
    get engaged() { return this.moved ? (this.on || this.moved.has('on')) && this.ready : this.active; }
    get using() { return this.moved ? this.on && !!this.unit && !!this.keyNode && this.ready : this.active; }
    get levels() { return this.used && !this.aside ? [0, 1] : [1, 0]; }
    get tail() { return .1 + this.latency * 2; }
    get warmth() { return .2 + this.latency; }
    get widens() { return this.engaged; }
    get heft() { return this.ready ? this.learned.refs * this.learned.sides : ''; }
    keyed() { this.settle(); }
    settle() { this.apply(); super.settle(); }
    uses(id) { const n = +id.at(-1); return !n || this.params['amount' + n] !== 0 || !!this.moved?.has('amount' + n); }

    // ---------- what was learned
    /* The filter as Length and the range leave it: {pre, sides, reach}. `reach` is how much of it is left. */
    get filter() {
      const {params: p, ctx, learned} = this, rate = ctx.sampleRate, sought = [p.length, p.low, p.high].join();
      if (!this.ready || !learned.high) return null;
      if (this.whole?.of !== learned) this.whole = {of: learned, ...L.filters(learned, rate)};
      if (this.whole.sought === sought) return this.whole.cut;
      const {pre, taps, sides} = this.whole, mid = pre + learned.arrive * rate, ahead = Math.max(.0005, p.length / 4) * rate, end = p.length * rate, ease = EASE * rate + p.length * rate * .15, bands = this.low > LOW || this.high < HIGH;
      let all = 0, kept = 0;
      const cut = sides.map(list => list.map(f => {
        const out = new Float32Array(taps);
        for (let i = 0; i < taps; i++) { const x = i - mid, u = x < 0 ? clamp((x + ahead + ease) / ease, 0, 1) : clamp((end + ease - x) / ease, 0, 1), v = f[i] * (.5 - .5 * Math.cos(Math.PI * u)); all += f[i] ** 2; kept += v * v; out[i] = v; }
        return bands ? this.within(out) : out;
      }));
      this.whole.sought = sought;
      return this.whole.cut = {pre, sides: cut, reach: all ? kept / all : 0};
    }
    get low() { return Math.min(this.params.low, this.params.high); }
    get high() { return Math.max(this.params.low, this.params.high); }
    /* Only the frequencies between From and Up to, without moving them in time. */
    within(f) {
      const n = f.length * 2, re = new Float32Array(n), im = new Float32Array(n), {low, high} = this, {sampleRate} = this.ctx;
      re.set(f); DAW.fft(re, im);
      for (let k = 0; k < n; k++) { const hz = Math.max(.5, Math.min(k, n - k)) * sampleRate / n, g = (low <= LOW ? 1 : 1 / (1 + (low / hz) ** 12)) * (high >= HIGH ? 1 : 1 / (1 + (hz / high) ** 12)) / n; re[k] *= g; im[k] *= -g; }
      DAW.fft(re, im);
      return re.slice(0, f.length);
    }
    profile() { return this.ready ? {first: this.learned.first, left: this.learned.left, reach: +(this.filter?.reach ?? 0).toFixed(4)} : null; }
    /* How loud the bleed is beside the other track at a frequency, in decibels: `first` as it comes in, and `now` with what Cancel leaves of it, Sensitivity and the points on top. `now` is null outside the range. */
    expected(f) {
      if (!this.ready) return {first: -120, now: null};
      const {params: p, learned: d} = this, at = clamp(Math.log2(f / L.FIRST) * L.STEPS, 0, L.BANDS - 1.001), i = at | 0, u = at - i, first = d.first[i] * (1 - u) + d.first[i + 1] * u, left = d.left[i] * (1 - u) + d.left[i + 1] * u;
      if (f < this.low || f > this.high) return {first, now: null};
      const part = (1 - (1 - p.cancel) ** 2) * (this.filter?.reach ?? 0), a = 10 ** (first / 10);
      return {first, now: 10 * Math.log10(Math.max(1e-12, a - (a - 10 ** (left / 10)) * part)) + this.shape(f)};
    }
    /* Sensitivity and the points at a frequency, in decibels. */
    shape(f) { const p = this.params; return p.sense + this.constructor.POINTS.reduce((s, n) => { const x = Math.log2(f / p['freq' + n]) / p['width' + n]; return s + p['amount' + n] * Math.exp(-2.77 * x * x); }, 0); }

    apply() {
      if (!this.looks) return; // still being made
      const {ctx, params: p, ready} = this;
      this.past.set(this.input, this.latency);
      if (this.unit && this.unit.detail !== p.detail) this.build();
      const {filter} = this, id = filter ? this.whole.sought : '';
      if (filter && (this.bent !== id || this.bentOf !== this.learned)) {
        const [a, b = a] = filter.sides;
        this.fir.change(() => a.length > 1 ? [a[0], b[0], a[1], b[1]] : a === b ? [a[0]] : [a[0], b[0]]);
        this.bent = id; this.bentOf = this.learned;
      }
      this.aim(this.less.gain, filter ? -p.cancel : 0);
      const wait = Math.round((this.pre + (ready ? this.learned.arrive : 0)) * ctx.sampleRate) / ctx.sampleRate;
      if (this.other.delayTime.value !== wait) DAW.put(ctx, this.other.delayTime, wait);
      this.steady().forEach((v, i) => { const {offset} = this.set_[i]; if (offset.aimed !== v) this.aim(offset, v); });
      this.aim(this.level.gain, lin(p.output));
      if (this.unit) { const profile = this.profile(), told = JSON.stringify(profile); if (told !== this.unit.told) { this.unit.told = told; if (DAW.now(ctx) - this.born < .05) { const old = this.unit; this.unit = null; this.drop(old); this.looks.out.part?.(); this.ducked.disconnect(); this.ducked = null; this.build(); } else this.unit.tell(profile); } }
      this.tune();
    }
    tune() { const n = +this.listening.at(-1); if (n) for (const f of this.near) { this.aim(f.frequency, this.params['freq' + n]); this.aim(f.Q, 1.2 / this.params['width' + n]); } }
    /* Sets several settings as one change. */
    change(changes) { const was = {...this.params}; Object.assign(this.params, changes); this.preset = ''; this.settle(); this.turned(was); }
    /* For measuring what it costs (see load.js): it listens to itself. */
    trial() { this.setKeyNode(this.input); }

    /* Plays only what is taken away: 'taken' for all of it, 'point1' to 'point3' for what is around that point, '' to stop. */
    listen(what) {
      const was = this.listening, from = !what ? null : what === 'taken' ? this.taken : this.near[1];
      this.listening = what;
      clearTimeout(this.quiet);
      this.tune();
      if (!was && what) { this.away.connect(this.taken); this.taken.connect(this.near[0]); this.probe.connect(this.output); }
      if (from) this.probeWire.set(from);
      else if (was) this.quiet = setTimeout(() => { this.probeWire.set(null); this.probe.disconnect(); this.taken.disconnect(); this.away.disconnect(); }, 300);
      this.aim(this.probe.gain, what ? 1 : 0);
      this.aim(this.voice.gain, what ? 0 : 1);
      this.settle();
    }
    /* Lets the sound past it to compare, or through it again. Both ways are equally late. */
    compare(aside) { if (aside === this.aside) return; this.aside = aside; this.blend(); }

    /* Listens to both tracks, faster than they play and without a sound, and learns how the other arrives here: from the loop when `loop` is its [from, to], otherwise from the first two minutes in which this track plays.
       Resolves what it learned, or null when the other track is silent. `project` is the one it belongs to. */
    async learn(project, {loop = null, progress = () => {}, stopped = () => false} = {}) {
      const {engine} = project, mine = engine.chains.find(c => c.effects.includes(this)), host = c => c?.host ?? c, all = project.toJSON(), {key} = this;
      const cast = new Set([host(mine), host(engine.strip(key))]);
      for (const c of cast) for (const e of [c, ...c.kit ?? []].flatMap(x => x.effects)) for (const id of [e.key, ...e.hears]) { const s = host(engine.strip(id)); if (s) cast.add(s); }
      const alone = [...cast].every(c => engine.channels.includes(c)), touch = d => { const chains = [...d.channels, ...d.channels.flatMap(c => c.sources?.drums?.pads ?? []), ...d.buses, d.master]; for (const c of chains) for (const e of c.effects ?? []) if (e.type === 'debleed') delete e.learned; for (const c of [...d.channels, ...d.buses]) { c.strip.mute = false; c.strip.solo = false; } return d; };
      const only = touch(alone ? structuredClone({version: DAW.Project.VERSION, bpm: project.bpm, meter: project.meter.list, buses: [], master: {effects: []}, channels: [...cast].map(c => ({...DAW.DrumWays.without(project.channelJSON(c)), to: '', strip: {...c.strip}, lanes: c.lanes.filter(l => /^(snd|fx)\./.test(l.id))}))}) : all);
      const clips = c => [...c?.clips ?? [], ...c?.frozen ?? []].filter(k => !k.mute), spans = clips(host(mine)).length ? clips(host(mine)) : clips(host(engine.strip(key)));
      const first = Math.max(0, Math.min(project.end, ...spans.map(k => k.start))), last = Math.max(first, ...spans.map(k => k.start + k.length));
      const [from, to] = loop ?? [first, Math.min(last || project.end, first + LONGEST)];
      if (!(to - from > .5)) return null;
      const {parts} = await DAW.renderProbe({end: project.end, pool: project.pool, toJSON: () => only}, {from, to: Math.min(to, from + LONGEST), rate: this.ctx.sampleRate, volume: 1, probe: this.id, stopped, progress: x => progress(x * .5)});
      const [own, other] = parts.map(p => [p.left, p.right]);
      return L.learn({own, other, rate: this.ctx.sampleRate}, {progress: x => progress(.5 + x * .5), stopped});
    }
    /* Works with what was learned from now on, or with null forgets it. */
    know(learned) { this.learned = learned; this.learnedKey = learned ? this.key : ''; this.settle(); }

    toJSON() { return {...super.toJSON(), ...this.ready && {learned: this.learned}}; }
    fromJSON(d) {
      const same = d.learned && this.learned?.data === d.learned.data && JSON.stringify(this.learned) === JSON.stringify(d.learned);
      if (!same) this.learned = d.key ? L.valid(d.learned) : null;
      this.learnedKey = this.learned ? String(d.key ?? '') : '';
      super.fromJSON(d);
    }
    dispose() { super.dispose(); this.gone = true; clearTimeout(this.quiet); this.fir.dispose(); this.unit?.stop(); this.probeWire.set(null); for (const s of this.set_) s.stop(); }
  }
  const group = (name, list) => list.map(p => [...p, name]);
  Debleed.presets = [
    ['Balanced', {}],
    ...group('Voice', [
      ['Vocal mic and room mic', {length: .15, duck: 14, smooth: .85, release: .15, tail: .15}],
      ['Two singers in one room', {length: .1, duck: 10, release: .12, tail: .1}],
      ['Podcast, two people', {length: .06, duck: 18, smooth: .8, release: .2, tail: .12}],
      ['Singer with a guitar', {length: .05, duck: 8, sense: -2, release: .12}],
      ['Headphone bleed', {length: .02, duck: 12, sense: 2, release: .1, low: 200, amount3: 4, freq3: 5000, width3: 2}],
      ['Click in the vocal', {length: .02, duck: 24, sense: 4, smooth: .4, release: .03, tail: .03, low: 300, detail: 'fast'}],
      ['Stage monitors', {length: .06, duck: 9, sense: -1, release: .12, tail: .08}]
    ]),
    ...group('Drums', [
      ['Snare without the overheads', {length: .04, duck: 14, smooth: .5, release: .06, tail: .04, detail: 'fast'}],
      ['Snare without the hi-hat', {length: .02, duck: 18, sense: 2, smooth: .5, release: .05, tail: .03, low: 1500, amount3: 5, freq3: 9000, width3: 2, detail: 'fast'}],
      ['Kick without the rest', {length: .03, duck: 20, sense: 2, smooth: .5, release: .08, tail: .05, low: 150, detail: 'fast'}],
      ['Toms without the cymbals', {length: .03, duck: 18, sense: 3, smooth: .6, release: .15, tail: .08, low: 400, detail: 'fast'}],
      ['Overheads without the snare', {length: .06, duck: 5, sense: -3, smooth: .6, release: .05, detail: 'fast'}],
      ['Room mic without the kick', {length: .15, duck: 8, sense: -2, smooth: .7, release: .1, tail: .1, high: 250}]
    ]),
    ...group('Instruments', [
      ['Guitar mic without the voice', {length: .06, duck: 9, sense: -1, release: .12, tail: .06}],
      ['Piano without the voice', {length: .1, duck: 8, sense: -2, smooth: .85, release: .2, tail: .1}],
      ['Amp without the drums', {length: .08, duck: 12, sense: 1, smooth: .6, release: .08, tail: .06, detail: 'fast'}],
      ['Strings without the brass', {length: .15, duck: 8, sense: -2, smooth: .9, release: .25, tail: .2}]
    ]),
    ...group('One step only', [
      ['Cancel only, most natural', {length: .1, duck: 0}],
      ['Cancel the direct sound only', {length: .006, duck: 0}],
      ['Duck only, mics that moved', {cancel: 0, duck: 14, smooth: .8, release: .12, tail: .1}],
      ['Everything out', {length: .15, duck: MOST, sense: 4, smooth: .8, release: .1, tail: .15}]
    ])
  ];
  DAW.registerEffect(Debleed);
}
