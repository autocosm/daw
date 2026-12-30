'use strict';
/* Clash: finds where one track hides another, and gives one of the two more room there. clash-view.js draws it.

   What is compared is how loud each track is at each frequency after its EQ, pan and volume, as placement.js works it out. A track under a louder
   one is not simply gone: `lost` says by how many decibels it seems quieter than it is alone. Two that are panned apart hide less of each other.
   Only the part of a track that matters counts, its loudest 18 decibels or so.

   `Now` goes by the last second and a half. For the loop and the song it keeps what it has heard while the picture was open, in pieces of two
   seconds, without EQ, pan and volume. So those can be changed afterwards, and the marks answer at once, even when the song stands still.

   A mark is {under, over, row, from, to, db}: `under` is hidden by `over`, both ids of tracks. What makes room is written into effects that the tracks
   have anyway, so it plays, saves, exports and undoes like anything else: a band of the EQ that dips while the other track plays (Duck), a steady
   cut (Carve), the pans (Move apart) and Phase Control (Shift). */
{
  const {clamp, Placement} = DAW, {ROWS, freqOf, rowOf} = Placement;
  const PIECE = 2, SLIVER = .5, MOST = 24;  // seconds in a piece, and how many pieces are compared: longer songs take several together
  const BELOW = 7, APART = 8;  // decibels a masking sound must be louder to hide one as loud as itself, and what panning apart is worth
  const MATTERS = 18, FLOOR = 34; // decibels below its loudest frequency, and below its loudest moment, where a track stops to matter
  const TOP = 12;              // the most a duck or a cut takes
  const eqOf = c => c.effects.find(e => e.constructor.type === 'eq' && e.on);
  const round = b => b.type === 'bell';

  /* The decibels that `a` loses at each row to `b`, two shapes from Placement.shape, and what each row of `a` matters, 0 to 1. */
  const lost = (a, b, out) => {
    for (let i = 0; i < ROWS; i++) {
      const wide = Math.max(a.wide[i], b.wide[i]), apart = Math.min(APART, 9 * Math.max(0, Math.abs(a.pan[i] - b.pan[i]) - .15 - wide * .3)) * clamp((i - 25) / 20, 0, 1); // the ear hardly tells where a bass is
      out[i] = 10 * Math.log10(1 + 10 ** ((b.level[i] - BELOW - apart - a.level[i]) / 10));
    }
    return out;
  };
  const matters = (a, loudest) => { const edge = Math.max(a.peak - MATTERS, loudest - FLOOR); return Float32Array.from(a.level, v => clamp((v - edge) / 9, 0, 1)); };

  class Clash {
    constructor({engine, project, transport, placement}) {
      Object.assign(this, {engine, project, transport, placement});
      this.range = 'now';     // or 'loop', 'song'
      this.least = 3;         // decibels hidden that are worth a mark
      this.out = new Set();   // ids of tracks to leave out
      this.pieces = new Map(); // channel -> Map(number -> {sum, time})
      this.passed = new Map(); // number of a piece -> seconds of it that were played, with or without a sound in them
      this.at = new Map();    // channel -> {time of its ear, piece}
      this.marks = []; this.clear = null; this.levels = new Map();
      this.soft = new Map();  // for Now: 'under|over' -> what is hidden a row, smoothed
      this.job = null; this.key = '';
    }
    /* The tracks that are compared. Buses are not: what plays into one is here itself. */
    get tracks() { return this.project.channels.filter(c => c.audible && !this.out.has(c.id) && this.placement.ear(c)?.heard); }
    forget() { this.pieces.clear(); this.passed.clear(); this.last = null; this.at.clear(); this.soft.clear(); this.marks = []; this.clear = null; this.key = ''; this.job = null; }

    // ---------- keeping what was heard
    listen() {
      const {placement, transport, project} = this;
      if (this.of !== project.id) { this.forget(); this.of = project.id; }
      if (!transport.playing) { this.at.clear(); this.last = null; return; }
      const time = Math.max(0, transport.heard), n = Math.floor(time / PIECE), went = this.last === null ? 0 : time - this.last;
      this.last = time;
      if (went > 0 && went < .5) this.passed.set(n, (this.passed.get(n) ?? 0) + went);
      for (const c of project.channels) {
        const ear = placement.ear(c);
        if (!ear) continue;
        const was = this.at.get(c), dt = was ? ear.at - was.at : 0;
        if (was && dt <= 0) continue;
        let all = this.pieces.get(c);
        if (!all) this.pieces.set(c, all = new Map());
        if (was?.n !== n || !all.has(n)) all.set(n, {sum: [0, 1, 2].map(() => new Float32Array(ROWS)), time: 0}); // heard anew, it may have changed
        this.at.set(c, {at: ear.at, n});
        if (!was || dt > .3 || c.idle) continue;
        const p = all.get(n);
        p.time += dt;
        for (let k = 0; k < 3; k++) for (let i = 0; i < ROWS; i++) p.sum[k][i] += ear.plain[k][i] * dt;
        this.grown = (this.grown ?? 0) + 1;
      }
    }
    /* Where the chosen range begins and ends, in seconds. */
    get ends() { const {loop, end} = this.project; return this.range === 'loop' && loop.end > loop.start ? [loop.start, loop.end] : [0, end]; }
    /* Its pieces, [first, last]. A sliver of a piece at either end is left out: it is over before it can be measured. */
    get span() {
      const [from, to] = this.ends, a = Math.floor(from / PIECE), b = Math.max(a, Math.ceil(to / PIECE) - 1);
      const first = a < b && (a + 1) * PIECE - from < SLIVER ? a + 1 : a, last = a < b && to - b * PIECE < SLIVER ? b - 1 : b;
      return first <= last ? [first, last] : [a, a]; // a tiny loop across the edge of two pieces
    }
    /* How much of it was played, 0 to 1. */
    get share() {
      const [from, to] = this.ends, [a, b] = this.span;
      let heard = 0;
      for (let n = a; n <= b; n++) if ((this.passed.get(n) ?? 0) > .6 * (Math.min(to, (n + 1) * PIECE) - Math.max(from, n * PIECE))) heard++;
      return heard / (b - a + 1);
    }

    // ---------- comparing
    /* Call once a frame. */
    frame() {
      this.listen();
      if (this.range === 'now') this.now(); else this.long();
    }
    now() {
      const clock = performance.now() / 1000, dt = clock - (this.was ?? 0);
      if (dt < .06) return;
      this.was = clock;
      const {tracks, placement} = this, shapes = tracks.map(c => placement.shape(c)), hidden = this.compare(tracks, shapes, placement.rest);
      const k = this.hurry ? 1 : 1 - Math.exp(-Math.min(dt, .5) / (placement.rest > .5 ? .15 : 1.5));
      this.hurry = false;
      for (const key of this.soft.keys()) if (!hidden.has(key)) this.soft.delete(key);
      for (const [key, now] of hidden) {
        const old = this.soft.get(key);
        if (!old) { this.soft.set(key, now.map(v => v * (placement.rest > .5 ? 1 : k))); continue; }
        for (let i = 0; i < ROWS; i++) old[i] += (now[i] - old[i]) * k;
      }
      this.levels = new Map(tracks.map((c, n) => [c.id, shapes[n]]));
      const clear = this.clearness(shapes, tracks);
      this.clear = this.clear === null || placement.rest > .5 ? clear : this.clear + (clear - this.clear) * k;
      this.mark(this.soft);
    }
    /* What each pair hides, for one moment: 'under|over' -> decibels a row. With `rest`, ducking is not in the levels, so it is worked out. */
    compare(tracks, shapes, rest, loudest = shapes.map(s => s.peak)) {
      const out = new Map(), buf = new Float32Array(ROWS);
      const care = this.care = shapes.map((s, n) => matters(s, loudest[n]));
      tracks.forEach((a, n) => tracks.forEach((b, m) => {
        if (n === m || shapes[m].peak < -120 || shapes[n].peak < -120) return;
        const yields = this.dips(b, a), gives = this.dips(a, b), hidden = lost(shapes[n], yields && rest > 0 ? {...shapes[m], level: shapes[m].level.map((v, i) => v + yields[i] * rest)} : shapes[m], buf);
        out.set(a.id + '|' + b.id, Float32Array.from(hidden, (v, i) => Math.min(24, v) * care[n][i] * (gives ? 1 - clamp(-gives[i] / 6, 0, 1) : 1))); // who steps back on purpose is not in trouble
      }));
      return out;
    }
    /* What the EQ of `c` takes away at each row while `other` plays, in decibels below 0, or null. */
    dips(c, other) {
      const eq = eqOf(c), mine = eq?.bands.flatMap((b, i) => b.on && eq.constructor.dips(b) && (b.key === other.id || b.key.startsWith(other.id + '/')) ? [i] : []);
      if (!mine?.length) return null;
      return Float32Array.from({length: ROWS}, (_, r) => mine.reduce((sum, i) => sum + eq.bandDb(i, freqOf(r), -eq.bands[i].duck * .85) - eq.bandDb(i, freqOf(r)), 0));
    }
    /* How much of all tracks can be heard, 0 to 1. */
    clearness(shapes, tracks) {
      let all = 0, sum = 0;
      const buf = new Float32Array(ROWS);
      shapes.forEach((s, n) => {
        const care = this.care[n], worst = new Float32Array(ROWS);
        shapes.forEach((o, m) => { if (n !== m && o.peak > -120) { lost(s, o, buf); const gives = this.dips(tracks[n], tracks[m]); for (let i = 0; i < ROWS; i++) worst[i] = Math.max(worst[i], buf[i] * (gives ? 1 - clamp(-gives[i] / 6, 0, 1) : 1)); } });
        let w = 0, x = 0;
        for (let i = 0; i < ROWS; i++) { w += care[i]; x += care[i] * 10 ** (-worst[i] / 10); }
        if (w > 1) { all++; sum += x / w; }
      });
      return all ? sum / all : 1;
    }
    /* The loop or the song: piece after piece, a few milliseconds each frame. When it is through, it begins again if anything has changed. */
    long() {
      const {tracks, span: [a, b]} = this;
      if (!this.job) {
        const key = JSON.stringify([this.range, a, b, [...this.out], tracks.map(c => [c.id, c.strip, c.buses.map(b => [b.strip, eqOf(b)?.bands]), eqOf(c)?.bands, eqOf(c)?.gain, c.effects.map(e => e.on)])]), grown = this.grown ?? 0;
        if (key === this.key && grown === this.seen) return;
        if (key === this.key && performance.now() - (this.done ?? 0) < 700) return; // more was heard, but nothing was touched
        this.key = key; this.seen = grown;
        const step = Math.max(1, Math.ceil((b - a + 1) / MOST)), groups = [];
        for (let n = a; n <= b; n += step) groups.push([n, Math.min(b, n + step - 1)]);
        this.job = {tracks, groups, at: 0, shapes: [], sums: new Map(), times: new Map(), clear: 0, count: 0};
      }
      const {job} = this, until = performance.now() + 5;
      while (performance.now() < until) if (this.work(job)) { this.finish(job); this.job = null; return; }
    }
    /* First the shapes of every track in every group, then the comparisons. True when all is done. */
    work(job) {
      const {tracks, groups} = job, n = groups.length;
      if (job.at < n) {
        const [a, b] = groups[job.at++];
        job.shapes.push(tracks.map(c => {
          const all = this.pieces.get(c), sum = [0, 1, 2].map(() => new Float32Array(ROWS));
          let time = 0;
          for (let k = a; k <= b; k++) { const p = all?.get(k); if (p?.time > .2) { time += p.time; for (let q = 0; q < 3; q++) for (let i = 0; i < ROWS; i++) sum[q][i] += p.sum[q][i]; } }
          if (!time) return null;
          for (const x of sum) for (let i = 0; i < ROWS; i++) x[i] /= time;
          return this.placement.shape(c, 1, sum);
        }));
        if (job.at === n) job.loudest = tracks.map((_, t) => Math.max(-200, ...job.shapes.map(g => g[t]?.peak ?? -200)));
        return false;
      }
      const k = job.at++ - n;
      if (k >= n) return true;
      const here = tracks.map((_, t) => t).filter(t => job.shapes[k][t] && job.shapes[k][t].peak > job.loudest[t] - FLOOR), who = here.map(t => tracks[t]), shapes = here.map(t => job.shapes[k][t]);
      if (!who.length) return false;
      for (const [key, row] of this.compare(who, shapes, 1, here.map(t => job.loudest[t]))) {
        const sum = job.sums.get(key) ?? new Float32Array(ROWS);
        for (let i = 0; i < ROWS; i++) sum[i] += row[i];
        job.sums.set(key, sum);
      }
      for (const c of who) job.times.set(c.id, (job.times.get(c.id) ?? 0) + 1);
      job.clear += this.clearness(shapes, who); job.count++;
      return false;
    }
    finish(job) {
      this.done = performance.now();
      for (const [key, sum] of job.sums) { const n = job.times.get(key.split('|')[0]); for (let i = 0; i < ROWS; i++) sum[i] /= n; }
      this.levels = new Map(job.tracks.map((c, t) => { // the average over the groups, as the picture shows it
        const mine = job.shapes.map(g => g[t]).filter(Boolean), level = new Float32Array(ROWS).fill(-200);
        for (let i = 0; i < ROWS && mine.length; i++) level[i] = 10 * Math.log10(mine.reduce((s, x) => s + 10 ** (x.level[i] / 10), 0) / mine.length + 1e-20);
        return [c.id, {level, peak: Math.max(...level)}];
      }));
      this.clear = job.count ? job.clear / job.count : null;
      this.mark(job.sums);
    }
    /* The worst places. One that was there already stays the same object, so that a mark on screen moves on and does not blink. */
    mark(hidden) {
      const found = [], had = this.marks;
      this.hidden = hidden;
      for (const [key, all] of hidden) {
        const [under, over] = key.split('|'), left = Float32Array.from(all);
        for (let n = 0; n < 2; n++) {
          let row = 0;
          for (let i = 1; i < ROWS; i++) if (left[i] > left[row]) row = i;
          const db = left[row];
          if (db < this.least) break;
          let from = row, to = row, sum = 0, at = 0;
          while (from > 0 && left[from - 1] > db * .55 && row - from < 18) from--;
          while (to < ROWS - 1 && left[to + 1] > db * .55 && to - row < 18) to++;
          for (let i = from; i <= to; i++) { sum += left[i]; at += left[i] * i; }
          found.push({under, over, row: at / sum, from, to, db});
          left.fill(0, Math.max(0, from - 6), to + 7);
        }
      }
      const weight = m => m.db * Math.sqrt(m.to - m.from + 3), best = [];
      for (const m of found.sort((a, b) => weight(b) - weight(a))) if (!best.some(x => x.under === m.over && x.over === m.under && Math.abs(x.row - m.row) < 8)) best.push(m); // where two hide each other, one mark is enough
      this.marks = best.slice(0, 8).map(m => {
        const old = had.find(x => x.under === m.under && x.over === m.over && Math.abs(x.row - m.row) < 9 && !best.some(y => y.old === x));
        if (!old) return m;
        m.old = old;
        const k = this.range === 'now' && this.placement.rest < .5 ? .15 : 1, ease = (a, b) => a + (b - a) * k;
        return Object.assign(old, {row: ease(old.row, m.row), from: ease(old.from, m.from), to: ease(old.to, m.to), db: m.db});
      });
    }
    /* What is hidden at a mark now, also when it is no longer among the worst. */
    dbAt({under, over, row}) { const all = this.hidden?.get(under + '|' + over); return all ? Math.max(...all.slice(Math.max(0, Math.round(row) - 4), Math.round(row) + 5)) : 0; }

    // ---------- making room. Every one of these belongs between an undo mark and `changed`, see clash-view.js
    /* The two tracks of a mark, and how each is called in it. */
    pair(m) { const under = this.project.channel(m.under), over = this.project.channel(m.over); return under && over ? {under, over} : null; }
    near(c, m, test) {
      const eq = eqOf(c);
      let best = -1, far = 10;
      eq?.bands.forEach((b, i) => { const d = Math.abs(rowOf(b.freq) - m.row); if (i > 1 && i < 6 && b.on && round(b) && b.place === 'both' && d < far && test(b)) { best = i; far = d; } });
      return best;
    }
    duckOf(c, other, m) { return this.near(c, m, b => b.key === other.id && b.duck > 0); }
    cutOf(c, m) { return this.near(c, m, b => !b.key && b.gain < -.05); }
    /* How much room one of the two gets, in decibels: above 0 it goes to the hidden one, below 0 to the one over it. */
    room(m, way = 'duck') {
      const {under, over} = this.pair(m) ?? {};
      if (!under) return 0;
      const take = (c, other) => { const i = way === 'duck' ? this.duckOf(c, other, m) : this.cutOf(c, m), b = i >= 0 && eqOf(c).bands[i]; return b ? way === 'duck' ? b.duck : -b.gain : 0; };
      return take(over, under) - take(under, over);
    }
    /* Gives it. Returns why not, or ''. */
    give(m, way, v, more = {}) {
      const {under, over} = this.pair(m) ?? {};
      if (!under) return 'One of the two tracks is gone.';
      v = clamp(v, -TOP, TOP);
      const [yields, wins] = v > 0 ? [over, under] : [under, over];
      this.take(wins, yields, m, way);
      if (Math.abs(v) < .05) { this.take(yields, wins, m, way); this.engine.route(); return ''; }
      const eq = eqOf(yields) ?? this.equalizer(yields);
      let i = way === 'duck' ? this.duckOf(yields, wins, m) : this.cutOf(yields, m);
      if (i < 0) {
        i = [2, 3, 4, 5].filter(k => eq.free(k)).sort((a, b) => Math.abs(rowOf(eq.bands[a].freq) - m.row) - Math.abs(rowOf(eq.bands[b].freq) - m.row))[0] ?? -1;
        if (i < 0) return `All four numbered EQ bands on ${yields.name} are in use, so there is none left for this.`;
        eq.setBand(i, {type: 'bell', place: 'both', freq: Math.round(freqOf(m.row)), q: this.narrow(m), gain: 0, duck: 0, key: way === 'duck' ? wins.id : '', attack: .004, release: .12, on: true});
      }
      if (way === 'duck') eq.setBand(i, {duck: Math.abs(v), threshold: this.threshold(wins, eq.bands[i], Math.abs(v)), ...more});
      else eq.setBand(i, {gain: -Math.abs(v), ...more});
      this.engine.route();
      return '';
    }
    equalizer(c) { const off = c.effects.find(e => e.constructor.type === 'eq'); if (off && !off.active) off.setOn(true); return eqOf(c) ?? c.addEffect('eq'); }
    /* Takes a duck or a cut back out. The band is free again after that. */
    take(c, other, m, way) {
      const i = way === 'duck' ? this.duckOf(c, other, m) : this.cutOf(c, m);
      if (i >= 0) eqOf(c).setBand(i, way === 'duck' ? {duck: 0, key: ''} : {gain: 0});
    }
    /* As wide as the clash. */
    narrow(m) { return +clamp(1.4 / Math.max(.3, (m.to - m.from + 1) / 12), .7, 4).toFixed(2); }
    /* From where on a duck reacts: well below how loud the other track usually is around that frequency, so that it reaches its full depth. */
    threshold(c, b, by) {
      const ear = this.placement.ear(c), [l, r] = ear.held, eq = ear.curve(), mid = rowOf(b.freq), half = clamp(6 / b.q, 2, 12);
      let sum = 1e-9;
      for (let i = Math.max(0, Math.round(mid - half)); i <= Math.min(ROWS - 1, mid + half); i++) sum += (l[i] + r[i]) / 2 * 10 ** (eq[i] / 10);
      return Math.round(clamp(10 * Math.log10(sum) - Math.max(6, by), -60, 0));
    }
    /* The band that a card shows and its knobs turn, as [eq, index], or null. */
    band(m, way) {
      const {under, over} = this.pair(m) ?? {};
      if (!under) return null;
      for (const [c, other] of [[over, under], [under, over]]) { const i = way === 'duck' ? this.duckOf(c, other, m) : this.cutOf(c, m); if (i >= 0) return [eqOf(c), i, c, other]; }
      return null;
    }
    /* How far the two are panned apart, 0 to 1, and a way to do it: each goes half the way, and their middle stays. */
    apart(m) { const {under, over} = this.pair(m) ?? {}, {middle} = DAW.SoundMap; return under ? Math.min(1, Math.abs(middle(under.strip) - middle(over.strip)) / 2) : 0; }
    part(m, v) {
      const {under, over} = this.pair(m) ?? {}, {middle, panTo} = DAW.SoundMap;
      if (!under) return;
      const a = middle(under.strip), b = middle(over.strip);
      if (this.parting?.m !== m || Math.abs((a + b) / 2 - this.parting.mid) > .02) this.parting = {m, mid: (a + b) / 2, side: a > b ? 1 : -1};
      if (Math.abs(a - b) > .02) this.parting.side = a > b ? 1 : -1;
      const {mid, side} = this.parting, fits = clamp(mid, v - 1, 1 - v); // near an edge, the middle gives way
      panTo(under, fits + side * v); panTo(over, fits - side * v);
    }
    /* Milliseconds that the hidden track is late, or early below 0. */
    shift(m) { return this.pair(m)?.under.effects.find(e => e.constructor.type === 'phase' && e.on)?.params.delay ?? 0; }
    move(m, ms) {
      const c = this.pair(m)?.under;
      if (!c) return;
      (c.effects.find(e => e.constructor.type === 'phase' && e.on) ?? c.addEffect('phase')).set('delay', ms);
    }
    /* Everything on the two tracks that the above can change, and a way to put it back, for comparing before and after. */
    note(m) { const p = this.pair(m); return p && [p.under, p.over].map(c => ({id: c.id, strip: {...c.strip}, bands: eqOf(c) ? structuredClone(eqOf(c).bands) : null, shift: c.effects.find(e => e.constructor.type === 'phase')?.params.delay ?? 0})); }
    recall(list) {
      for (const {id, strip: {pan, left, right}, bands, shift} of list) {
        const c = this.project.channel(id), eq = c && eqOf(c), phase = c?.effects.find(e => e.constructor.type === 'phase');
        if (!c) continue;
        if (eq) { eq.bands = bands ? structuredClone(bands) : eq.constructor.flat(); eq.apply(); }
        if (phase && phase.params.delay !== shift) phase.set('delay', shift);
        c.setStrip({pan, left, right});
      }
      this.engine.route();
    }
  }
  Clash.TOP = TOP;
  DAW.Clash = Clash;
}
