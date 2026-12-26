'use strict';
/* Routing: patch cables inside a synth, as on a modular one. A cable takes a source (an LFO, an envelope, velocity...) to
   something it moves (pitch, cutoff, pan...) by an amount from -1 to 1. Every note has its own set, so nothing reaches
   from one track to another. Both synths use this; what a cable can reach is up to the voice, see `reaches` in voice.js and
   additive.js, and the panel for it is in synth-view.js.

   A cable is three settings, such as c1From, c1To and c1Amt, so presets and projects hold it like any other.

   A synth also has room for four source modules, `m1` to `m4`, that do nothing but feed cables:
   - steps: a step sequencer, up to 32 levels in time with the song. Its place comes from the song's (see Engine.songTime), so a
     bar sounds the same wherever Play was pressed. It can also begin with each note, as it does while the song stands still
   - knob: one value, to move several things together
   A module's settings are m1Kind, m1Steps and so on. All settings in here are `late`: they came after the first songs were
   saved, and are left out of a sound until they are used. */
{
  const MOST = 8, SLOTS = Array.from({length: MOST}, (_, i) => 'c' + (i + 1));
  const SOURCES = [['lfo1', 'LFO 1'], ['lfo2', 'LFO 2'], ['env2', 'Envelope 2'], ['env1', 'Volume envelope'], ['velocity', 'Velocity'], ['key', 'Key'], ['wheel', 'Mod wheel'], ['random', 'Random']];
  const NOTES = [['1/32', .125], ['1/16 trip', 1 / 6], ['1/16', .25], ['1/8 trip', 1 / 3], ['1/16 dot', .375], ['1/8', .5], ['1/8 dot', .75], ['1/4', 1], ['1/2', 2], ['1/1', 4]]; // name, quarter notes
  const MODULES = ['m1', 'm2', 'm3', 'm4'], KINDS = {steps: 'Step sequencer', knob: 'Macro knob'}, LONGEST = 32, OCTAVES = 24; // semitones that a level of 1 stands for
  const lately = p => ({...p, hidden: true, late: true});
  const moduleSchema = m => [
    {id: m + 'Kind', def: ''}, {id: m + 'Steps', def: ''}, // the levels from -1 to 1, with spaces between
    {id: m + 'Note', label: 'Step', def: 2, min: 0, max: NOTES.length - 1, step: 1, names: NOTES.map(n => n[0])},
    {id: m + 'Shape', label: 'Shape', def: 'hold', options: [['hold', 'Hold'], ['glide', 'Glide'], ['fall', 'Fall'], ['rise', 'Rise']]},
    {id: m + 'Run', label: 'Starts', def: 'song', options: [['song', 'With the song'], ['note', 'With each note']]},
    {id: m + 'Snap', label: 'Levels', def: 'free', options: [['free', 'Free'], ['notes', 'Semitones']]},
    {id: m + 'Value', label: 'Value', def: 0, min: -1, max: 1, unit: '%', bipolar: true}
  ].map(lately);
  const schema = [...SLOTS.flatMap(c => [{id: c + 'From', def: ''}, {id: c + 'To', def: ''}, {id: c + 'Amt', def: 0, min: -1, max: 1}].map(lately)), ...MODULES.flatMap(moduleSchema)];
  const FALLBACK = Object.fromEntries(schema.map(p => [p.id, p.def]));
  /* A module's settings without its name in front: {kind, steps, note...}. Null when there is none. */
  const moduleOf = (p, m) => p[m + 'Kind'] ? Object.fromEntries(moduleSchema(m).map(({id}) => [id.slice(2).toLowerCase(), p[id] ?? FALLBACK[id]])) : null;
  const levels = text => text.split(' ').filter(Boolean).map(x => Math.max(-1, Math.min(1, +x || 0))).slice(0, LONGEST);
  const text = list => list.map(v => String(+v.toFixed(4))).join(' ');
  /* For presets: a step sequencer. `steps` counts semitones when `snap` is 'notes'. */
  const sequencer = (m, steps, {note = '1/16', shape = 'hold', run = 'song', snap = 'free'} = {}) => ({[m + 'Kind']: 'steps', [m + 'Steps']: text(steps.map(v => snap === 'notes' ? v / OCTAVES : v)), [m + 'Note']: NOTES.findIndex(n => n[0] === note), [m + 'Shape']: shape, [m + 'Run']: run, [m + 'Snap']: snap});
  const list = p => SLOTS.flatMap(c => p[c + 'From'] && p[c + 'To'] ? [{slot: c, from: p[c + 'From'], to: p[c + 'To'], amount: p[c + 'Amt'] ?? 0}] : []);
  /* Whether a cable leaves `from`, or arrives at one of `to`. */
  const uses = (p, ...ends) => SLOTS.some(c => p[c + 'From'] && p[c + 'To'] && (ends.includes(p[c + 'To']) || ends.includes('from ' + p[c + 'From'])));
  /* For presets: cables('lfo2 cutoff .3', ...). */
  const cables = (...all) => Object.fromEntries(all.flatMap((s, i) => { const [from, to, amount] = s.split(' '); return [[SLOTS[i] + 'From', from], [SLOTS[i] + 'To', to], [SLOTS[i] + 'Amt', +amount]]; }));
  const strength = a => Math.sign(a) * a * a; // fine near the middle

  const shaking = c => c.from === 'oscB' && (c.to === 'cutoff' || c.to === 'resonance'); // the filter swings as fast as a note

  /* A wave that jumps to another height at every turn. The same heights every time, from another place for each note. */
  const steps = new WeakMap(), TURN = 64;
  const stepBuffer = ctx => {
    if (!steps.has(ctx)) {
      const n = 256, b = ctx.createBuffer(1, n * TURN, ctx.sampleRate), d = b.getChannelData(0);
      let seed = 11;
      for (let i = 0; i < n; i++) { seed = seed * 16807 % 2147483647; d.fill(seed / 1073741823.5 - 1, i * TURN, (i + 1) * TURN); }
      steps.set(ctx, b);
    }
    return steps.get(ctx);
  };
  const LFO2 = [
    {id: 'lfo2Shape', label: 'Shape of LFO 2', group: 'LFO 1', def: 'sine', options: [['sine', 'Sine'], ['triangle', 'Triangle'], ['square', 'Square'], ['sawtooth', 'Saw'], ['steps', 'Random steps']], icons: true, late: true},
    {id: 'lfo2Rate', label: 'Rate of LFO 2', short: 'Rate 2', group: 'LFO 1', def: 1, min: .02, max: 30, curve: 'log', unit: 'Hz', late: true}
  ];

  /* The step sequencers of one synth, as sound that loops: every note plays the same buffer from its own place in it. */
  const RATE = 8000, SOFT = .003, FINEST = 4000; // samples a second, the seconds it takes to a new level, and the most samples in a step
  class Rack {
    constructor(ctx) { this.ctx = ctx; this.made = new Map(); }
    get engine() { return DAW.engines.get(this.ctx); }
    get beat() { return this.engine?.clock.beat ?? .5; }
    /* {buffer, speed, each, key}: `each` is how many samples a step has. Null when there are no steps. */
    loop(m, p) {
      const it = moduleOf(p, m), steps = it && levels(it.steps);
      if (!steps?.length) return null;
      const length = NOTES[it.note][1] * this.beat, key = [it.steps, it.shape, length].join();
      if (this.made.get(m)?.key === key) return this.made.get(m);
      const each = Math.min(FINEST, Math.round(length * RATE)), speed = each / RATE / length, soft = Math.min(each / 2, Math.round(SOFT * RATE * speed)) || 1;
      const buffer = this.ctx.createBuffer(1, each * steps.length, RATE), d = buffer.getChannelData(0), n = steps.length;
      const ends = steps.map((v, i) => ({hold: [v, v], glide: [v, steps[(i + 1) % n]], fall: [v, -1], rise: [-1, v]})[it.shape]);
      for (let i = 0; i < n; i++) {
        const [a, b] = ends[i], before = ends[(i + n - 1) % n][1];
        for (let k = 0; k < each; k++) {
          const v = a + (b - a) * (it.shape === 'fall' ? 1 - (1 - k / each) ** 3 : k / each);
          d[i * each + k] = k < soft ? before + (v - before) * (.5 - .5 * Math.cos(Math.PI * k / soft)) : v;
        }
      }
      const loop = {buffer, speed, each, key, n, length, run: it.run};
      this.made.set(m, loop);
      return loop;
    }
    /* Which step it is at, counted with a fraction, at the clock time t for a note that began at `start`. */
    place(loop, p, m, t, start) {
      const song = (p[m + 'Run'] ?? 'song') === 'song' ? this.engine?.songTime(t) ?? null : null, x = (song ?? t - start) / loop.length;
      return ((x + 1e-6) % loop.n + loop.n) % loop.n;
    }
  }

  /* The cables of one note. `voice` has addSource(node, time), `lfo`, `p`, and reaches[id] = {span, to()}: what an amount of 1
     comes to, and the params it moves as [param, factor]. A voice can have `links`, cables of its own that have a knob each: {slot, from, to, value}. */
  class Cables {
    constructor(voice, note, velocity, t) {
      Object.assign(this, {voice, note, velocity, t, ctx: voice.ctx, nodes: new Map(), plugs: new Map(), modules: {}, luck: DAW.chance(voice.ctx, t, note) * 2 - 1});
      this.set(voice.p, true);
      if (voice.slid) this.recalm(t, voice.slid, t + voice.p.glide * 2.5);
    }
    gain(v) { const g = this.ctx.createGain(); g.gain.value = v; return g; }
    /* The node of a source, made when the first cable needs it. */
    source(id) {
      if (this.nodes.has(id)) return this.nodes.get(id);
      const {ctx, voice, t} = this, p = voice.p, late = Math.max(t, DAW.now(ctx));
      let node = null;
      const one = () => { const c = ctx.createConstantSource(); voice.addSource(c, late); return c; };
      const env = shape => { const g = this.gain(0); one().connect(g); this[id] = new DAW.Env(g.gain, shape, t); return g; };
      if (id === 'lfo1') node = voice.lfo;
      else if (id === 'lfo2') {
        node = this.gain(1);
        this.wave = node;
        this.setWave(p, true);
      }
      else if (id === 'env2') node = env({a: p.fAttack, d: p.fDecay, s: p.fSustain});
      else if (id === 'env1') node = env({a: p.attack, d: p.decay, s: p.sustain});
      else if (id === 'velocity' || id === 'key' || id === 'random') { const c = one(); c.offset.value = {velocity: this.velocity / 127, key: (this.note - 60) / 12, random: this.luck}[id]; node = c; }
      else if (id === 'wheel') node = voice.wheel ??= this.gain(1); // see SoundSource.lean
      else if (MODULES.includes(id)) {
        const kind = p[id + 'Kind'];
        if (!kind) return null;
        node = this.gain(1);
        this.modules[id] = {out: node, kind};
        this.setModule(id, p);
      }
      else node = voice.jack?.(id) ?? null; // something only this kind of synth has
      this.nodes.set(id, node);
      return node;
    }
    setWave(p, first) {
      const {ctx, voice} = this, shape = p.lfo2Shape ?? 'sine', rate = p.lfo2Rate ?? 1, t = Math.max(this.t, DAW.now(ctx));
      const old = this.lfo2, to = (param, v) => { if (param.aimed === undefined) param.value = param.aimed = v; else DAW.aim(ctx, param, v, .01, true); };
      if (first || (shape === 'steps') !== !!this.lfo2.buffer) {
        if (old) DAW.at(ctx, () => old.disconnect());
        if (shape === 'steps') { this.lfo2 = ctx.createBufferSource(); this.lfo2.buffer = stepBuffer(ctx); this.lfo2.loop = true; voice.addSource(this.lfo2, t, Math.floor(DAW.chance(ctx, t, this.note) * 256) * TURN / ctx.sampleRate); }
        else { this.lfo2 = ctx.createOscillator(); voice.addSource(this.lfo2, t); }
        this.lfo2.connect(this.wave);
      }
      if (shape === 'steps') { to(this.lfo2.playbackRate, rate * TURN / ctx.sampleRate); return; }
      const wave = this.lfo2;
      if (wave !== old) wave.type = shape; else if (this.shape !== shape) DAW.at(ctx, () => { wave.type = shape; });
      this.shape = shape;
      to(wave.frequency, rate);
    }
    setModule(id, p) {
      const {ctx, voice} = this, x = this.modules[id], t = Math.max(this.t, DAW.now(ctx)), kind = p[id + 'Kind'];
      const start = (node, key, ...where) => { const old = x.node; if (old) DAW.at(ctx, () => old.disconnect()); x.node = node; x.key = key; node.connect(x.out); voice.addSource(node, t, ...where); };
      if (kind === 'knob') {
        if (x.key !== 'knob') { const c = ctx.createConstantSource(); c.offset.value = c.offset.aimed = p[id + 'Value'] ?? 0; start(c, 'knob'); }
        else DAW.aim(ctx, x.node.offset, p[id + 'Value'] ?? 0, .015, true);
        return;
      }
      const loop = kind === 'steps' ? p.rack.loop(id, p) : null, key = loop && loop.key + p[id + 'Run'];
      if (!loop) { x.node?.disconnect(); x.node = x.key = null; return; }
      if (key === x.key) return;
      const s = ctx.createBufferSource();
      s.buffer = loop.buffer; s.loop = true; s.playbackRate.value = loop.speed;
      start(s, key, p.rack.place(loop, p, id, t, this.t) * loop.each / RATE);
    }
    /* Plugs in, moves or takes out cables, also while the note sounds. */
    set(p, first) {
      const now = this.all(p), {ctx} = this;
      if (this.wave && !first) this.setWave(p);
      if (!first) for (const id in this.modules) this.setModule(id, p);
      for (const [slot, x] of this.plugs) { const c = now.find(c => c.slot === slot); if (!c || c.from !== x.from || c.to !== x.to) { DAW.aim(ctx, x.gain.gain, 0, .01, true); DAW.after(ctx, .1, () => { x.node.disconnect(x.gain); x.gain.disconnect(); }); this.plugs.delete(slot); } }
      if (first) this.calmed = this.calm(p, now);
      this.was = p;
      for (const c of now) {
        const reach = this.voice.reaches[c.to], v = this.reach(c) * (shaking(c) ? this.calmed : 1), x = this.plugs.get(c.slot);
        if (x) { if (x.v !== v) { x.v = v; DAW.aim(ctx, x.gain.gain, v, .015, true); } continue; }
        const ends = reach?.to(), node = ends?.length && this.source(c.from);
        if (!node) continue;
        const at = first || shaking(c), gain = this.gain(at ? v : 0);
        if (at) gain.gain.aimed = v; else DAW.aim(ctx, gain.gain, v, .01, true);
        node.connect(gain);
        for (const [param, factor] of ends) if (factor === 1) gain.connect(param); else { const g = this.gain(factor); gain.connect(g).connect(param); }
        this.plugs.set(c.slot, {...c, v, node, gain});
      }
    }
    all(p) { return [...this.voice.links?.(p) ?? [], ...list(p)]; }
    reach(c) { const reach = this.voice.reaches[c.to]; return c.value ?? (reach ? strength(c.amount) * reach.span : 0); }
    /* How much of what oscillator B does to the filter is safe, from 0 to 1, also on the way from other settings or another pitch. See Voice.calm. */
    calm(p, now, was = p, from) {
      if (!now.some(shaking)) return 1;
      const all = to => now.filter(c => c.from === 'oscB' && c.to === to).reduce((n, c) => n + this.reach(c), 0), flat = x => [x, x];
      const goes = id => id === 'velocity' ? flat(this.velocity / 127) : id === 'key' ? flat((this.note - 60) / 12) : id === 'random' ? flat(this.luck) : p[id + 'Kind'] === 'knob' ? flat(p[id + 'Value'] ?? 0) : ['env1', 'env2', 'wheel'].includes(id) ? [0, 1] : [-1, 1];
      const others = to => now.filter(c => c.to === to && c.from !== 'oscB').reduce(([a, b], c) => { const [x, y] = goes(c.from).map(n => n * this.reach(c)); return [a + Math.min(x, y), b + Math.max(x, y)]; }, [0, 0]);
      return this.voice.calm?.(p, was, all('cutoff'), all('resonance'), others, from) ?? 1;
    }
    /* Changes that share at once, since one between two safe ones may not be safe. */
    jump(x, v, t) { const {gain} = x.gain; gain.cancelScheduledValues(t); gain.setValueAtTime(v, t); x.v = gain.aimed = v; }
    /* Gets ready for other settings, before the filter and the pitch move there. */
    brace(p) {
      const {ctx, was} = this, now = this.all(p), t = ctx.ahead === undefined ? ctx.currentTime : Math.max(ctx.before ?? ctx.ahead, this.t), had = this.calmed;
      this.calmed = this.calm(p, now, was, t < this.slide?.end ? this.slide.from : undefined);
      const turned = SLOTS.filter(c => p[c + 'From'] === 'oscB' && p[c + 'Amt'] !== was[c + 'Amt']), between = share => ({...p, ...Object.fromEntries(turned.map(c => [c + 'Amt', p[c + 'Amt'] * share + (was[c + 'Amt'] ?? 0) * (1 - share)]))});
      if (Math.min(had, this.calmed) === 1 && (!turned.length || [.25, .5, .75].every(share => { const x = between(share); return this.calm(x, this.all(x), was) === 1; }))) return; // the usual soft way
      for (const [slot, x] of this.plugs) if (shaking(x)) {
        const c = now.find(c => c.slot === slot && c.from === x.from && c.to === x.to), v = c ? this.reach(c) * this.calmed : 0;
        if (x.v !== v || t < this.slide?.end) this.jump(x, v, t);
      }
    }
    /* The same while the note slides from another pitch until time `end`, or bends. */
    recalm(t, from, end) {
      const {p} = this.voice, now = this.all(p), after = this.calmed = this.calm(p, now), during = from ? this.calm(p, now, p, from) : after;
      if (from) this.slide = {from, end};
      for (const c of now) if (shaking(c)) {
        const x = this.plugs.get(c.slot), v = this.reach(c);
        if (!x || x.v === v * after && during === after) continue;
        this.jump(x, v * during, t);
        if (during !== after) this.jump(x, v * after, end);
      }
    }
    glide(note, t, from) {
      const time = this.voice.p.glide;
      this.note = note; this.nodes.get('key')?.offset.setTargetAtTime((note - 60) / 12, t, .02);
      this.recalm(t, time > .001 && from, t + time * 2.5);
    }
    end(t, r) { this.env1?.end(t, r / 5); this.env2?.end(t, Math.max(this.voice.p.fRelease, .015) / 5); }
  }
  DAW.SynthRack = Rack; DAW.SynthCables = Cables; // prints.js notices when these change
  DAW.Routing = {MOST, SLOTS, SOURCES, LFO2, NOTES, MODULES, KINDS, LONGEST, OCTAVES, schema, moduleSchema, moduleOf, levels, text, list, uses, cables, sequencer, strength, Rack, Cables};
}
