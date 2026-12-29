'use strict';
/* Plays stunts (see stunts.js): puts a box wherever one takes the sound, tells it what comes when, and turns held keys into blocks.

   A box is only there while something needs it: on the master, before its effects, for stunts on the whole mix, and on a track, after its effects and before its pan
   and volume, for stunts on that track. So a stunt takes what the track's own reverb was doing along, and a reverb the track sends to hears the stunt and rings on by itself.
   Underneath, everything plays on as ever, and the box lets it through again when the stunt ends.

   A key that is held is a stunt without an end. It becomes a block only while Record is on: `recording` here, or a recording of notes. One that begins or ends just after the beat counts from the beat: the box has kept what came in since. */
{
  const {Stunts} = DAW, LATE = .13; // seconds after a line of the grid in which a key still means that line
  /* What a box has to be told for a stretch of the song that begins at `pos` at clock time `t0` and ends at `until`. `lat` is how late the sound gets there. */
  const events = (project, blocks, {t0, pos, until}, lat, rate) => blocks.flatMap(k => {
    const from = Math.max(k.start, pos), to = Math.min(k.start + k.length, until);
    if (to - from < .01) return [];
    const start = Math.round((t0 + from - pos + lat) * rate);
    return [event(project, k, `${k.id}@${Math.round((t0 - pos) * 1000)}`, start, start + Math.round((to - from) * rate), from, rate, from - k.start)];
  });
  const event = (project, {kind, set, ride}, key, start, end, at, rate, into = 0) => ({key, kind, start, end, beat: project.beat * rate, phase: (at - project.meter.where(at + 1e-6).start) / project.beat, p: set, tail: set.tail * project.beat * rate,
    ride: ride?.length ? into > 0 ? ride.map(([t, a, f]) => [t - into, a, f]) : ride : null});
  /* The boxes that blocks need, as ids of tracks, '' for the mix. */
  const places = (project, lists) => new Set(lists.flatMap(to => to.length ? to.filter(id => project.channel(id)) : ['']));
  const takes = (k, id) => id ? k.to.includes(id) : !k.to.length;

  class StuntPlay {
    constructor(engine, project, transport) {
      Object.assign(this, {engine, project, transport, ctx: engine.ctx, boxes: new Map(), armed: false, recording: false, held: [], live: [], able: null, last: null, passes: []});
      this.onpeaks = null;  // (song time, seconds a value, values) => void: how loud the mix was, for the picture
      this.onchange = null; // a key went down or up, or a block was written
      this.onplayed = null; // (stunt) => void: one is over that is not kept
      this.onwrite = null;  // (blocks, how many others they took the place of) => void: a stunt was written
      this.onrecord = null; // Record went on or off
      this.onask = null;    // the page asks for what the Record button does
      this.on = true;
      transport.onpass = () => this.passed();
      project.onstunts = () => this.sync();
      let due = false;
      engine.onroute = () => { if (!due) { due = true; queueMicrotask(() => { due = false; this.sync(); }); } };
      setInterval(() => this.tidy(), 500);
    }
    get rate() { return this.ctx.sampleRate; }
    chain(id) { return id ? this.project.channel(id) : this.engine.main; }
    late(id) { return this.chain(id)?.through ?? 0; }

    /* ---------- boxes */
    /* While the Stunts page is open there is a box ready for the keys. */
    arm(on) { this.armed = on; this.sync(); }
    async sync() {
      const {stunts} = this.project, want = places(this.project, [...stunts.heard.map(k => k.to), ...this.live.map(k => k.to), ...this.armed ? [stunts.to, []] : []]);
      if (want.size && this.able === null) {
        this.asked ??= Stunts.ready(this.ctx).then(ok => { this.able = ok; this.onchange?.(); this.sync(); });
        return;
      }
      if (!this.able) return;
      for (const [id, b] of this.boxes) if (!want.has(id) || this.chain(id) !== b.chain) this.drop(id);
      for (const id of want) if (!this.boxes.has(id)) this.put(id);
      this.send();
    }
    put(id) {
      const chain = this.chain(id), node = Stunts.box(this.ctx);
      chain.setBox(node);
      if (!id) node.port.onmessage = ({data}) => this.heard(data);
      this.boxes.set(id, {chain, node});
      if (!id) node.port.postMessage({watch: true});
    }
    drop(id) { const b = this.boxes.get(id); this.boxes.delete(id); b.node.port.postMessage('stop'); if (b.chain.box === b.node) b.chain.setBox(null); }
    heard({end, bin, peaks}) {
      const {rate} = this, step = bin / rate, t = end / rate - this.late('') - peaks.length * step;
      const p = this.passes.findLast(p => p.t0 <= t + step);
      if (p && t < p.stop) this.onpeaks?.(p.pos + t - p.t0, step, peaks);
    }

    /* ---------- what they are told */
    passed() {
      const {transport, ctx} = this;
      if (transport.playing) {
        const p = transport.last;
        if (transport.passes.length === 1) this.floor = p.t0;
        if (this.passes.at(-1)?.stop === Infinity) this.passes.at(-1).stop = p.t0;
        this.passes = [...this.passes.filter(x => x.stop > ctx.currentTime - 20), {t0: p.t0, pos: p.pos, until: p.until, stop: Infinity}];
      } else {
        const now = ctx.currentTime;
        this.finish(now - transport.lag);
        for (const p of this.passes) p.stop = Math.min(p.stop, now);
        this.live = [];
        if (this.recording && !transport.starting) { this.recording = false; this.onrecord?.(); }
      }
      this.send();
    }
    send() {
      const {rate, transport, project, passes} = this, on = transport.playing;
      for (const [id, {node}] of this.boxes) {
        const lat = this.late(id), blocks = project.stunts.heard.filter(k => takes(k, id)), now = this.ctx.currentTime - 1;
        const all = !on || !this.on ? [] : [...passes.filter(p => p.stop > now).flatMap(p => events(project, blocks, {...p, until: Math.min(p.until, p.pos + p.stop - p.t0)}, lat, rate)),
          ...this.live.filter(k => takes(k, id)).map(k => ({...event(project, k, k.id, Math.round((k.from + lat) * rate), k.to_ === Infinity ? Infinity : Math.round((k.to_ + lat) * rate), k.at, rate), live: true}))].filter(e => e.end > now * rate);
        node.port.postMessage({events: all, floor: Math.round(((this.floor ?? 0) + lat) * rate), quiet: !on});
      }
    }
    tidy() { const n = this.live.length; this.live = this.live.filter(k => k.to_ + 1 > this.ctx.currentTime); if (this.live.length !== n) this.send(); }

    /* ---------- keys */
    /* The line of the grid a key means now, `step` beats apart (0: none): {clock, at}, on the clock and in the song. */
    line(step) {
      const {transport, project} = this, now = this.ctx.currentTime - transport.lag, p = this.passes.findLast(p => p.t0 <= now) ?? this.passes[0], t = Math.max(p.pos, p.pos + now - p.t0);
      let at = t;
      if (step) {
        const {start, span} = project.meter.where(t + 1e-6), len = Math.min(step * project.beat, span.len), line = start + Math.floor((t - start) / len + 1e-6) * len;
        at = t - line <= Math.min(LATE, len * .4) ? Math.max(line, p.pos) : Math.min(line + len, start + span.len);
      }
      at = Math.min(at, p.until);
      return {clock: p.t0 + at - p.pos, at};
    }
    /* Whether what is played now is kept. */
    get keeps() { return this.recording || !!this.transport.recording; }
    /* Turns Record on, which starts the song if it stands still, or off, while the song plays on. It also goes off when the song stops. */
    record(on) {
      if (on === this.recording) return;
      this.recording = on;
      if (on && !this.transport.playing) { this.transport.over = null; this.transport.start(); }
      this.onrecord?.();
    }
    /* The key of pad `i` goes down. `stay`: it holds by itself until it is pressed again. False while the song stands still. */
    press(i, stay = false) {
      if (!this.transport.playing || !this.able || !this.passes.length) return false;
      if (this.held.some(k => k.i === i)) { if (stay || this.held.find(k => k.i === i).stay) this.lift(i, true); return true; }
      this.held.push({i, stay});
      this.begin(i, this.line(this.project.stunts.starts));
      return true;
    }
    begin(i, {clock, at}) {
      const {stunts} = this.project, pad = stunts.pads[i], now = this.current;
      if (now) this.end(now, clock);
      this.live.push({id: 'live-' + DAW.uid(), i, kind: pad.kind, set: pad.set, to: [...stunts.to], from: clock, at, to_: Infinity, ride: null, keep: this.keeps});
      this.sync(); this.onchange?.();
    }
    /* The stunt that is held now. */
    get current() { return this.live.findLast(k => k.to_ === Infinity); }
    /* The key comes up. If another is still down, that one goes on. */
    lift(i, even = false) {
      const k = this.held.find(k => k.i === i), now = this.current;
      if (!k || k.stay && !even) return;
      this.held = this.held.filter(x => x !== k);
      if (now?.i !== i) return;
      const {ends} = this.project.stunts;
      let line = this.line(ends);
      const least = now.from + (ends ? Math.min(.05, ends * this.project.beat / 2) : .05);
      if (line.clock < least) { const by = ends ? ends * this.project.beat : .05, n = Math.ceil((least - line.clock) / by); line = {clock: line.clock + n * by, at: line.at + n * by}; }
      const next = this.held.at(-1);
      if (next) this.begin(next.i, line); else { this.end(now, line.clock); this.send(); this.onchange?.(); }
    }
    letGo() { for (const {i} of [...this.held].reverse()) this.lift(i, true); }
    /* The song stops at a clock time. */
    finish(clock) { const now = this.current; this.held = []; if (now) { this.end(now, clock); this.onchange?.(); } }
    /* The mouse sets the amount and the filter of the stunt that is held. */
    steer(amount, filter) {
      const now = this.current;
      if (!now) return;
      const t = Math.max(0, this.ctx.currentTime + .02 - now.from), had = now.ride ?? [[0, now.set.amount, now.set.filter]];
      now.ride = [...had.filter(p => p[0] < t - .012), [t, amount, filter]];
      this.send();
    }
    /* Ends a stunt. If Record was on when it began, or is now, it is written down: one block, or one for each stretch of the song it went over, when a loop came round. */
    end(k, clock) {
      k.to_ = Math.max(clock, k.from);
      const {project} = this, {stunts} = project;
      if (k.to_ - k.from < .03) return;
      const parts = this.passes.flatMap(p => { const a = Math.max(k.from, p.t0), b = Math.min(k.to_, p.stop, p.t0 + p.until - p.pos); return b - a > .02 ? [{start: p.pos + a - p.t0, length: b - a, into: a - k.from}] : []; });
      if (!parts.length) return;
      if (!k.keep && !this.keeps) { this.onplayed?.({...k, clock: k.to_, start: parts.at(-1).start - parts.at(-1).into, end: parts.at(-1).start + parts.at(-1).length}); return; }
      project.mark();
      const made = [];
      let gone = 0;
      for (const {start, length, into} of parts) {
        gone += stunts.clear(start, start + length, k.to);
        made.push(stunts.add({kind: k.kind, set: k.set, to: k.to, start, length, ...k.ride && {ride: k.ride.filter((p, i, all) => (all[i + 1]?.[0] ?? Infinity) > into && p[0] < into + length).map(([t, a, f]) => [Math.max(0, t - into), a, f])}}));
      }
      this.last = made.map(k => k.id);
      project.revision++;
      this.onwrite?.(made, gone);
    }
    /* Whether the last stunt is still there to be taken back. */
    get canUndo() { return !!this.last?.some(id => this.project.stunts.get(id)); }
    undoLast() { const {project, last} = this; if (!this.canUndo) return; this.last = null; project.edit(() => { for (const id of last) project.stunts.remove(id); }); }
  }

  /* For a render: boxes that know everything from the start. With `parts`, stunts on the whole mix are played in each part by itself: [{late, setBox}]. */
  StuntPlay.still = async (engine, project, {t0, from, end, parts, tap}) => {
    const list = project.stunts.heard, {ctx} = engine, rate = ctx.sampleRate;
    if (!list.length || tap) return;
    if (!await Stunts.ready(ctx)) throw new Error('This window can’t play the stunts, so they can’t be exported.');
    for (const id of places(project, list.map(k => k.to))) {
      const blocks = list.filter(k => takes(k, id)), where = id ? [{late: project.channel(id).through, setBox: n => project.channel(id).setBox(n)}] : parts ?? [{late: engine.main.through, setBox: n => engine.main.setBox(n)}];
      for (const {late, setBox} of where) setBox(Stunts.box(ctx, {events: events(project, blocks, {t0, pos: from, until: end}, late, rate), floor: Math.round((t0 + late) * rate)}));
    }
  };
  DAW.StuntPlay = StuntPlay;
}
