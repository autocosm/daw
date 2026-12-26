'use strict';
/* Width: how far the stereo sound spreads, set apart for up to four bands beside each other. Its editor is in width-view.js.

   Left and right become a middle, M = (L + R) / 2, and sides, S = (L − R) / 2. In each band the sides that go out are
     width × S  −  pan × M  +  spread × D
   where D is the middle made different from itself, by phase alone (Smooth) or a short delay (Delay). The middle always goes out as it came,
   and L + R is twice the middle. So a single speaker plays the same whatever is set here, and spread can make a mono sound wide without hollowing it out there.

   M and S travel as the two channels of one signal through a set of crossovers of 24 dB per octave, and D through another just like it. The parts of a crossover add up to an allpass
   filter, and each part goes through the ones of the crossovers it does not meet, so all bands stay in step. Bands that are not in use do what the last one does. */
{
  const MOST = 4, N = [1, 2, 3, 4], Q = Math.SQRT1_2, QdB = 20 * Math.log10(Q); // low and high cuts take theirs in decibels
  const TURNS = [210, 420, 780, 1400, 2500, 4300, 7200, 11500], DEEP = .8; // where Smooth turns the phase, and how loud 100% of Spread is against the middle
  const NEVER = 8; // hertz: Mono below at its lowest
  const band = n => [
    {id: 'width' + n, label: `Band ${n} width`, def: 1, min: 0, max: 2, unit: '%', hidden: true},
    {id: 'spread' + n, label: `Band ${n} spread`, def: 0, min: 0, max: 1, unit: '%', hidden: true},
    {id: 'pan' + n, label: `Band ${n} pan`, def: 0, min: -1, max: 1, unit: 'pan', hidden: true},
    {id: 'on' + n, label: `Band ${n}`, def: 'on', options: [['on', 'On'], ['off', 'Off']], hidden: true}
  ];
  const split = (n, def) => ({id: 'split' + n, label: `Border ${n}`, def, min: 30, max: 16000, curve: 'log', unit: 'Hz', hidden: true});

  DAW.registerEffect(class Width extends DAW.ParamEffect {
    static type = 'width';
    static label = 'Width';
    static MOST = MOST;
    static schema = [
      {id: 'bands', label: 'Bands', def: 3, options: N.map(n => [n, String(n)]), hidden: true},
      split(1, 150), split(2, 4000), split(3, 9000),
      ...N.flatMap(band),
      {id: 'all', label: 'All', def: 1, min: 0, max: 2, unit: '%'},
      {id: 'under', label: 'Mono below', def: 20, min: 20, max: 500, curve: 'log', unit: 'Hz', none: 'Off'},
      {id: 'style', label: 'Spread by', def: 'smooth', options: [['smooth', 'Smooth'], ['delay', 'Delay']]},
      {id: 'delay', label: 'Delay', def: .012, min: .001, max: .03, curve: 'log', unit: 's', when: p => p.style === 'delay'}
    ];
    static presets = [
      ['Neutral', {}],
      ['Gentle master', {width1: 0, split1: 120, width3: 1.15}, 'Master'],
      ['Wide master', {width1: 0, width2: 1.12, width3: 1.35}, 'Master'],
      ['Modern and wide', {bands: 4, split1: 110, split2: 600, split3: 5000, width1: 0, width2: .95, width3: 1.2, width4: 1.45, spread4: .1}, 'Master'],
      ['Open highs', {split2: 5000, width3: 1.4}, 'Master'],
      ['Firm center', {bands: 4, split1: 120, split2: 900, split3: 5000, width1: 0, width2: .8, width4: 1.2}, 'Master'],
      ['Mono lows', {bands: 1, under: 120}, 'Repair'],
      ['Safe for vinyl', {split1: 250, split2: 5000, width1: 0, width2: .95, width3: .85, under: 150}, 'Repair'],
      ['Safe for clubs', {split1: 200, width1: 0, width2: .9, under: 120}, 'Repair'],
      ['Calm the highs', {split2: 5000, width3: .65}, 'Repair'],
      ['Mix that is too wide', {width1: .3, width2: .75, width3: .7}, 'Repair'],
      ['Mono', {bands: 1, width1: 0}, 'Repair'],
      ['Mono sound, now stereo', {width2: 1, spread2: .45, spread3: .6}, 'Make it wide'],
      ['Doubled by a delay', {style: 'delay', delay: .016, split1: 200, spread2: .5, spread3: .5}, 'Make it wide'],
      ['Air around it', {split2: 6000, spread3: .5}, 'Make it wide'],
      ['Lead voice, a little wider', {split1: 250, split2: 5000, width1: 0, spread2: .1, spread3: .25}, 'Voice'],
      ['Backing voices to the sides', {split1: 250, width1: .3, width2: 1.6, width3: 1.8, spread2: .2, spread3: .3}, 'Voice'],
      ['Drums, wide cymbals', {split1: 200, split2: 5000, width1: 0, width3: 1.5}, 'Instruments'],
      ['Bass, wide on top', {split1: 200, split2: 1500, width1: 0, spread2: .15, spread3: .4, under: 150}, 'Instruments'],
      ['Guitar wall', {split1: 180, split2: 5000, width1: .4, width2: 1.5, width3: 1.3, spread2: .15}, 'Instruments'],
      ['Pad all around', {split1: 200, width1: .6, width2: 1.5, width3: 1.7, spread2: .25, spread3: .35}, 'Instruments'],
      ['Piano, not so wide', {split1: 200, width1: .2, width2: .65, width3: .75}, 'Instruments']
    ];
    /* As saved by project version 23, which had three ranges. */
    static update(d) {
      const p = d.params;
      if (!p || !('lowSplit' in p)) return [d];
      return [{...d, preset: d.preset === 'Neutral' ? 'Neutral' : '', params: {bands: 3, split1: p.lowSplit, split2: p.highSplit, width1: p.low, width2: p.mid, width3: p.high, all: p.all}}];
    }
    static renamed = {low: 'width1', mid: 'width2', high: 'width3', lowSplit: 'split1', highSplit: 'split2'}; // for its automation
    /* The limits of band n, from low to high, and the bands there are. */
    static ends(p, n) { const at = [1, 2, 3].slice(0, p.bands - 1).map(i => p['split' + i]).sort((a, b) => a - b); return [n > 1 ? at[n - 2] : 20, n < p.bands ? at[n - 1] : 20000]; }
    static has(p) { return N.slice(0, p.bands); }
    /* What band n does: {width, spread, pan}, with All in it. */
    static does(p, n) { return p['on' + n] === 'off' ? {width: 1, spread: 0, pan: 0} : {width: p['width' + n] * p.all, spread: p['spread' + n] * p.all, pan: p['pan' + n]}; }

    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; }, filter = (type, f) => { const b = ctx.createBiquadFilter(); b.type = type; b.Q.value = type === 'allpass' ? Q : QdB; b.frequency.value = b.frequency.aimed = f; return b; };
      const run = (from, ...list) => list.reduce((a, b) => (a.connect(b), b), from);
      this.body.channelCount = 2; this.body.channelCountMode = 'explicit';
      const middles = from => { // the middle and the sides of a sound
        const s = ctx.createChannelSplitter(2), out = [gain(.5), gain(.5)], turn = gain(-1);
        from.connect(s); s.connect(out[0], 0); s.connect(out[0], 1); s.connect(out[1], 0); s.connect(turn, 1); turn.connect(out[1]);
        return out;
      };
      const [middle, side] = middles(this.body), two = ctx.createChannelMerger(2), other = gain(1);
      // the middle, made different
      const thin = filter('highpass', 130);
      this.ways = {smooth: gain(1), delay: gain(0)}; this.late = ctx.createDelay(.05); this.late.delayTime.value = this.late.delayTime.aimed = this.params.delay;
      this.source = [middle, thin]; run(thin, ...TURNS.map(f => { const b = filter('allpass', f); b.Q.value = 1.1; return b; }), this.ways.smooth); run(thin, this.late, this.ways.delay);
      middle.connect(two, 0, 0); side.connect(two, 0, 1); this.ways.smooth.connect(other); this.ways.delay.connect(other);
      // the bands
      this.cuts = {1: [], 2: [], 3: []};
      const at = (type, n) => { const b = filter(type, this.params['split' + n]); this.cuts[n].push(b); return b; }, cut = (from, type, n) => run(from, at(type, n), at(type, n));
      const bands = from => { const over = cut(from, 'highpass', 1), above = cut(over, 'highpass', 2); return [run(cut(from, 'lowpass', 1), at('allpass', 2), at('allpass', 3)), run(cut(over, 'lowpass', 2), at('allpass', 3)), cut(above, 'lowpass', 3), cut(above, 'highpass', 3)]; };
      const mids = gain(1), sides = gain(1), spreads = bands(other); // these get no sound, and cost next to nothing, while nothing spreads
      this.parts = bands(two).map((part, i) => {
        const s = ctx.createChannelSplitter(2), g = {open: gain(1), width: gain(1), pan: gain(0), spread: gain(0)};
        part.connect(s); s.connect(g.open, 0); s.connect(g.width, 1); s.connect(g.pan, 0); spreads[i].connect(g.spread);
        g.open.connect(mids); for (const k of ['width', 'pan', 'spread']) g[k].connect(sides);
        return g;
      });
      this.low = [filter('allpass', NEVER), filter('highpass', NEVER), filter('highpass', NEVER)];
      const whole = run(mids, this.low[0]), wide = run(sides, this.low[1], this.low[2]), turned = gain(-1), join = ctx.createChannelMerger(2);
      wide.connect(turned);
      for (const c of [0, 1]) { whole.connect(join, 0, c); (c ? turned : wide).connect(join, 0, c); }
      join.connect(this.wet);
      // for the picture: what comes out
      const [m, s] = middles(this.output), ends = ctx.createChannelSplitter(2), lr = [gain(1), gain(1)];
      this.output.connect(ends); lr.forEach((g, i) => ends.connect(g, i));
      const fine = {fftSize: 8192, smoothingTimeConstant: .75};
      [this.middle, this.side, this.left, this.right] = [m, s, ...lr].map(g => this.glass(fine, () => [g]));
      this.mono = false;    // to hear what a single speaker makes of it, and
      this.listening = 0;   // to hear one band. Both are only for listening, and so not among the settings
      this.apply();
    }
    get active() { const p = this.params, C = Width; return this.on && (!!this.mono || !!this.listening || p.under > 20.5 || C.has(p).some(n => { const d = C.does(p, n); return Math.abs(d.width - 1) > 1e-6 || d.spread > 1e-6 || Math.abs(d.pan) > 1e-6; })); }
    /* Spread and pan make a mono sound stereo. */
    get widens() { const p = this.params; return this.engaged && !this.mono && this.either(Width.has(p).some(n => { const d = Width.does(p, n); return d.spread > 0 || d.pan !== 0; }), ...N.flatMap(n => ['spread' + n, 'pan' + n])); }
    get tail() { return .15; }
    hear(mono) { this.mono = mono; this.apply(); this.settle(); }
    /* Hear only band n; 0 returns to normal. */
    listen(n) { this.listening = n; this.apply(); this.settle(); }
    /* Several settings as one. */
    change(changes) { const was = {...this.params}; Object.assign(this.params, changes); this.preset = ''; this.apply(); this.settle(); this.turned(was); }
    /* The middle is only made different while a band spreads. */
    feed(on) {
      clearTimeout(this.starve);
      if (on && !this.feeding) { this.feeding = true; this.source[0].connect(this.source[1]); }
      else if (!on && this.feeding) this.starve = setTimeout(() => { this.feeding = false; this.source[0].disconnect(this.source[1]); }, 1000);
    }
    dispose() { clearTimeout(this.starve); super.dispose(); }
    apply() {
      if (!this.parts) return; // still being made
      const p = this.params, C = Width, to = (param, v) => { if (param.aimed !== v) this.aim(param, v); };
      this.parts.forEach((g, i) => {
        const n = Math.min(i + 1, p.bands), d = C.does(p, n), open = this.listening && this.listening !== n ? 0 : 1, wide = open && !this.mono ? 1 : 0;
        to(g.open.gain, open); to(g.width.gain, d.width * wide); to(g.pan.gain, -d.pan * wide); to(g.spread.gain, d.spread * DEEP * wide);
      });
      for (const n in this.cuts) { const f = +n < p.bands ? C.ends(p, +n)[1] : p['split' + n]; for (const b of this.cuts[n]) to(b.frequency, f); }
      this.feed(C.has(p).some(n => C.does(p, n).spread > 0) || !!this.moved && N.some(n => this.moved.has('spread' + n)));
      const under = p.under > 20.5 ? p.under : NEVER; for (const b of this.low) to(b.frequency, under);
      for (const k in this.ways) to(this.ways[k].gain, p.style === k ? 1 : 0);
      to(this.late.delayTime, p.delay);
    }
  });
}
