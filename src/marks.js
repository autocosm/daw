'use strict';
/* Marks: what a bounce was made from, small enough to keep with it (see mastering.js). Compared with the mix as it is now, they tell
   which stems no longer hold what the mix would put into them, and why, in words such as "Compressor on Drums".

   For every strip there is a short fingerprint of each thing that can change its sound: the source, what it plays, in lots of four
   beats, each effect, volume, pan, automation, and where it goes. Names and colors are not among them, and neither is a freeze, since it sounds the same.
   Which strips a stem depends on follows from that, in the bounce and now: those that play or send into it, and those that its effects react to.
   A change that is taken back leaves no trace. */
{
  const LOT = 4; // beats
  const mark = text => { let a = 0xdeadbeef, b = 0x41c6ce57; for (let i = 0; i < text.length; i++) { const c = text.charCodeAt(i); a = Math.imul(a ^ c, 2654435761); b = Math.imul(b ^ c, 1597334677); } a = Math.imul(a ^ a >>> 16, 2246822507) ^ Math.imul(b ^ b >>> 13, 3266489909); b = Math.imul(b ^ b >>> 16, 2246822507) ^ Math.imul(a ^ a >>> 13, 3266489909); return (4294967296 * (2097151 & b) + (a >>> 0)).toString(36); };
  const PLAIN = new Set(['preset', 'goal', 'show', 'now', 'name', 'color']); // what an effect or a source keeps that nobody hears
  const sign = x => mark(JSON.stringify(x, (k, v) => PLAIN.has(k) ? undefined : typeof v === 'number' ? Math.round(v * 1e6) / 1e6 : v) ?? '');
  const PLACES = ['volume', 'pan', 'left', 'right', 'trimL', 'trimR'];

  /* The marks of the mix as it is now. `events` lists what a channel plays, see prints.js. */
  function take(project, events) {
    const {engine} = project, lot = LOT * 60 / project.bpm, strips = {};
    const chain = (c, d) => ({
      fx: c.effects.flatMap((e, i) => e.engaged ? [[e.id, e.constructor.type, sign({...d.effects[i], id: 0, on: 0}), ...e.heeds]] : []),
      lanes: Object.fromEntries((c.lanes ?? []).map(l => [l.id, sign(l.points)]))
    });
    for (const c of engine.strips) {
      const track = c.type !== 'bus', d = project.steadied(c, {strip: c.strip, effects: c.effects.map(e => e.toJSON()), sources: track ? {[c.type]: c.source?.heard ?? c.source?.toJSON()} : {}, sends: c.sends.map(x => x.toJSON())}), s = d.strip, lots = {};
      if (track) {
        const warm = Object.create(c, {frozen: {value: null}, tape: {value: c.clips.filter(k => k.kind === 'audio')}});
        for (const x of events(warm)) (lots[Math.floor(x.start / lot + 1e-4)] ??= []).push(x.text);
      }
      const audio = c.type === 'audio', source = track && d.sources[c.type], notes = c.clips?.some(k => k.kind === 'notes');
      strips[c.id] = {name: c.name, ...track ? {type: c.type, src: sign(audio && !notes ? source?.params?.level ?? 1 : source), lots: Object.fromEntries(Object.entries(lots).map(([k, list]) => [k, mark(list.sort().join(' '))]))} : {bus: true},
        ...chain(c, d), level: sign(s.volume), pan: sign(s.stereo ? s.split ? [s.left, s.right, s.trimL, s.trimR] : [s.left, s.right] : [s.pan]), mode: s.stereo ? s.split ? 'split' : 'stereo' : 'mono',
        to: engine.bus(c.to)?.id ?? '', open: c.open, mute: !!s.mute,
        sends: Object.fromEntries(c.sends.filter(x => x.bus).map((x, i) => [x.to, [sign(d.sends[i].level), !!x.pre, c.opens(x.bus)]])),
        drums: Object.fromEntries((c.routes ?? []).filter(x => x.bus).map(x => [x.to + ' ' + x.pad, [x.main ? '' : sign(x.level), !!x.pre, c.opens(x.bus), x.main]]))};
    }
    // stunts on the whole mix are under '', those on a track under its id
    const stunts = {};
    for (const {id, to, ...k} of project.stunts.heard) for (const x of to.length ? to : ['']) (stunts[x] ??= []).push(k);
    for (const x in stunts) stunts[x] = sign(stunts[x]);
    return {bpm: project.bpm, bank: DAW.midiBank.current?.fileName ?? '', strips, stunts, main: chain(engine.main, project.steadied(engine.main, {strip: engine.main.strip, effects: engine.main.effects.map(e => e.toJSON())}))};
  }

  /* Whether anything at all comes out of a strip. */
  const sounds = (m, id, seen = []) => {
    const s = m.strips[id];
    if (!s || seen.includes(id)) return false;
    if (!s.bus) return Object.keys(s.lots).length > 0;
    return Object.keys(m.strips).some(x => into(m, x, id).length && sounds(m, x, [...seen, id]));
  };
  /* The ways of strip `x` into bus `id` that are open: [{key, vol, all}]. `all`: with its effects and pan, `vol`: after its volume. */
  const into = (m, x, id) => {
    const s = m.strips[x], out = [];
    if (s.to === id && s.open) out.push({all: true, vol: true});
    const send = s.sends[id];
    if (send?.[2]) out.push({all: true, vol: !send[1], send: send[0] + send[1]});
    for (const k in s.drums) { const [level, pre, open, main] = s.drums[k]; if (open && k.startsWith(id + ' ')) out.push({all: false, vol: !pre && !main, send: k + level + pre + main}); }
    return out;
  };
  /* The strips that play straight into the master and can be heard. */
  const tops = m => Object.keys(m.strips).filter(id => !m.strips[id].to && m.strips[id].open && sounds(m, id));
  /* All that a stem of these strips depends on: id -> {by, fx, vol, pan, hears}. `by` is the strip it was reached from. */
  function reach(m, ids, main) {
    const out = new Map();
    const visit = (id, by, {fx = true, vol = false, pan = false, hears = false}) => {
      const s = m.strips[id], had = out.get(id);
      if (!s || !sounds(m, id)) return;
      if (had && had.fx >= fx && had.vol >= vol && had.pan >= pan && had.hears <= hears) return;
      out.set(id, had ? {by: had.by, fx: had.fx || fx, vol: had.vol || vol, pan: had.pan || pan, hears: had.hears && hears} : {by, fx, vol, pan, hears});
      if (s.bus) for (const x in m.strips) for (const w of into(m, x, id)) visit(x, id, {fx: w.all, vol: w.vol, pan: w.all, hears});
      if (fx) for (const [, , , ...heeds] of s.fx) for (const x of heeds) if (x !== id) visit(x, id, {hears: true});
    };
    for (const id of ids) visit(id, '', {vol: true, pan: true});
    if (main) for (const [, , , ...heeds] of m.main.fx) for (const x of heeds) visit(x, '', {hears: true});
    return out;
  }
  const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

  /* Why the sound of these strips is not what it was: a list of a few words each, or none. `project` is only asked for bar numbers.
     `ids` in the marks `was`, and `now` the ones they have become. `main` when the master's effects are in the bounce. */
  function why(was, now, before, after, project, main = false) {
    if (Math.abs(was.bpm - now.bpm) > 1e-6) return ['Tempo'];
    const a = reach(was, before, main), b = reach(now, after, main), out = [], lot = LOT * 60 / now.bpm, bar = k => project.meter.where(k * lot + 1e-3).bar + 1;
    const say = (text, hears, name) => { const t = hears ? `Hears ${name}` : text; if (!out.includes(t)) out.push(t); };
    const effects = (x, y, name, hears) => {
      const label = type => DAW.effects[type]?.label ?? 'An effect', on = name ? ` on ${name}` : ' on the master', had = new Map(x.fx.map(e => [e[0], e])), has = new Map(y.fx.map(e => [e[0], e]));
      for (const [id, e] of has) if (!had.has(id)) say(`${label(e[1])} added${on}`, hears, name); else if (!same(e, had.get(id))) say(label(e[1]) + on, hears, name);
      for (const [id, e] of had) if (!has.has(id)) say(`${label(e[1])} off${on}`, hears, name);
      const [p, q] = [[...had.keys()].filter(id => has.has(id)), [...has.keys()].filter(id => had.has(id))];
      if (!same(p, q)) say(`Order of effects${on}`, hears, name);
    };
    const moved = (x, y, test) => [...new Set([...Object.keys(x.lanes), ...Object.keys(y.lanes)])].some(id => test(id) && x.lanes[id] !== y.lanes[id]);
    const automated = (x, y, list) => list.some(id => x.lanes[id] || y.lanes[id]);
    const tricks = (id, text) => { if (was.stunts?.[id] !== now.stunts?.[id]) say(text); };
    if (b.size) tricks('', 'Stunts on the mix');
    if (main) { effects(was.main, now.main, '', false); if (moved(was.main, now.main, id => id !== 'volume')) say('Automation on the master'); }
    for (const id of new Set([...a.keys(), ...b.keys()])) {
      const p = a.get(id), q = b.get(id), x = was.strips[id], y = now.strips[id], {name} = y ?? x;
      if (!p || !q) {
        const {by, hears} = p ?? q, there = p ? b : a;
        if (by && !there.has(by)) continue; // the bus it plays into is new or gone as a whole
        say(!y ? `${name} deleted` : !x ? `${name} added` : p && y.mute && !x.mute ? `${name} muted` : q && x.mute && !y.mute ? `${name} unmuted` : p && !sounds(now, id) ? `${name} is empty` : q && !sounds(was, id) ? `${name} at bar ${y.bus ? 1 : bar(Math.min(...Object.keys(y.lots)))}` : p && !y.open && x.open || q && y.open && !x.open ? `Solo` : by ? `${name} ${p ? 'no longer ' : ''}into ${(now.strips[by] ?? was.strips[by]).name}` : `${name} ${p ? 'plays elsewhere' : 'on the master'}`, hears, name);
        continue;
      }
      const hears = p.hears && q.hears;
      if (!x.bus && !y.bus) {
        if (x.type !== y.type || x.src !== y.src || x.type === 'midi' && now.bank && now.bank !== was.bank) say(`Sound of ${name}`, hears, name);
        const lots = [...new Set([...Object.keys(x.lots), ...Object.keys(y.lots)])].filter(k => x.lots[k] !== y.lots[k]).map(Number).sort((m, n) => m - n);
        if (lots.length) { const [m, n] = [bar(lots[0]), bar(lots.at(-1))]; say(m === n ? `${name} at bar ${m}` : lots.length === lots.at(-1) - lots[0] + 1 ? `${name} at bars ${m} to ${n}` : `${name} from bar ${m} on`, hears, name); }
        if (moved(x, y, k => k.startsWith(`snd.${y.type}.`))) say(`Automation on ${name}`, hears, name);
      }
      if (p.fx && q.fx) { effects(x, y, name, hears); if (moved(x, y, k => k.startsWith('fx.') && [...x.fx, ...y.fx].some(e => k.startsWith(`fx.${e[0]}.`)))) say(`Automation on ${name}`, hears, name); }
      if (p.fx && q.fx) tricks(id, `Stunts on ${name}`);
      if (p.vol && q.vol) { if (x.level !== y.level && !automated(x, y, ['volume'])) say(`Volume of ${name}`); if (moved(x, y, k => k === 'volume')) say(`Automation on ${name}`); }
      if (p.pan && q.pan) { if (x.mode !== y.mode) say(`${name} is now ${y.mode === 'split' ? 'split in two' : `in ${y.mode}`}`); else if (x.pan !== y.pan && !automated(x, y, PLACES.slice(1))) say(`Pan of ${name}`); if (moved(x, y, k => PLACES.indexOf(k) > 0)) say(`Automation on ${name}`); }
      for (const bus of new Set([...a.keys()].filter(k => b.has(k) && now.strips[k].bus && !a.get(k).hears))) {
        const pick = (m, w) => w(m, id, bus).map(o => o.send ?? 'plays');
        if (!same(pick(was, into), pick(now, into))) say(`${name} into ${now.strips[bus].name}`);
        else if (into(now, id, bus).some(o => o.send) && moved(x, y, k => k === `send.${bus}` || k.endsWith(`.send.${bus}`))) say(`Automation on ${name}`);
      }
    }
    return out;
  }

  /* What an update of a bounce has to do: [{id, name, color, how, why}], where `how` is 'same', 'changed', 'gone' or 'new', and for the new ones {strips}.
     Null when the bounce has no marks, because it is older than these. */
  function compare(bounce, now, project) {
    const was = bounce?.marks;
    if (!was) return null;
    const heard = tops(now);
    if (!bounce.stems) { const list = why(was, now, tops(was), heard, project, bounce.printed); return [{id: 'mix', name: 'Full mix', color: null, how: list.length ? 'changed' : 'same', why: list}]; }
    const taken = new Set(bounce.stems.flatMap(s => s.strips)), rows = bounce.stems.map(({id, name, color, strips, marks: own}) => {
      const had = own ?? was, mine = strips.filter(x => heard.includes(x)), list = why(had, now, strips.filter(x => tops(had).includes(x)), mine, project);
      return {id, name, color, how: !mine.length ? 'gone' : list.length ? 'changed' : 'same', why: list};
    });
    return [...rows, ...heard.filter(id => !taken.has(id)).map(id => ({id, name: now.strips[id].name, color: null, how: 'new', why: [was.strips[id] && tops(was).includes(id) ? 'Not in the bounce' : 'New since the bounce'], strips: [id]}))];
  }

  /* The strips that these depend on, or null when it takes all of them: with one in solo, the others are only silent because of it. */
  const needs = (m, ids) => Object.values(m.strips).some(s => s.open === s.mute) ? null : new Set(reach(m, ids).keys());

  /* Marks out of a file, or undefined. */
  const clean = m => m && m.bpm > 0 && m.strips && typeof m.strips === 'object' && m.main && Array.isArray(m.main.fx) && Object.values(m.strips).every(s => s && Array.isArray(s.fx) && s.lanes && s.sends && s.drums && (s.bus || s.lots)) ? m : undefined;
  DAW.Marks = {take, why, compare, needs, clean};
}
