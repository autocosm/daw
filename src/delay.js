'use strict';
/* Delay: echoes in five arrangements. Its editor is in delay-view.js.

   - echo: every repeat in the middle, or as wide as the sound is
   - pingpong: the repeats change sides
   - dual: the left and the right side have a time each
   - slap: one short repeat
   - steps: up to 16 steps in a row, each with its own level and pan. Feedback repeats the whole pattern

   Every repeat passes the filters and the warmth once more, so the third echo is three times as filtered as the first.

   A loop of audio nodes runs `DAW.loopLag()` samples late, so the delay in a loop is that much shorter. What is heard is taken
   from a second delay outside the loop, which keeps every echo on the sample it belongs to.

   Changes that need other nodes, or that would bend the pitch of every echo at once, such as another note length, start a new
   part. The old one gets no more sound and rings out. */
{
  const {clamp} = DAW, FLAT = 20 * Math.log10(Math.SQRT1_2), STEPS = 16, WOW = .7; // Hz
  const STEP_PANS = Array.from({length: STEPS}, (_, i) => 'pan' + (i + 1));
  const NOTES = [['1/32', .125], ['1/16 trip', 1 / 6], ['1/16', .25], ['1/8 trip', 1 / 3], ['1/16 dot', .375], ['1/8', .5], ['1/4 trip', 2 / 3], ['1/8 dot', .75], ['1/4', 1], ['1/2 trip', 4 / 3], ['1/4 dot', 1.5], ['1/2', 2], ['1/2 dot', 3], ['1/1', 4]]; // name, quarter notes
  const names = NOTES.map(n => n[0]), N = name => names.indexOf(name), SHORT = N('1/4') + 1; // a step is a quarter note at most
  const BEND = Float32Array.from({length: 8193}, (_, i) => Math.tanh(8 * (i / 4096 - 1)));
  const free = p => p.sync === 'free', kind = (...k) => p => k.includes(p.mode), all = (...tests) => p => tests.every(t => t(p)), tempo = p => p.sync === 'tempo';
  const note = (id, label, def, when, list = names) => ({id, label, def: N(def), min: 0, max: list.length - 1, step: 1, names: list, when: all(tempo, when)});
  const seconds = (id, label, def, max, when) => ({id, label, def, min: .02, max, curve: 'log', unit: 's', when: all(free, when)});
  const left = p => p.mode === 'dual' ? 'Left' : 'Time'; // what the knob is called
  const FIRST = [0, 0, 1, 0, 0, .8, 0, .65, 0, 0, .5, 0, 0, .4, 0, .3], SIDES = [0, 0, -.6, 0, 0, .6, 0, 0, 0, 0, -.6, 0, 0, .6, 0, 0];
  /* A pattern for a preset: how loud each step is, and where it plays, from -1 to 1. */
  const pattern = (levels, pans = []) => ({mode: 'steps', steps: levels.length, ...Object.fromEntries(Array.from({length: STEPS}, (_, i) => [['level' + (i + 1), levels[i] ?? 0], ['pan' + (i + 1), pans[i] ?? 0]]).flat())});

  DAW.registerEffect(class Delay extends DAW.ParamEffect {
    static type = 'delay';
    static label = 'Delay';
    static NOTES = NOTES;
    static STEPS = STEPS;
    static schema = [
      {id: 'mode', label: 'Kind', def: 'echo', options: [['echo', 'Echo'], ['pingpong', 'Ping-pong'], ['dual', 'Left/right'], ['slap', 'Slapback'], ['steps', 'Steps']]},
      {id: 'sync', label: 'Time', def: 'tempo', options: [['tempo', 'Tempo'], ['free', 'Free']], when: p => p.mode !== 'slap'},
      {...note('note', 'Time', '1/8 dot', kind('echo', 'pingpong', 'dual')), called: left}, {...seconds('time', 'Time', .35, 2, kind('echo', 'pingpong', 'dual')), called: left},
      note('noteR', 'Right', '1/4', kind('dual')), seconds('timeR', 'Right', .5, 2, kind('dual')),
      {id: 'slap', label: 'Time', def: .11, min: .03, max: .22, unit: 's', when: kind('slap')},
      note('step', 'Each step', '1/16', kind('steps'), names.slice(0, SHORT)), seconds('stepTime', 'Each step', .125, .5, kind('steps')),
      {id: 'steps', label: 'Steps', def: 16, min: 2, max: STEPS, step: 1, when: kind('steps')},
      {id: 'feedback', label: 'Feedback', def: .35, min: 0, max: .95, unit: '%', when: p => p.mode !== 'slap'},
      {id: 'width', label: 'Width', def: 1, min: -1, max: 1, unit: '%', bipolar: true, when: kind('pingpong', 'dual')}, // below zero, the sides change places
      {id: 'lowCut', label: 'Low cut', def: 150, min: 20, max: 2000, curve: 'log', unit: 'Hz'},
      {id: 'highCut', label: 'High cut', def: 6000, min: 500, max: 20000, curve: 'log', unit: 'Hz'},
      {id: 'warmth', label: 'Warmth', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'wobble', label: 'Wobble', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'duck', label: 'Duck', def: 0, min: 0, max: 1, unit: '%'}, // echoes step back while the sound itself plays
      {id: 'mix', label: 'Mix', def: .25, min: 0, max: 1, unit: '%'},
      ...Array.from({length: STEPS}, (_, i) => [
        {id: 'level' + (i + 1), label: `Step ${i + 1} level`, def: FIRST[i], min: 0, max: 1, unit: '%', hidden: true},
        {id: 'pan' + (i + 1), label: `Step ${i + 1} pan`, def: SIDES[i], min: -1, max: 1, unit: 'pan', hidden: true}]).flat()
    ];
    static presets = [
      ['Dotted eighths', {}],
      ['Quarter notes', {note: N('1/4'), feedback: .4}],
      ['Vocal slapback', {mode: 'slap', slap: .11, highCut: 5000, mix: .2}],
      ['Rockabilly slapback', {mode: 'slap', slap: .135, highCut: 3800, warmth: .45, wobble: .2, mix: .38}],
      ['Doubled take', {mode: 'slap', slap: .035, lowCut: 200, highCut: 9000, mix: .3}],
      ['Ping-pong eighths', {mode: 'pingpong', note: N('1/8'), feedback: .5}],
      ['Slow ping-pong', {mode: 'pingpong', note: N('1/4 dot'), feedback: .55, lowCut: 250, highCut: 4500, mix: .3}],
      ['Two clocks', {mode: 'dual', note: N('1/4'), noteR: N('1/8 dot'), feedback: .4}],
      ['Tape echo', {sync: 'free', time: .38, feedback: .5, lowCut: 180, highCut: 3500, warmth: .5, wobble: .35, mix: .3}],
      ['Worn-out tape', {sync: 'free', time: .52, feedback: .62, lowCut: 350, highCut: 2200, warmth: .8, wobble: 1, mix: .35}],
      ['Dub', {note: N('1/4 dot'), feedback: .78, lowCut: 350, highCut: 2400, warmth: .65, wobble: .15, mix: .35}],
      ['Out of the vocal’s way', {note: N('1/4'), feedback: .45, lowCut: 250, highCut: 5000, duck: .85, mix: .4}],
      ['Far away', {mode: 'pingpong', note: N('1/2'), feedback: .7, lowCut: 300, highCut: 2800, mix: .35, wobble: .2, width: .7}],
      ['Three, three, two', pattern([0, 0, 1, 0, 0, .8, 0, .65, 0, 0, .5, 0, 0, .4, 0, .3], [0, 0, -.6, 0, 0, .6, 0, 0, 0, 0, -.6, 0, 0, .6, 0, 0])],
      ['Gallop', {...pattern([0, .7, 1, 0, 0, .5, .75, 0], [0, -.5, .5, 0, 0, -.5, .5, 0]), feedback: .45}],
      ['Across the room', {...pattern([1, .9, .8, .7, .6, .5, .4, .3], [-1, -.7, -.4, -.15, .15, .4, .7, 1]), feedback: .2}],
      ['Rising steps', {...pattern([.1, 0, .2, 0, .35, 0, .55, 0, .75, 0, 1], [-.8, 0, .8, 0, -.6, 0, .6, 0, -.3, 0, 0]), feedback: 0, mix: .35}],
      ['Stutter', {...pattern([1, 1, .9, .8, 0, 0, 0, 0]), step: N('1/32'), feedback: .3, highCut: 9000}]
    ];
    constructor(ctx) {
      super(ctx);
      this.clock = {beat: .5, t0: 0, pos: 0};
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit'; // a mono sound fills both sides
      this.through = this.gain(1); this.send = this.gain(0); this.back = this.gain(1);
      this.body.connect(this.through).connect(this.wet);
      this.back.connect(this.send).connect(this.wet); // `back` turns down for Duck
      this.old = [];
      this.look = this.glass({fftSize: 1024}, () => [this.input]);
      this.apply();
    }
    gain(v) { const g = this.ctx.createGain(); g.gain.value = v; return g; }
    whole(t) { const {sampleRate} = this.ctx; return Math.round(t * sampleRate) / sampleRate; } // between samples, treble would be lost at every repeat
    get active() { return this.on && this.params.mix > 0; }
    get meter() { return this.look.node; }
    get widens() { const p = this.params; return this.engaged && this.either(p.mode === 'pingpong' ? Math.abs(p.width) > .01 : p.mode === 'dual' ? Math.abs(p.width) > .01 : p.mode === 'steps' && this.taps.some(s => s.level > 0 && Math.abs(s.pan) > .01), 'mode', 'width', ...STEP_PANS); }
    /* The engine calls this when the tempo changes, when playback starts, and for a new effect. */
    follow(clock) {
      const moved = !this.placed || clock.t0 !== this.clock.t0 || clock.pos !== this.clock.pos, faster = clock.beat !== this.clock.beat;
      this.clock = clock;
      if (faster) this.apply();
      if (moved) for (const part of this.parts) part.sweep?.align(clock);
      this.placed = true;
    }
    woke() { for (const part of this.parts) part.sweep?.restart(this.clock); }
    get parts() { return [this.part, ...this.old]; }

    // ---------- what the settings come to
    /* Seconds between repeats: [left, right], or the length of a step twice. */
    get times() {
      const p = this.params, of = (n, t) => tempo(p) ? NOTES[Math.round(p[n])][1] * this.clock.beat : p[t];
      if (p.mode === 'slap') return [p.slap, p.slap];
      if (p.mode === 'steps') { const t = of('step', 'stepTime'); return [t, t]; }
      const t = of('note', 'time');
      return [t, p.mode === 'dual' ? of('noteR', 'timeR') : t];
    }
    get feedback() { return this.params.mode === 'slap' ? 0 : this.params.feedback; }
    /* The steps in use, as {level, pan}. */
    get taps() { const p = this.params; return Array.from({length: Math.round(p.steps)}, (_, i) => ({level: p['level' + (i + 1)], pan: p['pan' + (i + 1)]})); }
    /* How loud the plain sound and the echoes are: the plain stays full up to half way. */
    get levels_() { const m = this.params.mix; return [Math.min(1, 2 - 2 * m), Math.min(1, 2 * m)]; }
    /* A sound sent to one side: what reaches that side and the other, for a width from -1 to 1. */
    get sides() { const a = (1 + this.params.width) * Math.PI / 4; return [Math.sin(a), Math.max(0, Math.cos(a))]; }
    /* Every echo up to `until` seconds as {t, l, r, n}: when, how loud on each side for a sound that is the same on both, and how
       many times it has been through the filters. Before Mix, Duck and the filters themselves. */
    echoes(until, quiet = .004) {
      const p = this.params, g = this.feedback, [a, b] = this.times, [near, far] = this.sides, list = [];
      const add = (t, l, r, n, from) => { if (t <= until) list.push({t, l, r, n, ...from}); };
      if (p.mode === 'steps') {
        const taps = this.taps;
        for (let k = 0, level = 1; k * taps.length * a < until && level > quiet; k++, level *= g) taps.forEach((s, i) => { if (s.level > 0) { const x = (s.pan + 1) * Math.PI / 4; add((k * taps.length + i + 1) * a, Math.SQRT2 * Math.cos(x) * s.level * level, Math.SQRT2 * Math.sin(x) * s.level * level, k + 1, {step: i, round: k}); } });
        return list;
      }
      const train = (t, l, r, from) => { for (let n = 1, level = 1; n * t <= until && level > quiet; n++, level *= g) { const turn = p.mode === 'pingpong' && n % 2 === 0; add(n * t, (turn ? r : l) * level, (turn ? l : r) * level, n, from); } };
      if (p.mode === 'dual') { train(a, near, far, {train: 0}); train(b, far, near, {train: 1}); }
      else if (p.mode === 'pingpong') train(a, near * Math.SQRT2, far * Math.SQRT2);
      else train(a, 1, 1);
      return list.sort((x, y) => x.t - y.t);
    }
    /* What `n` passes through the filters do to a frequency, in decibels. */
    toneDb(f, n = 1) {
      const {lowCut, highCut} = this.params, a = (f / lowCut) ** 4, b = (f / highCut) ** 4;
      return n * 10 * Math.log10(Math.max(1e-12, a / (1 + a) / (1 + b)));
    }
    get tail() {
      const p = this.params, g = this.feedback, round = p.mode === 'steps' ? this.times[0] * Math.round(p.steps) : Math.max(...this.times);
      const own = round * (1 + (g > .001 ? Math.ceil(Math.log(1e-4) / Math.log(g)) : 0)) + .1 + 2 / p.lowCut;
      return Math.max(own, ...this.old.map(o => o.until - this.ctx.currentTime));
    }

    // ---------- sound
    apply() {
      if (!this.through) return;
      const p = this.params, [dry, wet] = this.levels_, steps = p.mode === 'steps', t = this.times;
      const most = 2 ** Math.ceil(Math.log2(Math.max(...t) * (steps ? p.steps : 1) + .02)); // the longest delay it has room for
      const plan = [steps ? 'steps' + Math.round(p.steps) : p.mode, most, p.wobble > 0, p.warmth > 0, ...tempo(p) && p.mode !== 'slap' ? steps ? [p.step] : [p.note, p.mode === 'dual' && p.noteR] : ['free']].join();
      this.aim(this.through.gain, dry); this.aim(this.send.gain, wet);
      this.duck();
      if (plan !== this.planned) {
        const old = this.part, tail = old && this.tail_, now = DAW.now(this.ctx);
        this.planned = plan;
        this.part = steps ? this.pattern(Math.round(p.steps), most) : this.pair(most);
        this.part.input.gain.value = old ? 0 : 1;
        this.body.connect(this.part.input);
        this.part.output.connect(this.back);
        if (old) {
          this.part.input.gain.setTargetAtTime(1, now, .004);
          this.leave(old, tail);
        }
        this.part.sweep?.align(this.clock);
      }
      this.part.set(p, (param, v, slow) => { if (this.part.done) DAW.aim(this.ctx, param, v, slow ? .06 : .012); else param.value = param.aimed = v; });
      this.part.done = true;
      this.tail_ = Math.min(20, this.tail);
    }
    /* The old part hears nothing more and rings out. More than two at once are cut short. */
    leave(part, tail) {
      const {ctx} = this, now = DAW.now(ctx);
      part.input.gain.cancelScheduledValues(now); part.input.gain.setTargetAtTime(0, now, .004);
      part.until = now + tail;
      this.old.push(part);
      DAW.after(ctx, .06, () => { if (part.input) this.body.disconnect(part.input); part.input = null; });
      part.timer = DAW.after(ctx, tail, () => this.scrap(part));
      for (const o of this.old.slice(0, -2)) if (!o.cut) { o.cut = true; o.output.gain.setTargetAtTime(0, now, .03); DAW.forget(o.timer); o.timer = DAW.after(ctx, .25, () => this.scrap(o)); }
    }
    scrap(part) {
      DAW.forget(part.timer);
      if (part.input) this.body.disconnect(part.input);
      part.input = null;
      part.output.disconnect();
      part.sweep?.dispose();
      this.old = this.old.filter(o => o !== part);
    }
    dispose() { super.dispose(); DAW.forget(this.deaf); for (const part of this.parts) this.scrap(part); this.drop(); }
    /* Turns the echoes down by how loud the sound going in is. */
    duck() {
      const {duck} = this.params, {ctx} = this;
      if (duck > 0 && !this.ear) {
        this.ear = new DAW.Follower(ctx);
        this.ear.set({threshold: -36, ratio: 6, knee: 12, attack: .01, release: .3});
        this.body.connect(this.ear.input);
        this.ear.output.connect(this.ducked = this.gain(0)).connect(this.back.gain);
      }
      if (!this.ear) return;
      this.aim(this.back.gain, 1 - duck); this.aim(this.ducked.gain, duck);
      DAW.forget(this.deaf);
      if (!duck && !this.moved?.has('duck')) this.deaf = DAW.after(ctx, .2, () => this.drop()); // listening costs work
    }
    drop() {
      if (!this.ear) return;
      this.body.disconnect(this.ear.input); this.ear.dispose(); this.ducked.disconnect(); this.ear = null;
    }
    /* The filters and the warmth, for one side or both. */
    stage(list) {
      const {ctx} = this, low = ctx.createBiquadFilter(), high = ctx.createBiquadFilter();
      low.type = 'highpass'; high.type = 'lowpass'; low.Q.value = high.Q.value = FLAT;
      low.connect(high);
      if (!(this.params.warmth > 0)) { list.push({low, high}); return {input: low, output: high}; }
      const drive = this.gain(0), bend = ctx.createWaveShaper(), level = this.gain(1);
      bend.curve = BEND;
      high.connect(drive).connect(bend).connect(level);
      list.push({low, high, drive, level});
      return {input: low, output: level};
    }
    tune(stages, p, to) {
      const k = .15 * 16 ** p.warmth; // the curve is tanh(k x) / k
      const jump = (param, v) => { if (this.part.done) DAW.put(this.ctx, param, v); else param.value = param.aimed = v; }; // these two undo each other, so they have to change on the same sample
      for (const s of stages) { to(s.low.frequency, p.lowCut); to(s.high.frequency, p.highCut); if (s.drive && s.k !== k) { s.k = k; jump(s.drive.gain, k / 8); jump(s.level.gain, 1 / k); } }
    }
    /* A loop: sound that comes to `sum` returns there `time` seconds later, once more through the filters. */
    loop(most, stages) {
      const sum = this.gain(1), late = this.ctx.createDelay(most), stage = this.stage(stages), again = this.gain(0);
      sum.connect(late).connect(stage.input);
      stage.output.connect(again).connect(sum);
      return {sum, late, again};
    }
    wow() { const sweep = new DAW.Sweep(this.ctx, WOW, this.output), taps = [sweep.tap(), sweep.tap(.15)], depths = taps.map(t => { const g = this.gain(0); t.output.connect(g); return g; }); return {sweep, depths}; }
    /* Two loops side by side. They carry left and right, or for ping-pong the sum and the difference of the sides: turning the
       difference over at each pass makes the sides change places, without a loop that runs through both. */
    pair(most) {
      const {ctx} = this, input = this.gain(1), output = this.gain(1), split = ctx.createChannelSplitter(2), merge = ctx.createChannelMerger(2), stages = [], sides = [], into = [], out = [];
      const {sweep, depths} = this.params.wobble > 0 ? this.wow() : {};
      input.connect(split); merge.connect(output);
      for (const i of [0, 1]) {
        const first = this.stage(stages), loop = this.loop(most, stages), heard = ctx.createDelay(most), start = this.gain(1);
        [0, 1].forEach(j => { const g = this.gain(0); split.connect(g, j); g.connect(start); into.push({g, i, j}); });
        start.connect(first.input); first.output.connect(loop.sum);
        loop.sum.connect(heard);
        depths?.[i].connect(heard.delayTime);
        [0, 1].forEach(j => { const g = this.gain(0); heard.connect(g); g.connect(merge, 0, j); out.push({g, i, j}); });
        sides.push({...loop, heard});
      }
      return {input, output, sweep, set: (p, to) => {
        const times = this.times, turn = p.mode === 'pingpong', [near, far] = p.mode === 'dual' ? this.sides : [1, 0], g = this.feedback, lag = DAW.loopLag() / ctx.sampleRate;
        this.tune(stages, p, to);
        for (const {g, i, j} of into) to(g.gain, turn ? .25 : i === j ? 1 : 0);
        const [a, b] = this.sides.map(x => x * Math.SQRT2);
        for (const {g, i, j} of out) to(g.gain, turn ? i ? (a - b) * (j ? -1 : 1) : a + b : i === j ? near : far);
        sides.forEach((s, i) => {
          const t = this.whole(times[i]);
          to(s.heard.delayTime, t, true); to(s.late.delayTime, t - lag, true);
          to(s.again.gain, turn && i ? -g : g);
        });
        for (const d of depths ?? []) to(d.gain, this.wow_);
      }};
    }
    /* A row of delays with a tap after each. The whole row repeats. */
    pattern(count, most) {
      const {ctx} = this, input = this.gain(1), mono = this.gain(1), output = this.gain(1), stages = [], first = this.stage(stages), loop = this.loop(most, stages), taps = [], each = most / count + .02;
      const {sweep, depths} = this.params.wobble > 0 ? this.wow() : {};
      mono.channelCount = 1; mono.channelCountMode = 'explicit';
      input.connect(mono).connect(first.input); first.output.connect(loop.sum);
      let from = loop.sum;
      for (let i = 0; i < count; i++) {
        const late = ctx.createDelay(each), level = this.gain(0), pan = ctx.createStereoPanner();
        from.connect(late).connect(level).connect(pan).connect(output);
        if (!i) depths?.[0].connect(late.delayTime); // one is enough, since the others come after it
        taps.push({late, level, pan});
        from = late;
      }
      return {input, output, sweep, set: (p, to) => {
        const t = this.whole(this.times[0]);
        this.tune(stages, p, to);
        to(loop.late.delayTime, t * count - DAW.loopLag() / ctx.sampleRate, true); to(loop.again.gain, this.feedback);
        this.taps.forEach((s, i) => { to(taps[i].late.delayTime, t, true); to(taps[i].level.gain, s.level * Math.SQRT2); to(taps[i].pan.pan, s.pan); });
        for (const d of depths ?? []) to(d.gain, this.wow_);
      }};
    }
    /* How far Wobble moves the echoes, in seconds: up to about 30 hundredths of a semitone out of tune. */
    get wow_() { return Math.min(this.params.wobble ** 1.5 * .004, Math.min(...this.times) / 2); }
  });
}
