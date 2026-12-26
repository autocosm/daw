'use strict';
/* DLS (Downloadable Sounds) reader and player. macOS keeps its General MIDI
   instruments in a file of this format, so this plays the Mac's own sounds.
   Units follow the DLS 2.2 spec: times are timecents, gains are 1/655360 dB. */
{
  const SRC = {none: 0, lfo: 1, vel: 2, key: 3, eg2: 5, vib: 9};
  const DST = {gain: 1, pitch: 3, pan: 4, lfoFreq: 0x104, lfoDelay: 0x105, vibFreq: 0x114, vibDelay: 0x115,
    attack: 0x206, decay: 0x207, release: 0x209, sustain: 0x20a, delay: 0x20b, hold: 0x20c,
    attack2: 0x30a, decay2: 0x30b, release2: 0x30d, sustain2: 0x30e, delay2: 0x30f, hold2: 0x310, cutoff: 0x500, q: 0x501};

  class DLSBank {
    constructor(arrayBuffer) {
      const dv = this.dv = new DataView(arrayBuffer);
      const cc = p => String.fromCharCode(dv.getUint8(p), dv.getUint8(p + 1), dv.getUint8(p + 2), dv.getUint8(p + 3));
      if (dv.byteLength < 12 || cc(0) !== 'RIFF') throw new Error('This is not a DLS sound bank.');
      if (cc(8) === 'sfbk') throw new Error('This is a SoundFont (.sf2). Choose a DLS file (.dls).');
      if (cc(8) !== 'DLS ') throw new Error('This is not a DLS sound bank.');
      // A LIST chunk is named by its list type
      const split = (start, end) => {
        const out = [];
        for (let p = start; p + 8 <= end;) {
          const size = dv.getUint32(p + 4, true), list = cc(p) === 'LIST';
          out.push({id: list ? cc(p + 8) : cc(p), head: p, start: p + (list ? 12 : 8), end: Math.min(p + 8 + size, end)});
          p += 8 + size + (size & 1);
        }
        return out;
      };
      const pick = (list, ...ids) => list.find(c => ids.includes(c.id));
      const u16 = p => dv.getUint16(p, true), i16 = p => dv.getInt16(p, true), u32 = p => dv.getUint32(p, true), i32 = p => dv.getInt32(p, true);

      const readWsmp = c => {
        if (!c) return null;
        const loopAt = c.start + u32(c.start);
        const loops = u32(c.start + 16);
        return {root: u16(c.start + 4), fine: i16(c.start + 6), gain: i32(c.start + 8) / 655360,
          loop: loops && loopAt + 16 <= c.end ? {start: u32(loopAt + 8), length: u32(loopAt + 12)} : null};
      };
      const readArt = list => {
        const out = [];
        for (const l of list.filter(c => c.id === 'lart' || c.id === 'lar2'))
          for (const a of split(l.start, l.end)) {
            if (a.id !== 'art1' && a.id !== 'art2') continue;
            let p = a.start + u32(a.start);
            for (let i = u32(a.start + 4); i > 0 && p + 12 <= a.end; i--, p += 12)
              out.push({src: u16(p), ctl: u16(p + 2), dst: u16(p + 4), scale: i32(p + 8) / 65536});
          }
        return out;
      };
      const readName = list => {
        const info = pick(list, 'INFO'), n = info && pick(split(info.start, info.end), 'INAM');
        if (!n) return '';
        let s = '';
        for (let p = n.start; p < n.end && dv.getUint8(p); p++) s += String.fromCharCode(dv.getUint8(p));
        return s.trim();
      };

      const top = split(12, dv.byteLength);
      const pool = pick(top, 'wvpl'), table = pick(top, 'ptbl'), lins = pick(top, 'lins');
      if (!pool || !lins) throw new Error('This sound bank has no instruments in it.');
      const byOffset = new Map();
      const waves = split(pool.start, pool.end).filter(c => c.id === 'wave').map(w => {
        const cs = split(w.start, w.end), fmt = pick(cs, 'fmt '), data = pick(cs, 'data');
        const wave = {wsmp: readWsmp(pick(cs, 'wsmp')), data,
          tag: fmt ? u16(fmt.start) : 0, channels: fmt ? u16(fmt.start + 2) : 1, rate: fmt ? u32(fmt.start + 4) : 22050, bits: fmt ? u16(fmt.start + 14) : 16};
        byOffset.set(w.head - pool.start, wave);
        return wave;
      });
      const cues = [];
      if (table) for (let i = 0, p = table.start + u32(table.start), n = u32(table.start + 4); i < n && p + 4 <= table.end; i++, p += 4)
        cues.push(byOffset.get(u32(p)) ?? waves[i]);

      this.name = readName(top);
      this.waves = cues.length ? cues : waves;
      this.instruments = split(lins.start, lins.end).filter(c => c.id === 'ins ').flatMap(c => {
        const cs = split(c.start, c.end), h = pick(cs, 'insh'), lrgn = pick(cs, 'lrgn');
        if (!h || !lrgn) return [];
        const bank = u32(h.start + 4), art = readArt(cs);
        const regions = split(lrgn.start, lrgn.end).filter(r => r.id === 'rgn ' || r.id === 'rgn2').flatMap(r => {
          const rs = split(r.start, r.end), rh = pick(rs, 'rgnh'), link = pick(rs, 'wlnk');
          const wave = link && this.waves[u32(link.start + 8)];
          if (!rh || !wave?.data) return [];
          let vlo = u16(rh.start + 4), vhi = u16(rh.start + 6);
          if (!vlo && !vhi) vhi = 127;
          const own = readArt(rs);
          return [{klo: u16(rh.start), khi: u16(rh.start + 2), vlo, vhi, group: u16(rh.start + 10), wave,
            wsmp: readWsmp(pick(rs, 'wsmp')) ?? wave.wsmp ?? {root: 60, fine: 0, gain: 0, loop: null},
            art: own.length ? own : art}];
        });
        return [{name: readName(cs), drum: bank >>> 31 === 1, bank: bank & 0x7fff, program: u32(h.start + 8) & 127, regions}];
      });
      if (!this.instruments.length) throw new Error('This sound bank has no instruments in it.');
      this.unreadable = waves.filter(w => w.tag !== 1 || ![8, 16, 24].includes(w.bits)).length;
      this.buffers = new Map();
    }
    find(program, drum) {
      const list = this.instruments.filter(i => i.drum === drum && (drum || i.program === program));
      return list.sort((a, b) => a.bank - b.bank || a.program - b.program)[0];
    }
    buffer(ctx, w) {
      if (this.buffers.has(w)) return this.buffers.get(w);
      let buf = null;
      if (w.tag === 1 && [8, 16, 24].includes(w.bits)) {
        const step = w.bits / 8 * w.channels, n = Math.floor((w.data.end - w.data.start) / step);
        if (n > 0) {
          buf = ctx.createBuffer(w.channels, n, w.rate);
          for (let c = 0; c < w.channels; c++) {
            const d = buf.getChannelData(c);
            for (let i = 0, p = w.data.start + c * w.bits / 8; i < n; i++, p += step)
              d[i] = w.bits === 16 ? this.dv.getInt16(p, true) / 32768
                : w.bits === 8 ? (this.dv.getUint8(p) - 128) / 128
                : (this.dv.getUint16(p, true) | this.dv.getInt8(p + 2) << 16) / 8388608;
          }
        }
      }
      this.buffers.set(w, buf);
      return buf;
    }
  }
  DAW.DLSBank = DLSBank;

  const secs = tc => tc === undefined || tc <= -32768 ? 0 : 2 ** (tc / 1200);
  const hz = cents => 8.1758 * 2 ** (cents / 1200);

  /* One region of one note. `o` holds the person's own adjustments from the MIDI module. */
  class DLSVoice {
    constructor(ctx, dest, bank, region, note, velocity, t, o) {
      const buffer = bank.buffer(ctx, region.wave), w = region.wsmp;
      this.ctx = ctx; this.group = region.group;
      const sum = {}, lfoTo = {}, vibTo = {}, egTo = {};
      let keyScale = 100, velGain = 1;
      for (const c of region.art) {
        if (c.ctl) continue; // needs a wheel or pedal, which rest at zero here
        if (c.src === SRC.key && c.dst === DST.pitch) { keyScale = c.scale / 128; continue; }
        if (c.src === SRC.vel && c.dst === DST.gain) { velGain = Math.min(1.5, Math.abs(c.scale) / 960); continue; }
        const into = c.src === SRC.lfo ? lfoTo : c.src === SRC.vib ? vibTo : c.src === SRC.eg2 ? egTo : sum;
        const k = c.src === SRC.key ? note / 128 : c.src === SRC.vel ? velocity / 128 : [SRC.none, SRC.lfo, SRC.vib, SRC.eg2].includes(c.src) ? 1 : 0;
        if (k) into[c.dst] = (into[c.dst] ?? 0) + c.scale * k;
      }
      const src = this.src = ctx.createBufferSource();
      src.buffer = buffer;
      src.playbackRate.value = 2 ** (((note - w.root) * keyScale + w.fine + (sum[DST.pitch] ?? 0)) / 1200);
      src.detune.value = o.tune;
      if (w.loop && w.loop.length > 0) {
        src.loop = true;
        src.loopStart = w.loop.start / region.wave.rate;
        src.loopEnd = (w.loop.start + w.loop.length) / region.wave.rate;
      }
      this.vca = ctx.createGain(); this.vca.gain.value = 0;
      const pan = ctx.createStereoPanner();
      pan.pan.value = DAW.clamp((sum[DST.pan] ?? 0) / 500, -1, 1);
      let node = src;
      this.stops = [src];
      const eg2 = {a: secs(sum[DST.attack2]), d: secs(sum[DST.decay2]) / 2, s: (sum[DST.sustain2] ?? 1000) / 1000};
      if (sum[DST.cutoff] !== undefined && sum[DST.cutoff] < 13500) {
        const f = ctx.createBiquadFilter();
        f.frequency.value = Math.min(hz(sum[DST.cutoff]), ctx.sampleRate / 2.1);
        f.Q.value = (sum[DST.q] ?? 0) / 10;
        if (egTo[DST.cutoff]) this.fenv = new DAW.Env(f.detune, {...eg2, peak: egTo[DST.cutoff]}, t);
        node = node.connect(f);
      }
      if (egTo[DST.pitch]) this.penv = new DAW.Env(src.detune, {...eg2, peak: egTo[DST.pitch], base: o.tune}, t);
      const lfo = (depth, rate, wait) => {
        if (!depth) return;
        const l = ctx.createOscillator(), g = ctx.createGain();
        l.frequency.value = rate; g.gain.value = depth;
        l.connect(g).connect(src.detune);
        l.start(t + wait); this.stops.push(l);
      };
      lfo(lfoTo[DST.pitch], hz(sum[DST.lfoFreq] ?? -851), secs(sum[DST.lfoDelay]));
      lfo(vibTo[DST.pitch], hz(sum[DST.vibFreq] ?? -851), secs(sum[DST.vibDelay]));
      lfo(o.vibrato, 5.2, .15);
      node.connect(this.vca).connect(pan).connect(dest);

      // Volume envelope: linear attack, then straight lines in decibels
      const db = w.gain + (sum[DST.gain] ?? 0) / 10 + 40 * Math.log10(Math.max(velocity, 1) / 127) * velGain;
      const e = this.env = {t0: t + secs(sum[DST.delay]), peak: .5 * 10 ** (db / 20)};
      e.t1 = e.t0 + Math.max(secs(sum[DST.attack]), .001) + o.attack;
      e.t2 = e.t1 + secs(sum[DST.hold]);
      const drop = DAW.clamp(1 - (sum[DST.sustain] ?? 1000) / 1000, 0, 1); // share of the 96 dB range
      e.t3 = e.t2 + Math.max(secs(sum[DST.decay]) * drop, .001);
      e.sus = e.peak * 10 ** (-96 * drop / 20);
      this.rel = Math.max(secs(sum[DST.release]), .05) * o.release;
      const g = this.vca.gain;
      g.setValueAtTime(0, e.t0);
      g.linearRampToValueAtTime(e.peak, e.t1);
      g.setValueAtTime(e.peak, e.t2);
      g.exponentialRampToValueAtTime(Math.max(e.sus, 1e-6), e.t3);
      src.onended = () => { pan.disconnect(); this.onended?.(); };
      src.start(t);
      if (src.loop && drop > .9) this.stopAll(e.t3 + .05); // has faded to silence
    }
    level(t) {
      const e = this.env;
      if (this.off && t >= this.off.t) return this.off.v * Math.exp(-(t - this.off.t) / this.off.tau);
      if (t <= e.t0) return 0;
      if (t < e.t1) return e.peak * (t - e.t0) / (e.t1 - e.t0);
      if (t < e.t2) return e.peak;
      if (t < e.t3) return e.peak * (Math.max(e.sus, 1e-6) / e.peak) ** ((t - e.t2) / (e.t3 - e.t2));
      return e.sus;
    }
    stopAll(t) { for (const s of this.stops) s.stop(t); }
    end(t, r) {
      const v = this.level(t), g = this.vca.gain, e = this.env;
      g.cancelScheduledValues(t);
      // canceling removes a ramp still under way, so redraw it up to this moment
      if (!this.off && t > e.t0 && t < e.t1) g.linearRampToValueAtTime(v, t);
      else if (!this.off && t > e.t2 && t < e.t3) g.exponentialRampToValueAtTime(Math.max(v, 1e-6), t);
      g.setValueAtTime(v, t);
      g.setTargetAtTime(0, t, r / 11);
      this.off = {t, v, tau: r / 11};
      this.stopAll(t + r + .02);
    }
    release(t) { this.end(t, this.rel); }
    kill(t) { this.end(t, .03); }
  }
  DAW.DLSVoice = DLSVoice;
}
