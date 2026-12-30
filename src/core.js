'use strict';
/* Core: the contract every sound source follows, plus channels and the engine.

   A source is anything with an `output` AudioNode that understands note messages.
   To add one, extend SoundSource, give it a static `type`, `label`, `schema` and
   `presets`, and call DAW.register(YourClass). The interface builds its controls
   from the schema. */
const DAW = window.DAW = {types: {}, FONT: 'Excon,"Helvetica Neue",Arial,sans-serif'}; // FONT is for canvases; styles.css has the same
{
  const NOTE = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
  DAW.clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
  DAW.gainOf = dB => dB <= -60 ? 0 : 10 ** (dB / 20); // of a fader, whose lowest place is off
  DAW.levelOf = gain => gain > .001 ? 20 * Math.log10(gain) : -60;
  DAW.mtof = n => 440 * 2 ** ((n - 69) / 12);
  DAW.noteName = n => NOTE[((n % 12) + 12) % 12] + (Math.floor(n / 12) - 1); // middle C (60) is C4
  /* A time in seconds, moved to a whole sample. A recording that starts between two samples is averaged by the browser,
     which takes away treble: up to 6 dB at 16 kHz. */
  DAW.whole = (t, rate) => Math.round(t * rate) / rate;
  DAW.register = C => { DAW.types[C.type] = C; };

  /* ---------- when a setting changes
     Either now, because somebody turns a knob, or a little ahead of time, when automation.js hands over what comes next. Then
     `ctx.ahead` is the clock time it is for, and `ctx.before` where the last change was. Code that sends settings to audio nodes
     must not read currentTime itself but use these, or automation would come too early, and an export would not sound like playback. */
  DAW.now = ctx => ctx.ahead ?? ctx.currentTime;
  /* Moves a param to `v`: at once and softly, or under automation in a straight line from the last change. With `keep`, what is
     already planned for the param stays, such as the slide to another note. */
  DAW.aim = (ctx, param, v, soft = .012, keep = false) => {
    const {ahead, before, currentTime: t} = ctx;
    if (ahead === undefined) {
      if (!keep && ctx.horizon > t) param.cancelScheduledValues(t); // what automation has handed over already
      param.setTargetAtTime(v, t, soft);
    } else if (param.aimed === v) return;
    else if (param.aimed === undefined) param.setTargetAtTime(v, ahead, soft);
    else {
      if (param.reached !== before) param.setValueAtTime(param.aimed, before);
      param.linearRampToValueAtTime(v, ahead);
      param.reached = ahead;
    }
    param.aimed = v;
  };
  /* Sets a param without a slope. */
  DAW.put = (ctx, param, v) => {
    if (param.aimed === v) return;
    if (ctx.ahead !== undefined) param.setValueAtTime(v, ctx.ahead);
    else { if (ctx.horizon > ctx.currentTime) param.cancelScheduledValues(ctx.currentTime); param.value = v; }
    param.aimed = v;
  };
  /* Runs `fn` some seconds after `now`. A render has no real time, so there it is run between two stretches of work (see export.js). */
  DAW.after = (ctx, seconds, fn) => {
    const live = !(ctx instanceof OfflineAudioContext), at = DAW.now(ctx) + seconds;
    if (live || (ctx.ahead === undefined && !ctx.currentTime)) return setTimeout(fn, (at - ctx.currentTime) * 1000);
    const job = {at, fn};
    (ctx.jobs ??= []).push(job);
    return job;
  };
  DAW.forget = job => { if (job?.fn) job.fn = () => {}; else clearTimeout(job); };
  /* For what cannot be planned, such as the curve of a WaveShaper: runs `fn` at once, or when its time comes. */
  DAW.at = (ctx, fn) => { if (ctx.ahead === undefined) fn(); else DAW.after(ctx, 0, fn); };

  /* A node that still holds sound when nothing comes in any more, such as a delay. The browser takes a silent input for a mono one, and
     would play the rest of a stereo sound in mono. */
  DAW.stereo = node => Object.assign(node, {channelCount: 2, channelCountMode: 'explicit'});

  /* A connection that can hold the sound back. The delay is only made when it is first needed. */
  DAW.Wire = class {
    constructor(ctx, to) { Object.assign(this, {ctx, to, from: null, delay: null}); }
    get into() { return this.delay ?? this.to; }
    set(from, seconds = 0) {
      if (seconds > 0 && !this.delay) {
        const {from: old, into} = this;
        this.delay = DAW.stereo(this.ctx.createDelay(LONGEST));
        this.delay.connect(this.to);
        old?.disconnect(into); old?.connect(this.delay);
      }
      if (this.delay) this.delay.delayTime.value = seconds;
      if (from === this.from) return;
      this.from?.disconnect(this.into); from?.connect(this.into);
      this.from = from;
    }
  };
  const LONGEST = 1; // seconds that a strip can be held back

  class SoundSource {
    static schema = [];
    static presets = [];
    static defaults() {
      return Object.fromEntries(this.schema.map(p => [p.id, p.def]));
    }
    constructor(ctx) {
      this.ctx = ctx;
      this.output = ctx.createGain();
      this.params = this.constructor.defaults();
      this.preset = '';
      this.held = new Map();   // note -> voice still held down
      this.voices = new Set(); // every voice still sounding, including release tails
      this.maxVoices = 24;
    }
    get(id) { return this.params[id]; }
    set(id, value) {
      const was = {...this.params};
      this.params[id] = value;
      this.apply(id);
      this.turned(was);
    }
    /* Tells who records automation what somebody has turned. `was` holds the settings from before, `part` says whose they are. */
    turned(was, part = '') { DAW.turned(this, Object.keys(was).filter(k => was[k] !== this.params[k]).map(k => [part + k, was[k]])); }
    loadPreset(preset) {
      this.panic();
      this.params = {...this.constructor.defaults(), ...preset.params};
      this.preset = preset.name;
      this.apply();
    }
    /* Push params into the audio graph. `id` is missing when everything changed. */
    apply(id) {
      if (!id || id === 'level') DAW.aim(this.ctx, this.output.gain, this.params.level ?? 1, .01);
    }
    /* Subclasses return {release(time), kill(time), onended}. */
    startVoice() { throw new Error('startVoice is not implemented'); }
    /* `how` is what a note on the timeline says beyond its pitch: {v, bend, vol}, see project.js.
       It is missing for a note played live. Notes that share a slot cut each other off. */
    slot(note, how) { return note; }
    /* Whether a note is a hit that rings by itself, so that starting halfway through it is silent. */
    struck(how) { return false; }

    /* A live note is placed a few milliseconds ahead, so its attack is never already in the past. */
    get soon() { return this.ctx.currentTime + .005; }
    noteOn(note, velocity = 100, time = this.soon, how) {
      this.wake?.(); // the channel may be resting, see Chain.sleep
      this.noteOff(note, time, how);
      const v = this.startVoice(note, velocity, time, how);
      if (!v) return;
      this.lean(v, time, how?.wheels);
      this.track(v);
      this.held.set(this.slot(note, how), v);
    }
    noteOff(note, time = this.soon, how) {
      const slot = this.slot(note, how), v = this.held.get(slot);
      if (!v) return;
      this.held.delete(slot);
      v.release(time);
    }
    track(v) {
      v.onended = () => { this.voices.delete(v); for (const f of v.follow ?? []) f(); };
      this.voices.add(v);
      while (this.voices.size > this.maxVoices) {
        const oldest = this.voices.values().next().value;
        oldest.kill(this.ctx.currentTime);
        this.voices.delete(oldest);
        for (const [n, x] of this.held) if (x === oldest) this.held.delete(n);
      }
    }
    /* ---------- the wheels of a keyboard
       `hands` has a node for each wheel, 'bend' in semitones and 'mod' from 0 to 1, made when it is first moved, that reaches every
       voice. What was recorded comes with each note, as `how.wheels`: {bend, mod}, curves of [seconds into the note, value].
       A voice says what bends it with `pitches`, a list of params in hundredths of a semitone. One that has a use of its own for the
       mod wheel sets `wheel`, a node to join it to. For all others, it is a vibrato. */
    steer(id, v) {
      const {ctx} = this, hands = this.hands ??= {};
      if (id === 'bend') { this.bent = Math.abs(v); for (const x of this.voices) x.bend?.(this.bent, this.soon); }
      if (!hands[id]) {
        if (!v) return;
        hands[id] = ctx.createConstantSource();
        hands[id].offset.value = 0;
        hands[id].start();
        for (const x of this.voices) this.lean(x, this.soon);
      }
      hands[id].offset.setTargetAtTime(v, ctx.currentTime, .006);
    }
    /* Joins a voice to the wheels, and has it follow what was recorded from time `t` on. */
    lean(v, t, wheels) {
      const {ctx, hands} = this, {pitches} = v, follow = v.follow ??= [], gain = x => { const g = ctx.createGain(); g.gain.value = x; return g; };
      if (!pitches?.length) return;
      v.bend?.(Math.max(this.bent ?? 0, ...(wheels?.bend ?? []).map(k => Math.abs(k[1]))), t);
      const own = (id, into) => { // a node that plays the recorded curve
        const c = ctx.createConstantSource();
        c.offset.value = 0;
        c.connect(into); c.start(t);
        follow.push(() => { c.stop(); c.disconnect(); });
        return (v.curves ??= {})[id] = c.offset;
      };
      for (const [id, scale] of [['bend', 100], ['mod', 50]]) {
        const curve = wheels?.[id], hand = hands?.[id], had = v.curves?.[id];
        if (!curve && !hand && !had) continue;
        let into = v.leans?.[id];
        if (!into) {
          into = (v.leans ??= {})[id] = id === 'mod' && v.wheel || gain(1);
          if (id === 'bend') { const cents = gain(scale); into.connect(cents); for (const p of pitches) cents.connect(p); }
          else if (!v.wheel) {
            const wave = ctx.createOscillator(), depth = gain(0), cents = gain(scale);
            wave.frequency.value = 5.4;
            into.connect(cents).connect(depth.gain);
            wave.connect(depth);
            for (const p of pitches) depth.connect(p);
            wave.start(t);
            follow.push(() => { wave.stop(); wave.disconnect(); });
          }
          if (hand) { hand.connect(into); follow.push(() => hand.disconnect(into)); }
        }
        if (had) { had.cancelScheduledValues(t); if (!curve) had.setTargetAtTime(0, t, .006); }
        if (curve) DAW.trace(had ?? own(id, into), curve, t);
      }
    }
    /* Lets go of the recorded curves of a wheel that somebody moves now. */
    unlean(id) { for (const v of this.voices) { const p = v.curves?.[id]; if (p) { p.cancelScheduledValues(this.ctx.currentTime); p.setTargetAtTime(0, this.ctx.currentTime, .006); } } }

    /* Seconds it sounds on after its last voice has ended, from echoes of its own. */
    get tail() { return .05; }
    panic() {
      for (const v of this.voices) v.kill(DAW.now(this.ctx));
      this.voices.clear();
      this.held.clear();
    }
    toJSON() { return {params: this.params, preset: this.preset}; }
    fromJSON(d) {
      // keep only settings this version knows, so old saves still load
      for (const p of this.constructor.schema) {
        const v = d?.params?.[p.id];
        if (typeof v === typeof p.def) this.params[p.id] = v;
      }
      this.preset = String(d?.preset ?? '');
      this.apply();
    }
  }
  DAW.SoundSource = SoundSource;
  /* Plays a curve of [seconds, value] on a param from time `t` on, in straight lines. Two points at one time are a jump. */
  DAW.trace = (param, curve, t) => {
    param.setValueAtTime(curve[0][1], t);
    curve.forEach(([at, v], i) => { if (i) { if (at - curve[i - 1][0] < 1e-6) param.setValueAtTime(v, t + at); else param.linearRampToValueAtTime(v, t + at); } });
  };
  /* A curve's value at a time, and the rest of a curve from some seconds in. */
  DAW.along = (curve, t) => {
    let i = curve.length - 1;
    while (i >= 0 && curve[i][0] > t) i--;
    if (i < 0) return curve[0][1];
    const [a, x] = curve[i], next = curve[i + 1];
    return next && next[0] > a ? x + (next[1] - x) * (t - a) / (next[0] - a) : x;
  };
  DAW.later = (curve, by) => curve && [[0, DAW.along(curve, by)], ...curve.filter(p => p[0] > by).map(([t, v]) => [t - by, v])];
  /* Called when somebody turns something: `list` is [[what, its value before], ...]. See Automation.turned. */
  DAW.turned = (owner, list) => { if (list.length && owner.ctx.ahead === undefined) DAW.engines.get(owner.ctx)?.auto?.turned(owner, list); };


  /* Channels and buses are both strips:
     input -> effects chain -> 2x2 matrix -> volume -> mute -> output -> a bus, or the master.
     The matrix does all the stereo work, L' = ll*L + rl*R and R' = lr*L + rr*R.
     Beside that a strip can have sends: each gives some of its sound to a bus as well, see Send. */
  const STRIP = DAW.STRIP = {volume: 0, pan: 0, left: -1, right: 1, stereo: true, split: false, trimL: 0, trimR: 0, base: 1, mute: false, solo: false};
  /* Each side of a stereo channel is placed separately: `left` and `right` run from -1 (hard left)
     to 1 (hard right). A mono channel is the same thing with both sides folded onto `pan`.
     Everything is scaled so that sound common to both sides, such as a centered vocal,
     stays equally loud wherever the sides are put.
     A split stereo channel has a level for each side as well: `trimL` and `trimR` are decibels below `volume`.
     Its sides leave each other alone, so that scaling stays at `base`, what it was when the channel was split. */
  const place = p => { const at = (p + 1) * Math.PI / 4; return [Math.cos(at), Math.sin(at)]; };
  const evenly = (a, b) => { const [ll, lr] = place(a), [rl, rr] = place(b); return Math.SQRT2 / Math.hypot(ll + rl, lr + rr); };
  DAW.matrix = ({stereo, split, pan, left, right, trimL, trimR, base}) => {
    const [a, b] = stereo ? [left, right] : [pan, pan], [ll, lr] = place(a), [rl, rr] = place(b), apart = stereo && split;
    const k = apart ? base : evenly(a, b), l = apart ? k * 10 ** (trimL / 20) : k, r = apart ? k * 10 ** (trimR / 20) : k;
    return {ll: ll * l, rl: rl * r, lr: lr * l, rr: rr * r};
  };
  const OFF = -200; // decibels: a side turned all the way down
  /* Something with an effects chain: input -> effects in order -> tap. Other channels' effects
     listen at `tap` when they are set to react to this one.
     When it has been silent for longer than `tail`, it can `sleep`: then nothing leads from it to the speakers, and the
     browser leaves its nodes alone. It must be awake again before any sound reaches it. rest.js sees to both. */
  class Chain {
    constructor(engine, id, name) {
      this.engine = engine; this.id = id; this.name = name;
      this.input = engine.ctx.createGain();
      this.input.channelCount = 2; this.input.channelCountMode = 'explicit'; // a mono source feeds both sides
      this.feed = engine.ctx.createGain(); // where the effects start
      this.feed.channelCount = 2; this.feed.channelCountMode = 'explicit';
      this.entry = new DAW.Wire(engine.ctx, this.feed); // holds it back when one of its effects reacts to a channel that comes later, see Engine.route
      this.held = 0;
      this.entry.set(this.input);
      this.box = null; // what plays stunts here, see setBox
      this.tap = engine.ctx.createGain();
      this.out = this.tap; // where the effects end
      this.effects = [];
      this.sends = []; // only strips have any
      this.routes = []; // nor do any but channels with a drum machine, see Route
      this.lanes = []; // what moves its settings through the song: [{id, points: [[seconds, value], ...]}], see automation.js
      this.asleep = false;
      this.wire();
    }
    get ctx() { return this.engine.ctx; }
    /* Lanes are replaced and never changed in place, so that `===` tells whether one is the same. */
    setLanes(list) {
      this.lanes = list.filter(l => { const [kind, id] = l.id.split('.'); return l.points.length && (kind !== 'fx' || this.effects.some(e => e.id === id)) && (kind !== 'send' || this.sendTo(id)) && (!/^snd\.drums\.[^.]+\.(send|fx)\./.test(l.id) || DAW.Lanes.spot(this, l.id)); });
      for (const [e, begin] of this.movable) {
        const mine = this.lanes.filter(l => l.id.startsWith(begin)).map(l => l.id.slice(begin.length));
        e.moved = mine.length ? new Set(mine) : null;
        const {pace} = e.constructor, speed = pace && this.lanes.filter(l => pace.some(k => l.id === begin + k));
        e.turns = speed?.length ? pos => e.travel(step => DAW.Lanes.walk(e, speed, pos, step)) : null; // how far its wave has come, see modulation.js
        e.settle();
      }
      this.sense();
    }
    /* The effects that its lanes can move: [effect, how the ids of its lanes begin]. */
    get movable() { return this.effects.map(e => [e, `fx.${e.id}.`]); }
    /* Seconds from the end of what comes in to the end of what goes out. */
    get tail() { return this.effects.reduce((sum, e) => sum + (e.plugged ? e.tail : e.latency), .1 + this.held + (this.box ? 6 : 0)); }
    /* What it sends to the bus `id`. */
    sendTo(id) { return this.sends.find(x => x.to === id); }
    /* The connections it stands or falls by: [from, to]. */
    get ways() { return []; }
    sleep() {
      if (this.asleep) return;
      this.asleep = true;
      for (const [from, to] of this.ways) from.disconnect(to);
    }
    wake() {
      if (!this.asleep) return;
      this.asleep = false;
      for (const [from, to] of this.ways) from.connect(to);
      this.stir();
    }
    /* The effects run again after they stood still. */
    stir() { for (const e of this.effects) if (e.plugged) e.woke(); }
    /* Joins everything in order. Call after changing `effects`. */
    wire() {
      for (const [from, to] of this.links ?? []) from.disconnect(to);
      this.links = [];
      let from = this.feed;
      for (const e of this.effects) { this.links.push([from, e.input]); from = e.output; }
      this.links.push([from, this.out]);
      for (const [x, y] of this.links) x.connect(y);
      for (const e of this.effects) e.onuse = () => this.sense();
      this.sense();
      this.engine.route();
    }
    sense() {}
    /* At the end, or first or last for an effect that belongs there (`static first`, `static last`), unless `at` says where. One that is loaded or pasted (`data`) goes to the end. */
    addEffect(type, data, at = !data && DAW.effects[type]?.first ? 0 : data || DAW.effects[type]?.last ? this.effects.length : this.effects.length - +!!this.effects.at(-1)?.constructor.last) {
      const C = DAW.effects[type];
      if (!C) return null; // from a newer version
      const e = new C(this.engine.ctx);
      if (data) e.fromJSON(data);
      e.settle();
      this.effects.splice(at, 0, e);
      this.wire();
      return e;
    }
    setEffects(list) {
      const gone = this.effects.filter(e => !list.includes(e));
      this.effects = list;
      if (gone.length && this.lanes.length) this.setLanes(this.lanes);
      this.wire();
      for (const e of gone) e.dispose();
    }
    /* Has the effects that were saved as `list`. Those that are there already are set and not made anew, so that sound goes on. */
    restore(list) {
      const had = new Map(this.effects.map(e => [e.id, e])), now = [];
      for (const d of list.flatMap(d => DAW.effects[d.type]?.update?.(d) ?? [d])) { // an effect saved by an older version may have become two
        let e = had.get(d.id);
        if (e) e.fromJSON(d); else e = this.addEffect(d.type, d);
        if (e) now.push(e);
      }
      this.setEffects(now);
    }
    dispose() { for (const e of this.effects) e.dispose(); this.effects = []; }
  }

  /* Some of a strip's sound on its way to a bus, while the strip itself goes on playing where it plays: how several tracks share one
     reverb. It is taken after the pan and the volume, so that it follows the fader, or with `pre` after the pan and before the volume.
     A strip has at most one for each bus. It ends in Bus.aux. Add and remove them with Strip.setSends. */
  class Send {
    constructor(strip, {to, level = -12, pre = false}, more) {
      const {ctx} = strip;
      Object.assign(this, {strip, to, level, pre: !!pre, next: null, port: null, from: null, shut: false}, more);
      this.amount = ctx.createGain(); this.gate = ctx.createGain(); this.hold = DAW.stereo(ctx.createDelay(LONGEST)); // `hold`: see Engine.route
      this.amount.gain.value = this.amount.gain.aimed = this.gain;
      this.amount.connect(this.gate).connect(this.hold);
      this.take();
    }
    get bus() { return this.strip.engine.bus(this.to); }
    get gain() { return DAW.gainOf(this.level); }
    /* Where its sound comes from, and where it goes into the next bus. */
    get source() { return this.pre ? this.strip.placed : this.strip.fader; }
    into(next) { return next.fx && next.effects[0]?.admit?.(this.key) || next.aux; } // a Room takes every sound by itself, if it comes first
    get key() { return this.strip.id; } // the id of what sends
    take() {
      const from = this.source;
      if (from === this.from) return;
      this.from?.disconnect(this.amount);
      (this.from = from).connect(this.amount);
    }
    set({level = this.level, pre = this.pre}) {
      const was = this.level;
      this.level = level; this.pre = !!pre;
      this.take(); this.place();
      if (level !== was) DAW.turned(this.strip, [['send.' + this.to, was]]);
    }
    place() { DAW.aim(this.strip.ctx, this.amount.gain, this.gain, .01); }
    lead(next) {
      const port = next ? this.into(next) : null, {asleep} = this.strip;
      if (this.port === port) return;
      if (this.port && !asleep) this.hold.disconnect(this.port);
      this.next = next; this.port = port;
      if (next && !asleep) { this.hold.connect(port); next.wake(); }
    }
    let(open) {
      if (this.shut === !open) return;
      this.shut = !open;
      this.gate.gain.setTargetAtTime(open ? 1 : 0, this.strip.ctx.currentTime, .008);
    }
    dispose() { this.lead(null); this.from.disconnect(this.amount); }
    toJSON() { return {to: this.to, level: this.level, pre: this.pre}; }
  }

  /* The way of one drum of a drum machine to a bus of its own choosing, past the machine's effects, pan and volume. With `main` the drum
     plays there and no longer in the machine. Without, it is a send: it goes there as well, and after the fader it follows the drum's
     volume and the machine's. The machine's mute and solo hold for all of it. `node` is the drum's Pad, see drums.js. */
  class Route extends Send {
    constructor(strip, node, d) { super(strip, d, {node, pad: d.pad, main: !!d.main}); }
    get gain() { return this.main ? 1 : DAW.gainOf(this.level) * (this.pre ? 1 : DAW.gainOf(this.strip.strip.volume)); }
    get source() { return this.pre ? this.node.before : this.node.after; }
    into(next) { return this.main ? next.input : super.into(next); }
    get key() { return `${this.strip.id}/${this.pad.id}`; }
    toJSON() { return {...super.toJSON(), main: this.main}; }
  }

  class Strip extends Chain {
    constructor(engine, id, name) {
      super(engine, id, name);
      const {ctx} = engine;
      this.strip = {...STRIP};
      this.to = ''; // id of the bus it plays into, '' for the master. Change it with Engine.send.
      const gain = () => ctx.createGain();
      const split = ctx.createChannelSplitter(2), merge = ctx.createChannelMerger(2);
      this.tap.connect(this.split = split);
      this.cells = {};
      for (const [k, from, to] of [['ll', 0, 0], ['rl', 1, 0], ['lr', 0, 1], ['rr', 1, 1]]) {
        const g = this.cells[k] = gain();
        g.gain.value = from === to ? 1 : 0;
        split.connect(g, from); g.connect(merge, 0, to);
      }
      this.placed = merge;
      this.align = DAW.stereo(ctx.createDelay(LONGEST)); // see Engine.route
      this.fader = gain(); this.output = gain();
      merge.connect(this.fader).connect(this.align).connect(this.output);
      this.analyser = ctx.createAnalyser(); this.analyser.fftSize = 2048;
      this.output.connect(this.analyser);
    }
    /* Puts a node between its effects and its pan, or takes it out again with null: where stunts take a track, see stunt-play.js. */
    setBox(node) { this.tap.disconnect(this.box ?? this.split); this.box?.disconnect(); this.box = node; if (node) { this.tap.connect(node); node.connect(this.split); } else this.tap.connect(this.split); }
    /* All that leaves it beside its output. */
    get sides() { return [...this.sends, ...this.routes]; }
    get tail() { return super.tail + Math.max(this.align.delayTime.value, ...this.sides.map(x => x.hold.delayTime.value)); }
    get ways() { return [[this.output, this.analyser], ...this.next ? [[this.output, this.next.input]] : [], ...this.sides.filter(x => x.next).map(x => [x.hold, x.port])]; }
    wake() { super.wake(); this.next?.wake(); for (const x of this.sides) x.next?.wake(); }
    /* Its sends from now on: a list of {to, level, pre}. The ones that stay go on sounding. With `keep` they also stay as loud as they are. */
    setSends(list, keep) {
      const gone = new Map(this.sends.map(x => [x.to, x]));
      this.sends = list.map(({to, level, pre}) => {
        const x = gone.get(to);
        if (!x) return new Send(this, {to, level, pre});
        gone.delete(to);
        x.set(keep ? {pre} : {level, pre});
        return x;
      });
      for (const x of gone.values()) x.dispose();
      if (gone.size && this.lanes.length) this.setLanes(this.lanes);
      this.engine.route();
      this.engine.applyMutes();
    }
    /* Where its sound goes next. */
    lead(next) {
      if (this.next === next) return;
      if (this.next && !this.asleep) this.output.disconnect(this.next.input);
      this.next = next;
      if (!this.asleep) { this.output.connect(next.input); next.wake(); }
    }
    /* A mono strip is folded to one channel by its matrix, unless an effect on it makes stereo, such as a reverb. Then (`wide`) the
       sound is folded before the effects instead, and what they add keeps its width. The sound itself stays where `pan` puts it:
       the sides spread out evenly around that. Called on every frame, since any knob of an effect can change this. */
    sense() {
      if (!this.fader) return; // still being made
      const wide = !this.strip.stereo && this.effects.some(e => e.widens);
      if (wide === !!this.wide) return;
      this.wide = wide;
      this.input.channelCount = wide ? 1 : 2;
      this.aim();
    }
    get matrix() {
      const {pan} = this.strip, room = 1 - Math.abs(pan);
      return DAW.matrix(this.wide ? {...this.strip, stereo: true, split: false, left: pan - room, right: pan + room} : this.strip);
    }
    /* Whether both sides of it carry the same sound. */
    get single() { return !this.strip.stereo && !this.wide; }
    aim() {
      const m = this.matrix;
      for (const k in m) DAW.aim(this.ctx, this.cells[k].gain, m[k], .01);
    }
    /* Sends volume, pan and the levels of the sends to the nodes. */
    place() {
      const v = this.strip.volume;
      this.aim();
      DAW.aim(this.ctx, this.fader.gain, DAW.gainOf(v), .01);
      for (const x of this.sides) x.place();
    }
    /* Switches between mono and stereo and keeps the sound where it is: the middle of the two sides
       is the mono pan. Going to stereo, the sides spread out from there as far as they fit, unless the
       pan is where stereo left it, when they return to their old places. */
    setStereo(on) {
      const {pan, left, right} = this.strip, middle = (left + right) / 2;
      if (on !== this.strip.stereo) this.setLanes(DAW.Lanes.turn(this, on));
      if (!on) this.setStrip({stereo: false, pan: middle});
      else if (Math.abs(pan - middle) < .005) this.setStrip({stereo: true});
      else { const room = 1 - Math.abs(pan); this.setStrip({stereo: true, left: pan - room, right: pan + room}); }
      if (on) this.setStrip({base: evenly(this.strip.left, this.strip.right)});
    }
    /* 'mono', 'stereo' or 'split', which is stereo with a fader and a pan for each side. */
    get mode() { const {stereo, split} = this.strip; return stereo ? split ? 'split' : 'stereo' : 'mono'; }
    setMode(mode) {
      if (mode === 'mono') { this.setStereo(false); return; }
      if (!this.strip.stereo) this.setStereo(true);
      this.setStrip({split: mode === 'split', base: evenly(this.strip.left, this.strip.right)});
    }
    get nextMode() { return {mono: 'stereo', stereo: 'split', split: 'mono'}[this.mode]; }
    /* The level of one side of a split strip, in decibels. The louder side is always at `volume`, so turning that moves both. */
    level(side) { const {volume, trimL, trimR} = this.strip; return volume <= -60 ? OFF : volume + (side === 'left' ? trimL : trimR); }
    setLevel(side, v) {
      const mine = v <= -60 ? OFF : v, other = this.level(side === 'left' ? 'right' : 'left'), top = Math.max(mine, other);
      const under = x => Math.max(OFF, x - top), [l, r] = side === 'left' ? [mine, other] : [other, mine];
      this.setStrip(top <= -60 ? {volume: -60, trimL: 0, trimR: 0} : {volume: top, trimL: under(l), trimR: under(r)});
    }
    setStrip(changes) {
      const was = {...this.strip};
      Object.assign(this.strip, changes);
      this.sense();
      this.place();
      this.engine.applyMutes();
      if (!('stereo' in changes || 'split' in changes)) DAW.turned(this, ['volume', 'pan', 'left', 'right', 'trimL', 'trimR'].filter(k => was[k] !== this.strip[k]).map(k => [k, was[k]]));
    }
    /* What plays into this strip, what sends to it, and the buses its sound goes through, nearest first. */
    get feeds() { return this.engine.strips.filter(s => s !== this && s.to === this.id); }
    get senders() { return this.engine.strips.filter(s => s.sendTo(this.id)); }
    /* The single drums that play into it or send to it, as routes. */
    get drums() { return this.engine.channels.flatMap(c => c.routes.filter(x => x.to === this.id)); }
    get comers() { return [...new Set([...this.feeds, ...this.senders, ...this.drums.map(x => x.strip)])]; }
    get buses() { const out = []; for (let b = this.engine.bus(this.to); b && !out.includes(b); b = this.engine.bus(b.to)) out.push(b); return out; }
    /* Everywhere its sound goes: where it plays, then its sends. `passes` leaves out drums that go their own way. */
    get passes() { return [this.engine.bus(this.to) ?? this.engine.main, ...this.sends.map(x => x.bus).filter(Boolean)]; }
    get goes() { return [...this.passes, ...this.routes.map(x => x.bus).filter(Boolean)]; }
    /* Whether its sound comes to `s`, over any number of buses. */
    reaches(s) { return this.goes.some(n => n === s || !!n.goes && n.reaches(s)); }
    /* Whether this strip lets its sound go on to `next`. When anything is soloed, that needs a way open from one end to the other:
       the buses a soloed channel goes through, and everything on its way to a soloed bus. So a soloed track keeps its reverb, and
       a soloed reverb is heard without the tracks themselves. A mute there still holds, and it holds for a bus that a soloed
       channel only sends to. */
    opens(next) {
      const {engine} = this, {solo, mute} = this.strip;
      if (!engine.strips.some(s => s.strip.solo) || solo) return solo || !mute;
      const inside = s => s.feeds.some(f => f.strip.solo || inside(f)) || s.drums.some(x => x.main && x.strip.strip.solo), fed = s => s.comers.some(f => f.strip.solo || fed(f));
      const ahead = s => s !== engine.main && (s.strip.solo || s.goes.some(ahead));
      return inside(this) || (!mute && (fed(this) || ahead(next)));
    }
    /* The same for where it plays. */
    get open() { return this.opens(this.engine.bus(this.to) ?? this.engine.main); }
    /* Whether it can be heard in the mix, one way or another. */
    get audible() { return this.goes.some(n => this.opens(n) && (n === this.engine.main || n.audible)); }
    dispose() { this.output.disconnect(); for (const x of this.sides) x.dispose(); this.sends = []; this.routes = []; super.dispose(); }
  }

  /* A channel owns one source of each type it has used, and sounds one of them. */
  class Channel extends Strip {
    constructor(engine, id, name) {
      super(engine, id, name);
      this.clips = [];
      this.frozen = null; // audio clips that play in place of its notes, see freeze.js
      this.print = null;  // a recording that plays in place of its notes, clips and effects, see prints.js
      // it plays into `deck`, and the channel itself into `out`. Only one of them is open
      const {ctx} = engine;
      this.out = ctx.createGain(); this.deck = ctx.createGain();
      this.deck.gain.value = 0; this.deck.channelCount = 2; this.deck.channelCountMode = 'explicit';
      this.out.connect(this.tap); this.deck.connect(this.tap);
      this.standing = true; // `out` leads on, so that the effects run
      this.wire();
      this.sources = {};
      this.type = null;
      this.idle = false; // its notes and clips are left out for now, because nobody would hear them (see rest.js)
      this.pedal = false;    // the sustain pedal is down
      this.hung = new Map(); // slot -> a function that ends the note there, for keys let go of while it is
      this.taken = null;     // wheels being recorded anew, whose old curves are left out meanwhile
    }
    get tail() { return super.tail + (this.source?.tail ?? 0); }
    stir() { super.stir(); this.source?.woke?.(); for (const d of this.kit) d.stir(); }
    /* Its drums as strips, when it is a drum machine. See DrumStrip. */
    get kit() { return this.type === 'drums' ? this.sources.drums.strips : []; }
    get movable() { return [...super.movable, ...(this.sources?.drums?.strips ?? []).flatMap(d => d.effects.map(e => [e, `snd.drums.${d.pad.id}.fx.${e.id}.`]))]; }
    sense() { super.sense(); if (this.sources) for (const d of this.kit) d.sense(); }
    /* Turning its solo off ends that of its drums as well. */
    setStrip(changes) { if (changes.solo === false && this.strip.solo) for (const d of this.kit) d.pad.solo = false; super.setStrip(changes); }
    get source() { return this.sources[this.type]; }
    /* The audio to play: its audio clips, and when frozen the recording of its notes. */
    get tape() { return [...this.clips.filter(k => k.kind === 'audio'), ...this.frozen ?? []]; }
    /* Fades from the channel itself to its recording, or back, at a clock time. Once the effects have sounded out, they stand still. */
    turn(printed, when) {
      clearTimeout(this.resting);
      if (!printed && !this.standing) { this.out.connect(this.tap); this.standing = true; this.stir(); }
      for (const [{gain}, v] of [[this.out, printed ? 0 : 1], [this.deck, printed ? 1 : 0]]) { gain.cancelScheduledValues(when); gain.setValueAtTime(1 - v, when); gain.linearRampToValueAtTime(v, when + .03); }
      if (printed) this.resting = setTimeout(() => { this.out.disconnect(this.tap); this.standing = false; }, (this.tail + .5) * 1000);
    }
    /* Where audio clips on the timeline play into: the Audio module's level still applies. */
    get clipInput() { return this.type === 'audio' ? this.source.output : this.input; }
    setSource(type) {
      if (!DAW.types[type]) throw new Error('Unknown source type: ' + type);
      if (type === this.type) return this.source;
      if (this.source) { this.source.panic(); this.source.output.disconnect(); }
      this.type = type;
      if (!this.sources[type]) {
        const C = DAW.types[type], s = this.sources[type] = new C(this.engine.ctx);
        s.wake = () => this.wake();
        s.host = this;
        if (C.presets[0]) s.loadPreset(C.presets[0]); else s.apply();
        s.setStrips?.();
      }
      this.source.output.connect(this.input);
      this.branch();
      return this.source;
    }
    /* Gives every drum that has a way of its own a Route, as the drum machine's data says. The ones that stay go on sounding. */
    branch() {
      const {drums: s} = this.sources, {engine} = this;
      if (!s) return;
      s.known(id => !!engine.bus(id));
      const want = this.type === 'drums' ? s.ways : [], key = x => [x.pad.id, x.to, x.main].join(), had = new Map(this.routes.map(x => [key(x), x]));
      if (!want.length && !had.size) return;
      this.routes = want.map(d => {
        const x = had.get(key(d));
        if (!x) return new Route(this, s.nodes.get(d.pad.id), d);
        had.delete(key(d));
        Object.assign(x, {pad: d.pad, level: d.level, pre: d.pre});
        x.take(); x.place();
        return x;
      });
      for (const x of had.values()) x.dispose();
      engine.route();
      engine.applyMutes();
    }
    panic() { this.hung.clear(); for (const s of Object.values(this.sources)) s.panic(); }
    /* Begins and ends a note, live or from the timeline. The sustain pedal holds both. */
    strike(note, velocity, time, how) { const {source} = this; this.hung.delete(source.slot(note, how)); source.noteOn(note, velocity, time, how); }
    lift(note, time, how) {
      const {source} = this;
      if (this.pedal) this.hung.set(source.slot(note, how), () => source.noteOff(note, undefined, how)); else source.noteOff(note, time, how);
    }
    /* A wheel or the pedal: 'sustain' and 'mod' from 0 to 1, 'bend' in semitones. */
    control(id, v) {
      if (id !== 'sustain') { this.source.steer(id, v); return; }
      this.pedal = v >= .5;
      if (this.pedal) return;
      for (const f of this.hung.values()) f();
      this.hung.clear();
    }
    dispose() { clearTimeout(this.resting); this.panic(); super.dispose(); }
    /* MIDI-style message: {type: 'noteon' | 'noteoff', note, velocity, time} or {type: 'control', id, value} */
    send(msg) {
      if (!this.source) return;
      if (msg.type === 'noteon') this.strike(msg.note, msg.velocity, msg.time);
      else if (msg.type === 'noteoff') this.lift(msg.note, msg.time, this.source.stamp?.());
      else if (msg.type === 'control') this.control(msg.id, msg.value);
      this.engine.onmessage?.(this, msg);
    }
  }

  /* One drum of a drum machine, as a strip inside the machine's channel. Its settings are those of the drum's data (see drums.js): volume, pan,
     mute, solo, where it plays and its sends. What it adds is a chain of effects of its own, between the drum's sound and its pan.
     It is not one of `Engine.strips`, but of `Engine.drums`. `host` is the channel, `pad` the drum's data and `node` its Pad.
     Lanes for it belong to the channel. Its id is the channel's and the drum's, so that effects elsewhere can listen to a single drum. */
  class DrumStrip extends Chain {
    type = 'drum';
    constructor(host, pad, node) {
      super(host.engine, `${host.id}/${pad.id}`, pad.name);
      const own = key => ({get: () => this.pad[key], set: v => { this.pad[key] = v; }, enumerable: true}), {ctx} = this;
      Object.assign(this, {host, pad, node});
      this.strip = Object.defineProperties({...STRIP, stereo: false}, {volume: own('volume'), pan: own('pan'), mute: own('mute'), solo: own('solo')});
      this.fold = ctx.createGain(); this.fold.channelCountMode = 'explicit';
      this.tap.connect(this.fold);
      node.gate.connect(this.input);
      this.join();
    }
    get name() { return this.pad?.name ?? ''; }
    set name(v) { if (this.pad) this.pad.name = v; }
    get source() { return this.host.sources.drums; }
    get color() { return DAW.isColor(this.pad.color) ? this.pad.color : DAW.drumColor(this.host.color, this.pad.hue ?? this.source.pads.indexOf(this.pad)); }
    set color(v) { this.pad.color = v; }
    get frozen() { return this.host.frozen; }
    /* Without effects the drum's sound does not come by here at all, and is exactly what it always was. With some, a sound that is the same on
       both sides is put back into one before the pan, or the pan would treat it as stereo, which is louder. */
    join() {
      if (!this.fold) return;
      const on = this.effects.length > 0;
      if (!on && this.plain === this.node.mono) return; // nothing to do, and this is asked all the time
      this.plain = on ? null : this.node.mono;
      const one = on && this.node.mono, wide = one && this.effects.some(e => e.widens);
      this.fold.channelCount = one && !wide ? 1 : 2;
      this.fold.gain.value = wide ? Math.SQRT1_2 : 1;
      this.node.take(on ? this.fold : this.node.gate, one || !on && this.node.mono);
    }
    wire() { super.wire(); this.join(); }
    sense() { this.join(); }
    setEffects(list) { const fewer = this.effects.some(e => !list.includes(e)); super.setEffects(list); if (fewer && this.host?.lanes.length) this.host.setLanes(this.host.lanes); }
    // ---------- what the Mixer and the rest of the app ask of a strip
    get output() { return this.node.level; }
    get analyser() { if (!this.glass) { this.glass = this.ctx.createAnalyser(); this.glass.fftSize = 2048; this.output.connect(this.glass); } return this.glass; }
    get single() { return false; }
    get mode() { return 'mono'; }
    level() { return this.strip.volume; } // it is never split into two sides
    get feeds() { return []; }
    get drums() { return []; }
    get routes() { return []; } set routes(v) {}
    get to() { return this.pad.out; }
    get sends() { return !this.pad ? [] : this.pad.sends.map(d => ({to: d.to, level: d.level, pre: d.pre, bus: this.engine.bus(d.to), set: changes => this.setSend(d, changes)})); }
    set sends(v) {}
    get goes() { return [this.engine.bus(this.to) ?? this.host, ...this.sends.map(x => x.bus).filter(Boolean)]; }
    reaches(s) { return this.goes.some(n => n === s || n.reaches?.(s)); }
    get audible() { return this.host.audible && this.source.open(this.pad); }
    setStrip(changes) {
      const {pad, host, source} = this, was = {...this.strip};
      for (const k of ['volume', 'pan', 'mute', 'solo']) if (k in changes) pad[k] = changes[k];
      source.applyPad(pad);
      if ('solo' in changes) { // a drum in solo is heard alone in the song, not only among the drums
        const any = source.pads.some(p => p.solo);
        if (any !== host.strip.solo) host.setStrip({solo: any});
      }
      this.engine.onmutes?.();
      DAW.turned(source, ['volume', 'pan'].filter(k => was[k] !== pad[k]).map(k => [`${pad.id}.${k}`, was[k]]));
    }
    lead(to) { this.pad.out = to; this.pad.sends = this.pad.sends.filter(d => d.to !== to); this.source.reroute(); this.host.setLanes(this.host.lanes); }
    setSends(list) { this.pad.sends = list.map(({to, level, pre}) => ({to, level, pre: !!pre})); this.source.reroute(); this.host.setLanes(this.host.lanes); }
    setSend(d, {level = d.level, pre = d.pre}) {
      const was = d.level, turn = pre !== d.pre;
      Object.assign(d, {level, pre});
      if (turn) this.source.reroute(); else this.source.applyPad(this.pad);
      if (was !== level) DAW.turned(this.source, [[`${this.pad.id}.send.${d.to}`, was]]);
    }
    dispose() { this.glass?.disconnect(); try { this.node.gate.disconnect(this.input); } catch { /* the drum is gone already */ } super.dispose(); }
  }

  /* A bus adds up the strips routed to it. It has no source or clips of its own.
     With `fx` it is an effects bus, made for sends: what they bring is only there to be changed, since the tracks themselves are heard
     anyway. So its first effect starts without any of the plain sound in it, and presets leave that as it is. And while the effect
     that makes it one is switched off, the sends bring nothing, or the tracks would only get louder. */
  class Bus extends Strip {
    type = 'bus';
    fx = false;
    /* The effect on it that belongs to a module of the Mix view, such as a Room. That module has its controls, and nothing else offers this bus for sends. */
    get mix() { return this.fx ? this.effects.find(e => e.constructor.mix) ?? null : null; }
    constructor(engine, id, name) {
      super(engine, id, name);
      this.aux = engine.ctx.createGain(); // where sends come in
      this.aux.connect(this.input);
      this.shut = false;
    }
    addEffect(type, data, at) {
      const first = this.fx && !data && !this.effects.length, e = super.addEffect(type, data, at);
      if (first && 'mix' in (e?.params ?? {})) { e.params.mix = 1; e.apply(); e.settle(); }
      return e;
    }
    wire() { for (const e of this.effects) e.wetOnly = !!this.fx; super.wire(); }
    /* Whether its effects do anything with what is sent. An echo, a reverb or a chorus counts for more than what only shapes it. */
    get works() { const adding = this.effects.filter(e => e.adds); return !this.fx || (adding.length ? adding.some(e => e.used) : this.effects.some(e => e.on)); }
    sense() {
      super.sense();
      if (!this.aux || this.shut === !this.works) return;
      this.shut = !this.shut;
      DAW.aim(this.ctx, this.aux.gain, this.shut ? 0 : 1, .01);
    }
  }

  /* What all of it plays into. */
  class Main extends Chain {
    strip = {volume: 0}; // decibels
    place() { for (const p of this.engine.levels) DAW.aim(this.ctx, p, DAW.gainOf(this.strip.volume), .01); }
    get ways() { return [[this.tap, this.engine.master]]; }
    /* As Strip.setBox, but before the effects, so that they go on working on what a stunt makes of the mix. */
    setBox(node) { this.entry.set(node ?? this.input, this.held); if (this.box) this.input.disconnect(this.box); this.box = node; if (node) this.input.connect(node); }
  }

  DAW.engines = new WeakMap(); // audio context -> engine
  class Engine {
    constructor(ctx = new AudioContext()) {
      this.ctx = ctx;
      this.master = ctx.createGain();
      this.analyser = ctx.createAnalyser();
      this.analyser.fftSize = 1024;
      this.master.connect(this.analyser);
      this.master.connect(ctx.destination);
      this.levels = [this.master.gain]; // what the master volume moves
      this.channels = [];
      this.buses = [];
      this.clock = {beat: .5, t0: 0, pos: 0}; // see setClock
      this.passes = null; // see songTime
      DAW.engines.set(ctx, this);
      // what is not on a bus plays straight into `main`, whose effects chain ends in the master volume
      this.main = new Main(this, 'master', 'Master');
      this.main.tap.connect(this.master);
    }
    get strips() { return [...this.channels, ...this.buses]; }
    /* The drums of all drum machines, as strips. */
    get drums() { return this.channels.flatMap(c => c.kit); }
    /* Everything with effects. */
    get chains() { return [...this.strips, ...this.drums, this.main]; }
    /* A channel, a bus or a drum. */
    strip(id) { return id ? this.strips.find(s => s.id === id) ?? (id.includes('/') ? this.drums.find(d => d.id === id) : undefined) : undefined; }
    bus(id) { return this.buses.find(b => b.id === id); }
    /* Call after effects, strips or their `to` change. Joins every strip to where it plays, connects effects that react to
       another strip to that strip, and holds strips back so that one whose effects take time still lines up with the
       others at the bus where they meet. */
    route() {
      const {main, strips} = this, {drums} = this, node = id => { const s = this.strip(id); return s?.host?.frozen ? s.host : s; }; // a recording does not have the drums one by one
      if (!main || this.still) return; // still being made
      const into = new Map(), holds = new Map(), goes = new Map(strips.map(s => [s, s.passes]));
      /* What the effects on single drums take. The drums without any wait for it, so that they all stay together. A recording has it in it. */
      const lags = new Map(), lag = c => { if (!lags.has(c)) { lags.set(c, 0); lags.set(c, c.frozen ? 0 : Math.max(0, ...c.kit.map(through))); } return lags.get(c); };
      const late = c => { // when sound arrives at a bus, or at the master
        if (!into.has(c)) { into.set(c, 0); into.set(c, Math.max(0, ...strips.filter(s => goes.get(s).includes(c)).map(through), ...this.channels.filter(s => s.routes.some(x => x.to === c.id)).map(lag))); }
        return into.get(c);
      };
      const start = c => c.type === 'bus' || c === main ? late(c) : c.type === 'drum' ? 0 : lag(c);
      /* An effect that reacts to another channel must hear it in time. When that one is later, because of its own effects, this one waits
         for it. Not if they wait for each other: the zero that is there first ends the round. */
      const held = c => {
        if (holds.has(c)) return holds.get(c);
        holds.set(c, 0);
        let at = start(c), need = 0;
        for (const e of c.effects) { at += e.latency; for (const id of e.heeds) { const k = node(id); if (k && k !== c && !c.reaches?.(k)) need = Math.max(need, through(k) - at + e.sooner); } }
        holds.set(c, need);
        return need;
      };
      const own = c => held(c) + c.effects.reduce((sum, e) => sum + e.latency, 0), through = c => start(c) + own(c);
      const due = x => late(x.next) + (x.port === x.next.aux || x.port === x.next.input ? 0 : held(x.next)); // a door of a Room lies behind where a bus is held back
      for (const s of strips) if (s.align) {
        const next = this.bus(s.to) ?? main;
        s.lead(next);
        s.arrive = late(next); // how late its sound reaches the next stage
        s.through = through(s); // and how late it leaves its effects
        s.align.delayTime.value = s.arrive - through(s);
        for (const x of s.sends) { const {bus = null} = x; x.lead(bus); if (bus) x.hold.delayTime.value = due(x) - through(s); }
        for (const x of s.routes) { const {bus = null} = x; x.lead(bus); if (bus) x.hold.delayTime.value = due(x) - lag(s); } // only what holds up all of the drums
      }
      for (const c of this.channels) if (c.type === 'drums') { const all = lag(c); for (const d of c.kit) d.node.wait(all && all - through(d)); }
      for (const c of [...strips, ...drums, main]) for (const e of c.effects) if (e.callers) { const doors = [...c.senders ?? [], ...this.channels].flatMap(s => s.sides).filter((x, i, all) => x.next === c && all.indexOf(x) === i && x.port !== c.aux && x.port !== c.input && e === c.effects[0]); e.callers(doors.map(x => x.key), !doors.length || !!c.feeds?.length); }
      this.latency = through(main); // of the whole mix
      main.through = late(main); // before the master's effects
      const eared = new Set([...strips, ...drums, main].flatMap(c => c.effects.flatMap(e => [...e.heeds, e.key])));
      for (const d of drums) d.eared = eared.has(d.id);
      for (const c of this.channels) if (c.type === 'drums') c.source.guard();
      for (const chain of [...strips, ...drums, main]) { chain.held = held(chain); chain.entry.set(chain === main && chain.box || chain.input, chain.held); }
      for (const chain of [...strips, ...drums, main]) for (const [i, e] of chain.effects.entries()) {
        const find = id => { const c = node(id); return c === chain ? undefined : c; }, tap = id => find(id)?.tap ?? null;
        const now = start(chain) + chain.held + chain.effects.slice(0, i + 1).reduce((sum, x) => sum + x.latency, 0) - e.sooner;
        e.listenTo(tap, id => { const k = find(id), wait = k ? now - through(k) : 0; return wait > 1e-6 ? wait : 0; });
        e.setShownNode?.(tap(e.show));
        e.follow?.(this.clock);
      }
      this.onroute?.();
    }
    /* For effects that move with the song: `beat` is a quarter note in seconds, and the song was, or will be, at `pos` at audio time `t0`.
       Going round a loop does not change it. */
    setClock(changes) {
      this.clock = {...this.clock, ...changes};
      if (this.main) for (const chain of this.chains) for (const e of chain.effects) e.follow?.(this.clock);
      for (const c of this.channels) c.source?.follow?.(this.clock);
    }
    /* Where the song is at a clock time, also after a loop has jumped back. Null while it stands still. The transport keeps `passes`. */
    songTime(t) {
      if (!this.passes?.length) return null;
      const p = this.passes.findLast(p => p.t0 <= t + 1e-6) ?? this.passes[0];
      return p.pos + t - p.t0;
    }
    /* Whether a strip can play into the bus `id`, or send to it: not into itself, or into a bus that comes back to it. */
    canSend(strip, id) { const b = this.bus(id); return !id || (!!b && b !== strip && !b.reaches(strip)); }
    send(strips, id) {
      for (const s of strips) if (this.canSend(s, id)) { if (s.type === 'drum') s.lead(id); else s.to = id; }
      this.route();
      this.applyMutes();
    }
    /* The newest is the leftmost of its kind, and effects buses come after the others, so that they are beside the master. */
    addBus(id, name, fx = false) {
      const b = new Bus(this, id, name);
      b.fx = fx;
      this.buses.splice(fx ? this.buses.filter(x => !x.fx).length : 0, 0, b);
      this.route();
      return b;
    }
    /* The strips that `s` stands among, in order: tracks, buses, effects buses, or the drums of its group. */
    peers(s) { return s.type === 'drum' ? s.source.strips : s.type === 'bus' ? this.buses.filter(b => !!b.fx === !!s.fx) : this.channels; }
    /* Puts a strip at the place `to` among them. That is only the order on show: nothing sounds different. */
    place(s, to) {
      const list = this.peers(s).filter(x => x !== s);
      list.splice(to, 0, s);
      if (s.type === 'drum') s.source.arrange(list.map(d => d.pad));
      else if (s.type !== 'bus') this.channels = list;
      else { const rest = this.buses.filter(b => !!b.fx !== !!s.fx); this.buses = s.fx ? [...rest, ...list] : [...list, ...rest]; }
    }
    /* What played into it goes on to where the bus played. What was only sent to it is not. */
    removeBus(b) {
      for (const s of b.feeds) s.to = b.to;
      for (const s of b.senders) s.setSends(s.sends.filter(x => x.to !== b.id));
      for (const c of this.channels) c.sources.drums?.leave(b.id, b.to);
      this.buses = this.buses.filter(x => x !== b);
      this.route();
      b.dispose();
      this.applyMutes();
    }
    /* How many strips the longest way from a strip to the master goes over. */
    depth(s) { return s === this.main ? 0 : 1 + Math.max(...s.goes.map(n => this.depth(n))); }
    remove(strip) { if (strip.type === 'bus') this.removeBus(strip); else this.removeChannel(strip); }
    addChannel(id, name, at = this.channels.length) {
      const c = new Channel(this, id, name);
      this.channels.splice(at, 0, c);
      this.route();
      return c;
    }
    removeChannel(c) {
      c.dispose();
      this.channels = this.channels.filter(x => x !== c);
      this.route();
      this.applyMutes();
    }
    applyMutes() {
      for (const c of this.strips) {
        c.output.gain.setTargetAtTime(c.open ? 1 : 0, this.ctx.currentTime, .008);
        for (const x of c.sides) x.let(!x.bus || c.opens(x.bus));
      }
      this.onmutes?.();
    }
    /* The strips whose sound matters: those that can be heard, and those that effects on them listen to. */
    get wanted() {
      const {strips} = this, all = new Set([this.main, ...strips.filter(s => s.audible)]);
      for (const chain of all) { // what is added on the way is gone through as well
        for (const id of chain.print ? [] : [chain, ...chain.kit ?? []].flatMap(x => x.effects).flatMap(e => e.wanted ? e.hears : [])) { const s = this.strip(id); if (s) all.add(s.host ?? s); }
        if (chain.type === 'bus') for (const s of chain.comers) if (s.opens(chain)) all.add(s);
      }
      return all;
    }
    panic() { for (const c of this.channels) c.panic(); }
  }
  DAW.Chain = Chain;
  DAW.Channel = Channel;
  DAW.Bus = Bus;
  DAW.DrumStrip = DrumStrip;
  DAW.Engine = Engine;

  /* Files the person loaded (sound bank, clips), kept in this browser only. */
  let store = null;
  const open = () => store ??= new Promise((ok, no) => {
    const r = indexedDB.open('daw-files', 1);
    r.onupgradeneeded = () => r.result.createObjectStore('files');
    r.onsuccess = () => { r.result.onclose = () => { store = null; }; r.result.onversionchange = () => { r.result.close(); store = null; }; ok(r.result); };
    r.onerror = () => { store = null; no(r.error); };
  });
  const run = async (mode, fn) => {
    try {
      const db = await open();
      return await new Promise((ok, no) => {
        const tx = db.transaction('files', mode), r = fn(tx.objectStore('files'));
        tx.oncomplete = () => ok(r.result);
        tx.onerror = tx.onabort = () => no(tx.error);
      });
    } catch { return undefined; } // storage can be blocked: files then last until reload
  };
  DAW.files = {
    get: key => run('readonly', s => s.get(key)),
    put: (key, value) => run('readwrite', s => s.put(value, key)),
    keys: () => run('readonly', s => s.getAllKeys()),
    remove: key => run('readwrite', s => s.delete(key))
  };
}
