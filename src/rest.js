'use strict';
/* Rest: keeps the computer from working on sound that nobody hears. The browser runs every node that leads to the speakers,
   whether or not anything comes through it, so what is silent has to be taken off.

   - A channel that is muted, or left out by a solo, is `idle`: its notes and clips are not played (Transport.leave). When it is
     heard again it joins in where the song is. A channel that a sidechain listens to plays on even when it is muted.
   - A strip that has had nothing to play for longer than its echoes last goes to sleep (Chain.sleep). Whatever is about to
     play a sound on it wakes it first. When nothing plays at all, everything sleeps, the master's effects too.

   An effect that is switched off or changes nothing looks after itself, see Effect.settle. */
{
  const LINGER = 3; // seconds a channel plays on after it is muted, so that quick changes of mute and solo cost nothing
  class Rest {
    constructor(engine, project, transport) {
      Object.assign(this, {engine, project, transport});
      this.since = new Map(); // strip -> when it was last wanted, and when it was last busy
      engine.onmutes = () => this.wants();
      setInterval(() => this.check(), 200);
    }
    of(s) { if (!this.since.has(s)) this.since.set(s, {wanted: this.now, busy: this.now}); return this.since.get(s); }
    get now() { return performance.now() / 1000; }
    /* Lets channels leave, and brings them back at once. */
    wants() {
      const {engine, transport, now} = this, wanted = engine.wanted;
      for (const c of engine.channels) {
        if (wanted.has(c) || transport.recording?.channel === c) { this.of(c).wanted = now; if (c.idle) transport.enter(c); }
        else if (!c.idle && (!transport.playing || now - this.of(c).wanted > LINGER)) transport.leave(c);
      }
    }
    check() {
      const {engine, transport, now} = this, {channels, buses, main} = engine;
      if (transport.playing !== this.played) { this.played = transport.playing; for (const s of [...engine.strips, main]) for (const e of s.effects) e.played?.(transport.playing); }
      for (const s of this.since.keys()) if (s !== main && !engine.strips.includes(s)) this.since.delete(s);
      this.wants();
      const settle = (s, busy) => { // a sleeping strip is woken by what plays on it, so it is only watched for silence here
        if (busy) this.of(s).busy = now;
        else if (!s.asleep && now - this.of(s).busy > s.tail + .2) s.sleep();
      };
      for (const c of channels) settle(c, transport.busy(c) || Object.values(c.sources).some(s => s.voices.size));
      // a bus and the master hear from the strips before them. A bus may play into another bus, so the nearest to the sound come first
      const deep = new Map(buses.map(b => [b, engine.depth(b)]));
      for (const b of [...buses].sort((x, y) => deep.get(y) - deep.get(x))) settle(b, b.comers.some(s => !s.asleep));
      settle(main, engine.strips.some(s => !s.asleep));
    }
  }
  /* For a render: what cannot be heard is never played, and sleeps from the start. */
  Rest.still = engine => {
    const wanted = engine.wanted;
    for (const s of engine.strips) if (!wanted.has(s)) { s.idle = true; s.sleep(); }
  };
  DAW.Rest = Rest;
}
