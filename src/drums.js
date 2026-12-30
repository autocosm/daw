'use strict';
/* Drum machine: up to 16 drums, each with a sound of its own from the General MIDI instruments, the synth or a file.
   A drum is plain data, kept in the project:
     {id, name, note, kind, volume, pan, tune, decay, group, mute, solo, out, sends, color, effects,
      bank: {program, key, preset}, synth: {params, preset, drop, dropTime}, file: {fileId, name, start, end}}
   `note` is the MIDI note that plays it, so a pattern is an ordinary notes clip and everything that works on those works here.
   `kind` says which of the three sounds is used; the others are kept for when it changes back.
   `out` is the bus it plays into by itself, '' to play with the machine, and `sends` are like those of a strip: [{to, level, pre}].
   What becomes of them is in core.js, see Route. `color` is there once somebody chose one, and `effects`, in what is saved, when it has any of
   its own: while the app runs they are in the drum's strip, see DrumStrip in core.js. */
{
  const {clamp} = DAW, MOST = 16, LONG = 4; // a decay of LONG leaves the sound its own length
  const NAMES = {35: 'Low kick', 36: 'Kick', 37: 'Side stick', 38: 'Snare', 39: 'Clap', 40: 'Electric snare', 41: 'Floor tom', 42: 'Closed hat', 43: 'High floor tom', 44: 'Pedal hat', 45: 'Low tom',
    46: 'Open hat', 47: 'Mid tom', 48: 'High-mid tom', 49: 'Crash', 50: 'High tom', 51: 'Ride', 52: 'China cymbal', 53: 'Ride bell', 54: 'Tambourine', 55: 'Splash', 56: 'Cowbell', 57: 'Second crash',
    58: 'Vibraslap', 59: 'Second ride', 60: 'High bongo', 61: 'Low bongo', 62: 'Muted conga', 63: 'Open conga', 64: 'Low conga', 65: 'High timbale', 66: 'Low timbale', 67: 'High agogo', 68: 'Low agogo',
    69: 'Cabasa', 70: 'Maracas', 71: 'Short whistle', 72: 'Long whistle', 73: 'Short guiro', 74: 'Long guiro', 75: 'Claves', 76: 'High woodblock', 77: 'Low woodblock', 78: 'Muted cuica', 79: 'Open cuica', 80: 'Muted triangle', 81: 'Open triangle'};
  const flat = {filterType: 'lowpass', cutoff: 18000, resonance: 0, keyTrack: 0, fVel: 0, attack: .001, sustain: 0, release: .05, reverb: 0};
  /* Synth patches for drums. `key` is the note they are played on; `drop` is how many semitones the pitch falls, in `dropTime` seconds. */
  const S = (name, key, drop, dropTime, params) => ({cat: 'Synth drums', name, key, drop, dropTime, params: {...flat, ...params}});
  const SYNTH = [
    S('Deep kick', 31, 30, .05, {oscAShape: 'sine', oscALevel: 1, decay: .9, drive: .12, level: 1.2}),
    S('Punchy kick', 33, 36, .03, {oscAShape: 'sine', oscALevel: 1, noise: .05, decay: .45, drive: .3, level: 1.1}),
    S('Tight snare', 54, 7, .03, {oscAShape: 'triangle', oscALevel: .9, noise: .9, filterType: 'highpass', cutoff: 170, decay: .32, level: 1.5}),
    S('Noise clap', 60, 0, .02, {oscALevel: 0, noise: 1, filterType: 'bandpass', cutoff: 1500, resonance: .5, decay: .34, level: 1.5}),
    S('Synth closed hat', 84, 0, .02, {oscAShape: 'square', oscBShape: 'square', oscBSemi: 6, oscALevel: .1, fm: 3.3, noise: .7, filterType: 'highpass', cutoff: 8200, decay: .09, level: .9}),
    S('Synth open hat', 84, 0, .02, {oscAShape: 'square', oscBShape: 'square', oscBSemi: 6, oscALevel: .1, fm: 3.3, noise: .7, filterType: 'highpass', cutoff: 7600, decay: .75, level: .8}),
    S('Synth low tom', 43, 9, .08, {oscAShape: 'sine', oscALevel: 1, noise: .04, decay: .7, level: 1.4}),
    S('Synth high tom', 52, 9, .07, {oscAShape: 'sine', oscALevel: 1, noise: .04, decay: .5, level: 1.4}),
    S('Synth cowbell', 79, 0, .02, {oscAShape: 'square', oscBShape: 'square', oscBSemi: -7, oscALevel: 1, oscBLevel: 1, filterType: 'bandpass', cutoff: 1100, resonance: 1, decay: .4, level: 1.2}),
    S('Rim click', 88, 5, .01, {oscAShape: 'triangle', oscALevel: 1, noise: .1, filterType: 'highpass', cutoff: 700, decay: .06, level: 1.1}),
    S('Long sub kick', 29, 38, .035, {oscAShape: 'sine', oscALevel: 1, decay: 2.4, drive: .28, level: 1.05}),
    S('Snap snare', 57, 12, .02, {oscAShape: 'triangle', oscALevel: .7, noise: 1, filterType: 'highpass', cutoff: 420, decay: .2, drive: .25, level: 1.3}),
    S('Crisp hat', 96, 0, .02, {oscAShape: 'square', oscBShape: 'square', oscBSemi: 7, oscALevel: .08, fm: 4.2, noise: .55, filterType: 'highpass', cutoff: 10500, decay: .05, level: 1.1}),
    S('Synth cymbal', 90, 0, .02, {oscAShape: 'square', oscBShape: 'square', oscBSemi: 6, oscALevel: .12, fm: 5, noise: .8, filterType: 'highpass', cutoff: 5600, decay: 2.2, level: .7}),
    S('Hand drum', 58, 5, .025, {oscAShape: 'sine', oscBShape: 'sine', oscBSemi: 7, oscALevel: 1, fm: .35, noise: .06, cutoff: 4200, decay: .34, level: 1.3}),
    S('Wood tap', 81, 3, .008, {oscAShape: 'sine', oscBShape: 'sine', oscBSemi: 9, oscALevel: 1, fm: .9, cutoff: 6500, decay: .11, level: 1.2}),
    S('Synth shaker', 72, 0, .02, {oscALevel: 0, noise: 1, filterType: 'bandpass', cutoff: 6800, resonance: 1, attack: .018, decay: .13, level: 1}),
    S('Zap', 57, 48, .12, {oscAShape: 'sawtooth', cutoff: 7000, decay: .3, level: .7})
  ];
  const BANK = Object.entries(NAMES).map(([key, name]) => ({cat: 'Drum kit', name, program: 128, key: +key}));
  const TONAL = DAW.gm.filter(g => g.program < 128).map(g => ({...g, key: 60}));

  const stem = DAW.stem = name => name.replace(/\.\w+$/, '');
  let count = 0;
  const uid = () => `d${Date.now().toString(36)}${(count++).toString(36)}`;
  const make = (d = {}) => ({id: uid(), name: 'Drum', note: 36, kind: 'bank', volume: 0, pan: 0, tune: 0, decay: LONG, group: 0, mute: false, solo: false, out: '', sends: [], ...structuredClone(d),
    bank: {program: 128, key: 38, preset: 'Snare', ...d.bank},
    synth: {preset: SYNTH[0].name, key: SYNTH[0].key, drop: SYNTH[0].drop, dropTime: SYNTH[0].dropTime, ...d.synth, params: {...DAW.types.synth.defaults(), ...(d.synth?.params ?? SYNTH[0].params)}},
    file: {fileId: '', name: '', start: 0, end: 1, ...d.file}});
  const mac = (key, more) => ({name: NAMES[key], note: key, bank: {program: 128, key, preset: NAMES[key]}, ...more});
  /* A drum with a synth sound. `turned` are the settings of that sound which this kit has its own way. */
  const synthetic = (note, sound, more, turned) => { const {name, cat, params, ...rest} = SYNTH.find(s => s.name === sound); return {name: NAMES[note], note, kind: 'synth', synth: {...rest, preset: name, params: {...params, ...turned}}, ...more}; };
  const cuts = {group: 1};
  /* The kits. Drums stand where the listener sees them on a stage: the hats right of the middle, low toms on the left.
     All of them have something on the notes of a kick, snare, clap, hats, toms, rim and cowbell, so that a beat plays on whichever kit it is given. */
  const KITS = {
    'Studio kit': [mac(36), mac(38, {pan: .05}), mac(39, {pan: -.15, volume: -1}), mac(42, {...cuts, pan: .3, volume: -2}), mac(46, {...cuts, pan: .3, volume: -3, decay: 1.4}), mac(45, {pan: -.35, tune: -2, volume: -1}),
      mac(50, {pan: .25, volume: -1}), mac(49, {pan: .45, volume: -4}), mac(51, {pan: -.45, volume: -2}), mac(56, {pan: .2, volume: -5, decay: .5})],
    'Analog kit': [synthetic(36, 'Deep kick', {}, {decay: .75, drive: .2}), synthetic(38, 'Tight snare', {pan: .05}, {cutoff: 200, decay: .28}), synthetic(39, 'Noise clap', {pan: -.15, volume: 5.5}, {resonance: 2}), synthetic(42, 'Synth closed hat', {...cuts, pan: .25, volume: 1}),
      synthetic(46, 'Synth open hat', {...cuts, pan: .25, volume: -1}, {decay: .6}), synthetic(45, 'Synth low tom', {pan: -.4, volume: -2}), synthetic(50, 'Synth high tom', {pan: .35, volume: -2}), synthetic(37, 'Rim click', {pan: -.3}),
      synthetic(56, 'Synth cowbell', {pan: .4, volume: -4}, {decay: .3}), synthetic(49, 'Synth cymbal', {pan: -.2, volume: -1})],
    'Mixed kit': [synthetic(36, 'Punchy kick', {}, {noise: .08, drive: .4}), mac(38, {pan: .05, tune: -1}), synthetic(39, 'Noise clap', {pan: -.2, volume: 3.5}, {cutoff: 1900, decay: .28}), mac(42, {...cuts, pan: .25, volume: -2, decay: .25}), mac(46, {...cuts, pan: .25, volume: -3, decay: 1}),
      synthetic(45, 'Synth low tom', {pan: -.4, volume: -2}, {noise: .12}), synthetic(50, 'Synth high tom', {pan: .35, volume: -2}, {noise: .12}), mac(49, {pan: .4, volume: -4}), mac(54, {pan: -.35, volume: -3}), mac(56, {pan: -.25, volume: -5, tune: 2, decay: .4})],
    'Trap kit': [synthetic(36, 'Long sub kick', {name: 'Sub kick'}), synthetic(38, 'Snap snare'), synthetic(39, 'Noise clap', {pan: -.1, volume: 3}, {cutoff: 1800, resonance: 1.5, decay: .3, drive: .2}), synthetic(42, 'Crisp hat', {...cuts, pan: .15, volume: 3}),
      synthetic(44, 'Crisp hat', {...cuts, name: 'Low hat', pan: -.2, volume: 1, tune: -5}, {cutoff: 7800, decay: .07}), synthetic(46, 'Synth open hat', {...cuts, pan: .15, volume: 1}, {cutoff: 9000, decay: .45}), synthetic(37, 'Rim click', {pan: -.4, volume: -1, tune: 3}),
      synthetic(56, 'Wood tap', {name: 'Wood tap', pan: .45, volume: -2}), synthetic(45, 'Synth low tom', {pan: -.3, volume: -4, tune: 3}, {drive: .3, decay: .5}), synthetic(50, 'Synth high tom', {pan: .3, volume: -3, tune: 2}, {drive: .3, decay: .35}), synthetic(49, 'Synth cymbal', {pan: .3, volume: -1}, {decay: 1.6})],
    'Percussion kit': [synthetic(36, 'Deep kick', {name: 'Frame drum', volume: 3}, {decay: .5, drive: 0, noise: .03}), synthetic(38, 'Hand drum', {name: 'Open conga', pan: -.2, tune: -2}, {decay: .42}),
      synthetic(39, 'Hand drum', {name: 'Muted conga', group: 2, pan: -.2, tune: -1}, {noise: .22, decay: .1}), synthetic(42, 'Synth shaker', {name: 'Shaker', pan: .5, volume: -1}), mac(54, {note: 46, pan: -.5, volume: -4}),
      synthetic(45, 'Hand drum', {name: 'Low conga', pan: -.35, tune: -7}, {decay: .5}), synthetic(47, 'Hand drum', {name: 'Low bongo', pan: .25, tune: 4, volume: -1}, {decay: .22}), synthetic(50, 'Hand drum', {name: 'High bongo', pan: .35, tune: 9}, {decay: .17}),
      synthetic(76, 'Wood tap', {name: 'Woodblock', pan: .15, volume: -3}), synthetic(37, 'Wood tap', {name: 'Claves', pan: -.1, volume: -3, tune: 8}, {decay: .08}),
      synthetic(56, 'Synth cowbell', {name: 'Bell', pan: .6, volume: -9, tune: 12}, {resonance: 3, decay: 1.1})]
  };

  /* For parts of a project that are rendered without its buses. `x` is a channel's data. */
  const pads = (x, fn) => x.sources?.drums ? {...x, sources: {...x.sources, drums: {...x.sources.drums, pads: x.sources.drums.pads.map(fn)}}} : x, NOWHERE = 'none';
  DAW.DrumWays = {
    home: x => pads(x, p => ({...p, out: '', sends: []})),                    // every drum plays in the machine
    without: x => pads(x, p => ({...p, out: p.out && NOWHERE, sends: []})),   // the drums that play elsewhere are missing
    to: (x, ways) => pads(x, p => ({...p, out: ways.get(p.id) ?? '', sends: []}))
  };

  /* One drum's way out: its sound, a gate that shapes the decay, then its pan and volume. Drums that go their own way have more:
       level -> loud -> after    for routes, with the machine's level in it, which the machine's own output has otherwise
       place -> soft -> before   the same without the drum's volume
     `tape` is where the recording of a single drum plays when the machine is frozen. It has the volume and the level in it. */
  class Pad {
    constructor(ctx, dest) {
      this.ctx = ctx; this.dest = dest;
      this.gate = ctx.createGain(); this.level = ctx.createGain(); this.place = ctx.createStereoPanner();
      this.gate.connect(this.place); this.place.connect(this.level);
      this.from = this.gate; this.mono = true;
      this.full = this.volume = 1;
    }
    /* What comes to the pan: the sound itself, or what its effects made of it. `one` says that it has a single channel, see DrumStrip.join. */
    take(from, one) {
      this.one = one;
      if (this.hold) this.hold.channelCount = one ? 1 : 2;
      if (from === this.from) return;
      if (this.hold) { this.from.disconnect(this.hold); from.connect(this.hold); }
      else if (!this.closed) { this.from.disconnect(this.place); from.connect(this.place); }
      this.from = from;
    }
    /* Whether it plays for nobody but the effects that listen to it. */
    shut(on) {
      if (on === !!this.closed) return;
      this.closed = on;
      const last = this.hold ?? this.from;
      if (on) last.disconnect(this.place); else last.connect(this.place);
    }
    /* Holds it back by some seconds, while effects on other drums take as long. */
    wait(seconds) {
      if (seconds > 0 && !this.hold) {
        this.hold = this.ctx.createDelay(1);
        this.hold.channelCountMode = 'explicit'; this.hold.channelCount = this.one ?? this.mono ? 1 : 2;
        if (!this.closed) { this.from.disconnect(this.place); this.hold.connect(this.place); }
        this.from.connect(this.hold);
      }
      if (this.hold) this.hold.delayTime.value = seconds;
    }
    /* Whether it is heard in the machine. */
    home(on, input) {
      if (on === this.homely && input === this.input) return;
      const was = this.homely;
      this.homely = on; this.input = input;
      if (on) this.level.connect(this.dest); else if (was) this.level.disconnect(this.dest);
      this.joinTape();
    }
    node(from, v) { const g = this.ctx.createGain(); g.gain.value = g.gain.aimed = v; from.connect(g); return g; }
    get after() {
      if (!this.post) { this.loud = this.node(this.level, this.full); this.post = this.node(this.loud, 1); this.taped?.connect(this.post); }
      return this.post;
    }
    get before() {
      if (!this.early) { this.soft = this.node(this.place, this.full); this.early = this.node(this.soft, 1); if (this.taped) this.unmade(); }
      return this.early;
    }
    unmade() { this.back = this.node(this.taped, 1 / Math.max(.001, this.volume)); this.back.connect(this.early); }
    get tape() {
      if (!this.taped) { this.taped = this.ctx.createGain(); this.taped.connect(this.after); if (this.early) this.unmade(); this.joinTape(); }
      return this.taped;
    }
    joinTape() {
      if (!this.taped || !this.input || !!this.homely === !!this.played) return;
      this.played = this.homely;
      if (this.homely) this.taped.connect(this.input); else this.taped.disconnect(this.input);
    }
    /* The machine's level and the drum's volume, as gains. */
    set(full, volume) {
      const aim = (g, v) => g && DAW.aim(this.ctx, g.gain, v, .01);
      this.full = full; this.volume = volume;
      aim(this.level, volume); aim(this.loud, full); aim(this.soft, full); aim(this.back, 1 / Math.max(.001, volume));
    }
    /* The sound source for `kind`, made the first time it is needed. */
    use(kind) {
      if (this.kind === kind) return;
      this.source?.panic();
      this.source?.output.disconnect();
      this.kind = kind;
      this.source = new DAW.types[{bank: 'midi', synth: 'synth', file: 'audio'}[kind]](this.ctx);
      this.source.output.connect(this.gate);
    }
    drop() { this.source?.panic(); this.source?.output.disconnect(); for (const n of [this.gate, this.hold, this.place, this.level, this.loud, this.soft, this.post, this.early, this.taped, this.back]) n?.disconnect(); }
  }

  class DrumSource extends DAW.SoundSource {
    static type = 'drums';
    static label = 'Drums';
    static schema = [
      {id: 'swing', label: 'Swing', group: 'Machine', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'level', label: 'Level', group: 'Machine', def: .8, min: 0, max: 1.5, unit: '%'}
    ];
    static MOST = MOST;
    static LONG = LONG;
    static NAMES = NAMES;
    static kits = Object.keys(KITS);
    static SOUNDS = ['name', 'note', 'kind', 'volume', 'pan', 'tune', 'decay', 'group', 'bank', 'synth', 'file']; // what a kit says about each drum
    static make = make;
    static sounds = {synth: SYNTH, bank: BANK};
    /* What a kit holds: the drums as they are before `make` completes them. */
    static inKit(name) { return KITS[name]; }
    constructor(ctx) {
      super(ctx);
      this.maxVoices = 64;
      this.nodes = new Map(); // drum id -> Pad
      this.strips = [];       // a DrumStrip for each drum, in order, once the machine is on a channel
      this.now = '';
      this.loadKit('Studio kit');
    }
    get current() { return this.pads.find(p => p.id === this.now) ?? this.pads[0]; }
    pad(note) { return this.pads.find(p => p.note === note); }
    setPads(pads) {
      this.pads = pads;
      if (pads.some(p => p.hue !== undefined)) { // drums that were moved keep their colors, see `arrange`, and others get one that is free
        const taken = new Set(), left = pads.filter(p => !(Number.isInteger(p.hue) && p.hue >= 0 && !taken.has(p.hue) && taken.add(p.hue)));
        for (const p of left) { p.hue = 0; while (taken.has(p.hue)) p.hue++; taken.add(p.hue); }
      }
      for (const [id, n] of this.nodes) if (!pads.some(p => p.id === id)) { this.hush(id); this.nodes.delete(id); setTimeout(() => n.drop(), 100); }
      for (const p of pads) if (!this.nodes.has(p.id)) this.nodes.set(p.id, new Pad(this.ctx, this.output));
      this.apply();
      this.setStrips();
      this.host?.branch();
    }
    /* Gives every drum its strip, and the strip the effects that come with the drum's data. */
    setStrips() {
      const {host} = this, {engine} = host ?? {}, had = new Map(this.strips.map(d => [d.pad.id, d]));
      if (!host) return;
      const was = engine.still;
      engine.still = true;
      try {
        this.strips = this.pads.map(p => {
          const d = had.get(p.id) ?? new DAW.DrumStrip(host, p, this.nodes.get(p.id)), {effects} = p;
          had.delete(p.id);
          d.pad = p;
          delete p.effects;
          if (Array.isArray(effects)) d.restore(effects);
          return d;
        });
        for (const d of had.values()) d.dispose();
      } finally { engine.still = was; }
      engine.route();
    }
    /* Puts the same drums in another order. `hue` is the place a drum had at first, which its color comes from, so that the color goes along. */
    arrange(pads) {
      this.pads.forEach((p, i) => { p.hue ??= i; });
      this.pads = pads;
      this.strips = pads.map(p => this.strip(p));
    }
    /* What there is to hear, for comparing: drums that were only moved make no difference. */
    get heard() { const d = this.toJSON(); return d.pads.some(p => p.hue !== undefined) ? {...d, pads: d.pads.toSorted((a, b) => a.hue - b.hue).map(({hue, ...p}) => p)} : d; }
    /* The strip of a drum. */
    strip(p) { return this.strips?.find(d => d.pad === p); }
    /* Call after a drum's `out` or `sends` changed. */
    reroute() { this.apply(); this.host?.branch(); }
    /* What the drums need routes for, see Channel.branch. */
    get ways() { return this.pads.flatMap(p => [...p.out && p.out !== NOWHERE ? [{pad: p, to: p.out, main: true}] : [], ...p.sends.map(d => ({pad: p, main: false, ...d}))]); }
    /* Drums whose bus is not there play in the machine. */
    known(is) { for (const p of this.pads) { if (p.out && p.out !== NOWHERE && !is(p.out)) p.out = ''; if (p.sends.some(d => !is(d.to))) p.sends = p.sends.filter(d => is(d.to)); const n = this.nodes.get(p.id); n?.home(!p.out, this.host?.input); } }
    /* The bus `id` goes away. What played into it goes on to `next`. */
    leave(id, next) {
      if (!this.pads.some(p => p.out === id || p.sends.some(d => d.to === id))) return;
      for (const p of this.pads) { if (p.out === id) p.out = next; p.sends = p.sends.filter(d => d.to !== id); }
      this.reroute();
    }
    /* Replaces every drum, by those of a built-in kit or by `pads`, see kits.js. The hits of a pattern go on to the drums on the same notes. */
    loadKit(name, pads = KITS[name]) {
      const own = p => { const d = this.strips.find(d => d.pad.note === p.note); return d?.effects.length ? {effects: d.effects.map(e => e.toJSON())} : {}; }; // the effects of a drum go on to the one that takes its place
      this.preset = name;
      this.setPads(pads.map(p => make({...p, ...own(p)})));
      this.now = this.pads[0].id;
    }
    /* A new drum on the first free note from the standard kit. */
    addPad(d = {}) {
      if (this.pads.length >= MOST) return null;
      const note = [36, 38, 42, 46, 39, 45, 50, 49, 51, 56, 37, 41, 43, 47, 48, 54, 70, 75, ...Array(128).keys()].find(n => !this.pad(n));
      const p = make({...(NAMES[note] ? mac(note) : {name: 'Drum', note}), ...d});
      this.setPads([...this.pads, p]);
      this.now = p.id;
      return p;
    }

    // ---------- the current drum's sound, for the list on the left
    library(pool) { const {kind} = this.current; return kind === 'file' ? [...pool.items.values()].filter(x => x.buffer && !x.id.startsWith('ice-')).map(x => ({cat: 'In this project', name: x.name, item: x})) : kind === 'bank' ? [...BANK, ...TONAL] : [...SYNTH, ...DAW.types.synth.presets]; }
    get chosen() { const p = this.current; return p.kind === 'file' ? p.file.name : p[p.kind].preset; }
    /* Whether a drum still has the name its sound came with, and so takes the name of its next sound. */
    plain(p) { return ['Drum', NAMES[p.note], p.bank.preset, p.synth.preset, stem(p.file.name)].includes(p.name); }
    loadPreset(s) {
      if (s.item) { this.setFile(this.current, s.item); return; }
      const p = this.current, own = !this.plain(p);
      if (p.kind === 'bank') p.bank = {program: s.program, key: s.key, preset: s.name};
      else p.synth = {preset: s.name, key: s.key ?? 60, drop: s.drop ?? 0, dropTime: s.dropTime ?? .05, params: {...DAW.types.synth.defaults(), ...s.params}};
      if (!own) p.name = s.name; // a drum that was named after its sound still is
      this.apply();
    }
    /* Gives a drum a file from the pool. */
    setFile(p, item) {
      if (this.plain(p)) p.name = stem(item.name).slice(0, 40);
      p.kind = 'file';
      p.file = {fileId: item.id, name: item.name, start: 0, end: 1};
      this.fetch(async () => item);
      this.apply();
    }
    get fileIds() { return this.pads.map(p => p.file.fileId).filter(Boolean); }
    /* Asks `load` for every file the drums need. See Project.loadFiles. */
    fetch(load) {
      this.files ??= new Map();
      for (const id of new Set(this.fileIds)) if (!this.files.get(id)) load(id).then(async f => { if (f.id === id && f.buffer) { this.files.set(id, await DAW.inMemory(f.buffer)); this.apply(); this.onfile?.(); } });
    }
    buffer(p) { return this.files?.get(p.file.fileId) ?? null; }

    apply(id) {
      super.apply(id);
      for (const p of this.pads ?? []) this.applyPad(p);
    }
    /* Sends the settings of one drum to its nodes. */
    applyPad(p) {
      const n = this.nodes.get(p.id), s = (n.use(p.kind), n.source);
      n.home(!p.out, this.host?.input);
      const q = p.synth.params;
      n.mono = p.kind === 'bank' || (p.kind === 'file' ? (this.buffer(p)?.numberOfChannels ?? 1) === 1 : !(q.reverb || q.chorus || q.delay || q.unison > 1));
      n.set(this.params.level, DAW.gainOf(p.volume));
      for (const x of this.host?.routes ?? []) if (x.pad === p && !x.main) { x.level = p.sends.find(d => d.to === x.to)?.level ?? x.level; x.place(); }
      DAW.aim(this.ctx, n.place.pan, p.pan, .01);
      if (p.kind === 'bank') { s.params.program = p.bank.program; s.params.tune = p.tune * 100; s.params.level = 1; s.apply(); }
      else if (p.kind === 'synth') { const same = JSON.stringify(s.params) === JSON.stringify(p.synth.params); s.params = {...p.synth.params}; if (!same) s.apply(); }
      else { Object.assign(s, {buffer: this.buffer(p)}); Object.assign(s.params, {mode: 'once', pitch: true, root: 60, start: p.file.start, end: p.file.end, fadeIn: .001, fadeOut: .005, level: 1}); s.apply('level'); }
      this.strip(p)?.join();
      this.guard();
    }
    /* A drum that is not heard, but that an effect listens to, plays on without being heard, as a muted track does. */
    guard() { for (const d of this.strips ?? []) d.node.shut(!!d.eared && !this.open(d.pad)); }
    hush(id, t = DAW.now(this.ctx)) { for (const v of this.voices) if (v.pad === id) v.kill(t); }
    struck() { return true; }
    get tail() { return Math.max(.05, ...this.pads.map(p => (this.nodes.get(p.id).source?.tail ?? 0) + (this.strip(p)?.effects.length ? this.strip(p).tail : 0))); }
    /* A drum is heard unless it is muted, or others are soloed. */
    open(p) { return this.pads.some(x => x.solo) ? p.solo : !p.mute; }

    startVoice(note, velocity, t) {
      const p = this.pad(note);
      if (!p || !this.open(p) && !this.strip(p)?.eared) return null;
      const n = this.nodes.get(p.id), s = n.source;
      for (const v of this.voices) { // a drum cuts off its own last hit, and the others in its group
        const o = v.pad === p.id ? p : p.group && this.pads.find(x => x.id === v.pad && x.group === p.group);
        if (!o || v.cut) continue;
        v.cut = true;
        v.kill(t);
      }
      const key = p.kind === 'bank' ? p.bank.key : (p.kind === 'synth' ? p.synth.key : 60) + p.tune;
      const v = s.startVoice(key, velocity, t);
      if (!v) return null;
      const w = {pad: p.id, release() {}, kill: at => v.kill(at)};
      v.onended = () => { for (const f of v.follow ?? []) f(); w.onended?.(); };
      const g = n.gate.gain;
      g.setValueAtTime(1, t);
      if (p.decay < LONG) g.setTargetAtTime(0, t + Math.min(.01, p.decay / 4), p.decay / 3);
      if (p.kind === 'synth') {
        const {attack, decay, sustain} = p.synth.params;
        if (p.synth.drop && v.oscs?.length) { // the fall in pitch that makes a kick or a tom
          const fall = this.ctx.createConstantSource();
          fall.offset.setValueAtTime(p.synth.drop * 100, t);
          fall.offset.setTargetAtTime(0, t, p.synth.dropTime / 3);
          for (const o of v.oscs) fall.connect(o.detune);
          fall.start(t);
          (v.follow ??= []).push(() => { fall.stop(); fall.disconnect(); });
        }
        v.release(t + attack + (sustain > .01 ? Math.min(decay, .5) : decay * 1.5)); // a hit lasts as long as its envelope, however short its step
      }
      return w;
    }

    toJSON() { return {params: this.params, preset: this.preset, pads: this.pads.map(p => { const e = this.strip(p)?.effects; return e?.length ? {...p, effects: e.map(x => x.toJSON())} : p; }), now: this.now}; }
    fromJSON(d) {
      super.fromJSON(d);
      if (!Array.isArray(d?.pads) || !d.pads.length) return;
      const text = (v, or) => typeof v === 'string' ? v : or, num = (v, or, lo, hi) => Number.isFinite(v) ? clamp(v, lo, hi) : or, synth = DAW.types.synth.defaults();
      this.setPads(d.pads.slice(0, MOST).map(x => {
        const p = make(x);
        p.id = text(x.id, p.id); p.name = text(x.name, 'Drum');
        if (!['bank', 'synth', 'file'].includes(p.kind)) p.kind = 'bank';
        p.note = num(x.note, 36, 0, 127); p.volume = num(x.volume, 0, -60, 6); p.pan = num(x.pan, 0, -1, 1); p.tune = num(x.tune, 0, -24, 24); p.decay = num(x.decay, LONG, .02, LONG); p.group = num(x.group, 0, 0, 3);
        p.out = text(x.out, '');
        p.sends = (Array.isArray(x.sends) ? x.sends : []).flatMap((d, i, all) => typeof d?.to === 'string' && d.to && all.findIndex(y => y?.to === d.to) === i ? [{to: d.to, level: num(d.level, DAW.SEND.def, -60, 6), pre: !!d.pre}] : []);
        if (!DAW.isColor(x.color)) delete p.color;
        if (!Array.isArray(p.effects)) p.effects = [];
        for (const k in p.synth.params) if (typeof p.synth.params[k] !== typeof synth[k]) p.synth.params[k] = synth[k];
        return p;
      }));
      this.now = text(d.now, '');
    }
    /* Undo: which drums there are, and what each plays, goes back. How they are set does not, as on other tracks. `flag` is 'mute' or 'solo' when
       turning all of those off is what is undone. */
    rewind(d, flag) {
      if (!d?.pads) return;
      const had = new Map(this.pads.map(p => [p.id, p]));
      this.preset = d.preset;
      if (Number.isFinite(d.params?.swing)) this.params.swing = d.params.swing; // the notes were moved by it, so it goes with them
      this.setPads(d.pads.map(x => {
        const p = had.get(x.id);
        if (!p) return make(x);
        const {name, note, kind, group, out = ''} = x, sends = (x.sends ?? []).map(d => ({...d, level: p.sends.find(y => y.to === d.to)?.level ?? d.level}));
        return Object.assign(p, {name, note, kind, group, out, sends, color: x.color, hue: x.hue, effects: x.effects ?? []}, flag ? {[flag]: x[flag]} : {}, p.bank.preset !== x.bank.preset ? {bank: x.bank} : {}, p.synth.preset !== x.synth.preset ? {synth: x.synth} : {}, p.file.fileId !== x.file.fileId ? {file: x.file} : {});
      }));
    }
  }
  DAW.register(DrumSource);
}
