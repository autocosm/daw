'use strict';
/* Cues: messages to the stage, at points on the timeline. They belong to the song, not to a track.
     {id, t, kind, ...}, with `t` in seconds and `kind` one of
       light  do: 'look' (color, level, fade), 'move' (pan, tilt, fade), 'chase' (color, level, every, in quarter notes),
              'strobe' (color, level, rate in Hz), 'fog' (level, hold) or 'off' (fade). `to` lists the lights it is for; empty means all
       sign   text, color, how: 'still', 'scroll' or 'flash', hold: seconds, 0 until the next one
       page   go: 'next', 'back' or 'to', with `page` the id of a page
       midi   send: 'program' (a), 'control' (a, b), 'note' (a, b, hold), 'desk' (cmd, cue, list, device) or 'bytes' (hex); ch: 1 to 16
   A light: {id, name, at, roles, place}. `at` is its first DMX channel, `roles` says what each of its channels does, in order.
   A page of the set list: {id, title, text}.
   What the stage shows at a time is worked out from the cues before it, so scrubbing, looping and playing always agree. */
{
  const {clamp} = DAW, NEAR = 1e-4;
  const ROLES = {Dim: 'Dimmer', R: 'Red', G: 'Green', B: 'Blue', W: 'White', Strobe: 'Strobe', Pan: 'Pan', Tilt: 'Tilt', Fog: 'Fog', Full: 'Always full', Off: 'Always 0'};
  const MODELS = {rgb: ['Color light', ['Dim', 'R', 'G', 'B']], bare: ['Color light without a dimmer', ['R', 'G', 'B']], lamp: ['Single lamp', ['Dim']],
    head: ['Moving head', ['Pan', 'Tilt', 'Dim', 'Strobe', 'R', 'G', 'B', 'W']], strobe: ['Strobe', ['Dim', 'Strobe']], fog: ['Fog machine', ['Fog']]};
  const RIG = () => [...[1, 5, 9, 13].map((at, i) => ({id: `f${i + 1}`, name: `Color ${i + 1}`, at, roles: [...MODELS.rgb[1]], place: 'top'})),
    ...[17, 25].map((at, i) => ({id: `f${i + 5}`, name: `Mover ${i + 1}`, at, roles: [...MODELS.head[1]], place: 'top'})), {id: 'f7', name: 'Fog', at: 33, roles: ['Fog'], place: 'floor'}];
  const FRESH = JSON.stringify(RIG());
  const COLORS = ['#ff2a1f', '#ff8a00', '#ffd21f', '#19d84a', '#14c8ff', '#2456ff', '#b13cff', '#ff3fa4', '#ffffff'];
  const CMDS = {go: 1, stop: 2, resume: 3, load: 5, fire: 7, alloff: 8, restore: 9, reset: 10}; // MIDI Show Control
  const KINDS = {light: 'Lights', sign: 'Sign', page: 'Pages', midi: 'MIDI'};
  const DEFAULTS = {
    light: {do: 'look', to: [], color: COLORS[5], level: 1, fade: 1, pan: 0, tilt: .3, every: 1, rate: 8, hold: 4},
    sign: {text: 'Hello', color: '#ffb020', how: 'still', hold: 0},
    page: {go: 'next', page: ''},
    midi: {send: 'program', ch: 1, a: 0, b: 127, hold: .5, cmd: 'go', cue: '1', list: '', device: 127, bytes: ''}
  };
  const RANGE = {level: [0, 1], fade: [0, 60], pan: [-1, 1], tilt: [0, 1], every: [.125, 16], rate: [1, 20], hold: [0, 600], ch: [1, 16], a: [0, 127], b: [0, 127], device: [0, 127]};
  const ONE = {do: ['look', 'move', 'chase', 'strobe', 'fog', 'off'], how: ['still', 'scroll', 'flash'], go: ['next', 'back', 'to'], send: ['program', 'control', 'note', 'desk', 'bytes'], cmd: Object.keys(CMDS)};
  const LONG = {text: 200, cue: 12, list: 12, bytes: 1500, page: 40};

  /* A cue with everything it needs and nothing else, whatever a file held. */
  const clean = c => {
    const d = DEFAULTS[c?.kind];
    if (!d || !Number.isFinite(+c.t)) return null;
    const out = {id: String(c.id || DAW.uid()), t: Math.max(0, +c.t), kind: c.kind};
    for (const [k, def] of Object.entries(d)) {
      const v = c[k];
      if (k === 'to') out.to = Array.isArray(v) ? v.map(String) : [];
      else if (k === 'color') out.color = /^#[0-9a-f]{6}$/i.test(v) ? v : def;
      else if (RANGE[k]) out[k] = Number.isFinite(v) ? clamp(v, ...RANGE[k]) : def;
      else if (ONE[k]) out[k] = ONE[k].includes(v) ? v : def;
      else out[k] = String(v ?? def).slice(0, LONG[k]);
    }
    return out;
  };
  const rgb = hex => [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16) / 255);

  /* A value on its way from one place to another. */
  const still = v => ({from: v, to: v, t: 0, d: 0});
  const read = (r, t, settled) => { const x = settled || r.d <= 0 ? 1 : clamp((t - r.t) / r.d, 0, 1); return r.from + (r.to - r.from) * x; };
  const send = (r, to, t, d) => ({from: read(r, t), to, t, d});

  DAW.Cues = class {
    constructor(project) { this.project = project; this.load(); }
    load(d) {
      this.list = (Array.isArray(d?.list) ? d.list : []).map(clean).filter(Boolean);
      this.rig = Array.isArray(d?.rig) ? d.rig.filter(f => f && Array.isArray(f.roles)).slice(0, 64).map(f => ({id: String(f.id || DAW.uid()), name: String(f.name ?? 'Light').slice(0, 40), at: clamp(Math.round(+f.at) || 1, 1, 512),
        roles: f.roles.filter(r => Object.hasOwn(ROLES, r)).slice(0, 40), place: f.place === 'floor' ? 'floor' : 'top'})) : RIG();
      this.pages = (Array.isArray(d?.pages) ? d.pages : []).slice(0, 300).map(p => ({id: String(p?.id || DAW.uid()), title: String(p?.title ?? '').slice(0, 80), text: String(p?.text ?? '').slice(0, 2000)}));
      this.sort();
    }
    get used() { return !!(this.list.length || this.pages.length) || JSON.stringify(this.rig) !== FRESH; }
    toJSON() { return {list: this.list, rig: this.rig, pages: this.pages}; }
    sort() { this.list.sort((a, b) => a.t - b.t); }
    get(id) { return this.list.find(c => c.id === id); }
    of(kind) { return this.list.filter(c => c.kind === kind); }
    get end() { return this.list.at(-1)?.t ?? 0; }
    add(kind, t, set = {}) {
      const c = clean({...DEFAULTS[kind], ...structuredClone(set), kind, t, id: DAW.uid()});
      this.list.push(c); this.sort();
      return c;
    }
    remove(id) { this.list = this.list.filter(c => c.id !== id); }
    scale(k) { for (const c of this.list) c.t *= k; }

    // ---------- lights
    lights(cue) { return cue.to.length ? this.rig.filter(f => cue.to.includes(f.id)) : this.rig; }
    /* What every light does at time `t`: [{light, dim, rgb, strobe, pan, tilt, fog}]. `settled` shows fades as finished, for looking at a cue while stopped. */
    look(t, settled) {
      const beat = this.project.beat, all = new Map(this.rig.map(f => [f.id, {dim: still(0), rgb: [still(1), still(1), still(1)], strobe: 0, pan: still(0), tilt: still(.3), fog: null, chase: null}]));
      const lit = s => s.chase && (time => Math.floor((time - s.chase.t + NEAR) / s.chase.step) % s.chase.n === s.chase.i ? s.chase.level : 0);
      for (const c of this.list) {
        if (c.t > t + NEAR) break;
        if (c.kind !== 'light') continue;
        const on = this.lights(c), color = rgb(c.color), bulbs = on.filter(f => f.roles.some(r => /^(Dim|R|G|B|W)$/.test(r)));
        for (const f of on) {
          const s = all.get(f.id);
          if (c.do === 'fog') { s.fog = {t: c.t, level: c.level, hold: c.hold}; continue; }
          if (c.do === 'move') { s.pan = send(s.pan, c.pan, c.t, c.fade); s.tilt = send(s.tilt, c.tilt, c.t, c.fade); continue; }
          if (s.chase) { s.dim = still(lit(s)(c.t)); s.chase = null; }
          s.strobe = c.do === 'strobe' ? c.rate : 0;
          if (c.do === 'off') { s.dim = send(s.dim, 0, c.t, c.fade); s.fog = null; continue; }
          const quick = c.do !== 'look' ? 0 : c.fade;
          s.rgb = s.rgb.map((r, i) => read(s.dim, c.t) < .004 ? still(color[i]) : send(r, color[i], c.t, quick)); // a light that is dark takes its color at once
          s.dim = send(s.dim, c.level, c.t, quick);
          if (c.do === 'chase' && bulbs.includes(f)) s.chase = {t: c.t, step: c.every * beat, n: bulbs.length, i: bulbs.indexOf(f), level: c.level};
        }
      }
      return this.rig.map(light => {
        const s = all.get(light.id), blow = s.fog && t < s.fog.t + s.fog.hold;
        return {light, dim: s.chase ? lit(s)(t) : read(s.dim, t, settled), rgb: s.rgb.map(r => read(r, t, settled)), strobe: s.strobe, pan: read(s.pan, t, settled), tilt: read(s.tilt, t, settled), fog: blow ? s.fog.level : 0};
      });
    }
    /* The 512 DMX channels for such a look. `clock` in seconds beats the strobes of lights that have no strobe channel. */
    dmx(look, clock) {
      const out = new Uint8Array(512), byte = v => Math.round(clamp(v, 0, 1) * 255);
      for (const {light, dim, rgb, strobe, pan, tilt, fog} of look) {
        const {roles} = light, level = strobe && !roles.includes('Strobe') && clock * strobe % 1 >= .5 ? 0 : dim, k = roles.includes('Dim') ? 1 : level;
        const white = roles.includes('W') ? Math.min(...rgb) : 0, [r, g, b] = rgb.map(v => (v - white) * k);
        const value = {Dim: level, R: r, G: g, B: b, W: white * k, Strobe: strobe ? .1 + .9 * (strobe - 1) / 19 : 0, Pan: (pan + 1) / 2, Tilt: tilt, Fog: fog, Full: 1, Off: 0};
        roles.forEach((role, i) => { if (light.at + i <= 512) out[light.at - 1 + i] = byte(value[role]); });
      }
      return out;
    }
    /* Pairs of lights that share a DMX channel, and lights that run past the last one. */
    clashes() {
      const out = [], end = f => f.at + f.roles.length - 1;
      this.rig.forEach((a, i) => { if (end(a) > 512) out.push(`${a.name} runs past channel 512.`); for (const b of this.rig.slice(i + 1)) if (a.at <= end(b) && b.at <= end(a)) out.push(`${a.name} and ${b.name} share channels.`); });
      return out;
    }
    /* The first run of `n` free channels. */
    free(n) {
      let at = 1;
      for (const f of this.rig.toSorted((a, b) => a.at - b.at)) { if (f.at >= at + n) break; at = Math.max(at, f.at + f.roles.length); }
      return Math.min(at, 512);
    }

    // ---------- the sign and the set list
    sign(t) {
      const c = this.list.findLast(c => c.kind === 'sign' && c.t <= t + NEAR);
      return c?.text.trim() && !(c.hold && t >= c.t + c.hold) ? c : null;
    }
    /* Which page is open, from 0. The song starts on the first. */
    pageAt(t, until) {
      let n = 0;
      for (const c of this.list) {
        if (c.t > t + NEAR || c === until) break;
        if (c.kind === 'page') n = this.turn(n, c);
      }
      return n;
    }
    turn(n, c) {
      const last = this.pages.length ? this.pages.length - 1 : Infinity;
      if (c.go === 'to') { const i = this.pages.findIndex(p => p.id === c.page); return i < 0 ? n : i; }
      return clamp(n + (c.go === 'next' ? 1 : -1), 0, last);
    }

    // ---------- MIDI
    /* What a cue sends: [{after: seconds, bytes}]. `turns` says how page turns go out: {on, ch, next, back}. */
    messages(c, turns) {
      const now = (...bytes) => [{after: 0, bytes}];
      if (c.kind === 'page') {
        if (!turns?.on) return [];
        const ch = turns.ch - 1, i = this.pages.findIndex(p => p.id === c.page);
        return c.go === 'to' ? i < 0 || i > 127 ? [] : now(0xc0 | ch, i) : now(0xb0 | ch, turns[c.go], 127);
      }
      if (c.kind !== 'midi') return [];
      const ch = c.ch - 1;
      switch (c.send) {
        case 'program': return now(0xc0 | ch, c.a);
        case 'control': return now(0xb0 | ch, c.a, c.b);
        case 'note': return [{after: 0, bytes: [0x90 | ch, c.a, Math.max(1, c.b)]}, {after: Math.max(.02, c.hold), bytes: [0x80 | ch, c.a, 0]}];
        case 'desk': {
          const text = s => [...s.replace(/[^\d.]/g, '')].map(x => x.charCodeAt(0)), cue = text(c.cue), list = text(c.list), whole = c.cmd === 'alloff' || c.cmd === 'restore' || c.cmd === 'reset';
          if (c.cmd === 'fire') return now(0xf0, 0x7f, c.device, 2, 1, CMDS.fire, clamp(parseInt(c.cue) || 0, 0, 127), 0xf7); // fires a macro, by number
          if (c.cmd === 'load' && !cue.length) return [];
          return now(0xf0, 0x7f, c.device, 2, 1, CMDS[c.cmd], ...(whole || !cue.length ? [] : [...cue, ...(list.length ? [0, ...list] : [])]), 0xf7);
        }
        default: { const b = DAW.Cues.hex(c.bytes); return b ? now(...b) : []; }
      }
    }
    /* Hex text as one whole MIDI message, or null. */
    static hex(text) {
      const t = text.replace(/0x|[\s,]/gi, '');
      if (!t || t.length % 2 || /[^\da-f]/i.test(t)) return null;
      const b = t.match(/../g).map(x => parseInt(x, 16)), rest = b.slice(1);
      if (b[0] === 0xf0) return b.length > 2 && b.at(-1) === 0xf7 && rest.slice(0, -1).every(x => x < 128) ? b : null;
      const size = b[0] < 0x80 ? 0 : b[0] < 0xf0 ? (b[0] >> 5 === 6 ? 2 : 3) : {0xf1: 2, 0xf2: 3, 0xf3: 2, 0xf6: 1, 0xf8: 1, 0xfa: 1, 0xfb: 1, 0xfc: 1, 0xfe: 1, 0xff: 1}[b[0]];
      return b.length === size && rest.every(x => x < 128) ? b : null;
    }
    /* All cues as a standard MIDI file: what is MIDI as such, and lights and sign as cue points to read. */
    writeMidi(turns) {
      const {bpm, beat, meter} = this.project, DIV = 480, tick = t => Math.round(t / beat * DIV), utf = s => [...new TextEncoder().encode(s)];
      const varint = n => { const out = [n & 127]; while (n >>= 7) out.unshift(n & 127 | 128); return out; }, meta = (type, data) => [255, type, ...varint(data.length), ...data], u32 = n => [n >>> 24, n >> 16 & 255, n >> 8 & 255, n & 255];
      const track = events => {
        let at = 0;
        const body = [...events.sort((a, b) => a[0] - b[0]).flatMap(([t, bytes]) => { const out = [...varint(t - at), ...bytes]; at = t; return out; }), 0, 255, 47, 0];
        return [...utf('MTrk'), ...u32(body.length), ...body];
      };
      const us = Math.round(6e7 / bpm), song = [[0, meta(3, utf(this.project.name))], [0, meta(0x51, [us >> 16, us >> 8 & 255, us & 255])], ...meter.spans.map(s => [tick(s.t), meta(0x58, [s.beats, Math.log2(s.unit), 24, 8])])];
      const cues = [[0, meta(3, utf('Stage cues'))], ...this.list.flatMap(c => [[tick(c.t), meta(7, utf(`${KINDS[c.kind]}: ${this.say(c)}`))],
        ...this.messages(c, turns).filter(m => m.bytes[0] <= 0xf0).map(m => [tick(c.t + m.after), m.bytes[0] === 0xf0 ? [0xf0, ...varint(m.bytes.length - 1), ...m.bytes.slice(1)] : m.bytes])])];
      return new Uint8Array([...utf('MThd'), ...u32(6), 0, 1, 0, 2, DIV >> 8, DIV & 255, ...track(song), ...track(cues)]);
    }

    // ---------- in words
    /* A cue in a few words, for its block and the cue list. */
    say(c) {
      const who = () => { const on = this.rig.filter(f => c.to.includes(f.id)); return !c.to.length ? '' : on.length === 1 ? `, ${on[0].name}` : `, ${on.length} lights`; };
      if (c.kind === 'light') return {look: `${DAW.Cues.colorName(c.color)} ${Math.round(c.level * 100)}%`, move: 'Move', chase: `Chase ${DAW.Cues.colorName(c.color).toLowerCase()}`, strobe: `Strobe ${+c.rate.toFixed(1)} Hz`, fog: 'Fog', off: 'Blackout'}[c.do] + who();
      if (c.kind === 'sign') return c.text.trim() || 'Clear the sign';
      if (c.kind === 'page') return c.go === 'to' ? this.pages.find(p => p.id === c.page)?.title || (this.pages.some(p => p.id === c.page) ? 'Untitled page' : 'No page chosen') : c.go === 'next' ? 'Next page' : 'Previous page';
      return {program: `Program ${c.a + 1}`, control: `Control ${c.a} = ${c.b}`, note: `Note ${DAW.noteName(c.a)}`, desk: `Desk ${DESK[c.cmd].toLowerCase()}${/all|res/.test(c.cmd) ? '' : ` ${c.cue}`}`, bytes: 'Custom bytes'}[c.send];
    }
    static colorName(hex) {
      const [r, g, b] = rgb(hex), hi = Math.max(r, g, b), lo = Math.min(r, g, b), d = hi - lo;
      if (hi < .06) return 'Black';
      if (d < .12) return 'White';
      const hue = ((hi === r ? (g - b) / d : hi === g ? 2 + (b - r) / d : 4 + (r - g) / d) * 60 + 360) % 360;
      return [[12, 'Red'], [42, 'Orange'], [66, 'Yellow'], [165, 'Green'], [200, 'Cyan'], [255, 'Blue'], [292, 'Purple'], [345, 'Pink'], [361, 'Red']].find(([h]) => hue < h)[1];
    }
  };
  const DESK = {go: 'Go', stop: 'Stop', resume: 'Resume', load: 'Load', fire: 'Fire macro', alloff: 'All off', restore: 'Restore', reset: 'Reset'};
  Object.assign(DAW.Cues, {ROLES, MODELS, COLORS, KINDS, DESK, DEFAULTS});
}
