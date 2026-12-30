'use strict';
/* Automation: settings that move through the song.

   A chain (a channel, a bus or the master) has `lanes`: [{id, points: [[seconds in the song, value], ...]}]. The id says what moves:
     volume, pan, left, right, trimL, trimR       the strip, see STRIP in core.js
     send.<bus>                                   how much of it goes to that bus
     snd.<type>.<setting>                         a sound source; snd.midi.<part>.<setting> for one of several instruments,
                                                  snd.drums.<drum>.<setting> for one drum, or .send.<bus>
     snd.drums.<drum>.fx.<effect>.<setting>       an effect on one drum
     fx.<effect>.<setting>                        an effect; fx.<effect>.on switches it, and a band of an EQ is fx.<effect>.b<n>.<setting>
   Before its first point a lane has the first value, after the last one the last. In between it goes in a straight line, measured in
   how far the knob is turned. What has steps or names stays put until the next point. Two points at one time are a jump.
   Lists of lanes, lanes and points are replaced and never changed, so that `===` tells whether something is as it was.

   A setting with a lane is saved as the lane's first value, so that a project does not differ by where the playhead happens to stand.

   `Automation` plays the lanes: the transport asks it for every change between two times, and it hands each to the sound a moment
   ahead (see DAW.aim in core.js). It also records them, while the write button is on: from when somebody turns something until they
   let go. The pedal and the wheels of a keyboard belong to the notes and are kept in the blocks, see the end of this file. */
{
  const {clamp} = DAW, GRID = .02, JUMP = .004; // seconds: between two changes on a slope, and how long a jump takes
  const LAG = .1;     // seconds in which a recording comes back to the old curve
  const REST = .12;   // seconds without a change that count as holding still
  const FINE = .005;  // how far, in parts of a knob's way, a recording may be simplified
  const PAUSE = 500;  // milliseconds after which a knob that is turned without a mouse button counts as let go
  /* Settings that cost a lot to change go in larger steps. Seconds. */
  const COARSE = {room: Object.fromEntries(['width', 'depth', 'height', 'decay', 'scatter', 'micX', 'micY', 'micZ', 'spread', 'angle', 'turn'].map(k => [k, .16])), space: Object.fromEntries(['size', 'decay', 'distance', 'density', 'bright', 'hold', 'holdNote', ...[1, 2, 3, 4, 5, 6].flatMap(i => ['bandFreq' + i, 'band' + i, 'bandQ' + i])].map(k => [k, .5])), reverb: {decay: .5, bright: .4}, compressor: {color: .1}, gate: {hold: .25, range: .04, ratio: .04, knee: .04, threshold: .03}, debleed: {low: .1, high: .1}, envelope: {hold: .25, start: .03, full: .03, dyn: .03, bend: .03}, eq: {duck: .06}, multiband: Object.fromEntries([1, 2, 3, 4, 5, 6].flatMap(n => [...['threshold', 'range', 'ratio', 'knee', 'gain'].map(k => [k + n, .04]), ...['low', 'high', 'from', 'to'].map(k => [k + n, .1])])), synth: {reverbSize: .5, drive: .06}, additive: {reverbSize: .5, drive: .06, tilt: .06, odd: .06, morph: .04}, sampler: {reverbSize: .5, drive: .06}, strings: {reverbSize: .5, drive: .06, bodySize: .4, bodyRing: .4, alongRoot: .4}};
  const STRIPS = ['volume', 'pan', 'left', 'right', 'trimL', 'trimR'], SWITCH = [[false, 'Off'], [true, 'On']];
  const find = (list, id) => list?.find(x => x.id === id);

  // ---------- one setting
  const inBand = path => /^b(\d+)\.(.+)$/.exec(path);
  /* Where a setting is kept, as [object, key]. `x` is a chain, or one saved as data. Null if it does not exist there. */
  /* The id of a lane for an effect on a single drum, as [what has the effect, the rest of the id, the drum]. Null for all others. */
  const inDrum = (x, id) => {
    const m = /^snd\.drums\.([^.]+)\.(fx\..+)$/.exec(id), s = m && x.sources?.drums, pad = find(s?.pads, m?.[1]);
    return m && [{effects: (s?.strips ? s.strips.find(d => d.pad === pad) : pad)?.effects ?? []}, m[2], pad];
  };
  const spot = (x, id) => {
    const drum = inDrum(x, id);
    if (drum) return spot(drum[0], drum[1]);
    const [kind, who, ...rest] = id.split('.'), last = rest.at(-1);
    if (kind === 'snd') {
      const s = x.sources?.[who];
      if (!s) return null;
      if (who === 'midi') { const p = find(s.parts, rest[0]); return p ? [p.params, last] : null; }
      if (who !== 'drums' || rest.length < 2) return [s.params, last];
      const p = find(s.pads, rest[0]);
      if (!p) return null;
      if (rest[1] === 'send') { const d = p.sends?.find(d => d.to === last); return d ? [d, 'level'] : null; }
      return rest.length < 3 ? [p, last] : rest[1] === 'synth' && last in p.synth.params ? [p.synth.params, last] : p[rest[1]] ? [p[rest[1]], last] : null;
    }
    if (kind === 'fx') {
      const e = find(x.effects, who), b = inBand(rest.join('.'));
      if (!e) return null;
      if (rest[0] === 'on') return [e, 'on'];
      if (!e.bands) return [e.params, last];
      return b ? e.bands[b[1]] ? [e.bands[b[1]], b[2]] : null : [e, 'gain'];
    }
    if (kind === 'send') { const s = x.sends?.find(s => s.to === who); return s ? [s, 'level'] : null; }
    return x.strip ? [x.strip, id] : null;
  };
  /* The two halves of a split EQ node share some settings, so those have one lane. */
  const SHARED = ['type', 'threshold', 'attack', 'release'];
  const twin = (x, id) => {
    const drum = inDrum(x, id);
    if (drum) return twin(drum[0], drum[1]);
    const [kind, who, band, key] = id.split('.'), i = kind === 'fx' && key ? +band.slice(1) : -1, e = i >= 0 && SHARED.includes(key) && find(x.effects, who);
    return e?.bands && i > 1 && i < 6 && e.bands[i + 6] && e.bands[i].place !== 'both' ? [e.bands[i + 6], key] : null;
  };
  const single = (x, id) => { const m = /^((?:snd\.drums\.[^.]+\.)?fx\.[^.]+\.b)(\d+)\.(\w+)$/.exec(id); return m && +m[2] > 7 && SHARED.includes(m[3]) ? `${m[1]}${m[2] - 6}.${m[3]}` : id; };
  const write = (x, id, v) => {
    const at = spot(x, id);
    if (!at) return;
    at[0][at[1]] = v <= -60 && id.startsWith('trim') ? -200 : v; // all the way down is off
    const other = twin(x, id);
    if (other) other[0][other[1]] = v;
  };

  /* What a setting is called and what it can be: like an entry of a schema, with `group`, `text` (its name where nothing says what it is part of)
     and `hold`, which says that it stays put between points. Null for what cannot move. */
  const spec = (x, id) => {
    const drum = inDrum(x, id);
    if (drum) { const p = drum[2] && spec(drum[0], drum[1]), group = p && `${drum[2].name}, ${p.group}`; return p && {...p, id, group, text: `${group}: ${p.label}`}; }
    const [kind, who, ...rest] = id.split('.'), last = rest.at(-1), out = (p, group, label = p?.label) => p && {...p, id, label, group, text: group === 'Mix' ? label : `${group}: ${label}`, hold: !!(p.options || p.names || p.step)};
    if (kind === 'snd') {
      const C = DAW.types[who], s = x.sources?.[who], movable = p => p && !p.fixed && (p.options || Number.isFinite(p.min)) && (!p.hidden || p.late), name = C?.label;
      if (!C || !s || !spot(x, id)) return null;
      if (who === 'drums' && rest.length > 1) {
        const p = find(s.pads, rest[0]), K = DAW.drumKnobs, q = rest.length < 3 ? find(K.pad, last) : rest[1] === 'file' ? find(K.span, last) : find(K.drop, last) ?? DAW.types.synth.schema.find(p => p.id === last && !p.late);
        if (rest[1] === 'send') return out(DAW.SEND, p.name, `Send to ${x.engine?.bus(last)?.name ?? 'a bus'}`);
        return q && movable(q) ? out(q, p.name) : null;
      }
      const p = C.schema.find(p => p.id === last), part = who === 'midi' && s.parts.length > 1 && find(s.parts, rest[0]);
      if (!movable(p) || id === 'snd.drums.swing') return null; // swing moves notes when it is turned, and nothing after that
      const cable = /^c\d+Amt$/.test(last), module = /^(m\d)(\w+)$/.exec(last);
      if (cable) { const c = DAW.Routing.list(s.params).find(c => c.slot + 'Amt' === last); return out({...p, unit: '%', bipolar: true}, name, c ? `Cable from ${C.SOURCES?.find(s => s[0] === c.from)?.[1] ?? 'a module'} to ${C.REACH?.find(r => r[0] === c.to)?.[1].toLowerCase() ?? c.to}` : `Cable ${last[1]}`); }
      if (module && p.late) return out(p, name, `Module ${module[1][1]}, ${p.label.toLowerCase()}`);
      if (/^c\d+/.test(last) && p.late) return null;
      return out(p, part ? part.name || part.preset : name);
    }
    if (kind === 'fx') {
      const e = find(x.effects, who);
      if (!e) return null;
      const C = e.constructor, alike = x.effects.filter(y => y.constructor === C), name = alike.length > 1 ? `${C.label} ${alike.indexOf(e) + 1}` : C.label, b = inBand(rest.join('.'));
      if (rest[0] === 'on') return out({label: 'On', options: SWITCH}, name);
      if (!e.bands) return out(C.schema.find(p => p.id === last && !p.fixed && (p.options || Number.isFinite(p.min))), name);
      if (!b) return last === 'gain' ? out({label: 'Output', min: -24, max: 24, unit: 'dB', bipolar: true}, name) : null;
      const band = e.bands[b[1]], key = b[2], own = C.numbered(+b[1]), called = band && (own ? `Node ${e.label(+b[1])}` : e.label(+b[1])), range = C.RANGE[key] ?? C.DUCK[key];
      if (!band) return null;
      const KEYS = {freq: ['frequency', {curve: 'log', unit: 'Hz'}], gain: ['gain', {unit: 'dB', bipolar: true}], q: ['Q', {curve: 'log', unit: 'q'}], duck: ['ducking', {unit: 'dB'}], threshold: ['ducking threshold', {unit: 'dB'}], attack: ['ducking attack', {curve: 'log', unit: 's'}], release: ['ducking release', {curve: 'log', unit: 's'}],
        on: ['on', {options: SWITCH}], slope: ['slope', {options: [[12, '12 dB'], [24, '24 dB'], [48, '48 dB']]}], type: ['kind', {options: [['bell', 'Bell'], ['notch', 'Notch']]}]};
      return KEYS[key] && (range || KEYS[key][1].options) ? out({label: `${called} ${KEYS[key][0]}`, ...range && {min: range[0], max: range[1]}, ...KEYS[key][1]}, name) : null;
    }
    if (kind === 'send') return spot(x, id) && out(DAW.SEND, 'Mix', `Send to ${x.engine?.bus(who)?.name ?? 'a bus'}`);
    if (!STRIPS.includes(id) || !x.strip || (x === x.engine?.main && id !== 'volume')) return null;
    const trim = {min: -60, max: 0, curve: 'fader', unit: 'vol'};
    return out({volume: DAW.VOLUME, pan: DAW.PAN, left: DAW.PAN, right: DAW.PAN, trimL: trim, trimR: trim}[id], 'Mix', {volume: 'Volume', pan: 'Pan', left: 'Left pan', right: 'Right pan', trimL: 'Left level', trimR: 'Right level'}[id]);
  };

  // ---------- curves
  const posOf = (p, v) => p.options ? p.options.findIndex(o => o[0] === v) / Math.max(1, p.options.length - 1) : clamp(DAW.toPos(p, clamp(v, p.min, p.max)), 0, 1);
  const valueAt = (p, pos) => p.options ? p.options[Math.round(clamp(pos, 0, 1) * (p.options.length - 1))][0] : DAW.toVal(p, pos);
  /* The last point at or before `t`, or -1. */
  const before = (points, t) => { let lo = 0, hi = points.length; while (lo < hi) { const m = lo + hi >> 1; if (points[m][0] <= t + 1e-9) lo = m + 1; else hi = m; } return lo - 1; };
  const at = (p, points, t) => {
    const i = before(points, t), a = points[Math.max(i, 0)], b = points[i + 1];
    if (i < 0 || !b || p.hold || a[1] === b[1] || t - a[0] < 1e-9) return a[1];
    const x = posOf(p, a[1]);
    return DAW.toVal(p, x + (posOf(p, b[1]) - x) * (t - a[0]) / (b[0] - a[0]));
  };
  /* Leaves out points that a straight line gets close enough to (after Ramer, Douglas and Peucker). `y` gives a point's height, 0 to 1. */
  const thin = DAW.thin = (points, y, most = FINE) => {
    const keep = new Set([0, points.length - 1]), todo = [[0, points.length - 1]];
    while (todo.length) {
      const [a, b] = todo.pop(), [ta, tb] = [points[a][0], points[b][0]], [ya, yb] = [y(points[a][1]), y(points[b][1])];
      let far = most, i = 0;
      for (let k = a + 1; k < b; k++) { const d = Math.abs(y(points[k][1]) - (tb > ta ? ya + (yb - ya) * (points[k][0] - ta) / (tb - ta) : ya)); if (d > far) { far = d; i = k; } }
      if (i) { keep.add(i); todo.push([a, i], [i, b]); }
    }
    return points.filter((_, i) => keep.has(i));
  };

  /* A lane of an effect whose settings had other names in an older version, see `renamed` in width.js. */
  const renamed = (x, l) => { const drum = inDrum(x, String(l?.id)); if (drum) return {...l, id: l.id.slice(0, -drum[1].length) + renamed(drum[0], {id: drum[1]}).id}; const [kind, who, id] = String(l?.id).split('.'), to = kind === 'fx' && x.effects?.find(e => e.id === who)?.constructor.renamed?.[id]; return to ? {...l, id: `fx.${who}.${to}`} : l; };
  const Lanes = DAW.Lanes = {
    spot, spec, at, posOf, valueAt, write, twin,
    /* Sends one setting to the sound. */
    apply: (chain, id) => apply(chain, groupOf(id), [id.split('.').at(-1)]),
    read: (x, id) => { const o = spot(x, id); return o ? o[0][o[1]] ?? spec(x, id)?.def : undefined; },
    /* The lanes whose ids begin like this. */
    of: (chain, begin) => chain.lanes.filter(l => l.id.startsWith(begin)),
    scale: (lanes, k) => lanes.map(l => ({...l, points: l.points.map(([t, v]) => [t * k, v])})),
    /* Puts first values in place of whatever a chain's data holds now. */
    steady: data => { for (const {id, points} of data.lanes ?? []) write(data, id, points[0][1]); return data; },
    /* Lanes from a file, without anything impossible. */
    clean: (x, list) => (Array.isArray(list) ? list : []).map(l => renamed(x, l)).flatMap(l => {
      const p = typeof l?.id === 'string' && spec(x, l.id);
      if (!p || !Array.isArray(l.points)) return [];
      const ok = v => p.options ? p.options.some(o => o[0] === v) : Number.isFinite(v);
      const points = l.points.filter(q => Array.isArray(q) && Number.isFinite(q[0]) && q[0] >= 0 && ok(q[1])).map(([t, v]) => [t, p.options ? v : clamp(v, p.min, p.max)]).sort((a, b) => a[0] - b[0]);
      return points.length ? [{id: l.id, points}] : [];
    }),
    /* The lanes of a strip that is about to become mono or stereo: one pan becomes two that keep the sound where it is, and back. */
    turn: (strip, on) => {
      const of = id => find(strip.lanes, id)?.points, others = strip.lanes.filter(l => !['pan', 'left', 'right', 'trimL', 'trimR'].includes(l.id)), S = DAW.PAN;
      if (on) {
        const pan = of('pan');
        if (!pan) return strip.lanes;
        const all = pan.flatMap(([t, v], i) => { const [a, x] = pan[i - 1] ?? [t, v]; return x * v < 0 && t > a ? [[a + (t - a) * x / (x - v), 0], [t, v]] : [[t, v]]; }), room = v => 1 - Math.abs(v); // a point in the middle, where the way out turns round
        return [...others, {id: 'left', points: all.map(([t, v]) => [t, v - room(v)])}, {id: 'right', points: all.map(([t, v]) => [t, v + room(v)])}];
      }
      const left = of('left'), right = of('right');
      if (!left && !right) return others;
      const {left: l, right: r} = strip.strip, times = [...new Set([...left ?? [], ...right ?? []].map(p => p[0]))].sort((a, b) => a - b);
      return [...others, {id: 'pan', points: times.map(t => [t, ((left ? at({...S}, left, t) : l) + (right ? at({...S}, right, t) : r)) / 2])}];
    },
    /* Goes through the song up to a time in small steps, for what depends on all that came before, such as how often the wave of a
       phaser has gone round when its speed moves: calls `step` with the settings of an effect at each, and how long it lasts. The last is where it arrives and lasts no time. */
    walk: (e, lanes, pos, step) => {
      const p = {...e.params}, mine = lanes.map(l => [l.id.split('.').at(-1), l.points, spec({effects: [e]}, l.id)]), marks = [...new Set(lanes.flatMap(l => l.points.map(q => q[0])))].filter(t => t < pos).sort((a, b) => a - b);
      let t = 0;
      for (let k = 1, m = 0; t < pos; ) {
        while (m < marks.length && marks[m] <= t) m++;
        while (k * GRID <= t + 1e-9) k++;
        const next = Math.min(k * GRID, marks[m] ?? Infinity, pos);
        for (const [key, points, s] of mine) p[key] = at(s, points, t);
        step(p, next - t);
        t = next;
      }
      for (const [key, points, s] of mine) p[key] = at(s, points, Math.max(0, pos));
      step(p, 0);
    },
    /* Everything of a chain that could move: [{group, items: [spec, ...]}]. */
    choices: x => {
      const groups = [], add = (group, ids) => { const items = ids.map(id => spec(x, id)).filter(Boolean); if (items.length) groups.push({group: group ?? items[0].group, items}); };
      const shown = (schema, params) => schema.filter(p => !p.when || p.when(params)).map(p => p.id);
      const {stereo, split} = x.strip, s = x.source;
      const effect = (e, begin = '') => {
        const keys = e.bands ? ['gain', ...e.bands.flatMap((b, i) => !e.exists(i) ? [] : ['on', 'freq', ...e.constructor.hasGain(b) ? ['gain'] : [], 'q', ...e.constructor.isCut(b) ? ['slope'] : b.key ? ['duck', ...i < 8 ? ['threshold', 'attack', 'release'] : []] : []].map(k => `b${i}.${k}`))] : e.constructor.schema.filter(p => p.id === 'level1' || !/^(level|pan)\d+$/.test(p.id) || p.id.match(/\d+$/)[0] <= e.params.steps).filter(p => (!p.when || p.when(e.params)) && (!p.hidden || (e.uses ? e.uses(p.id) : e.params.mode === 'steps'))).map(p => p.id);
        add(null, ['on', ...keys].map(k => `${begin}fx.${e.id}.${k}`));
      };
      add('Mix', ['volume', ...x === x.engine.main ? [] : stereo ? ['left', 'right', ...split ? ['trimL', 'trimR'] : []] : ['pan'], ...x.sends.map(s => 'send.' + s.to)]);
      if (s && x.type === 'midi') for (const p of s.parts) add(null, shown(s.constructor.schema, p.params).map(k => `snd.midi.${p.id}.${k}`));
      else if (s && x.type === 'drums') {
        add('Drums', ['snd.drums.level']);
        const K = DAW.drumKnobs;
        for (const p of s.pads) { add(p.name, [...K.pad.map(k => k.id), ...p.kind === 'file' ? K.span.map(k => 'file.' + k.id) : p.kind === 'synth' ? [...K.drop.map(k => 'synth.' + k.id), ...shown(DAW.types.synth.schema.filter(q => !q.late && (q.group !== 'Playing' || q.id === 'level')), p.synth.params).map(k => 'synth.' + k)] : [], ...p.sends.map(d => 'send.' + d.to)].map(k => `snd.drums.${p.id}.${k}`)); for (const e of s.strip(p)?.effects ?? []) effect(e, `snd.drums.${p.id}.`); }
      }
      else if (s) {
        const {params} = s, used = new Set([...DAW.Routing.list(params).map(c => c.slot + 'Amt'), ...DAW.Routing.MODULES.filter(m => params[m + 'Kind']).map(m => m + (params[m + 'Kind'] === 'knob' ? 'Value' : 'Note'))]);
        add(null, shown(s.constructor.schema.filter(p => !p.hidden || used.has(p.id)), params).map(k => `snd.${x.type}.${k}`));
      }
      for (const e of x.effects) effect(e);
      return groups;
    }
  };

  /* Which settings go to the sound together: all of a strip, an effect, a sound source or one instrument or drum in it. */
  const groupOf = id => { const [kind, who, part, more, effect] = id.split('.'); return more === 'fx' && who === 'drums' ? `snd.drums.${part}.fx.${effect}` : kind === 'fx' ? `fx.${who}` : kind !== 'snd' ? 'mix' : who === 'midi' || (who === 'drums' && id.split('.').length > 3) ? `snd.${who}.${part}` : `snd.${who}`; };
  const SPECIAL = ['level', 'drive', 'reverbSize', 'shape', 'mono', 'start', 'end']; // SoundSource.apply does something more for these
  const apply = (chain, group, keys) => {
    const [kind, who, part, more, effect] = group.split('.');
    if (kind === 'mix') { chain.place(); return; }
    if (kind === 'fx') { const e = find(chain.effects, who); if (e) { e.apply?.(); e.settle(); } return; }
    const s = chain.sources?.[who];
    if (!s) return;
    if (more === 'fx') { const e = find(s.strips?.find(d => d.pad.id === part)?.effects, effect); if (e) { e.apply?.(); e.settle(); } return; }
    if (who === 'drums' && part) { const p = find(s.pads, part); if (p) s.applyPad(p); return; }
    const own = keys.filter(k => SPECIAL.includes(k));
    for (const k of own) s.apply(k);
    if (own.length < keys.length) s.apply(keys.find(k => !SPECIAL.includes(k)));
  };

  // ---------- playing and recording them
  DAW.Automation = class {
    constructor(engine, project) {
      Object.assign(this, {engine, project, ctx: engine.ctx, writing: false});
      this.made = new WeakMap(); // a list of lanes -> what is needed to play them
      this.sent = new Map();     // chain id and group -> the song time of its last change
      this.due = new Set();      // chains whose lanes have changed while playing, so that every value has to be sent again
      this.takes = new Map();    // what somebody has hold of: chain id and lane id -> take
      this.news = new Set();     // chains whose settings have moved by themselves since the window was last drawn
      this.last = null;          // {chain, id}: what was turned last
      this.down = false;         // a mouse button is held
      this.onlanes = null;       // (chain) => void: a recording has changed its lanes
      this.onrefuse = null;      // (chain, spec): somebody turned what follows a lane
      engine.auto = this;
    }
    get chains() { return [...this.engine.strips, this.engine.main]; }
    get used() { return this.chains.some(c => c.lanes.length); }
    lines(chain) {
      let all = this.made.get(chain.lanes);
      if (!all) this.made.set(chain.lanes, all = chain.lanes.flatMap(({id, points}) => {
        const p = spec(chain, id), [kind, who, ...rest] = id.split('.'), drum = inDrum(chain, id), inner = drum?.[1].split('.'), type = drum ? find(drum[0].effects, inner[1])?.constructor.type : kind === 'fx' ? find(chain.effects, who)?.constructor.type : who === 'drums' ? 'synth' : who;
        return p ? [{id, points, spec: p, group: groupOf(id), key: rest.at(-1), every: COARSE[type]?.[inBand((inner?.slice(2) ?? rest).join('.'))?.[2] ?? rest.at(-1)] ?? GRID}] : [];
      }));
      return all;
    }
    /* Whether a lane does nothing for now: what it moves is not in use, or somebody has hold of it. */
    off(chain, {id, group}) {
      if (this.takes.has(`${chain.id} ${id}`)) return true;
      if (group === 'mix') return false;
      if (chain.print || chain.idle) return true;
      return group.startsWith('snd.') && (group.split('.')[1] !== chain.type || !!chain.frozen);
    }

    /* Every change between two times in the song, in order: [{t, chain, group, moves: [[line, value], ...], near}]. */
    steps(from, to, chains = this.chains) {
      const all = new Map(), end = to - 1e-9, first = from - 1e-9;
      for (const chain of chains) if (chain.lanes.length) {
        const due = this.due.delete(chain);
        for (const line of this.lines(chain)) {
          if (this.off(chain, line)) continue;
          const {points, spec: p, every} = line, add = (t, v) => {
            const key = `${Math.round(t * 1e6)} ${chain.id} ${line.group}`;
            if (!all.has(key)) all.set(key, {t, chain, group: line.group, moves: [], near: JUMP});
            const s = all.get(key), had = s.moves.find(m => m[0] === line);
            if (had) had[1] = v; else s.moves.push([line, v]);
            if (!p.hold) s.near = Math.max(s.near, every);
          };
          if (due) add(from, at(p, points, from));
          for (let i = Math.max(0, before(points, from)); i < points.length && points[i][0] < end + JUMP; i++) {
            const [t, v] = points[i], next = points[i + 1], after = points[i + 2];
            if (t >= first && t < end && next?.[0] !== t) add(t, v);
            if (!next || p.hold) continue;
            if (next[1] !== v && next[0] > t) for (let k = Math.max(Math.floor(t / every + 1e-6) + 1, Math.ceil(first / every)); k * every < Math.min(next[0] - 1e-6, end); k++) add(k * every, at(p, points, k * every));
            const soon = next[0] - JUMP; // stay on the old way until just before a jump
            if (after?.[0] === next[0] && soon > t && soon >= first && soon < end) add(soon, at(p, points, soon));
          }
        }
      }
      return [...all.values()].sort((a, b) => a.t - b.t);
    }
    /* Hands one of them to the sound. `when` turns a time in the song into one on the clock. */
    send({t, chain, group, moves, near}, when) {
      const {ctx} = this, key = `${chain.id} ${group}`;
      ctx.ahead = when(t);
      ctx.before = Math.min(ctx.ahead, when(Math.max(this.sent.get(key) ?? -Infinity, t - near, this.from ?? -Infinity)));
      try { for (const [line, v] of moves) write(chain, line.id, v); apply(chain, group, moves.map(m => m[0].key)); }
      finally { ctx.horizon = Math.max(ctx.horizon ?? 0, ctx.ahead); ctx.ahead = ctx.before = undefined; }
      this.sent.set(key, t);
      this.news.add(chain);
    }
    /* Puts everything where it belongs at a time in the song: now, or with `clock` at that time, where a loop begins again. With `all`
       also what is there already, because more has been handed over than was heard. */
    place(t, {chains = this.chains, clock, all = clock === undefined && this.ctx.horizon > this.ctx.currentTime} = {}) {
      const {ctx} = this;
      for (const chain of chains) if (chain.lanes.length) {
        const groups = new Map();
        for (const line of this.lines(chain)) {
          if (this.off(chain, line)) continue;
          const v = at(line.spec, line.points, t);
          if (!all && Lanes.read(chain, line.id) === v) continue;
          write(chain, line.id, v);
          if (!groups.has(line.group)) groups.set(line.group, []);
          groups.get(line.group).push(line.key);
        }
        if (clock !== undefined) { ctx.ahead = clock; ctx.before = clock - JUMP; }
        try { for (const [group, keys] of groups) apply(chain, group, keys); }
        finally { if (clock !== undefined) { ctx.horizon = Math.max(ctx.horizon ?? 0, clock); ctx.ahead = ctx.before = undefined; } }
        if (groups.size) this.news.add(chain);
      }
    }
    /* The transport calls this where a stretch of the song begins, first or again. */
    enter(t, clock) { this.sent.clear(); this.from = t; if (clock === undefined) this.place(t); else this.place(t, {clock}); }
    /* Lanes were replaced: by an undo, or by somebody drawing. */
    renew(chain) {
      const {transport} = this;
      if (transport?.playing) for (const c of chain ? [chain] : this.chains) this.due.add(c);
      else this.place(transport?.pos ?? 0, chain ? {chains: [chain]} : {});
    }

    // ---------- somebody turns something
    /* Which chain something belongs to, and how the ids of its lanes begin. */
    whose(owner) {
      if (owner.lanes) return [owner, ''];
      for (const chain of this.chains) {
        if (chain.effects.includes(owner)) return [chain, `fx.${owner.id}.`];
        for (const d of chain.kit ?? []) if (d.effects.includes(owner)) return [chain, `snd.drums.${d.pad.id}.fx.${owner.id}.`];
        if (chain.sources) for (const type in chain.sources) if (chain.sources[type] === owner) return [chain, `snd.${type}.`];
      }
      return null;
    }
    /* `list` is [[setting, its value before], ...]. The settings have been changed already. */
    turned(owner, list) {
      if (this.deaf) return;
      const [chain, begin] = this.whose(owner) ?? [];
      if (!chain) return;
      const seen = new Set();
      for (const [what, was] of list) {
        const id = single(chain, begin + what), p = !seen.has(id) && spec(chain, id);
        seen.add(id);
        if (!p) continue;
        this.last = {chain, id};
        this.hold(chain, id, p, was);
      }
      const {ctx} = this, late = (ctx.horizon ?? 0) - ctx.currentTime;
      if (late > 0 && chain.lanes.length) setTimeout(() => { for (const id of seen) apply(chain, groupOf(id), [id.split('.').at(-1)]); }, late * 1000 + 20); // what was handed over before is through then
    }
    /* What is being recorded, or would be: whether the song runs. */
    get running() { const {transport} = this; return !!transport?.playing && !transport.counting; }
    hold(chain, id, p, was) {
      const key = `${chain.id} ${id}`, lane = find(chain.lanes, id), v = Lanes.read(chain, id), {transport} = this, write = this.writing && this.running;
      let take = this.takes.get(key);
      if (!take) {
        if (!write && !lane) return;
        const t = write ? transport.heard : 0;
        if (write && performance.now() - this.project.marked < 40) this.step = this.project.past.at(-1); // the knob has made an undo step for itself
        this.takes.set(key, take = {chain, id, spec: p, write, points: [[t, was]], pass: write ? transport.hearing : null});
        if (write && !lane) this.onlanes?.(chain); // its lane shows up at once
      }
      take.at = performance.now();
      if (!take.write) return;
      if (take.pass.round !== transport.hearing.round) this.wrap(take);
      const t = transport.heard, last = take.points.at(-1);
      if (p.hold) take.points.push([t, v]);
      else { if (t - last[0] > REST) take.points.push([t - GRID, last[1]]); take.points.push([t, v]); }
    }
    /* The song has jumped back to the start of the loop with this in somebody's hand. */
    wrap(take) {
      const v = take.points.at(-1)[1];
      this.commit(take, take.pass.until);
      take.pass = this.transport.hearing;
      take.points = [[take.pass.pos, v]];
      take.held = true; // it begins with a value of its own, not with what was there
    }
    /* Call this often: notices what was let go of, and when a loop goes round. */
    check() {
      const now = performance.now();
      for (const take of this.takes.values()) {
        if (take.write && this.running && take.pass.round !== this.transport.hearing.round) this.wrap(take);
        if (!this.down && now - take.at > PAUSE) this.release(take);
      }
    }
    /* A mouse button went up: what was turned with it is let go of. */
    lift() { this.down = false; for (const take of this.takes.values()) this.release(take); }
    release(take, end = this.transport?.heard) {
      const {chain, id, spec: p} = take, lane = find(chain.lanes, id);
      this.takes.delete(`${chain.id} ${id}`);
      if (take.write) { this.commit(take, end); return; }
      if (!lane) return;
      const v = Lanes.read(chain, id), flat = lane.points.every(q => q[1] === lane.points[0][1]);
      if (flat) { if (v !== lane.points[0][1]) this.change(chain, id, lane.points.map(q => [q[0], v])); return; } // a level line goes along with the knob
      this.renew(chain);
      if (this.transport?.playing) this.place(this.transport.position, {chains: [chain], all: true});
      this.onrefuse?.(chain, p);
    }
    /* Puts a recording into its lane. After it the lane goes on as before, if anything comes there, or stays where it was left. */
    commit({chain, id, spec: p, points, held}, end) {
      const lane = find(chain.lanes, id), start = points[0][0], last = points.at(-1);
      if ((points.length < 2 && !held) || !this.chains.includes(chain)) { this.onlanes?.(chain); return; }
      end = Math.max(end, last[0]);
      const mine = p.hold ? points.filter((q, i) => !i || q[1] !== points[i - 1][1]) : thin([...points, [end, last[1]]], v => posOf(p, v));
      if (!lane) { this.change(chain, id, mine); return; }
      const sooner = lane.points.filter(q => q[0] < start), later = lane.points.filter(q => q[0] > end), back = end + LAG, old = q => at(p, lane.points, q);
      if (p.hold) this.change(chain, id, [...sooner, ...held ? mine : mine.slice(1), ...later]);
      else this.change(chain, id, [...sooner, [start, old(start)], ...held ? mine : mine.slice(1), ...later.length ? [[back, old(back)], ...later.filter(q => q[0] > back)] : []]);
    }
    /* Gives a lane other points, or takes it away when there are none. All that is recorded in one go is one undo step. */
    mark() { const {project} = this; if (!this.step || project.past.at(-1) !== this.step) { project.mark(); this.step = project.past.at(-1); } }
    change(chain, id, points) {
      const {project} = this;
      this.mark();
      const lane = {id, points}, had = find(chain.lanes, id);
      chain.setLanes(had ? chain.lanes.map(l => l === had ? lane : l) : [...chain.lanes, lane]);
      project.revision++;
      this.due.add(chain);
      this.onlanes?.(chain);
    }
    /* Playback has ended, or moves elsewhere. */
    stop(end) { for (const take of [...this.takes.values()]) this.release(take, end); this.step = null; }
  };

  // ---------- the pedal and the wheels of a keyboard
  /* What they do is kept in a block of notes, as `ctl`: {sustain, bend, mod}, each a list of [time in the block, value], timed like the
     notes. `sustain` is 0 or 1, `bend` counts semitones and `mod` goes from 0 to 1. All are at 0 before the first point. */
  const KINDS = {
    sustain: {label: 'Sustain pedal', def: 0, options: [[0, 'Up'], [1, 'Down']], hold: true},
    bend: {label: 'Pitch bend', def: 0, min: -2, max: 2, unit: 'st', bipolar: true, digits: 2},
    mod: {label: 'Mod wheel', def: 0, min: 0, max: 1, unit: '%'}
  };
  const FINEST = {bend: .03, mod: .015}, LONGEST = 4; // how far a curve may be simplified, and the seconds after a note's end in which it still follows
  const value = (kind, list, t) => { const i = before(list, t); return i < 0 ? 0 : kind === 'sustain' ? list[i][1] : DAW.along(list, t); };
  const Ctl = DAW.Ctl = {
    KINDS, value,
    /* When a note that is let go of at time `t` in a block falls silent: when the pedal comes up, or at the latest at `most`. */
    held: (ctl, t, most) => {
      const list = ctl?.sustain, i = list ? before(list, t) : -1;
      return i < 0 || list[i][1] < .5 ? t : Math.max(t, Math.min(most, list.slice(i).find(p => p[1] < .5)?.[0] ?? most));
    },
    /* The start and the end of a note in the song. */
    span: (k, n) => {
      const start = k.start + n.t - k.offset, end = k.offset + k.length;
      return [start, k.start - k.offset + (k.ctl ? Ctl.held(k.ctl, Math.min(n.t + n.d, end), end) : Math.min(n.t + n.d, end))];
    },
    /* What the wheels do during a note, from time `from` in the block: {bend, mod}, timed from there. Undefined if nothing. `but` are kinds to leave out. */
    wheels: (ctl, from, length, but) => {
      let out;
      for (const kind of ['bend', 'mod']) {
        const list = ctl?.[kind];
        if (!list?.length || but?.has(kind)) continue;
        const curve = DAW.later([[-1e6, 0], [list[0][0], 0], ...list], from), until = curve.findIndex(p => p[0] > length + LONGEST);
        if (until >= 0) curve.length = until + 1;
        if (curve.some(p => p[1])) (out ??= {})[kind] = curve;
      }
      return out;
    },
    /* A list with what was played, [[time, value], ...], in place of what it had from the first of those to the last. */
    lay: (kind, list, played) => {
      const a = played[0][0], b = played.at(-1)[0], sooner = list.filter(p => p[0] < a), later = list.filter(p => p[0] > b), points = [];
      if (kind === 'sustain') { for (const p of played) if (p[1] !== (points.at(-1)?.[1] ?? value(kind, sooner, a))) points.push(p); if (later.length && points.length) { const was = value(kind, list, b); if (was !== points.at(-1)[1]) points.push([b + 1e-3, was]); } return [...sooner, ...points, ...later]; }
      const old = value(kind, list, a);
      if (sooner.length || old) points.push([a, old]);
      for (const p of played) { const last = points.at(-1); if (last && p[0] - last[0] > REST) points.push([p[0] - GRID, last[1]]); points.push(p); }
      if (later.length) { const x = value(kind, list, b); if (x !== points.at(-1)[1]) points.push([b, x]); }
      return [...sooner, ...thin(points, v => v, FINEST[kind]), ...later];
    },
    /* The part between two times, timed from the first. */
    cut: (ctl, from, to) => {
      const out = {};
      for (const kind in ctl) {
        const list = ctl[kind], v = value(kind, list, from), points = [...v ? [[0, v]] : [], ...list.filter(p => p[0] > from && p[0] <= to).map(([t, x]) => [t - from, x])];
        if (points.some(p => p[1])) out[kind] = points;
      }
      return Object.keys(out).length ? out : null;
    },
    scale: (ctl, k) => { for (const list of Object.values(ctl)) for (const p of list) p[0] *= k; },
    /* A block's `ctl` from a file, without anything impossible. */
    clean: d => {
      const out = {};
      for (const kind in KINDS) if (Array.isArray(d?.[kind])) {
        const list = d[kind].filter(p => Array.isArray(p) && p.every(Number.isFinite)).map(([t, v]) => [t, kind === 'sustain' ? +(v >= .5) : kind === 'mod' ? clamp(v, 0, 1) : clamp(v, -48, 48)]).sort((a, b) => a[0] - b[0]);
        if (list.length) out[kind] = list;
      }
      return Object.keys(out).length ? out : null;
    }
  };

  /* What somebody does with them while the song runs. `rounds` keeps what was played each time round a loop apart, so that the newest
     counts. Times are times in the song. */
  DAW.Steering = class {
    constructor(channel) { this.channel = channel; this.rounds = []; }
    add(kind, t, v, round, until) {
      let r = this.rounds.at(-1);
      if (r?.round !== round) this.rounds.push(r = {round, until, played: {}});
      const {played} = r, list = played[kind] ??= [], last = list.at(-1);
      if (last && last[0] >= t) last[1] = v; else list.push([t, v]);
      (this.channel.taken ??= new Set()).add(kind);
      if (kind !== 'sustain') this.channel.source.unlean(kind);
    }
    /* The song goes round: what is held down ends here, and the pedal begins anew. */
    wrap({round, pos, until}) {
      const {channel} = this, r = this.rounds.at(-1);
      if (r && r.round !== round) this.close(until);
      if (channel.pedal) this.add('sustain', pos, 1, round);
      channel.taken = channel.pedal ? new Set(['sustain']) : null;
    }
    close(end) {
      const r = this.rounds.at(-1), {channel} = this;
      for (const kind in r?.played) { const list = r.played[kind], last = list.at(-1); if (last[1] && end > last[0]) list.push([end, last[1]]); if (last[1] && kind !== 'mod') list.push([end + 1e-3, 0]); }
      for (const kind of ['bend', 'mod']) channel.source?.steer(kind, 0); // from here on, what was recorded is heard
    }
    /* All of it, laid over `ctl`. */
    over(ctl = {}) {
      const out = {...ctl};
      for (const {played} of this.rounds) for (const kind in played) out[kind] = Ctl.lay(kind, out[kind] ?? [], played[kind]);
      return out;
    }
  };
}
