'use strict';
/* Audio: a loaded file played as an instrument from notes. Clips on the timeline are
   played by transport.js and pass through this module's output, so its level applies to them. */
{
  const P = (name, params) => ({cat: 'Ways to play', name, params});

  class Clip {
    constructor(src, t) { this.src = src; this.t = t; src.onended = () => { this.vca.disconnect(); this.onended?.(); }; }
    fade(t, r) {
      const g = this.vca.gain;
      if (g.cancelAndHoldAtTime) g.cancelAndHoldAtTime(t);
      else { const v = g.value; g.cancelScheduledValues(t); g.setValueAtTime(v, t); }
      g.setTargetAtTime(0, t, r / 5);
      this.src.stop(t + r * 1.4 + .01);
    }
    release(t) { if (!this.oneShot) this.fade(t, this.r); }
    kill(t) { this.fade(t, .012); }
  }

  class AudioSource extends DAW.SoundSource {
    static type = 'audio';
    static label = 'Audio';
    static schema = [
      {id: 'mode', label: 'When a key is played', group: 'Playing', def: 'once', options: [['once', 'Play to the end'], ['hold', 'Play while held'], ['loop', 'Loop while held']]},
      {id: 'pitch', label: 'Keys change', group: 'Playing', def: false, options: [[false, 'Nothing'], [true, 'Pitch and speed']]},
      {id: 'root', label: 'Original pitch at', group: 'Playing', def: 60, min: 24, max: 96, step: 1, unit: 'note', when: p => p.pitch},
      {id: 'start', label: 'Start', group: 'Sample', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'end', label: 'End', group: 'Sample', def: 1, min: 0, max: 1, unit: '%'},
      {id: 'transpose', label: 'Transpose', group: 'Sample', def: 0, min: -24, max: 24, step: 1, unit: 'st', bipolar: true},
      {id: 'fadeIn', label: 'Fade in', group: 'Sample', def: .003, min: .001, max: 5, curve: 'log', unit: 's'},
      {id: 'fadeOut', label: 'Fade out', group: 'Sample', def: .03, min: .005, max: 5, curve: 'log', unit: 's'},
      {id: 'level', label: 'Level', group: 'Output', def: 1, min: 0, max: 1.5, unit: '%'}
    ];
    static presets = [
      P('Whole file', {}),
      P('One-shot sample', {pitch: true}),
      P('Play while held', {mode: 'hold', pitch: true}),
      P('Looped instrument', {mode: 'loop', pitch: true, fadeOut: .15}),
      P('Slow pad from a file', {mode: 'loop', pitch: true, transpose: -12, fadeIn: .8, fadeOut: 1.5})
    ];
    constructor(ctx) {
      super(ctx);
      this.buffer = null; this.fileName = ''; this.fileId = '';
      this.whole = null; // see `ready`
    }
    setBuffer(buffer, fileName, fileId, range = {start: 0, end: 1}) {
      this.panic();
      Object.assign(this, {buffer, fileName, fileId, whole: null, fetching: null});
      Object.assign(this.params, range);
      this.onbuffer?.();
    }
    toJSON() { return {...super.toJSON(), fileId: this.fileId}; }
    fromJSON(d) { super.fromJSON(d); this.fileId = String(d?.fileId ?? ''); }
    /* What a voice plays: the file, once it is in memory. A long one (see reel.js) is fetched when keys or notes need it, and
       let go of when they have not for a minute. */
    get sound() { return this.buffer instanceof DAW.Reel ? this.whole : this.buffer; }
    /* A promise while the file is on its way, or null when it can play. */
    ready() {
      const reel = this.buffer;
      if (!(reel instanceof DAW.Reel)) return null;
      this.asked = performance.now();
      if (this.whole) return null;
      return this.fetching ??= reel.whole().then(b => {
        if (this.buffer !== reel) return;
        Object.assign(this, {whole: b, fetching: null});
        const look = () => { if (this.buffer !== reel) return; if (this.voices.size || performance.now() - this.asked < 6e4) setTimeout(look, 2e4); else this.whole = null; };
        look();
      });
    }
    get range() {
      const d = this.buffer?.duration ?? 0, a = this.params.start * d;
      return [a, Math.max(this.params.end * d, a + .01)];
    }
    makeClip(offset, semis, loop, peak, t) {
      let [a, b] = this.range;
      const {ctx} = this, src = ctx.createBufferSource();
      if (!semis) [t, offset, a, b] = [t, offset, a, b].map(x => DAW.whole(x, ctx.sampleRate));
      const c = new Clip(src, t);
      src.buffer = this.sound;
      c.rate = src.playbackRate.value = 2 ** (semis / 12);
      c.from = offset; c.r = this.params.fadeOut;
      c.vca = this.ctx.createGain();
      const g = c.vca.gain, len = (b - offset) / c.rate, fin = Math.min(this.params.fadeIn, len / 2), fout = Math.min(this.params.fadeOut, len / 2);
      g.value = 0;
      g.setValueAtTime(0, t);
      g.linearRampToValueAtTime(peak, t + fin);
      src.connect(c.vca).connect(this.output);
      if (loop) { src.loop = true; src.loopStart = a; src.loopEnd = b; src.start(t, offset); }
      else {
        g.setValueAtTime(peak, t + len - fout);
        g.linearRampToValueAtTime(0, t + len);
        src.start(t, offset, b - offset);
      }
      return c;
    }
    apply(id) {
      super.apply(id);
      if (id === 'start' && this.params.start > this.params.end - .001) this.params.start = Math.max(0, this.params.end - .001);
      if (id === 'end' && this.params.end < this.params.start + .001) this.params.end = Math.min(1, this.params.start + .001);
    }
    startVoice(note, velocity, t) {
      if (!this.sound) return null;
      const p = this.params;
      if (p.mode === 'once' && !p.pitch) for (const v of this.voices) v.kill(t); // every key restarts the same track
      const c = this.makeClip(this.range[0], (p.pitch ? note - p.root : 0) + p.transpose, p.mode === 'loop', (velocity / 127) ** 1.5, t);
      c.note = note;
      c.pitches = [c.src.detune];
      c.oneShot = p.mode === 'once';
      return c;
    }
    struck() { return true; }
    noteOn(note, velocity, t = this.soon) {
      const wait = this.ready(), want = this.want = {note};
      if (wait) { wait.then(() => { if (this.want === want) this.noteOn(note, velocity); }); return; }
      if (this.params.mode === 'once') for (const v of this.voices) if (v.note === note) v.kill(t);
      super.noteOn(note, velocity, t);
    }
    noteOff(note, t, how) {
      if (this.want?.note === note && this.params.mode !== 'once') this.want = null; // let go of before the file was there
      super.noteOff(note, t, how);
    }
    panic() { this.want = null; super.panic(); }
  }
  DAW.register(AudioSource);

  /* 16-bit WAV bytes from an AudioBuffer. */
  DAW.encodeWav = b => {
    const n = b.length, ch = b.numberOfChannels, out = new DataView(new ArrayBuffer(44 + n * ch * 2));
    const text = (p, s) => [...s].forEach((c, i) => out.setUint8(p + i, c.charCodeAt(0)));
    text(0, 'RIFF'); out.setUint32(4, 36 + n * ch * 2, true); text(8, 'WAVEfmt ');
    out.setUint32(16, 16, true); out.setUint16(20, 1, true); out.setUint16(22, ch, true);
    out.setUint32(24, b.sampleRate, true); out.setUint32(28, b.sampleRate * ch * 2, true); out.setUint16(32, ch * 2, true); out.setUint16(34, 16, true);
    text(36, 'data'); out.setUint32(40, n * ch * 2, true);
    for (let c = 0; c < ch; c++) { const d = b.getChannelData(c); for (let i = 0; i < n; i++) out.setInt16(44 + (i * ch + c) * 2, DAW.clamp(d[i], -1, 1) * 32767, true); }
    return out.buffer;
  };
  /* Two-bar drum loops at 104 beats a minute, for the example project. */
  const BEATS = {
    shaker: {70: 'xoxoxoxoxoxoxoxoxoxoxoxoxoxoxoxo'}, snap: {39: 'x'},
    main: {36: 'x.....x.x.......x.....x.x..x....', 38: '....x.......x.......x.......x..x', 42: 'x.x.x.x.x.x.x...x.x.x.x.x.x.x.x.', 46: '..............x.................'},
    busy: {36: 'x..x..x.x.......x..x..x.x.x.....', 38: '....x..x....x.......x..x....x...', 42: 'xxx.xxx.xxx.xx..xxx.xxx.xxx.xx..', 46: '..............x...............x.'},
    fill: {36: 'x.....x.x.......x.....x.x...x...', 38: '....x.......x.......x...x.xxxxxx', 42: 'x.x.x.x.x.x.x...x.x.x.x.........', 46: '..............x.................'}
  };
  DAW.testLoop = async (sampleRate, beat = 'main') => {
    const step = 60 / 104 / 4, len = step * (beat === 'snap' ? 3 : 32), ctx = new OfflineAudioContext(2, Math.round(len * sampleRate), sampleRate);
    for (const [note, row] of Object.entries(BEATS[beat]))
      [...row].forEach((c, i) => { if (c !== '.') DAW.drumHit(ctx, ctx.destination, +note, c === 'o' ? 55 : i % 4 ? 88 : 112, i * step + (i % 2 ? .012 : 0)); });
    return ctx.startRendering();
  };
}
