'use strict';
/* Demo songs: whole projects that come with the app, opened like any other. What is played is in demo-songs.js, this is what turns it into a project.

   DAW.demos lists them: {id, name, about, bpm, bars, meter, chords, sounds(pool, rate), write(score, sounds)}. `chords` has one name for each bar, or two with | between them.
   `DAW.openDemo(project, demo)` puts one in the project's place, as one undo step. A song is written with the same calls as everything else in the app
   (channels, presets, effects), so a preset or setting that is renamed has to be renamed there too: Score stops at a name it can't find.

   How notes are written, everywhere below: bars are parted by |, and every sign lasts one `step` (in quarter notes).
     .            silence
     -            the note before goes on
     c#5          a note, c4 being the middle C. Several at once: a3+c4+e4
     0 1 2, -1    in `over`: a note of the bar's chord, counted from its lowest. * is the whole chord
     !  ,         after a note: louder, softer
   Drums have one row of steps for each drum: x a hit, o a soft one, X a hard one, 2 to 8 a roll, . nothing. */
{
  const {clamp} = DAW;
  const LETTER = {c: 0, d: 2, e: 4, f: 5, g: 7, a: 9, b: 11};
  const KINDS = {'': [0, 4, 7], m: [0, 3, 7], 5: [0, 7], sus2: [0, 2, 7], sus4: [0, 5, 7], 6: [0, 4, 7, 9], m6: [0, 3, 7, 9], 7: [0, 4, 7, 10], m7: [0, 3, 7, 10], maj7: [0, 4, 7, 11], 9: [0, 4, 7, 10, 14], m9: [0, 3, 7, 10, 14], maj9: [0, 4, 7, 11, 14],
    add9: [0, 4, 7, 14], madd9: [0, 3, 7, 14], 13: [0, 4, 10, 14, 21], '7b9': [0, 4, 7, 10, 13], m7b5: [0, 3, 6, 10]};
  const pitch = name => {
    const m = /^([a-g])([#b]?)(-?\d)$/.exec(name);
    if (!m) throw new Error(`"${name}" is not a note`);
    return LETTER[m[1]] + {'#': 1, b: -1, '': 0}[m[2]] + 12 * (+m[3] + 1);
  };
  /* A chord's name as {root, tones}: its lowest note as 0 to 11, and what is above it in semitones. */
  const chord = name => {
    const m = /^([A-G])([#b]?)(.*)$/.exec(name), tones = m && KINDS[m[3]];
    if (!tones) throw new Error(`"${name}" is not a chord`);
    return {root: (LETTER[m[1].toLowerCase()] + {'#': 1, b: 11, '': 0}[m[2]]) % 12, tones};
  };
  const random = text => { let s = [...text].reduce((a, c) => Math.imul(a ^ c.charCodeAt(0), 16777619), 2166136261); return () => { s = s + 0x6d2b79f5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
  const found = (list, name, name_, where) => { const x = list.find(p => name_(p) === name); if (!x) throw new Error(`${where} has no "${name}"`); return x; };

  /* One track while it is written. Bars are counted from 1, as on the ruler. */
  class Part {
    constructor(score, channel) { Object.assign(this, {score, channel, next: random(channel.name)}); }
    get id() { return this.channel.id; }
    /* Puts notes ({b, d, note, vel}, in quarter notes from the start of the song) into blocks of `block` bars, from bar `from` up to and with bar `to`. */
    lay(from, to, notes, {block = 4, name = this.channel.name, pedal = false, bends, loose = true} = {}) {
      const {score, channel} = this, {beat} = score.project;
      for (let bar = from; bar <= to; bar += block) {
        const a = score.at(bar), z = score.at(Math.min(to + 1, bar + block));
        const mine = notes.filter(n => n.b >= a - 1e-6 && n.b < z - 1e-6).map(({b, d, note, vel, roll}) => {
          const t = Math.max(0, (b - a) * beat + (loose ? (this.next() - .4) * .009 : 0)); // people don't hit every note alike
          return {t, d: Math.min(d * beat, (z - a) * beat - t), note, vel: clamp(Math.round(vel + (loose ? (this.next() - .5) * 11 : 0)), 1, 127), ...roll ? {roll} : {}};
        });
        if (!mine.length) continue;
        const ctl = {};
        if (pedal) ctl.sustain = Array.from({length: Math.min(to + 1, bar + block) - bar}, (_, i) => [score.at(bar + i) - a, score.at(bar + i + 1) - a]).flatMap(([on, off]) => [[on * beat + .03, 1], [off * beat - .04, 0]]);
        const turned = bends?.filter(([b, k]) => score.at(b, k) >= a - 1e-6 && score.at(b, k) < z).map(([b, k, v]) => [(score.at(b, k) - a) * beat, v]);
        if (turned?.length) ctl.bend = turned;
        channel.clips.push({id: DAW.uid(), kind: 'notes', name, start: a * beat, offset: 0, length: (z - a) * beat, notes: mine, ...Object.keys(ctl).length ? {ctl} : {}});
      }
      return this;
    }
    /* Reads bars of signs. `tones` gives the notes that a sign stands for at a time in the song. */
    read(from, bars, step, {vel = 86, gate = .92}, tones) {
      const {score} = this, out = [];
      let last = [];
      bars.forEach((text, i) => {
        const a = score.at(from + i), long = score.at(from + i + 1) - a, signs = text.trim().split(/\s+/);
        if (signs.length * step < long - 1e-6) throw new Error(`${this.channel.name}, bar ${from + i}: ${signs.length} steps, not ${long / step}`);
        signs.slice(0, Math.round(long / step)).forEach((sign, k) => {
          if (sign === '-') { for (const n of last) n.d += step; return; }
          last = [];
          if (sign === '.') return;
          const [, body, force] = /^(.*?)([!,]?)$/.exec(sign), b = a + k * step;
          last = tones(body, b).map(note => ({b, d: step, note, vel: vel + {'!': 20, ',': -22, '': 0}[force]}));
          out.push(...last);
        });
      });
      for (const n of out) n.d *= gate;
      return out;
    }
    /* A melody from bar `from` on. */
    line(from, text, {step = .5, ...more} = {}) {
      const bars = text.split('|').filter(x => x.trim());
      return this.lay(from, from + bars.length - 1, this.read(from, bars, step, more, s => s.split('+').map(pitch)), more);
    }
    /* A pattern played over the song's chords. The chord's notes are stacked from `lo` up, in whatever order brings them closest to it, so that chords stay near each other.
       With `most`, chords of more notes leave out their root first, and then what is in the middle. With `root` the chord's own lowest note is at the bottom, as for a bass, and only its root and fifth are used unless `all`. */
    over(from, to, pattern, {step = .5, lo = 48, root = false, all = !root, most = 9, ...more} = {}) {
      const bars = pattern.split('|').filter(x => x.trim()), {score} = this;
      const stack = b => {
        const {root: r, tones} = chord(score.chordAt(b)), first = lo + (r - lo % 12 + 12) % 12;
        if (root) return (all ? tones : [0, tones.includes(6) ? 6 : 7]).map(t => first + t);
        return [...new Set((tones.length > most ? [...tones.slice(1, most), tones.at(-1)] : tones).map(t => lo + (r + t - lo % 12 + 24) % 12))].sort((x, y) => x - y);
      };
      const wide = Array.from({length: to - from + 1}, (_, i) => bars[i % bars.length]);
      return this.lay(from, to, this.read(from, wide, step, more, (s, b) => {
        const c = stack(b);
        if (s === '*') return c;
        if (!/^-?\d+$/.test(s)) throw new Error(`${this.channel.name}: what is "${s}"?`);
        const n = +s, k = (n % c.length + c.length) % c.length;
        return [c[k] + 12 * Math.floor(n / c.length)];
      }), more);
    }
    /* A drum pattern of `long` bars, from bar `from` up to and with bar `to`. rows: {36: 'x...', ...}. */
    beat(from, to, rows, {long = 2, steps = 16, swing = 0, ...more} = {}) {
      const {score} = this, notes = [], step = (score.at(from + 1) - score.at(from)) / steps, late = i => (i % 2 ? swing / 3 : 0);
      for (let bar = from; bar <= to; bar += long) for (const [note, row] of Object.entries(rows)) {
        if (row.length !== steps * long) throw new Error(`${this.channel.name}, ${note}: ${row.length} steps, not ${steps * long}`);
        [...row].forEach((c, i) => {
          if (c === '.' || bar + Math.floor(i / steps) > to) return;
          const b = score.at(bar) + (i + late(i)) * step, many = +c || 1, gap = (1 + (many > 1 ? late(i + 1) - late(i) : 0)) * step / many;
          for (let k = 0; k < many; k++) notes.push({b: b + k * gap, d: gap * .9, note: +note, vel: {x: i % 4 ? 90 : 108, o: 56, X: 124}[c] ?? 62 + Math.round(k * 44 / many), ...k ? {roll: k} : {}});
        });
      }
      return this.lay(from, to, notes.sort((a, b) => a.b - b.b), {block: long, loose: false, ...more});
    }
    /* A sound from the pool as a block. `more` can hold offset, fades, gain and curve. */
    sound(item, from, beat, length, more = {}) {
      const {score, channel} = this;
      channel.clips.push({id: DAW.uid(), kind: 'audio', name: item.name, fileId: item.id, start: score.at(from, beat) * score.project.beat, offset: 0, length: Math.min(length ?? Infinity, item.buffer.duration - (more.offset ?? 0)), ...more});
      if (!channel.source.buffer) channel.source.setBuffer(item.buffer, item.name, item.id);
      return this;
    }
    /* Settings of the sound that differ from its preset. */
    set(changes) { for (const k in changes) this.channel.source.set(k, changes[k]); return this; }
    to(bus, sends = {}) { if (bus) this.score.project.engine.send([this.channel], bus.id); return this.sends(sends); }
    /* How much goes to effects buses, in decibels: [[bus, -12], ...]. */
    sends(list) { if (Array.isArray(list)) this.channel.setSends(list.map(([bus, level]) => ({to: bus.id, level, pre: false}))); return this; }
    fx(...list) { this.score.fx(this.channel, ...list); return this; }
    /* One drum of a kit, by its note: something with effects of its own. */
    drum(note, changes = {}) { const s = this.channel.source, pad = s.pad(note); Object.assign(pad, changes); s.apply(); return s.strip(pad); }
    auto(id, ...points) { this.score.auto(this.channel, id, ...points); return this; }
  }

  class Score {
    constructor(project, demo) {
      Object.assign(this, {project, demo, lanes: new Map()});
      const signs = demo.meter ?? [[1, 4]];
      this.starts = [0]; // of every bar, in quarter notes
      for (let bar = 1; bar <= demo.bars; bar++) this.starts.push(this.starts.at(-1) + signs.findLast(s => s[0] <= bar)[1]);
      project.meter.load(signs.map(([bar, beats]) => ({bar: bar - 1, beats, unit: 4})));
      if (demo.chords && demo.chords.length !== demo.bars) throw new Error(`${demo.name}: ${demo.chords.length} chords for ${demo.bars} bars`);
    }
    /* Quarter notes from the start of the song to a beat of a bar, both as on the ruler less one for the beat: at(5) is the start of bar 5. */
    at(bar, beat = 0) { return this.starts[bar - 1] + beat; }
    time(bar, beat = 0) { return this.at(bar, beat) * this.project.beat; }
    chordAt(b) {
      const i = this.starts.findLastIndex(s => s <= b + 1e-6), parts = this.demo.chords[i].split('|');
      return parts[Math.min(parts.length - 1, Math.floor((b - this.starts[i] + 1e-6) / (this.starts[i + 1] - this.starts[i]) * parts.length))];
    }
    /* strip: {vol, pan} for mono or {vol, sides: [left, right]}. */
    track(type, name, preset, {vol = 0, pan = 0, sides} = {}) {
      const c = this.project.addChannel(type, name);
      if (preset && type !== 'drums') c.source.loadPreset(found(DAW.types[type].presets, preset, p => p.name, type));
      if (type === 'drums') c.source.loadKit(preset);
      for (const k of ['reverb', 'delay', 'chorus']) if (c.source.params[k] > 0) c.source.set(k, 0); // the tracks share the rooms on effects buses, or every one would need an echo and a reverb of its own
      c.setStrip({volume: vol, ...sides ? {stereo: true, left: sides[0], right: sides[1]} : {stereo: false, pan}});
      return new Part(this, c);
    }
    bus(name, parts, vol = 0) { const b = this.project.addBus(parts.map(p => p.channel), name); b.setStrip({volume: vol}); return b; }
    /* An effects bus with one effect. */
    room(type, preset, changes = {}, vol = 0) { const b = this.project.addEffectsBus(type), [e] = b.effects; this.dress(e, preset, changes); b.setStrip({volume: vol}); return b; }
    dress(e, preset, changes = {}, key) {
      const C = e.constructor;
      if (preset) e.usePreset(found(C.presets, preset, p => p[0], C.label));
      if (key) e.key = key;
      for (const [k, v] of Object.entries(changes)) {
        if (e.bands) { if (k === 'gain') e.setGain(v); else e.setBand(+k, v); }
        else if (!C.schema.some(p => p.id === k)) throw new Error(`${C.label} has no setting "${k}"`);
        else e.set(k, v);
      }
      return e;
    }
    /* Adds effects to a chain: [type, preset or '', changes, id of the track it reacts to]. The flat EQ that every track begins with is the first 'eq'. */
    fx(chain, ...list) {
      for (const [type, preset, changes, key] of list) {
        const flat = type === 'eq' && chain.effects.find(e => e.bands && e.preset === 'Flat' && e.gain === 0);
        this.dress(flat || chain.addEffect(type), preset, changes, key);
      }
    }
    /* Automation: points are [bar, beat, value]. `id` as in automation.js, with fx.<type>.<setting> for the first effect of that kind. */
    auto(chain, id, ...points) {
      const [kind, who, ...rest] = id.split('.');
      if (kind === 'fx') { const e = chain.effects.find(e => e.constructor.type === who); id = `fx.${e?.id}.${rest.join('.')}`; }
      const lane = DAW.Lanes.clean(chain, [{id, points: points.map(([bar, beat, v]) => [this.time(bar, beat), v])}]);
      if (lane[0]?.points.length !== points.length) throw new Error(`${chain.name ?? 'Master'}: ${id} can't be automated like this`);
      this.lanes.set(chain, [...this.lanes.get(chain) ?? [], ...lane]);
    }
    /* A stunt for `beats` quarter notes, on the whole mix or on some tracks. */
    stunt(kind, bar, beat, beats, set = {}, parts = []) { this.project.stunts.add({kind, start: this.time(bar, beat), length: beats * this.project.beat, set, to: parts.map(p => p.id)}); }
    done() { for (const [chain, lanes] of this.lanes) chain.setLanes(lanes); this.project.engine.route(); }
  }

  /* Rejects with everything as it was if the song can't be made. */
  DAW.openDemo = async (project, demo) => {
    const sounds = await demo.sounds?.(project.pool, project.engine.ctx.sampleRate);
    project.mark();
    try {
      project.fresh(demo.name);
      project.bpm = demo.bpm;
      project.volume = demo.volume ?? 1;
      const score = new Score(project, demo);
      demo.write(score, sounds);
      score.done();
    } catch (e) { const back = project.past.pop(); project.clear(); project.fromJSON(back); project.onswap?.(); project.changed(); throw e; }
    project.onswap?.();
    project.changed();
  };
}
