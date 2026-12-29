'use strict';
/* Transport: one clock for the whole project. A timer hands audio clips and notes to the audio thread a little ahead
   of time, and what automation changes in between (see automation.js). Channels that are `idle` are left out (see rest.js). Long
   sounds are read from storage as it goes (see reel.js). */
{
  const FADE = .003, AHEAD = 1; // seconds: audio is handed over further ahead than notes, so a busy moment on screen makes no gap in it
  const READ = 3; // seconds: long sounds are read this much further ahead still
  const PATIENCE = 1500; // milliseconds Play waits for what it needs from storage
  const joined = (a, b) => DAW.Blocks.joined(a, b);
  class Transport {
    static FADE = FADE;
    constructor(engine, project) {
      Object.assign(this, {engine, project, ctx: engine.ctx, playing: false, pos: 0, passes: [], round: 0, click: false, countIn: false, recording: null});
      this.steering = null;   // what the pedal and the wheels do while automation is recorded, without notes
      this.auto = engine.auto ?? null;
      if (this.auto) this.auto.transport = this;
      this.live = new Set();  // sounding audio clips and grains
      this.offs = [];         // note-offs still to be sent: {at, source, n, how}
      this.lastGrain = 0;
      this.onstate = null;
      this.gaps = 0;          // how often a piece of a long sound came too late
      this.onplay = null;     // called before anything is played or played anew
      this.onpass = null;     // called when a pass over the song is planned, and when it all stops, see stunt-play.js
      this.oncues = null;     // (from, to) => void, as notes between two song times are scheduled. Only the live transport has it, so renders send nothing
      this.onstart = null;    // called when somebody presses Play
    }
    /* While playing, time is a list of passes {t0, pos}: at audio-clock time t0 the project was
       at `pos`. Looping adds a pass each time round, scheduled before the last one ends. */
    passAt(clock) { return this.passes.findLast(p => p.t0 <= clock) ?? this.passes[0]; }
    timeAt(clock) {
      if (!this.playing) return this.pos;
      const p = this.passAt(clock);
      return p.pos + Math.max(0, clock - p.t0);
    }
    /* Project time being sent to the speakers now, and the time being heard. */
    get position() { return this.timeAt(this.ctx.currentTime); }
    get heard() { return this.timeAt(this.ctx.currentTime - this.lag); }
    /* How much later than it is played everything is heard: what the computer takes, and what effects do, see Engine.route. */
    get lag() { return (this.ctx.outputLatency || 0) + (this.engine.latency || 0); }
    /* The pass being heard now. */
    get hearing() { return this.passAt(this.ctx.currentTime - this.lag); }
    /* Seconds until playback starts, during a count-in. */
    get counting() { return this.playing ? Math.max(0, this.passes[0].t0 - this.ctx.currentTime + this.lag) : 0; }
    get loop() { const l = this.project.loop; return l.on && l.end - l.start >= .1 ? l : null; }

    /* What the Play button does: jumps into the loop if there is one, and counts in if asked. */
    start() {
      if (this.playing) return;
      this.onstart?.();
      const l = this.loop;
      if (this.pos === this.over) this.pos = 0; // it had played to the end and nobody moved it
      this.over = null;
      if (l && (this.pos < l.start || this.pos >= l.end - .001)) this.pos = l.start;
      this.play(this.countIn ? this.project.meter.spanAt(this.pos).len : 0); // one bar
    }
    play(count = 0) {
      if (this.playing) return;
      if (this.ctx.state === 'suspended') this.ctx.resume();
      this.onplay?.();
      const go = this.starting = () => { if (this.starting !== go) return; this.starting = null; this.begin(this.ctx.currentTime + .05 + 1.5 * (this.ctx.baseLatency || 0) + count, count); }; // the audio thread is ahead by up to its buffer
      const wait = this.fetch(this.pos, this.pos + AHEAD);
      if (wait) { wait.then(go); setTimeout(go, PATIENCE); } else go();
    }
    /* Reads what long sounds play between two project times. A promise, or null when all of it is in memory. */
    fetch(from, to) {
      const waits = [], SIZE = DAW.Reel.SIZE;
      for (const c of this.project.channels) if (!c.idle) {
        for (const k of c.print ?? c.tape) if (!k.mute) {
          const reel = k.reel ?? this.project.pool.get(k.fileId)?.buffer, a = Math.max(from, k.start), b = Math.min(to, k.start + k.length);
          if (!(reel instanceof DAW.Reel) || a >= b) continue;
          const at = t => (t - k.start + k.offset) * reel.rate / SIZE;
          for (let i = Math.max(0, Math.floor(at(a))), end = Math.min(reel.count, at(b)); i < end; i++) if (!reel.at(i)) waits.push(reel.load(i));
        }
        if (c.type === 'audio' && !c.frozen && !c.print && c.source.buffer instanceof DAW.Reel && c.clips.some(k => k.kind === 'notes')) { const wait = c.source.ready(); if (wait) waits.push(wait); }
        if (c.type === 'sampler' && !c.frozen && !c.print && c.clips.some(k => k.kind === 'notes')) { const wait = c.source.ready(); if (wait) waits.push(wait); }
      }
      return waits.length ? Promise.allSettled(waits) : null;
    }
    begin(t0, count) {
      t0 = DAW.whole(t0, this.ctx.sampleRate);
      this.playing = true;
      this.passes = [];
      this.auto?.enter(this.pos);
      this.engine.setClock({t0, pos: this.pos});
      this.pass(t0, this.pos);
      if (count) this.countBar(count);
      this.tick();
      this.timer = setInterval(() => this.tick(), 25);
      this.onstate?.();
    }
    /* Starts a pass over the project from `pos`. Everything scheduled next belongs to it. */
    pass(t0, pos, end) {
      [t0, pos] = [t0, pos].map(x => DAW.whole(x, this.ctx.sampleRate));
      const l = this.loop, inside = !end && l && pos < l.end;
      this.last = {t0, pos, round: this.round, until: end ?? (inside ? l.end : Infinity), again: inside ? l.start : 0}; // read once: the range may be dragged meanwhile
      if (this.passes.length) this.auto?.enter(pos, t0);
      const old = this.ctx.currentTime - 1 - this.lag;
      this.passes = [...this.passes.filter((p, i, all) => !(all[i + 1]?.t0 < old)), this.last];
      this.engine.passes = this.passes;
      this.edge = this.far = pos; // notes, and audio, that begin before this project time are already scheduled
      this.onpass?.();
      this.reach(this.ctx.currentTime, true);
      this.chase();
    }
    /* For an offline render (see export.js): plays `from` to `to` once, starting at clock time t0.
       Call renderTo with a clock time slightly ahead, again and again. */
    beginRender(t0, from, to) { this.playing = true; this.passes = []; this.auto?.enter(from); this.engine.setClock({t0, pos: from}); this.pass(t0, from, to); }
    renderTo(clock) {
      const {t0, pos, until} = this.last, to = Math.min(pos + clock - t0, until);
      this.reach(clock);
      if (to <= this.edge) return;
      this.schedule(this.edge, to);
      if (to < until) return;
      for (const o of this.offs) o.at = Math.min(o.at, until);
      this.sendOffs(until);
    }
    pause() {
      this.starting = null;
      if (!this.playing) return;
      const at = this.heard;
      this.finish(at);
      this.halt();
      this.pos = at;
      this.auto?.place(at);
      this.onstate?.();
    }
    /* Ends all recording at a time in the song. */
    finish(at) { this.finishRecording(at); this.finishSteering(at); this.auto?.stop(at); }
    /* The first press stops where it is, and one more goes back to the beginning. */
    stop() {
      if (this.playing || this.starting) { this.pause(); return; }
      this.pos = 0;
      this.auto?.place(0);
      this.fetch(0, AHEAD);
      this.onstate?.();
    }
    seek(t) {
      const was = this.playing || this.starting;
      if (this.playing) { this.finish(this.heard); this.halt(); }
      this.pos = Math.max(0, t);
      if (was) this.play(); else { this.auto?.place(this.pos); this.fetch(this.pos, this.pos + AHEAD); this.onstate?.(); }
    }
    /* Call after clips change so that playback follows the edit. */
    refresh() {
      if (!this.playing) { this.fetch(this.pos, this.pos + AHEAD); return; }
      const at = this.position, {t0} = this.passes[0], left = t0 - this.ctx.currentTime;
      this.halt();
      this.pos = at;
      this.onplay?.();
      if (left > .06) this.begin(t0, left); else this.play(); // an edit during a count-in keeps the count
    }
    halt() {
      clearInterval(this.timer);
      this.starting = null;
      this.playing = false;
      this.engine.passes = null;
      this.onpass?.();
      this.offs = [];
      for (const v of this.live) this.hush(v);
      this.engine.panic();
    }
    hush(v) {
      const t = this.ctx.currentTime;
      v.gain.gain.cancelScheduledValues(t); v.gain.gain.setTargetAtTime(0, t, .004);
      for (const src of v.srcs) src.stop(t + .03);
      this.live.delete(v);
    }

    // ---------- channels that come and go while it plays, see rest.js
    /* Whether anything on the timeline is sounding on a channel, or about to. */
    busy(channel) { for (const v of this.live) if (v.channel === channel) return true; return this.offs.some(o => o.n.channel === channel); }
    leave(channel) {
      channel.idle = true;
      for (const v of this.live) if (v.channel === channel) this.hush(v);
      this.offs = this.offs.filter(o => o.n.channel !== channel);
      channel.panic();
    }
    enter(channel) {
      channel.idle = false;
      if (this.playing) this.join(channel);
    }
    /* Starts a channel where the song is. */
    join(channel) {
      const {t0, pos} = this.last, at = pos + Math.max(0, this.ctx.currentTime + .02 - t0);
      this.tapes(at, this.far, [channel], true);
      if (this.auto) { this.auto.place(at, {chains: [channel]}); for (const s of this.auto.steps(at, this.edge, [channel])) this.auto.send(s, t => this.when(t)); }
      for (const n of this.notes([channel])) {
        if (n.start >= at) { if (n.start < this.edge) this.on(n, n.start); }
        else if (n.end > at + .05 && !channel.source.struck(n.how)) this.on(n, at);
      }
    }

    /* Has a recording take a channel's place, or with null the channel its own. While it plays, both run until one has faded into the other. */
    cover(channel, print) {
      const was = [...this.live].filter(v => v.channel === channel), offs = this.offs.filter(o => o.n.channel === channel), {ctx} = this;
      channel.print = print;
      // effects need a moment before they sound as they should
      const wait = !this.playing || print ? .03 : .1 + Math.min(.5, channel.effects.reduce((sum, e) => sum + (e.plugged ? e.warmth + Math.min(.2, e.tail / 4) : 0), 0));
      channel.turn(!!print, ctx.currentTime + wait);
      if (!this.playing) { if (!print) this.auto?.place(this.pos, {chains: [channel]}); return; }
      this.offs = this.offs.filter(o => !offs.includes(o));
      if (!channel.idle) this.join(channel);
      setTimeout(() => {
        for (const v of was) if (this.live.has(v)) this.hush(v);
        if (print && channel.print === print) channel.panic();
      }, wait * 1000 + 60);
    }

    // ---------- audio clips
    /* Hands over what the audio thread will need soon after `clock`. */
    reach(clock, into) {
      const ahead = this.timer && document.hidden ? 4 : AHEAD, {t0, pos, until} = this.last, to = Math.min(pos + Math.max(0, clock - t0) + ahead, until);
      for (const v of this.live) if (v.reel) this.feed(v, clock + ahead);
      if (to <= this.far) return;
      this.tapes(this.far, to, this.project.channels, into);
      this.far = to;
    }
    /* Plays the audio clips that begin between two project times, and with `into` also what is going on at the first. */
    tapes(from, to, channels, into) {
      const {t0, pos, until} = this.last;
      for (const c of channels) if (!c.idle) for (const k of c.print ?? c.tape) {
        const at = Math.max(from, k.start), end = Math.min(k.start + k.length, until);
        if (k.mute || k.start >= to || end <= from || (k.start < from && !into)) continue;
        const whole = at === k.start, last = end === k.start + k.length, near = x => !k.reel && c.tape.some(x); // pieces of one recording go on into each other
        this.sound(c, k, t0 + at - pos, k.offset + at - k.start, end - at, k.seam ?? (last && near(x => joined(k, x)) ? 0 : FADE), !whole ? FADE : k.reel ? k.start ? k.seam : 0 : near(x => joined(x, k)) ? 0 : FADE);
      }
    }
    /* A clip fades in over `join` seconds and out over `fade`, which keeps its edges from clicking, or in a recording joins it to the next (see prints.js).
       The fades and the gain a person gives it come after that (see blocks.js). A `whole` clip is the bounce of a mix (see mastering.js),
       which may begin in full swing. */
    sound(channel, clip, when, offset, length, fade, join = fade) {
      const {ctx} = this, into = offset - clip.offset, buffer = clip.reel ?? this.project.pool.get(clip.fileId)?.buffer, reel = buffer instanceof DAW.Reel ? buffer : null;
      if (!buffer) return;
      [when, offset, length] = [when, offset, Math.min(length, buffer.duration - offset)].map(x => DAW.whole(x, ctx.sampleRate));
      if (length <= 0) return;
      channel.wake();
      const gain = ctx.createGain(), g = gain.gain, f = Math.min(fade, length / 2), rise = Math.min(join, length / 2);
      if (!rise || clip.whole && offset === 0 || join === FADE && offset === 0 && Math.abs(reel ? reel.first : buffer.getChannelData(0)[0]) < .001) g.setValueAtTime(1, when); // a file that starts from silence keeps its first hit whole
      else { g.value = 0; g.setValueAtTime(0, when); g.linearRampToValueAtTime(1, when + rise); } // `value`: or the very first sample could come out at full level, a click
      g.setValueAtTime(1, when + length - f);
      g.linearRampToValueAtTime(0, when + length);
      const env = !clip.reel && !DAW.Blocks.plain(clip) ? ctx.createGain() : null;
      if (env) { DAW.Blocks.ride(env.gain, clip, into, length, when); gain.connect(env); }
      (env ?? gain).connect(clip.reel ? channel.deck : channel.frozen?.includes(clip) ? channel.sources.drums?.nodes.get(clip.pad)?.tape ?? channel.input : channel.clipInput); // a recording of the notes has the module's level in it
      const v = {gain, env, channel, srcs: new Set()};
      this.live.add(v);
      if (!reel) { this.part(v, buffer, when, offset, length); return; }
      const {rate} = reel, from = Math.round(offset * rate);
      Object.assign(v, {reel, from, to: Math.min(reel.length, from + Math.round(length * rate)), zero: Math.round(when * rate) - from, next: Math.floor(from / DAW.Reel.SIZE)}); // counted in samples; `zero` is where on the clock the reel would begin
      this.feed(v, when + AHEAD);
    }
    /* Plays (a part of) a buffer through `v.gain`. */
    part(v, buffer, when, offset, length, to = v.gain) {
      const src = this.ctx.createBufferSource();
      src.buffer = buffer;
      src.connect(to);
      src.start(when, offset, length);
      v.srcs.add(src);
      src.onended = () => { v.srcs.delete(src); if (to !== v.gain) to.disconnect(); this.done(v); };
    }
    done(v) { if (v.srcs.size || (v.reel && v.next * DAW.Reel.SIZE < v.to)) return; this.live.delete(v); v.gain.disconnect(); v.env?.disconnect(); }
    /* Hands over the pieces of a reel that begin before the clock time `until`, each right after the last. */
    feed(v, until) {
      const {reel, from, to, zero} = v, {rate} = reel, SIZE = DAW.Reel.SIZE;
      for (; v.next * SIZE < to; v.next++) {
        const piece = v.next * SIZE, end = Math.min(to, piece + SIZE);
        let a = Math.max(from, piece);
        if ((zero + a) / rate > until) return;
        const buffer = reel.at(v.next), soon = Math.ceil((this.ctx.currentTime + .004) * rate) - zero;
        if (soon >= end) { if (v.begun) this.gaps++; continue; } // it is over already
        if (!buffer) { reel.load(v.next); return; }
        let into = v.gain;
        if (soon > a) { // storage was slow: come in where the song is, without a click
          if (v.begun) this.gaps++;
          a = soon;
          into = this.ctx.createGain();
          into.gain.value = 0; into.gain.setValueAtTime(0, (zero + a) / rate); into.gain.linearRampToValueAtTime(1, (zero + a) / rate + .01);
          into.connect(v.gain);
        }
        v.begun = true;
        this.part(v, buffer, (zero + a) / rate, (a - piece) / rate, (end - a) / rate, into);
      }
      this.done(v);
    }

    // ---------- notes
    * notes(channels = this.project.channels) {
      for (const channel of channels) if (!channel.frozen && !channel.print && !channel.idle) for (const k of channel.clips) {
        if (k.kind !== 'notes' || k.mute) continue;
        for (const n of k.notes) {
          if (n.t < k.offset - 1e-6 || n.t >= k.offset + k.length) continue; // trimmed away
          const [start, end] = DAW.Ctl.span(k, n);
          yield {channel, start, end, note: n.note, vel: n.vel, how: n, ctl: k.ctl};
        }
      }
      // what has been recorded so far is heard the next time round a loop
      const r = this.recording;
      if (r) { const ctl = r.steer.rounds.length ? r.steer.over() : null; for (const n of r.notes) if (n.d) yield {channel: r.channel, start: n.t, end: DAW.Ctl.held(ctl, n.t + n.d, r.far), note: n.note, vel: n.vel, how: n, ctl}; }
    }
    /* On a whole sample, or a sampled sound at its own pitch would lose treble. A hair before it, because a sum that comes out a hair
       before or after by chance makes an oscillator start one sample sooner or later. */
    when(t) { const rate = this.ctx.sampleRate; return (Math.round((this.last.t0 + t - this.last.pos) * rate) - 1e-4) / rate; }
    on(n, start) {
      const source = n.channel.source, slot = source.slot(n.note, n.how), clash = this.offs.findIndex(o => o.source === source && source.slot(o.n.note, o.n.how) === slot);
      if (clash >= 0) this.offs.splice(clash, 1); // the source ends the earlier note itself
      const into = start - n.start, wheels = n.ctl && DAW.Ctl.wheels(n.ctl, n.how.t + into, n.end - start, n.channel.taken), how = into > 0 || wheels ? {...n.how, ...into > 0 && {into}, wheels} : n.how;
      n.channel.strike(n.note, n.vel, this.when(start), how);
      this.offs.push({at: n.end, source, n});
    }
    /* Starting in the middle of a held note sounds what is left of it. */
    chase() {
      for (const n of this.notes()) {
        if (n.start < this.last.pos && n.end > this.last.pos + .05 && !n.channel.source.struck(n.how)) this.on(n, this.last.pos);
      }
    }
    tick() {
      const ahead = document.hidden ? 1.5 : .15; // hidden windows run timers once a second
      const clock = this.ctx.currentTime + ahead;
      for (let i = 0; i < 100; i++) {
        const {t0, pos, until, again} = this.last, to = Math.min(pos + Math.max(0, clock - t0), until);
        if (to > this.edge) this.schedule(this.edge, to);
        if (to < until) break;
        // the loop's end is in reach: end what is held there and go round again
        for (const o of this.offs) o.at = Math.min(o.at, until);
        this.sendOffs(until);
        this.round++; // how many times round, to tell passes apart
        this.pass(t0 + until - pos, again);
      }
      this.reach(this.ctx.currentTime);
      this.read();
      const end = this.project.end && Math.max(this.project.end, this.project.cues.end);
      if (!this.recording && this.last.until === Infinity && end && this.last.pos < end && this.position > end + 4) { this.pause(); this.pos = this.over = end; this.onstate?.(); } // leaves room for echoes to die away
    }
    /* Has storage bring what comes next, also where a loop starts again. */
    read() {
      const {t0, pos, until, again} = this.last, to = pos + Math.max(0, this.ctx.currentTime - t0) + AHEAD + READ;
      this.fetch(this.far, Math.min(to, until));
      if (to > until) this.fetch(again, again + to - until);
    }
    schedule(from, to) {
      const events = [];
      for (const n of this.notes()) if (n.start >= from && n.start < to) events.push(n);
      events.sort((a, b) => a.start - b.start);
      const steps = this.auto?.steps(from, to) ?? [], when = t => this.when(t);
      let i = 0;
      const until = t => { for (; steps[i]?.t <= t; i++) { this.sendOffs(steps[i].t); this.auto.send(steps[i], when); } this.sendOffs(t); };
      for (const n of events) { until(n.start); this.on(n, n.start); } // a note that begins with a change has it already
      until(to);
      if (this.click) this.clicks(from, to);
      this.oncues?.(from, to);
      this.edge = to;
    }
    sendOffs(t) {
      const due = this.offs.filter(o => o.at <= t).sort((a, b) => a.at - b.at);
      this.offs = this.offs.filter(o => o.at > t);
      for (const o of due) { const {channel} = o.n; if (channel.source === o.source) channel.lift(o.n.note, this.when(o.at), o.n.how); else o.source.noteOff(o.n.note, this.when(o.at), o.n.how); }
    }
    /* The metronome: a click on every beat, higher on the first of a bar. */
    clicks(from, to) {
      for (const l of this.project.meter.lines(from, to, 0)) if (l.level && l.t >= from - 1e-6 && l.t < to - 1e-6) this.tock(l.t, l.level === 2);
    }
    /* The bar before `pos`, in the signature that is about to play, so the count leads into the beat correctly. */
    countBar(count) {
      const s = this.project.meter.spanAt(this.pos), from = this.pos - count;
      for (let i = Math.ceil((from - s.t) / s.beat - 1e-6), t; (t = s.t + i * s.beat) < this.pos - 1e-6; i++) this.tock(t, i % s.beats === 0);
    }
    tock(at, first) {
      const t = this.when(at) + (this.engine.latency || 0); // no effect holds it up, so it waits for the music
      if (t < this.ctx.currentTime) return;
      const o = this.ctx.createOscillator(), g = this.ctx.createGain();
      o.frequency.value = first ? 1600 : 1000;
      g.gain.setValueAtTime(.25, t); g.gain.exponentialRampToValueAtTime(.001, t + .04);
      o.connect(g).connect(this.engine.master);
      o.start(t); o.stop(t + .05);
      const v = {srcs: [o], gain: g};
      this.live.add(v);
      o.onended = () => { this.live.delete(v); g.disconnect(); };
    }

    // ---------- scrubbing: short overlapping grains of whatever audio is under the playhead
    beginScrub() {
      this.resumeAfter = this.playing;
      if (this.playing) this.pause();
      this.scrubbing = true;
      if (this.ctx.state === 'suspended') this.ctx.resume();
    }
    scrubTo(t, audible = true) {
      this.pos = Math.max(0, t);
      this.auto?.place(this.pos);
      this.onstate?.();
      this.fetch(this.pos - .5, this.pos + .5);
      if (!audible) return;
      const now = this.ctx.currentTime, wait = this.lastGrain + .045 - now;
      clearTimeout(this.grainTimer);
      if (wait > 0) { this.grainTimer = setTimeout(() => this.scrubbing && this.grain(), wait * 1000); return; }
      this.grain();
    }
    grain() {
      const now = this.ctx.currentTime + .005, size = .1;
      this.lastGrain = now;
      for (const c of this.project.channels) if (!c.idle) for (const k of c.print ?? c.tape) {
        if (k.mute || this.pos < k.start || this.pos >= k.start + k.length) continue;
        const into = this.pos - k.start;
        this.sound(c, k, now, k.offset + into, Math.min(size, k.length - into), size / 2);
      }
    }
    endScrub() {
      this.scrubbing = false;
      clearTimeout(this.grainTimer);
      if (this.resumeAfter) this.play();
      this.resumeAfter = false;
    }

    // ---------- recording notes on one channel
    record(channel) {
      if (this.recording) { this.pause(); return; }
      if (!this.playing) { this.over = null; this.start(); }
      const at = this.position;
      this.recording = {channel, start: at, far: at, notes: [], open: new Map(), steer: new DAW.Steering(channel)}; // note times are project times
      this.onstate?.();
    }
    /* Called for every note the person plays, and for the pedal and the wheels. */
    capture(channel, msg) {
      if (msg.type === 'control') { this.steer(channel, msg); return; }
      const r = this.recording;
      if (!r || r.channel !== channel) return;
      if (this.counting > .12) return; // during the count-in, except just ahead of the beat
      const at = this.heard, {round} = this.hearing, open = r.open.get(msg.note);
      if (open) { this.closeNote(open, at, round); r.open.delete(msg.note); }
      if (msg.type === 'noteon') { const n = {t: at, d: 0, note: msg.note, vel: msg.velocity, ...channel.source.stamp?.()}; r.notes.push(n); r.open.set(msg.note, {n, round}); }
    }
    steer(channel, {id, value}) {
      if (!this.playing || this.counting > .12) return;
      const {recording: r, hearing: {round, until}} = this;
      let s = r?.channel === channel ? r.steer : null;
      if (!s && this.auto?.writing) {
        if (this.steering && this.steering.channel !== channel) this.finishSteering(this.heard);
        s = this.steering ??= new DAW.Steering(channel);
      }
      s?.add(id, this.heard, value, round, until);
    }
    /* Puts what the pedal and the wheels did into the blocks that were playing. */
    finishSteering(at) {
      const s = this.steering;
      if (!s) return;
      this.steering = null;
      s.close(at);
      s.channel.taken = null;
      if (s.rounds.length) this.project.steer(s.channel, s, () => this.auto.mark());
    }
    /* Call often while it plays: notices when a loop has gone round for the ear. */
    listen() {
      if (!this.playing) return;
      const pass = this.hearing;
      for (const s of [this.recording?.steer, this.steering]) if (s && s.at?.round !== pass.round) { if (s.at) s.wrap({round: pass.round, pos: pass.pos, until: s.at.until}); s.at = pass; }
    }
    closeNote({n, round}, at, now) {
      if (now !== round) at = this.loop?.end ?? n.t; // held past the end of the loop
      n.d = Math.max(at - n.t, .02);
    }
    /* How far the take reaches, for drawing it as it grows. */
    grow() { const r = this.recording, at = this.heard; r.start = Math.min(r.start, at); r.far = Math.max(r.far, at); return r; }
    finishRecording(at) {
      const r = this.recording;
      if (!r) return;
      this.recording = null;
      const {round} = this.hearing;
      for (const o of r.open.values()) this.closeNote(o, at, round);
      r.notes.sort((a, b) => a.t - b.t);
      r.steer.close(at);
      r.channel.taken = null;
      if (!r.notes.length) { this.onrecorded?.(null, r.steer.rounds.length > 0 && this.project.steer(r.channel, r.steer, () => this.project.mark())); return; }
      // the clip runs from the bar line before the first note to the one after the last
      const {meter} = this.project, first = r.notes[0].t, all = r.steer.over(), last = Math.max(...r.notes.map(n => DAW.Ctl.held(all, n.t + n.d, at)));
      const {start, span} = meter.where(first), end = Math.max(meter.barAfter(last), start + span.len), ctl = DAW.Ctl.cut(all, start, end);
      const clip = {id: DAW.uid(), kind: 'notes', name: r.channel.source.preset || r.channel.name, start, offset: 0, length: end - start,
        notes: r.notes.map(n => ({...n, t: n.t - start})), ...ctl && {ctl}};
      this.project.edit(() => r.channel.clips.push(clip));
      this.onrecorded?.(clip);
    }
  }
  DAW.Transport = Transport;
}
