'use strict';
/* Sampler: recorded instruments. sampler-library.js says what there is, docs/tools/samples.py makes it from recordings.

   The recordings are not part of the page. Those of an instrument are fetched when a track first plays it, the middle layer first, so that it can be
   played soon, and kept in the browser's storage for the next time. All tracks and all exports share what was decoded.

   A recording that stops while its sound still rings has a loop at its end, brought to an even level. The note takes over the fading there. */
{
  const {clamp, mtof} = DAW, R = DAW.Routing, {synth: Synth} = DAW.types, {secs, pct, P} = DAW.synthParts, LOUD = .95, TOP = 20000;

  // ---------- the library
  const FEW = 6; // files fetched at once
  class Instrument {
    constructor({zones, ...about}) {
      Object.assign(this, about);
      this.zones = zones.map(([key, layer, gain, cents, from, to, fall]) => ({key, layer, gain: 10 ** (gain / 20), cents, loop: to ? [from, to] : null, fall: fall ?? 0, buffer: null}));
      this.middle = Math.floor((this.tops.length - 1) * .6);
      this.order = this.zones.toSorted((a, b) => Math.abs(a.layer - this.middle) - Math.abs(b.layer - this.middle));
      this.keys = [Math.min(...this.zones.map(z => z.key)), Math.max(...this.zones.map(z => z.key))];
      this.state = 'idle'; this.error = '';
    }
    get done() { return this.zones.filter(z => z.buffer).length / this.zones.length; }
    get playable() { return this.zones.every(z => z.buffer || z.layer !== this.middle); }
    get rings() { return this.zones.some(z => z.loop); }
    /* All of its recordings, as a promise. One that could not be had is asked for again. */
    load() {
      if (this.state === 'failed') this.loading = null;
      return this.loading ??= this.fetch();
    }
    async fetch() {
      const decoder = new OfflineAudioContext(1, 1, 44100), todo = this.order.filter(z => !z.buffer), store = `sampler-${this.id}-`, mine = `${store}${this.rev}/`;
      this.state = 'loading'; this.error = '';
      DAW.sampler.tell?.(`Loading ${this.name}, ${(this.bytes / 1e6).toFixed(1)} MB. It can be played as soon as its middle layer is there.`);
      const worker = async () => {
        for (let z; (z = todo.shift());) {
          const name = `${z.key}-${z.layer}`, had = await DAW.files.get(mine + name);
          let bytes = had instanceof ArrayBuffer ? had : null;
          if (!bytes) {
            const answer = await fetch(`samples/${this.id}/${name}.mp3`);
            if (!answer.ok) throw new Error(answer.status === 404 ? 'they are not where this DAW was opened from' : `the answer was ${answer.status}`);
            bytes = await answer.arrayBuffer();
            DAW.files.put(mine + name, bytes.slice(0));
          }
          z.buffer = await decoder.decodeAudioData(bytes);
        }
      };
      try {
        await Promise.all(Array.from({length: FEW}, worker));
        this.state = 'ready';
        DAW.sampler.tell?.(`${this.name} is loaded.`);
        for (const k of await DAW.files.keys() ?? []) if (typeof k === 'string' && k.startsWith(store) && !k.startsWith(mine)) DAW.files.remove(k); // of an older version
      } catch (e) {
        todo.length = 0;
        this.state = 'failed'; this.error = `The sounds of ${this.name} could not be loaded: ${e instanceof TypeError ? 'there is no connection' : e.message}.`;
        DAW.sampler.tell?.(this.error);
        throw new Error(this.error);
      }
    }
    /* The recording for a key and a layer: the nearest key, and rather another layer than one that is far away. */
    zone(note, layer) {
      let best = null, least = Infinity;
      for (const z of this.zones) if (z.buffer) { const cost = Math.abs(note - z.key) + 5 * Math.abs(layer - z.layer) + (z.key > note ? .1 : 0); if (cost < least) { least = cost; best = z; } }
      return best;
    }
    layerOf(velocity) { const i = this.tops.findIndex(top => velocity <= top); return i < 0 ? this.tops.length - 1 : i; }
  }
  const all = new Map(DAW.samplerLibrary.map(x => [x.id, new Instrument(x)])), first = [...all.keys()][0];
  DAW.sampler = {
    all: [...all.values()], tell: null,
    get: id => all.get(id) ?? all.get(first),
    /* For whoever renders: waits until these instruments are whole. */
    load: ids => Promise.all([...new Set(ids)].map(id => DAW.sampler.get(id).load())),
    of: data => (data.channels ?? []).filter(c => c.sources.sampler && c.type === 'sampler' && !c.frozen?.length).map(c => c.sources.sampler.params?.instrument)
  };

  // ---------- settings
  const shared = (id, more) => ({...Synth.schema.find(p => p.id === id), ...more}), group = name => Synth.schema.filter(p => p.group === name), of = p => DAW.sampler.get(p.instrument);
  const bi = (id, label, group, short = label) => ({id, label, short, group, def: 0, min: -1, max: 1, unit: '%', bipolar: true});
  const SCHEMA = [
    {id: 'instrument', def: first, hidden: true},
    bi('touch', 'Softer or harder', 'Recording', 'Touch'), pct('velTone', 'Velocity to tone', 'Recording', 1, 1, 'Vel tone'), pct('velocity', 'Velocity to volume', 'Recording', .75, 1, 'Vel vol'),
    {id: 'start', label: 'Start', group: 'Recording', def: 0, min: 0, max: 1.5, unit: 's'}, {...pct('endless', 'Endless', 'Recording', 0), when: p => of(p).rings},
    {id: 'oct', label: 'Octave', group: 'Pitch', def: 0, min: -3, max: 3, step: 1, bipolar: true}, {id: 'semi', label: 'Semitones', short: 'Semi', group: 'Pitch', def: 0, min: -12, max: 12, step: 1, bipolar: true}, {id: 'fine', label: 'Fine', group: 'Pitch', def: 0, min: -50, max: 50, step: 1, unit: 'ct', bipolar: true},
    {id: 'cutoff', label: 'Brightness', short: 'Bright', group: 'Tone', def: TOP, min: 100, max: TOP, curve: 'log', unit: 'Hz', top: 'Open'}, shared('resonance', {group: 'Tone', def: 0, short: 'Reso'}), pct('fVel', 'Softer is darker', 'Tone', 0, 1, 'Vel dark'), shared('fAmount', {group: 'Tone'}),
    {id: 'lowCut', label: 'Low cut', group: 'Tone', def: 20, min: 20, max: 1000, curve: 'log', unit: 'Hz', none: 'Off'},
    {id: 'width', label: 'Stereo width', short: 'Width', group: 'Stereo', def: 1, min: 0, max: 1.5, unit: '%', when: p => of(p).sides > 1}, pct('keyPan', 'Keys from left to right', 'Stereo', 0, 1, 'Key pan'),
    pct('tremolo', 'Tremolo', 'Tremolo', 0, 1, 'Depth'), {id: 'tremRate', label: 'Tremolo rate', short: 'Rate', group: 'Tremolo', def: 5.6, min: .1, max: 12, curve: 'log', unit: 'Hz', fixed: true}, pct('tremPan', 'Tremolo from side to side', 'Tremolo', 0, 1, 'Sides'),
    ...group('Envelope 2'),
    shared('attack', {def: .001}), shared('decay', {def: 1}), shared('sustain', {def: 1}), shared('release', {def: .25}),
    shared('lfoShape'), shared('lfoRate'), shared('lfoPitch'), shared('lfoFilter'), shared('lfoAmp'), ...R.LFO2,
    ...group('Effects'), ...group('Playing'), ...R.schema
  ];

  // ---------- a note
  class SampleNote extends DAW.Note {
    constructor(ctx, dest, p, zone, note, velocity, t, from) {
      super(ctx, dest, p, note);
      const src = this.src = ctx.createBufferSource(), fall = this.fall = ctx.createGain(), filter = this.filter = ctx.createBiquadFilter(), start = p.glide > .001 && from ? from : this.freq, {buffer, loop} = zone;
      Object.assign(this, {zone, velocity, began: t, instrument: p.instrument});
      src.buffer = buffer;
      src.connect(filter).connect(fall).connect(this.vca);
      this.pitches = [src.detune];
      src.playbackRate.value = src.playbackRate.aimed = this.rateOf(start);
      const skip = clamp(p.start, 0, buffer.duration * .8), speed = this.rateOf(this.freq) * 2 ** ((p.oct * 1200 + p.semi * 100 + p.fine + zone.cents) / 1200);
      this.skip = skip; this.speed = speed;
      this.addSource(this.lfo, t);
      if (loop) { src.loop = true; [src.loopStart, src.loopEnd] = loop; }
      this.addSource(src, t, skip);
      const lasts = this.fade(t, p.endless);
      this.tweak(p, true);
      if (start !== this.freq) this.glideTo(note, t);
      this.amp = new DAW.Env(this.vca.gain, {a: p.attack, d: p.decay, s: p.sustain, peak: LOUD * zone.gain * (velocity / 127) ** (2 * p.velocity)}, p.attack > .003 || skip ? t : Math.max(0, t - .0022)); // open by the time the hammer strikes
      this.cables = new R.Cables(this, note, velocity, t);
      if (p.keyPan > 0) this.reaches.pan.to()[0][0].value = clamp((note - 60) / 36, -1, 1) * p.keyPan;
      if (lasts < 600) for (const s of this.sources) s.stop(t + lasts);
    }
    rateOf(freq) { return freq / mtof(this.zone.key); }
    /* How the sound dies away. Before its loop the recording does that itself, and `endless` holds against it. Gives the seconds until nothing is left. */
    fade(t, endless) {
      const {gain} = this.fall, {loop, fall, buffer} = this.zone, {skip, speed} = this;
      if (!loop) return (buffer.duration - skip) / speed;
      const wait = Math.max(0, loop[0] - skip) / speed, lift = fall * endless * wait * speed / 20, slope = fall * (1 - endless) * speed; // decibels a second
      this.level = s => 10 ** (s < wait ? lift * s / wait : lift - slope * (s - wait) / 20);
      if (lift > .005) { gain.setValueAtTime(1, t); gain.exponentialRampToValueAtTime(10 ** lift, t + wait); gain.setValueAtTime(10 ** lift, t + wait); }
      if (slope > .02) gain.setTargetAtTime(0, t + wait, 20 / Math.LN10 / slope);
      return slope > .02 ? wait + 70 / slope : Infinity;
    }
    links(p) {
      const link = (slot, from, to, span = 1) => p[slot] ? [{slot, from, to, value: p[slot] * span}] : [];
      return [...link('lfoPitch', 'lfo1', 'pitch'), ...link('lfoFilter', 'lfo1', 'cutoff', 1200), ...link('lfoAmp', 'lfo1', 'trem', .5), ...link('fAmount', 'env2', 'cutoff', 1200)];
    }
    get reaches() {
      return this.reached ??= {
        pitch: {span: 2400, to: () => [[this.src.detune, 1]]}, cutoff: {span: 7200, to: () => [[this.filter.detune, 1]]}, resonance: {span: 24, to: () => [[this.filter.Q, 1]]},
        trem: {to: () => [[this.trem.gain, 1]]}, ...this.common
      };
    }
    tweak(p, first) {
      const {ctx} = this, to = (param, v) => first ? param.value = param.aimed = v : DAW.aim(ctx, param, v, .015, true), moves = p.fAmount || p.lfoFilter || R.uses(p, 'cutoff');
      this.p = p;
      to(this.src.detune, p.oct * 1200 + p.semi * 100 + p.fine + this.zone.cents);
      const bright = p.cutoff * 2 ** (-5 * p.fVel * (1 - this.velocity / 127));
      to(this.filter.frequency, p.cutoff >= TOP && !p.fVel && !moves ? ctx.sampleRate / 2 : Math.min(bright, ctx.sampleRate / 2)); // there, all of it passes
      to(this.filter.Q, p.resonance);
      if (this.wave !== p.lfoShape) { const wave = this.wave = p.lfoShape; if (first) this.lfo.type = wave; else DAW.at(ctx, () => { this.lfo.type = wave; }); }
      to(this.lfo.frequency, p.lfoRate);
      to(this.trem.gain, 1 - p.lfoAmp / 2);
      if (!first) this.cables.set(p);
    }
    glideTo(note, t) {
      this.note = note; this.freq = mtof(note);
      const {playbackRate} = this.src;
      playbackRate.cancelScheduledValues(t);
      playbackRate.setTargetAtTime(playbackRate.aimed = this.rateOf(this.freq), t, Math.max(this.p.glide, .001) / 4);
      this.cables?.glide(note, t);
    }
    /* The highest strings of a grand piano have no dampers. */
    release(t) { this.finish(t, this.note + 12 * this.p.oct >= DAW.sampler.get(this.instrument).free ? Math.max(this.p.release, UNDAMPED) : this.p.release); }
  }
  const UNDAMPED = 2.5;

  // ---------- what all notes of a track go through: stereo width, low cut, tremolo
  class Desk {
    constructor(ctx, out) {
      const gain = v => { const g = ctx.createGain(); g.gain.value = v; return g; };
      Object.assign(this, {ctx, gain, input: gain(1), cut: ctx.createBiquadFilter()});
      this.input.channelCount = 2; this.input.channelCountMode = 'explicit';
      const sides = ctx.createChannelSplitter(2), join = ctx.createChannelMerger(2), last = ctx.createChannelMerger(2);
      this.own = [gain(1), gain(1)]; this.other = [gain(0), gain(0)]; this.trem = [gain(1), gain(1)];
      this.input.connect(sides);
      for (const i of [0, 1]) { sides.connect(this.own[i], i); sides.connect(this.other[i], i); this.own[i].connect(join, 0, i); this.other[i].connect(join, 0, 1 - i); }
      this.cut.type = 'highpass'; this.cut.frequency.value = 0; this.cut.Q.value = -3;
      const apart = ctx.createChannelSplitter(2);
      join.connect(this.cut).connect(apart);
      for (const i of [0, 1]) { apart.connect(this.trem[i], i); this.trem[i].connect(last, 0, i); }
      last.connect(out);
    }
    /* The waves stand where they would be if they had always run through the song, so that parts recorded at different times join. */
    swing(rate) {
      const {ctx} = this, t = ctx.currentTime, turn = 2 * Math.PI * rate * ((ctx.songAt ?? 0) + t);
      if (!this.depth) { // left: a sine. Right: the same, later by up to half a turn, which is a mix of a sine and a cosine
        this.depth = this.gain(0); this.same = this.gain(1); this.late = this.gain(0);
        this.depth.connect(this.trem[0].gain); this.same.connect(this.trem[1].gain); this.late.connect(this.trem[1].gain);
      }
      for (const w of this.waves ?? []) { w.stop(); w.disconnect(); }
      this.waves = [0, Math.PI / 2].map((more, i) => {
        const w = ctx.createOscillator(), at = turn + more;
        w.frequency.value = w.frequency.aimed = rate;
        w.setPeriodicWave(ctx.createPeriodicWave(new Float32Array([0, Math.sin(at)]), new Float32Array([0, Math.cos(at)]), {disableNormalization: true}));
        if (!i) { w.connect(this.depth); w.connect(this.same); } else w.connect(this.late);
        w.start(t);
        return w;
      });
    }
    apply(p, sides) {
      const {ctx} = this, to = (param, v) => DAW.aim(ctx, param, v, .02), width = sides > 1 ? p.width : 1, late = p.tremPan * Math.PI, d = p.tremolo / 2;
      for (const i of [0, 1]) { to(this.own[i].gain, (1 + width) / 2); to(this.other[i].gain, (1 - width) / 2); to(this.trem[i].gain, 1 - d); }
      to(this.cut.frequency, p.lowCut > 20.5 ? p.lowCut : 0);
      if (d > 0 && !this.depth) this.swing(p.tremRate);
      if (this.depth) { to(this.depth.gain, d); to(this.same.gain, d * Math.cos(late)); to(this.late.gain, d * Math.sin(late)); for (const w of this.waves) to(w.frequency, p.tremRate); }
    }
  }

  // ---------- presets
  const {cables, sequencer} = R, on = (instrument, cat) => (name, more = {}) => P(cat, name, {instrument, reverb: .12, ...more}), grand = on('grand', 'Grand piano'), lofi = on('lofi', 'Lo-fi piano'), wurli = on('wurlitzer', 'Wurlitzer');
  const PRESETS = [
    grand('Concert grand'),
    grand('Soft grand', {level: .69, touch: -.55, velTone: .7, cutoff: 5200, fVel: .25, attack: .006, release: .4, reverb: .24, reverbSize: 2.6}),
    grand('Bright pop grand', {level: .66, touch: .4, velocity: .5, lowCut: 95, width: 1.25, reverb: .16, reverbSize: 1.6}),
    grand('Mono practice room', {level: 1.5, width: 0, touch: .1, lowCut: 130, cutoff: 7500, reverb: .2, reverbSize: .6}),
    grand('Ballroom from afar', {level: .53, touch: -.2, cutoff: 3000, lowCut: 120, release: 1.1, reverb: .7, reverbSize: 5.5, width: 1.3}),
    grand('Bowed grand', {level: 1.5, start: .3, attack: .9, endless: 1, touch: .1, release: 1.8, chorus: .2, reverb: .45, reverbSize: 4.5, cutoff: 6500}),
    grand('Sequenced gate', {level: 1.5, endless: 1, sustain: 1, release: .5, reverb: .3, delay: .22, delayTime: .36, ...sequencer('m1', [.4, -1, -.1, -1, .3, -.4, -1, 0], {shape: 'fall'}), ...cables('m1 volume 1', 'lfo2 pan .5'), lfo2Rate: .2}),
    lofi('Plain lo-fi piano', {level: .59, fVel: .35}),
    lofi('Worn tape', {level: .4, fVel: .4, cutoff: 4200, lowCut: 140, drive: .35, lfo2Shape: 'sine', lfo2Rate: .55, ...cables('lfo2 pitch .08'), reverb: .18}),
    lofi('Tape music box', {level: 1.18, oct: 2, fVel: .3, lowCut: 300, decay: .7, sustain: .2, release: .8, delay: .22, delayTime: .42, reverb: .35, reverbSize: 3, lfo2Rate: .8, ...cables('lfo2 pitch .07')}),
    lofi('Slowed-down piano', {level: .37, oct: -1, attack: .02, cutoff: 3000, release: 1.2, chorus: .25, reverb: .4, reverbSize: 4}),
    wurli('Stage Wurlitzer', {level: .69, reverb: .08}),
    wurli('Wurlitzer tremolo', {level: .92, tremolo: .55, reverb: .1}),
    wurli('Side-to-side tremolo', {level: .98, tremolo: .75, tremPan: 1, tremRate: 4.4, chorus: .15, reverb: .16}),
    wurli('Soft Wurlitzer', {level: .67, touch: -.5, velTone: .6, cutoff: 3800, tremolo: .3, tremRate: 4.8, reverb: .2}),
    wurli('Overdriven Wurlitzer', {level: .43, touch: .35, drive: .7, lowCut: 110, tremolo: .25, reverb: .08}),
    wurli('Endless reeds', {level: .39, endless: 1, attack: .35, start: .06, release: 1.4, touch: -.2, tremolo: .35, tremPan: .8, tremRate: 2.6, chorus: .3, reverb: .4, reverbSize: 4})
  ];

  class SamplerSource extends Synth {
    static type = 'sampler';
    static label = 'Sampler';
    static about = 'Recordings of real instruments, fuller than the ones of "midi": a grand piano in six strengths of touch, a lo-fi piano off old tape, a Wurlitzer electric piano. The first choice for piano and electric piano parts.';
    static schema = SCHEMA;
    static presets = PRESETS;
    static LINKS = [['lfo1', 'pitch', 'lfoPitch'], ['lfo1', 'cutoff', 'lfoFilter'], ['lfo1', 'volume', 'lfoAmp'], ['env2', 'cutoff', 'fAmount'], ['velocity', 'cutoff', 'fVel']];
    static SOURCES = R.SOURCES;
    static REACH = [['pitch', 'Pitch', 24, 'st'], ['cutoff', 'Brightness', 6, 'oct'], ['resonance', 'Resonance', 24, 'dB'], ['volume', 'Volume', 1, '%'], ['pan', 'Pan', 1, '%'], ['lfo1', 'Rate of LFO 1', 4, 'oct']];
    constructor(ctx) {
      super(ctx);
      this.maxVoices = 40; // a piano with its pedal down
      this.desk = new Desk(ctx, this.fx.input);
      this.want();
    }
    get instrument() { return DAW.sampler.get(this.params.instrument); }
    /* Fetches what it plays, once whoever makes it has also set it up. A track without notes that nobody has looked at waits: every new project has one. */
    want() {
      if (this.ctx.ahead !== undefined || this.ctx instanceof OfflineAudioContext || this.asked) return;
      this.asked = true;
      setTimeout(() => {
        this.asked = false;
        const c = DAW.engines.get(this.ctx)?.channels.find(c => c.sources.sampler === this);
        if (c && c.type === 'sampler' && !c.frozen && (this.used || c.clips.some(k => k.kind === 'notes'))) this.fetch();
      });
    }
    fetch() { const x = this.instrument; this.used = true; if (x.state === 'idle') x.load().catch(() => {}); return x; }
    /* A promise while it cannot play yet, or null. */
    ready() { const x = this.fetch(); return x.playable || x.state === 'failed' ? null : x.load().catch(() => {}); }
    apply(id) {
      super.apply(id);
      this.desk?.apply(this.params, this.instrument.sides);
      if (this.desk && (!id || id === 'instrument')) this.want();
    }
    woke() { super.woke(); if (this.desk.depth) this.desk.swing(this.params.tremRate); }
    /* Another instrument. A preset that nobody has turned anything of makes way for that instrument's first one. Otherwise only the recordings change. */
    choose(id) {
      const {params} = this, own = PRESETS.find(p => p.name === this.preset), same = own && Object.entries({...SamplerSource.defaults(), ...own.params}).every(([k, v]) => params[k] === v);
      if (same) { this.loadPreset(PRESETS.find(p => p.params.instrument === id)); return; }
      this.panic(); this.preset = '';
      this.set('instrument', id);
    }
    /* What a velocity plays: which layer, after the settings for touch. */
    layer(velocity) { const p = this.params; return this.instrument.layerOf(clamp(84 + (velocity - 84) * p.velTone + p.touch * 63, 1, 127)); }
    voice(note, velocity, t, from) {
      const x = this.fetch(), zone = x.playable && x.zone(note + 12 * this.params.oct + this.params.semi, this.layer(velocity));
      return zone ? new SampleNote(this.ctx, this.desk.input, this.patch, zone, note, velocity, t, from) : null;
    }
  }
  DAW.register(SamplerSource);
  Object.assign(DAW, {SampleNote, SamplerDesk: Desk, SAMPLER_UNDAMPED: UNDAMPED});
}
