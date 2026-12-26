'use strict';
/* Standard MIDI file reader. Returns {bpm, meter, parts: [{name, pan, voices: [{program, level}], notes}]}.
   A part is one channel of one track. It has a voice for each instrument it switches to. `level` is 1 for
   a file that never sets the volume. Notes are as in project.js, in seconds, with `v` the index of
   the voice, and `bend` and `vol` curves where the file moves the pitch wheel or volume. A part has `ctl` when the file
   uses the sustain pedal or the mod wheel, as a block does (see DAW.Ctl in automation.js). */
{
  const DRUMS = 128;
  const CONTROLS = {1: 'mod', 7: 'volume', 11: 'expression', 10: 'pan', 64: 'sustain'};
  DAW.readMidiFile = arrayBuffer => {
    const dv = new DataView(arrayBuffer), bad = () => new Error('This is not a MIDI file this app can read.');
    const cc = p => String.fromCharCode(dv.getUint8(p), dv.getUint8(p + 1), dv.getUint8(p + 2), dv.getUint8(p + 3));
    if (dv.byteLength < 14 || cc(0) !== 'MThd') throw bad();
    const division = dv.getUint16(12);
    if (division & 0x8000) throw new Error('This MIDI file uses film timecode, which is not supported.');
    const tempos = [], signs = [], lines = []; // lines: one for each channel of each track
    let p = 8 + dv.getUint32(4), trackNo = 0;
    while (p + 8 <= dv.byteLength) {
      const id = cc(p), end = Math.min(p + 8 + dv.getUint32(p + 4), dv.byteLength);
      p += 8;
      if (id !== 'MTrk') { p = end; continue; }
      let tick = 0, status = 0, name = '';
      const byChannel = new Map(), varint = () => { let v = 0, b; do { b = dv.getUint8(p++); v = v << 7 | b & 127; } while (b & 128); return v; };
      const line = ch => { if (!byChannel.has(ch)) byChannel.set(ch, {ch, notes: [], open: new Map(), moves: {}, param: [127, 127]}); return byChannel.get(ch); };
      try {
        while (p < end) {
          tick += varint();
          if (dv.getUint8(p) & 128) status = dv.getUint8(p++);
          if (status === 0xff) {
            const type = dv.getUint8(p++), len = varint();
            if (type === 0x51) tempos.push({tick, us: dv.getUint8(p) << 16 | dv.getUint8(p + 1) << 8 | dv.getUint8(p + 2)});
            if (type === 0x58) signs.push({tick, beats: dv.getUint8(p), unit: 2 ** dv.getUint8(p + 1)});
            if (type === 3 && !name) name = new TextDecoder().decode(new Uint8Array(arrayBuffer, p, len)).trim();
            p += len;
            if (type === 0x2f) break;
          } else if (status >= 0xf0) p += varint();
          else {
            const kind = status & 0xf0, c = line(status & 15), a = dv.getUint8(p++), b = kind === 0xc0 || kind === 0xd0 ? 0 : dv.getUint8(p++);
            const move = (what, v) => (c.moves[what] ??= []).push({tick, v});
            if (kind === 0xc0) move('program', a);
            if (kind === 0xe0) move('wheel', ((b << 7 | a) - 8192) / 8192);
            if (kind === 0xb0) {
              if (CONTROLS[a]) move(CONTROLS[a], b);
              if (a === 101) c.param[0] = b;
              if (a === 100) c.param[1] = b;
              if (a === 6 && !c.param[0] && !c.param[1]) move('range', b); // how far the pitch wheel reaches, in semitones
            }
            if (kind === 0x90 || kind === 0x80) {
              const on = c.open.get(a);
              if (on) { on.end = tick; c.open.delete(a); }
              if (kind === 0x90 && b) { const n = {tick, end: tick, note: a, vel: b}; c.notes.push(n); c.open.set(a, n); }
            }
          }
        }
      } catch (e) { if (!(e instanceof RangeError)) throw e; } // cut short: keep what was read
      trackNo++;
      for (const c of byChannel.values()) {
        for (const n of c.open.values()) n.end = tick;
        lines.push(Object.assign(c, {name: name || `Track ${trackNo}`}));
      }
      p = end;
    }
    if (!lines.some(c => c.notes.length)) throw new Error('This MIDI file has no notes in it.');
    tempos.sort((a, b) => a.tick - b.tick);
    const secs = tick => {
      let t = 0, at = 0, us = 500000;
      for (const m of tempos) { if (m.tick >= tick) break; t += (m.tick - at) * us; at = m.tick; us = m.us; }
      return (t + (tick - at) * us) / division / 1e6;
    };
    const parts = lines.filter(c => c.notes.length).map(c => {
      /* A track's own settings count first, since many files put every track on channel 1. Without any,
         those from a track that only sets things up for this channel do. */
      const moves = what => c.moves[what] ?? lines.find(x => x !== c && x.ch === c.ch && !x.notes.length && x.moves[what])?.moves[what] ?? [];
      const at = (list, tick, rest) => list.findLast(m => m.tick <= tick)?.v ?? rest;
      const [programs, volume, expression, wheel, range, pan] = ['program', 'volume', 'expression', 'wheel', 'range', 'pan'].map(moves);
      const loud = tick => (at(volume, tick, 100) / 100) ** 2 * (at(expression, tick, 127) / 127) ** 2;
      const bent = tick => at(wheel, tick, 0) * at(range, tick, 2);
      /* The value of `fn` through a note, as steps from its start. */
      const curve = (n, fn, ...lists) => {
        const out = [[0, fn(n.tick)]], ticks = [...new Set(lists.flat().map(m => m.tick))].filter(x => x > n.tick && x < n.end).sort((a, b) => a - b);
        for (const x of ticks) { const v = fn(x); if (v !== out.at(-1)[1]) out.push([secs(x) - secs(n.tick), v]); }
        return out;
      };
      const voices = [], index = new Map();
      const notes = c.notes.sort((a, b) => a.tick - b.tick).map(n => {
        const program = c.ch === 9 ? DRUMS : at(programs, n.tick, 0), vol = curve(n, loud, volume, expression), bend = curve(n, bent, wheel, range);
        if (!index.has(program)) { index.set(program, voices.length); voices.push({program, level: 0}); }
        const v = index.get(program);
        voices[v].level = Math.max(voices[v].level, ...vol.map(x => x[1]));
        return {t: secs(n.tick), d: Math.max(secs(n.end) - secs(n.tick), .02), note: n.note, vel: n.vel, v, vol, ...(bend.length > 1 || bend[0][1] ? {bend} : {})};
      });
      // each voice is as loud as its loudest moment, and a note says only where it is softer
      for (const n of notes) {
        const top = voices[n.v].level;
        n.vol = n.vol.map(([t, x]) => [t, top ? x / top : 1]);
        if (n.vol.every(([, x]) => x > .999)) delete n.vol;
      }
      const played = c.ch === 9 ? [] : [['sustain', v => +(v >= 64)], ['mod', v => v / 127]].flatMap(([kind, of]) => { const list = moves(kind).map(m => [secs(m.tick), of(m.v)]); return list.some(p => p[1]) ? [[kind, DAW.Ctl.lay(kind, [], list)]] : []; });
      return {...played.length && {ctl: Object.fromEntries(played)}, name: c.name, pan: DAW.clamp((at(pan, c.notes[0].tick, 64) - 64) / 63, -1, 1), voices, notes};
    });
    /* Time signatures by bar, as in meter.js. One that falls inside a bar moves to the nearest bar line. */
    const meter = [];
    signs.sort((a, b) => a.tick - b.tick);
    for (const s of signs) {
      const last = meter.at(-1) ?? {tick: 0, bar: 0, beats: 4, unit: 4};
      if (DAW.Meter.UNITS.includes(s.unit) && s.beats) meter.push({...s, bar: last.bar + Math.round((s.tick - last.tick) / (division * 4 / last.unit * last.beats))});
    }
    return {meter, bpm: tempos[0] ? Math.round(6e9 / tempos[0].us) / 100 : 120, parts};
  };
}
