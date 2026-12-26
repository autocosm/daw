'use strict';
/* MIDI: pick an instrument by name. Plays the Mac's own General MIDI bank once it is
   loaded; until then, or for a sound the bank lacks, plays a stand-in. */
{
  let bank = null;
  const shared = DAW.midiBank = {
    path: '/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.dls',
    onchange: null,
    get current() { return bank; },
    load(arrayBuffer, fileName, remember = true) {
      const b = new DAW.DLSBank(arrayBuffer); // throws with a readable reason
      b.fileName = fileName;
      bank = b;
      if (remember) DAW.files.put('midi-bank', {buffer: arrayBuffer, fileName});
      shared.onchange?.();
      return b;
    },
    async restore() {
      const saved = await DAW.files.get('midi-bank');
      if (saved && !bank) try { shared.load(saved.buffer, saved.fileName, false); } catch { /* unreadable copy: ask again */ }
    }
  };

  class MidiSource extends DAW.SoundSource {
    static type = 'midi';
    static label = 'MIDI';
    static schema = [
      {id: 'program', hidden: true, def: 0},
      {id: 'octave', label: 'Octave', group: 'Pitch', def: 0, min: -3, max: 3, step: 1, bipolar: true},
      {id: 'tune', label: 'Tune', group: 'Pitch', def: 0, min: -100, max: 100, step: 1, unit: 'ct', bipolar: true},
      {id: 'vibrato', label: 'Extra vibrato', short: 'Vibrato', group: 'Pitch', def: 0, min: 0, max: 50, unit: 'ct'},
      {id: 'attack', label: 'Slower attack', short: 'Attack', group: 'Tone', def: 0, min: 0, max: 2, unit: 's'},
      {id: 'release', label: 'Release', group: 'Tone', def: 1, min: .1, max: 6, curve: 'log', unit: '×'},
      {id: 'tone', label: 'Brightness', group: 'Tone', def: 18000, min: 200, max: 18000, curve: 'log', unit: 'Hz'},
      {id: 'level', label: 'Level', group: 'Output', def: .8, min: 0, max: 1.5, unit: '%'}
    ];
    static presets = DAW.gm.map(g => ({cat: g.cat, name: g.name, params: {program: g.program}}));
    /* A track can hold up to 16 instruments, called parts: {id, name, preset, params}. The panel and
       live playing use the `current` one. A note on the timeline names its part in `v`; a note
       without one, as on any track with a single instrument, belongs to the first. */
    static MOST = 16;
    static part(program = 0, changes = {}) {
      const {params, ...rest} = changes;
      return {id: DAW.uid(), name: '', preset: this.presets[program].name, ...rest, params: {...this.defaults(), program, ...params}};
    }
    constructor(ctx) {
      super(ctx);
      this.maxVoices = 64;
      this.nodes = new Map(); // part id -> {tone, level}
      this.setParts([MidiSource.part()]);
    }
    get current() { return this.parts.find(p => p.id === this.now) ?? this.parts[0]; }
    // the SoundSource contract speaks of one set of settings: those are the current part's
    get params() { return this.current.params; }
    set params(v) { if (this.parts) this.current.params = v; }
    get preset() { return this.current.preset; }
    set preset(v) { if (this.parts) this.current.preset = v; }

    setParts(parts) {
      this.parts = parts;
      for (const [id, n] of this.nodes) if (!parts.some(p => p.id === id)) {
        this.silence(id);
        this.nodes.delete(id);
        setTimeout(() => n.level.disconnect(), 200);
      }
      for (const p of parts) if (!this.nodes.has(p.id)) {
        const tone = this.ctx.createBiquadFilter(), level = this.ctx.createGain();
        tone.Q.value = 0;
        tone.connect(level).connect(this.output);
        this.nodes.set(p.id, {tone, level});
      }
      this.apply();
    }
    addPart(part) { this.setParts([...this.parts, part]); return part; }
    part(how) { return how ? this.parts.find(p => p.id === how.v) ?? this.parts[0] : this.current; }
    /* What a newly recorded note needs to find its instrument again. */
    stamp() { return this.parts.length > 1 ? {v: this.current.id} : {}; }
    slot(note, how) { return this.part(how).id + note; }
    struck(how) { return this.part(how).params.program === 128; }
    silence(id) {
      for (const v of [...this.voices]) if (v.part === id) { v.kill(DAW.now(this.ctx)); this.voices.delete(v); }
      for (const [slot, v] of [...this.held]) if (v.part === id) this.held.delete(slot);
    }

    /* Choosing another instrument keeps the person's tone settings. */
    loadPreset(preset) {
      this.silence(this.current.id);
      this.params.program = preset.params.program;
      this.preset = preset.name;
      this.apply();
    }
    turned(was) { super.turned(was, this.current.id + '.'); }
    apply() {
      for (const {id, params: p} of this.parts) {
        const n = this.nodes.get(id);
        DAW.aim(this.ctx, n.tone.frequency, p.tone, .02);
        DAW.aim(this.ctx, n.level.gain, p.level, .01);
      }
    }
    toJSON() { return {parts: this.parts, now: this.now}; }
    fromJSON(d) {
      const saved = d?.parts?.length ? d.parts : [d]; // before version 5 a track had one instrument
      this.setParts(saved.slice(0, MidiSource.MOST).map(x => {
        const p = MidiSource.part(0, {name: String(x?.name ?? ''), preset: String(x?.preset ?? '')});
        if (x?.id) p.id = String(x.id);
        for (const s of MidiSource.schema) if (typeof x?.params?.[s.id] === typeof s.def) p.params[s.id] = x.params[s.id];
        return p;
      }));
      this.now = d?.now;
    }
    /* Undo: which instruments the track has goes back, but not how each is set. */
    rewind(d) {
      if (!d?.parts) return;
      const had = new Map(this.parts.map(p => [p.id, p]));
      this.setParts(d.parts.map(p => had.get(p.id) ?? structuredClone(p)));
    }

    startVoice(note, velocity, t, how) {
      const part = this.part(how), p = part.params, drum = p.program === 128, inst = bank?.find(p.program % 128, drum) ?? null;
      const key = DAW.clamp(drum ? note : note + p.octave * 12, 0, 127);
      if (drum && [42, 44, 46].includes(key)) // a closed hat cuts off an open one
        for (const v of this.voices) if (v.hat && v.part === part.id) v.kill(t);
      const regions = inst?.regions.filter(r => key >= r.klo && key <= r.khi && velocity >= r.vlo && velocity <= r.vhi && bank.buffer(this.ctx, r.wave)).slice(0, 6);
      if (regions && !regions.length) return null; // the instrument has no sound on this key
      let v, tuned = [], dest = this.nodes.get(part.id).tone;
      const follow = [];
      if (how?.vol) { // the file moved this channel's volume while the note was held
        const g = this.ctx.createGain();
        this.ride(g.gain, how.vol, how.into, t);
        g.connect(dest);
        follow.push(() => g.disconnect());
        dest = g;
      }
      if (inst) {
        const o = {tune: p.tune, vibrato: p.vibrato, attack: p.attack, release: p.release};
        const parts = regions.map(r => new DAW.DLSVoice(this.ctx, dest, bank, r, key, velocity, t, o));
        tuned = parts.map(q => q.src.detune);
        let left = parts.length;
        v = {release: x => { if (!drum) parts.forEach(q => q.release(x)); }, kill: x => parts.forEach(q => q.kill(x))};
        for (const q of parts) q.onended = () => { if (!--left) v.onended?.(); };
      } else if (drum) v = DAW.drumHit(this.ctx, dest, key, velocity, t, p.tune);
      else {
        const s = DAW.standInPatch(p.program);
        v = new DAW.Voice(this.ctx, dest, {...s, oscAFine: s.oscAFine + p.tune, oscBFine: s.oscBFine + p.tune, lfoPitch: s.lfoPitch + p.vibrato, attack: s.attack + p.attack, release: s.release * p.release}, key, velocity, t);
        tuned = v.oscs.map(o => o.detune);
      }
      if (how?.bend && tuned.length) {
        const wheel = this.ctx.createConstantSource();
        wheel.offset.value = 0;
        this.ride(wheel.offset, how.bend, how.into, t, 100);
        for (const d of tuned) wheel.connect(d);
        wheel.start(t);
        follow.push(() => { wheel.stop(); wheel.disconnect(); });
      }
      v.part = part.id;
      v.hat = drum && key === 46;
      v.follow = follow;
      v.pitches = tuned;
      return v;
    }
    /* Plays a curve of [seconds into the note, value] steps onto `param`, starting `into` seconds in. */
    ride(param, curve, into = 0, t, scale = 1) {
      const first = curve.findLast(([at]) => at <= into) ?? curve[0];
      param.setValueAtTime(first[1] * scale, t);
      for (const [at, value] of curve) if (at > into) param.setTargetAtTime(value * scale, t + at - into, .004);
    }
  }
  DAW.register(MidiSource);
}
