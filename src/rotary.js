'use strict';
/* Rotary: a speaker cabinet with a horn that turns for the high notes and a drum that turns for the low ones, after the ones
   made for organs by Don Leslie. Its editor is in rotary-view.js.

   Two microphones stand around it. As the horn comes round it gets closer to one of them: the pitch rises a little, the sound gets louder and
   brighter, and then the same happens on the other side. The drum mostly changes how loud it is.

   Horn and drum have a motor each. The light horn is up to speed in a moment, the heavy drum takes several times as long. How far they have turned is
   worked out from the song's place, like the wave of a phaser (see modulation.js), also where Speed is automated. */
{
  const FLAT = 20 * Math.log10(Math.SQRT1_2), HEAVY = 4.2, COAST = 1.25; // how much longer the drum takes, and slowing down
  const REACH = {horn: .00055, drum: .0002}; // seconds of sound from the middle to the mouth of the horn, and of the drum
  const BEND = Float32Array.from({length: 4097}, (_, i) => { const x = 6 * (i / 2048 - 1), y = Math.tanh(x + .18) - Math.tanh(.18); return y; }); // a valve: a little rounder on one side

  /* A wave whose speed runs up and down like a motor's: `goal` is reached little by little, `tau` seconds for the first 63%. */
  class Rotor extends DAW.Sweep {
    at(t) { const {t: from, phase, hz, goal = hz, tau = 1} = this.mark, d = Math.max(0, t - from); return phase + goal * d + (hz - goal) * tau * (1 - Math.exp(-d / tau)); }
    speedAt(t) { const {t: from, hz, goal = hz, tau = 1} = this.mark; return goal + (hz - goal) * Math.exp(-Math.max(0, t - from) / tau); }
    /* At once with `tau` 0. */
    head(goal, tau) {
      const {ctx, mark} = this;
      if (goal === (mark.goal ?? mark.hz) && (tau || mark.hz === goal)) return;
      const t = Math.max(DAW.now(ctx), mark.t) + (ctx.ahead === undefined && ctx.state === 'running' ? .02 : 0), hz = tau ? this.speedAt(t) : goal;
      this.run({t, phase: this.at(t), hz, goal, tau: tau || 1});
    }
    run(mark) {
      const {t, hz, goal, tau} = this.mark = mark;
      for (const w of this.waves) { if (this.ctx.ahead === undefined) w.frequency.cancelScheduledValues(t); w.frequency.setValueAtTime(hz, t); if (goal !== hz) w.frequency.setTargetAtTime(goal, t, tau); }
    }
    /* `state` is how far it has turned and how fast it goes when the song is there; without it, it has gone at its speed all along. */
    settle({t0, pos}, state) {
      const {mark} = this, from = Math.max(t0, mark.t), goal = state?.goal ?? mark.goal ?? mark.hz;
      if (state && (state.goal !== (mark.goal ?? mark.hz) || Math.abs(state.hz - this.speedAt(from)) > 1e-3)) this.run({...state, t: from, phase: this.at(from)});
      this.shift = (state ? state.turns : goal * pos) + goal * (from - t0) - this.at(from);
      for (const tap of this.taps) tap.set();
    }
    tap(offset = 0) { // only a sine
      const {ctx} = this, gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; }, mix = [gain(0), gain(0)], output = gain(1), join = () => mix.forEach((g, i) => this.waves[i].connect(g));
      join();
      for (const g of mix) g.connect(output);
      let first = true;
      const put = (param, v) => { if (first) param.value = param.aimed = v; else DAW.aim(ctx, param, v, .008); };
      const tap = {output, offset, join, set: () => { const a = (this.shift + tap.offset) % 1 * 2 * Math.PI; put(mix[0].gain, Math.cos(a)); put(mix[1].gain, Math.sin(a)); first = false; }, drop: () => {}};
      tap.set();
      this.taps.add(tap);
      return tap;
    }
  }

  DAW.registerEffect(class Rotary extends DAW.ParamEffect {
    static type = 'rotary';
    static label = 'Rotary';
    static pace = ['speed', 'slow', 'fast', 'drum', 'rise']; // what decides how far it has turned, see Chain.setLanes
    static schema = [
      {id: 'speed', label: 'Speed', def: 'slow', options: [['slow', 'Slow'], ['fast', 'Fast'], ['stop', 'Stop']]},
      {id: 'slow', label: 'Slow', def: .8, min: .2, max: 3, curve: 'log', unit: 'Hz', digits: 2},
      {id: 'fast', label: 'Fast', def: 6.6, min: 3, max: 12, curve: 'log', unit: 'Hz', digits: 1},
      {id: 'rise', label: 'Speed-up', def: 1, min: .1, max: 6, curve: 'log', unit: 's'},
      {id: 'drum', label: 'Drum speed', short: 'Drum', def: .85, min: .4, max: 1.2, unit: '%'}, // against the horn's
      {id: 'split', label: 'Crossover', def: 800, min: 200, max: 3000, curve: 'log', unit: 'Hz'},
      {id: 'balance', label: 'Balance', def: 0, min: -1, max: 1, unit: '%', bipolar: true}, // to the right: more horn
      {id: 'depth', label: 'Pitch', def: .8, min: 0, max: 1.5, unit: '%'},
      {id: 'distance', label: 'Distance', def: .35, min: 0, max: 1, unit: '%'},
      {id: 'angle', label: 'Mic angle', def: 120, min: 0, max: 180, unit: '°'},
      {id: 'drive', label: 'Drive', def: .2, min: 0, max: 1, unit: '%'},
      {id: 'highCut', label: 'High cut', def: 7500, min: 1500, max: 18000, curve: 'log', unit: 'Hz'},
      {id: 'mix', label: 'Mix', def: 1, min: 0, max: 1, unit: '%'}
    ];
    static presets = [
      ['Slow organ', {}],
      ['Fast organ', {speed: 'fast'}],
      ['Gospel shout', {speed: 'fast', fast: 7.1, drive: .65, distance: .2, balance: .1}],
      ['Church, far away', {slow: .7, distance: .85, angle: 160, drive: 0, highCut: 5500}],
      ['Growling rock', {speed: 'fast', drive: .9, distance: .1, balance: -.1, highCut: 6000}],
      ['Slow guitar', {slow: .95, split: 600, depth: .7, drive: .15, mix: .75}],
      ['Vocal through the horn', {slow: 1.1, balance: .7, split: 500, distance: .3, drive: .35, mix: .7}],
      ['Electric piano', {speed: 'fast', fast: 5.4, depth: .55, distance: .55, drive: .05, mix: .7}],
      ['Drum only', {slow: 1.2, balance: -1, split: 1200, distance: .1, drive: .3}],
      ['Slow to start', {speed: 'fast', rise: 4, fast: 6.2, drum: .75}],
      ['Parked', {speed: 'stop', distance: .15, drive: .4}],
      ['A little movement', {slow: .6, depth: .4, distance: .8, drive: 0, mix: .35, highCut: 12000}]
    ];
    constructor(ctx) {
      super(ctx);
      this.clock = {beat: .5, t0: 0, pos: 0};
      const gain = v => this.gain(v), filter = (type, f, q = FLAT) => { const b = ctx.createBiquadFilter(); b.type = type; b.frequency.value = f; b.Q.value = q; return b; };
      this.through = gain(1); this.send = gain(0);
      this.body.connect(this.through).connect(this.wet);
      this.mono = gain(1); this.mono.channelCount = 1; this.mono.channelCountMode = 'explicit'; // it has one input, like the real one
      this.body.connect(this.mono);
      this.amp = gain(1); // between here and `after` stands the valve, when there is any drive
      this.still = filter('highpass', 22); // the valve is not even on both sides, which shifts the middle
      this.mono.connect(this.amp);
      this.lows = [filter('lowpass', 800), filter('lowpass', 800)]; this.highs = [filter('highpass', 800), filter('highpass', 800)];
      this.top = filter('lowpass', 7500);
      this.amp.connect(this.lows[0]).connect(this.lows[1]); this.amp.connect(this.highs[0]).connect(this.highs[1]).connect(this.top);
      const pace = this.goals(this.params);
      this.horn = new Rotor(ctx, pace.horn, this.output); this.bass = new Rotor(ctx, pace.drum, this.output);
      // the horn: channel 0 is the sound in front of it, channel 1 what still comes round from behind
      const both = ctx.createChannelMerger(2), behind = filter('lowpass', 1500, -3), join = ctx.createChannelMerger(2);
      this.top.connect(both, 0, 0); this.top.connect(behind).connect(both, 0, 1);
      this.hornLevel = gain(1); this.drumLevel = gain(1);
      this.hornLevel.channelCount = 2; this.hornLevel.channelCountMode = 'explicit'; this.hornLevel.channelInterpretation = 'discrete';
      both.connect(this.hornLevel); this.lows[1].connect(this.drumLevel);
      this.mics = [0, 1].map(side => {
        const horn = this.horn.tap(), drum = this.bass.tap(), out = gain(1), m = {horn, drum};
        const line = (from, tap, base, name) => { const d = ctx.createDelay(.02), g = gain(0); d.delayTime.value = base; d.channelInterpretation = 'discrete'; tap.output.connect(g).connect(d.delayTime); from.connect(d); m[name + 'Bend'] = g; return d; };
        const facing = (from, channel, tap, name) => { const g = gain(1), by = gain(0); if (channel === null) from.connect(g); else from.connect(g, channel); tap.output.connect(by).connect(g.gain); g.connect(out); m[name] = g; m[name + 'Move'] = by; };
        const near = ctx.createChannelSplitter(2), wall = ctx.createChannelSplitter(2);
        line(this.hornLevel, horn, .0015, 'horn').connect(near);
        facing(near, 0, horn, 'front'); facing(near, 1, horn, 'back');
        line(this.hornLevel, horn, side ? .0083 : .0061, 'wall').connect(wall); // thrown back by the other end of the room
        facing(wall, 1, horn, 'echo');
        facing(line(this.drumLevel, drum, .0015, 'drum'), null, drum, 'low');
        out.connect(join, 0, side);
        return m;
      });
      join.connect(this.send).connect(this.wet);
      this.look = this.glass({fftSize: 4096, smoothingTimeConstant: .75}, () => [this.amp]);
      this.apply();
    }
    gain(v) { const g = this.ctx.createGain(); g.gain.value = v; return g; }
    get active() { return this.on && this.params.mix > 0; }
    get widens() { return this.engaged && this.either(this.params.angle > .5, 'angle'); }
    get tail() { return .2; }

    // ---------- turning
    /* The speeds that horn and drum are heading for. Hertz. */
    goals(p) { const horn = Math.fround(p.speed === 'stop' ? 0 : p[p.speed]); return {horn, drum: Math.fround(horn * p.drum)}; }
    /* How long they take for the first 63% of the way: Speed-up is the time for 95% of it. */
    lag(p, from, to) { const horn = p.rise / 3 * (to < from ? COAST : 1); return {horn, drum: horn * HEAVY}; }
    speed(p) { return this.goals(p).horn; }
    /* How far both have turned, when their speed is automated, and how fast they go then: `walk` calls back with the settings after every step, see Lanes.walk. */
    travel(walk) {
      const now = {};
      walk((p, dt) => {
        const goals = this.goals(p);
        for (const k of ['horn', 'drum']) {
          const s = now[k] ??= {turns: 0, hz: goals[k], goal: goals[k], tau: 1};
          if (s.goal !== goals[k]) { s.tau = this.lag(p, s.hz, goals[k])[k]; s.goal = goals[k]; }
          const fade = Math.exp(-dt / s.tau);
          s.turns += s.goal * dt + (s.hz - s.goal) * s.tau * (1 - fade); s.hz = s.goal + (s.hz - s.goal) * fade;
        }
      });
      return now;
    }
    place(clock) { const state = this.turns?.(clock.pos); this.horn.settle(clock, state?.horn); this.bass.settle(clock, state?.drum); }
    follow(clock) {
      const moved = !this.placed || clock.t0 !== this.clock.t0 || clock.pos !== this.clock.pos;
      this.clock = clock; this.placed = true;
      if (moved) this.place(clock);
    }
    woke() {
      const t0 = DAW.now(this.ctx), pos = DAW.engines.get(this.ctx)?.songTime(t0), {horn, bass} = this;
      for (const r of [horn, bass]) { const {goal = r.mark.hz} = r.mark; r.dispose(); r.start(goal); for (const tap of r.taps) tap.join(); }
      this.place(pos > 0 ? {t0, pos} : this.clock);
    }
    /* What is being heard now: {horn, drum}, each {turn, hz}. A turn of 0 points away from the listener, between the two microphones at half. */
    get now() { const t = this.ctx.currentTime - (this.ctx.outputLatency || 0), of = r => ({turn: r.phase(t), hz: r.speedAt(t)}); return {horn: of(this.horn), drum: of(this.bass)}; }
    dispose() { super.dispose(); this.horn.dispose(); this.bass.dispose(); this.horn.idle.disconnect(); this.bass.idle.disconnect(); }

    // ---------- sound
    /* How much each part changes as it turns, by how close the microphones stand. */
    get contrast() { const d = this.params.distance; return {front: .92 - .55 * d, back: .5 - .3 * d, wall: .16 + .3 * d, low: .62 - .4 * d}; }
    apply() {
      if (!this.mics) return;
      const p = this.params, {ctx} = this, m = p.mix, goals = this.goals(p), c = this.contrast;
      const fresh = ctx.ahead === undefined && DAW.now(ctx) <= this.horn.mark.t; // nothing has been heard yet
      for (const [r, k] of [[this.horn, 'horn'], [this.bass, 'drum']]) r.head(goals[k], fresh ? 0 : this.lag(p, r.speedAt(DAW.now(ctx)), goals[k])[k]);
      if (fresh && this.placed) this.place(this.clock);
      this.aim(this.through.gain, Math.min(1, 2 - 2 * m)); // dry stays full up to half way
      this.aim(this.send.gain, Math.min(1, 2 * m));
      for (const f of [...this.lows, ...this.highs]) this.aim(f.frequency, p.split);
      this.aim(this.top.frequency, p.highCut);
      this.aim(this.hornLevel.gain, Math.min(1, 1 + p.balance)); this.aim(this.drumLevel.gain, Math.min(1, 1 - p.balance));
      this.heat(p.drive);
      this.mics.forEach((x, i) => {
        const turn = (i ? 1 : -1) * p.angle / 720; // each stands half the angle away from the middle
        for (const tap of [x.horn, x.drum]) if (tap.offset !== turn - .25) { tap.offset = turn - .25; tap.set(); } // the wave is at its top when the horn points here, at half a turn
        const put = (g, v) => this.aim(g.gain, v), even = v => 1 / Math.sqrt(1 + v * v / 2); // as loud on the whole, however much it changes
        const f = even(c.front) * .88;
        put(x.front, f); put(x.frontMove, f * c.front); put(x.back, f * .55); put(x.backMove, -f * .55 * c.back);
        put(x.echo, c.wall); put(x.echoMove, -c.wall * .8);
        const l = even(c.low) * .97; put(x.low, l); put(x.lowMove, l * c.low);
        put(x.hornBend, -REACH.horn * p.depth); put(x.wallBend, REACH.horn * p.depth); put(x.drumBend, -REACH.drum * p.depth);
      });
    }
    /* The valve amplifier. Without any drive it is left out. */
    heat(drive) {
      const {ctx} = this;
      if (drive > 0 && !this.valve) {
        const into = this.gain(0), bend = ctx.createWaveShaper(), back = this.gain(1), t = DAW.now(ctx);
        bend.curve = BEND;
        this.mono.disconnect(this.amp);
        this.mono.connect(into).connect(bend).connect(back).connect(this.still).connect(this.amp);
        this.valve = {into, back};
      }
      if (!this.valve) return;
      const k = .12 * 60 ** drive, slope = 1 - Math.tanh(.18) ** 2, up = (1 + k * .5) ** .5 / slope; // louder sounds are held back, so it is turned up a little less than it is driven
      const jump = (param, v) => { if (this.hot) DAW.put(ctx, param, v); else param.value = param.aimed = v; }; // these two undo each other
      if (this.k !== k) { this.k = k; jump(this.valve.into.gain, k / 6); jump(this.valve.back.gain, up / k); this.hot = true; }
    }
  });
}
