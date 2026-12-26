'use strict';
/* Time signatures: where bars and beats fall in the project. A list of changes, each from the start of a
   bar until the next one: {id, bar, beats, unit}, with bars counted from 0 and `unit` 4 for quarter
   notes, 8 for eighths. The tempo always counts quarter notes. Changes are kept by bar and clips by
   time, so a new signature moves the bar lines and leaves the music where it is. */
{
  const {clamp} = DAW, NEAR = 1e-6; // seconds: closer than this is on the line
  DAW.Meter = class {
    static UNITS = [2, 4, 8, 16];
    static MOST = 32;
    constructor(project) { this.project = project; this.load(); }
    load(list) {
      const ok = (list ?? []).filter(m => m && this.constructor.UNITS.includes(m.unit) && m.beats >= 1 && m.bar >= 0);
      this.list = [...new Map(ok.map(m => [Math.round(m.bar), {id: m.id || DAW.uid(), bar: Math.round(m.bar), beats: clamp(Math.round(m.beats), 1, this.constructor.MOST), unit: m.unit}])).values()];
      this.sort();
      if (this.list[0]?.bar !== 0) this.list.unshift({id: DAW.uid(), bar: 0, beats: 4, unit: 4});
    }
    sort() { this.list.sort((a, b) => a.bar - b.bar); }

    /* The changes with their times: `beat` and `len` are seconds per beat and per bar. */
    get spans() {
      let t = 0;
      return this.list.map((m, i) => {
        const beat = this.project.beat * 4 / m.unit, len = beat * m.beats, next = this.list[i + 1];
        const s = {...m, beat, len, t, end: next ? t + (next.bar - m.bar) * len : Infinity};
        t = s.end;
        return s;
      });
    }
    spanAt(t) { const all = this.spans; return all.findLast(s => t >= s.t - NEAR) ?? all[0]; }
    /* {bar, beat, part, start, span}: bar and beat from 0, `part` how far through the beat, `start` the time of the bar line. */
    where(t) {
      const span = this.spanAt(t), n = Math.floor((t - span.t + NEAR) / span.len), start = span.t + n * span.len;
      const into = Math.max(0, t - start), beat = Math.min(span.beats - 1, Math.floor((into + NEAR) / span.beat));
      return {bar: span.bar + n, beat, part: Math.max(0, into / span.beat - beat), start, span};
    }
    /* "Bar 5, beat 1", or "Bar 5, beat 2.25" between beats. */
    say(t) {
      const {bar, beat, part} = this.where(t);
      return `Bar ${bar + 1}, beat ${+(beat + 1 + Math.min(.99, Math.round(part * 100) / 100)).toFixed(2)}`;
    }
    timeOf(bar) { const all = this.spans, s = all.findLast(s => bar >= s.bar) ?? all[0]; return s.t + (bar - s.bar) * s.len; }
    barNear(t) { const s = this.spanAt(t); return s.bar + Math.round((t - s.t) / s.len); }
    /* The first bar line at or after `t`. */
    barAfter(t) { const {start, span} = this.where(t); return t - start < NEAR * 2 ? start : start + span.len; }

    /* The smallest musical step of at least `least` seconds: a part of a bar, or a number of whole bars. */
    step(span, least) {
      const q = this.project.beat, {beat, beats, len, unit} = span, threes = unit >= 8 && beats > 3 && beats % 3 === 0;
      const parts = [.25, .5, 1, 2].map(n => n * q).filter(s => s <= beat + NEAR);
      if (threes) parts.push(beat * 3); else if (beats % 2 === 0) parts.push(beat * 2);
      const part = parts.find(s => s >= least && s < len - NEAR);
      if (part) return part;
      let n = 1;
      while (n * len < least) n *= 2;
      return n * len;
    }
    /* Grid lines from `from` to `to`: {t, bar, beat, level}, level 2 on a bar line, 1 on a beat, 0 between. */
    lines(from, to, least) {
      const out = [];
      for (const s of this.spans) {
        if (s.end <= from || s.t > to) continue;
        const step = this.step(s, least), each = Math.max(1, Math.round(s.len / step)), bars = Math.max(1, Math.round(step / s.len));
        for (let i = Math.max(0, Math.floor((from - s.t) / step)); ; i++) {
          const n = Math.floor(i / each) * bars, in_ = i % each * step, t = s.t + n * s.len + in_;
          if (t > to || t >= s.end - NEAR) break;
          const beat = in_ / s.beat, whole = Math.abs(beat - Math.round(beat)) < NEAR;
          out.push({t, bar: s.bar + n, beat: Math.floor(beat + NEAR), level: i % each === 0 ? 2 : whole ? 1 : 0});
        }
      }
      return out;
    }
    /* The grid line `round` chooses for a time. */
    snap(t, least, round = Math.round) {
      const s = this.spanAt(t), step = this.step(s, least), from = step < s.len - NEAR ? s.t + Math.floor((t - s.t + NEAR) / s.len) * s.len : s.t;
      const line = from + round((t - from) / step + (round === Math.floor ? NEAR : 0)) * step;
      const next = Math.min(s.end, step < s.len - NEAR ? from + s.len : Infinity); // the grid starts again at each bar, and at each change
      return line > next || (round === Math.round && next - t < Math.abs(line - t)) ? next : line;
    }

    // ---------- changes
    at(bar) { return this.list.find(m => m.bar === bar); }
    /* Adds a change at `bar`, at first with the signature that is in force there. */
    add(bar) {
      const {beats, unit} = this.list.findLast(m => m.bar <= bar), m = {id: DAW.uid(), bar, beats, unit};
      this.list.push(m);
      this.sort();
      return m;
    }
    remove(m) { if (m.bar) this.list = this.list.filter(x => x !== m); }
  };
}
