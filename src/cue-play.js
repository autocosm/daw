'use strict';
/* Sends cues to real equipment while the song plays, as far as this window allows it:
     MIDI     through Web MIDI: MIDI cues, lighting desks (MIDI Show Control) and page turns
     DMX      through Web Serial, to an ENTTEC DMX USB Pro or an interface that speaks its protocol
     screens  other windows of this app, opened with #stage at the end of the address, through Claude's `room` (see display.js)
   Inside Claude the browser refuses the first two, and `state` says so. What is connected belongs to this computer, so it is not in the project. */
{
  const KEEP = 'daw-stage', rules = document.permissionsPolicy ?? document.featurePolicy;
  const allows = what => !rules?.features().includes(what) || rules.allowsFeature(what);
  DAW.StageOut = class {
    constructor(project, transport) {
      Object.assign(this, {project, transport, ctx: transport.ctx, access: null, port: null, serial: null, writer: null, room: null, screens: 0, offs: [], onchange: null, trouble: ''});
      this.set = {midi: '', turns: {on: true, ch: 1, next: 20, back: 21}};
      try { const s = JSON.parse(localStorage.getItem(KEEP)); if (s) this.set = {midi: String(s.midi ?? ''), turns: {...this.set.turns, ...s.turns}}; } catch { /* nothing stored */ }
      transport.oncues = (from, to) => this.reach(from, to);
      addEventListener('pagehide', () => this.hush());
      this.meet();
    }
    keep() { try { localStorage.setItem(KEEP, JSON.stringify(this.set)); } catch { /* storage blocked */ } }
    /* 'ready' to connect, 'on', 'none' when the browser cannot do it at all, or 'blocked' when this window may not. */
    get midiState() { return this.access ? 'on' : !navigator.requestMIDIAccess ? 'none' : this.refused === 'midi' || !allows('midi') ? 'blocked' : 'ready'; }
    get dmxState() { return this.writer ? 'on' : !navigator.serial ? (window !== window.top ? 'blocked' : 'none') : this.shut || !allows('serial') ? 'blocked' : 'ready'; }
    changed() {
      const busy = this.access || this.writer || this.screens;
      if (busy && !this.timer) this.timer = setInterval(() => this.tick(), 33);
      if (!busy) { clearInterval(this.timer); this.timer = 0; }
      this.onchange?.();
    }

    // ---------- MIDI
    /* Call it from a click. */
    async openMidi() {
      this.trouble = '';
      try { this.access = await navigator.requestMIDIAccess({sysex: true}); } // lighting desks need system exclusive messages
      catch { this.refused = 'midi'; this.trouble = 'This window was not allowed to use MIDI.'; this.changed(); return; }
      this.access.onstatechange = () => this.choose(this.set.midi);
      this.choose(this.set.midi);
    }
    get ports() { return this.access ? [...this.access.outputs.values()].filter(p => p.state !== 'disconnected') : []; }
    /* Ports are remembered by name, since ids change. With none remembered it takes the only one there is. */
    choose(name) {
      const {ports} = this;
      this.hush();
      this.port = ports.find(p => p.name === name) ?? (!name && ports.length === 1 ? ports[0] : null);
      this.changed();
    }
    pick(name) { this.set.midi = name; this.keep(); this.choose(name); }
    /* Sends what lies between two song times, a moment before they come. Transport calls it as it schedules notes. */
    reach(from, to) {
      if (!this.port) return;
      for (const c of this.project.cues.list) if (c.t >= from && c.t < to) this.send(c, this.transport.when(c.t));
    }
    /* `clock` is on the audio clock. MIDI waits as long as the sound takes to come out. */
    send(c, clock = this.ctx.currentTime) {
      if (!this.port) return false;
      const start = performance.now() + Math.max(0, clock - this.ctx.currentTime + (this.transport.playing ? this.transport.lag : 0)) * 1000, all = this.project.cues.messages(c, this.set.turns);
      for (const {after, bytes} of all) {
        if (after) this.offs.push({at: start + after * 1000, bytes, port: this.port}); // held back, so that Stop can end it early
        else this.put(this.port, bytes, start);
      }
      return !!all.length;
    }
    put(port, bytes, at) { try { port.send(bytes, at); } catch (e) { this.trouble = `${port.name} did not take a message. ${e.message}`; this.onchange?.(); } }
    hush() { for (const o of this.offs) this.put(o.port, o.bytes); this.offs = []; }

    // ---------- DMX
    async openDmx() {
      this.trouble = '';
      let port;
      try { port = await navigator.serial.requestPort(); }
      catch (e) { if (e.name === 'NotFoundError') return; this.shut = true; this.changed(); return; } // closed without choosing, or not allowed
      try { await port.open({baudRate: 57600}); }
      catch (e) { this.trouble = `The interface could not be opened. Another program may be using it. ${e.message}`; this.changed(); return; }
      this.serial = port;
      this.writer = port.writable.getWriter();
      this.sent = '';
      port.addEventListener('disconnect', () => this.lose('The DMX interface was unplugged.'));
      this.changed();
    }
    lose(why) { this.writer = this.serial = null; this.trouble = why; this.changed(); }
    /* Turns every light off first. */
    async closeDmx() {
      const {writer, serial} = this;
      this.writer = this.serial = null;
      this.changed();
      try { await this.waiting; await writer.write(DAW.StageOut.packet(new Uint8Array(512))); writer.releaseLock(); await serial.close(); } catch { /* gone already */ }
    }
    static packet(channels) { const n = channels.length + 1; return new Uint8Array([0x7e, 6, n & 255, n >> 8, 0, ...channels, 0xe7]); }
    dmx(now) {
      if (this.writing) return; // the interface is still taking the last one, and only the newest matters
      const data = this.project.cues.dmx(this.look, now / 1000), text = data.join();
      if (text === this.sent && now - this.at < 1000) return;
      this.sent = text; this.at = now; this.writing = true;
      this.waiting = this.writer.write(DAW.StageOut.packet(data)).catch(e => { if (this.writer) this.lose(`The DMX interface stopped answering. ${e.message}`); }).finally(() => { this.writing = false; });
    }

    // ---------- other screens
    async meet() {
      try { this.room = await window.claude?.use?.('room') ?? null; } catch { this.room = null; }
      this.room?.onPeers(({peers}) => {
        const n = peers.filter(p => p.isMe && !p.sameTab && p.presence.display).length;
        if (n === this.screens) return;
        this.screens = n; this.told = '';
        this.changed();
      }, () => { this.room = null; this.screens = 0; this.changed(); });
    }
    /* What the screens show. All of it every time, so that one that joins late is right at once. */
    show(t) {
      const {cues} = this.project, sign = cues.sign(t), n = cues.pageAt(t), page = cues.pages[n];
      const stage = {sign: sign ? {text: sign.text, color: sign.color, how: sign.how} : null, page: page ? {n: n + 1, of: cues.pages.length, title: page.title, text: page.text, next: cues.pages[n + 1]?.title ?? ''} : null};
      const text = JSON.stringify(stage);
      if (text === this.told) return;
      this.told = text;
      const enc = new TextEncoder();
      while (stage.page?.text && enc.encode(JSON.stringify(stage)).length > 3900) stage.page.text = stage.page.text.slice(0, -100); // the most a message may hold
      this.room.presence({stage}).catch(() => { this.told = ''; });
    }

    tick() {
      const {transport} = this, now = performance.now(), t = transport.heard;
      if (!transport.playing) this.hush();
      else if (this.offs.length) { for (const o of this.offs) if (o.at <= now) this.put(o.port, o.bytes); this.offs = this.offs.filter(o => o.at > now); }
      if (this.writer) { this.look = this.project.cues.look(t, !transport.playing); this.dmx(now); }
      if (this.screens && this.room) this.show(t);
    }
  };
}
