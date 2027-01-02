#!/usr/bin/env node
'use strict';
/* Records what the edits of the Chrome version do to blocks, what it makes of MIDI files, and how loud it makes a mix, for desktop/tests:

     node desktop/reference/edits.js        writes desktop/tests/edits.json, which belongs into the repository

   Every case begins with made-up tracks and does some edits to them, both by chance but the same every time. Blocks are named by the place of
   their track and their place on it, since ids are never the same. */
const fs = require('fs'), path = require('path'), http = require('http');
const {chromium} = require('playwright');
const ROOT = path.resolve(__dirname, '../..'), TYPES = {'.js': 'text/javascript', '.css': 'text/css', '.html': 'text/html', '.svg': 'image/svg+xml'};

const server = http.createServer((q, r) => {
  const name = decodeURIComponent(new URL(q.url, 'http://localhost').pathname), file = path.resolve(ROOT, name === '/' ? 'index.html' : name.slice(1));
  if (!file.startsWith(ROOT + path.sep)) { r.writeHead(403).end(); return; }
  fs.readFile(file, (e, d) => { r.writeHead(e ? 404 : 200, {'content-type': TYPES[path.extname(file)] ?? 'application/octet-stream'}); r.end(d ?? ''); });
});

// ---------- MIDI files
const len = n => { const out = [n & 127]; while (n >>= 7) out.unshift(n & 127 | 128); return out; };
const meta = (type, ...data) => [0xff, type, ...len(data.length), ...data], text = s => [...Buffer.from(s)];
const track = events => { let at = 0; const body = []; for (const [tick, ...bytes] of events.map((e, i) => [e, i]).sort(([a, i], [b, j]) => a[0] - b[0] || i - j).map(([e]) => e)) { body.push(...len(tick - at), ...bytes); at = tick; } body.push(0, ...meta(0x2f)); return [...text('MTrk'), body.length >>> 24, body.length >> 16 & 255, body.length >> 8 & 255, body.length & 255, ...body]; };
const midi = (division, ...tracks) => Buffer.from([...text('MThd'), 0, 0, 0, 6, 0, 1, 0, tracks.length, division >> 8, division & 255, ...tracks.flatMap(track)]);
const note = (ch, tick, long, n, vel = 90) => [[tick, 0x90 | ch, n, vel], [tick + long, 0x80 | ch, n, 0]], tempo = (tick, bpm) => { const us = Math.round(6e7 / bpm); return [tick, ...meta(0x51, us >> 16, us >> 8 & 255, us & 255)]; };
const FILES = {
  'Plain.mid': midi(480, [[0, ...meta(3, ...text('Flute'))], tempo(0, 96), [0, 0xc0, 73], ...note(0, 0, 400, 72), ...note(0, 480, 960, 76, 40), ...note(0, 1900, 30, 79, 127)]),
  'Moves.mid': midi(960, [tempo(0, 140), tempo(3840, 70), [0, ...meta(0x58, 3, 2, 24, 8)], [5760, ...meta(0x58, 7, 3, 24, 8)]],
    [[0, ...meta(3, ...text(' Strings and more \u00fc '))], [0, 0xc1, 48], [0, 0xb1, 7, 80], [0, 0xb1, 10, 20], ...note(1, 0, 3000, 60), [500, 0xb1, 11, 60], [1000, 0xb1, 11, 127], [1500, 0xe1, 0, 80], [1700, 0xe1, 0, 64], [100, 0xb1, 64, 127], [3300, 0xb1, 64, 0], ...note(1, 3100, 100, 64), [3500, 0xc1, 52], ...note(1, 3600, 1900, 67), [3600, 0xb1, 1, 0], ...[...Array(20)].map((_, i) => [3700 + i * 60, 0xb1, 1, Math.round(60 + 50 * Math.sin(i / 3))]), [6000, 0xb1, 1, 0]],
    [...note(9, 0, 100, 36), ...note(9, 960, 100, 38, 70), ...note(9, 1920, 100, 36), [0, 0xb9, 64, 127]],
    [[0, 0xb2, 101, 0], [0, 0xb2, 100, 0], [0, 0xb2, 6, 12], [10, 0xe2, 0, 32], [900, 0xe2, 0, 64], ...note(2, 0, 960, 40), ...note(2, 960, 960, 43), [960, 0x92, 43, 50], [2000, 0x92, 47, 60]]),
  'Many.mid': midi(96, ...[...Array(19)].map((_, i) => [[0, 0xc0 | i % 9, i * 6], ...note(i % 9, i * 24, 60 + i, 40 + i, 50 + i)])),
  'Setup.mid': midi(120, [[0, 0xc3, 20], [0, 0xb3, 7, 64], [0, 0xb3, 64, 100], [700, 0xb3, 64, 0]], [...note(3, 0, 120, 50), ...note(3, 240, 120, 52)], [[0, ...meta(3, ...text('Own'))], [0, 0xc3, 33], ...note(3, 0, 240, 38)])
};
FILES['Cut short.mid'] = FILES['Moves.mid'].subarray(0, 190);

(async () => {
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const here = `http://127.0.0.1:${server.address().port}/`, browser = await chromium.launch(), page = await browser.newPage();
  await page.route(url => !url.href.startsWith(here), route => route.abort());
  page.on('pageerror', e => { console.error('In the page:', e.message); process.exitCode = 1; });
  await page.goto(here);
  await page.waitForFunction(() => window.DAW?.placement);

  const cases = await page.evaluate(async () => {
    const {project, Blocks} = DAW, rate = project.engine.ctx.sampleRate, {end} = Blocks, LONG = {one: 6, two: 3.5, three: 9.25};
    let s = 1;
    const chance = () => { s = s + 0x6d2b79f5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
    const among = list => list[Math.floor(chance() * list.length)], num = (a, b) => +(a + (b - a) * chance()).toFixed(3), maybe = p => chance() < p;
    for (const [id, seconds] of Object.entries(LONG)) {
      const buffer = project.engine.ctx.createBuffer(1, seconds * rate, rate), d = buffer.getChannelData(0);
      for (let i = 0; i < d.length; i++) d[i] = (i * 7 % 1000 / 1000 - .3) * Math.floor(1 + i / rate) / 10;
      project.pool.items.set(id, {id, name: id, buffer, peaks: DAW.peaks(buffer), kept: true});
    }
    const list = (n, a, b, most) => Array.from({length: n}, () => num(a, b)).sort((x, y) => x - y).map(t => [t, most === 1 ? +maybe(.5) : num(-2, 2)]);
    const begin = () => {
      project.fresh('Cases');
      for (const [i, type] of ['audio', 'audio', 'midi', 'midi'].entries()) {
        const c = project.addChannel(type, `Track ${i + 1}`);
        if (i === 2) { c.source.setParts([DAW.types.midi.part(3), DAW.types.midi.part(40)]); c.source.parts.forEach((p, k) => { p.id = 'p' + k; }); }
        if (i === 3) { c.source.setParts([DAW.types.midi.part(40)]); c.source.parts[0].id = 'q0'; }
        let at = num(0, 1);
        c.clips = Array.from({length: 3 + Math.floor(chance() * 3)}, (_, k) => {
          const length = num(.5, 3), clip = {id: DAW.uid(), kind: type === 'audio' ? 'audio' : 'notes', name: `${i + 1}.${k + 1}`, start: at, offset: num(0, .4), length};
          at = +(at + length + among([0, 0, -.25, .01, .5])).toFixed(3);
          if (maybe(.2)) clip.mute = true;
          if (type === 'audio') {
            clip.fileId = among(Object.keys(LONG));
            if (maybe(.4)) Blocks.set(clip, 'gain', num(-9, 9));
            if (maybe(.5)) { Blocks.set(clip, 'fadeIn', num(.05, 1)); if (maybe(.5) && clip.fadeIn) Blocks.set(clip, 'bendIn', num(-1, 1)); }
            if (maybe(.5)) { Blocks.set(clip, 'fadeOut', num(.05, 1)); if (maybe(.5) && clip.fadeOut) Blocks.set(clip, 'bendOut', num(-1, 1)); }
          } else {
            clip.notes = Array.from({length: 6}, () => ({t: num(0, length + .4), d: num(.05, 1), note: 40 + Math.floor(chance() * 40), vel: 90, ...i === 2 && {v: among(['p0', 'p1'])}})).sort((a, b) => a.t - b.t);
            if (maybe(.5)) { const ctl = {}; if (maybe(.6)) ctl.sustain = list(4, 0, length, 1); if (maybe(.6)) ctl.bend = list(4, 0, length); if (Object.keys(ctl).length) clip.ctl = ctl; }
          }
          return clip;
        });
      }
    };
    const state = () => project.channels.map(c => ({clips: c.clips.map(({id, ...k}) => k), ...c.type === 'midi' && {parts: c.source.parts.map(p => p.params.program)}}));
    const named = () => { const names = new Map(project.channels.flatMap(c => c.type === 'midi' ? c.source.parts.map((p, i) => [p.id, i]) : [])); return JSON.parse(JSON.stringify(state(), (key, v) => key === 'v' ? names.get(v) : v)); }; // instruments by their place, for the same reason
    const where = id => { const {channel, clip} = project.find(id); return [project.channels.indexOf(channel), channel.clips.indexOf(clip)]; };
    const some = (n, tracks = project.channels) => { const all = tracks.flatMap(c => c.clips); return Array.from({length: n}, () => among(all)).filter((k, i, l) => k && l.indexOf(k) === i).map(k => k.id); };
    const sound = () => project.channels.slice(0, 2);
    const OPS = {
      split: () => { const [id] = some(1); if (!id) return; const {clip} = project.find(id), t = num(clip.start - .1, end(clip) + .1), args = {at: where(id), t}; project.split(id, t); return args; },
      isolate: () => { const from = num(0, 5), to = from + num(.2, 3), n = Math.floor(chance() * 4), tracks = [n, n + 1].filter(x => x < 4), args = {tracks, from, to}; args.inside = project.isolate(tracks.map(i => project.channels[i]), from, to).map(x => where(x.clip.id)); return args; },
      remove: () => { const ids = some(2), args = {ids: ids.map(where)}; project.removeBlocks(project.blocks(ids)); return args; },
      close: () => { const ids = some(2), args = {ids: ids.map(where)}; project.removeAndClose(project.blocks(ids)); return args; },
      cross: () => { const c = among(sound()), pairs = project.meeting(c.clips); if (!pairs.length) return; const [a, b] = among(pairs), mid = (end(a) + b.start) / 2, half = num(.01, .8), args = {a: where(a.id), b: where(b.id), from: mid - half, to: mid + half}; args.long = project.crossfade(a, b, args.from, args.to); return args; },
      move: () => { const c = among(sound()), [id] = some(1, [c]); if (!id) return; const pairs = project.crossed(c), by = num(-.6, .6), {clip} = project.find(id), args = {at: where(id), by}; clip.start = Math.max(0, clip.start + by); project.recross(pairs); return args; },
      slice: () => { const [id] = some(1); if (!id) return; const f = project.find(id), from = num(f.clip.start - .2, end(f.clip)), to = from + num(.1, 2), args = {at: where(id), from, to}, got = Blocks.slice(f.clip, from, to); if (got) f.channel.clips.push(got); return args; },
      place: () => { const [id] = some(1); if (!id) return; const f = project.find(id), to = among(project.channels); if (!project.takes(to, f.clip)) return; const args = {at: where(id), to: project.channels.indexOf(to), t: num(0, 9)}; project.place(f.clip, f.channel, to, args.t); return args; },
      normalize: () => { const [id] = some(1, sound()); if (!id) return; const args = {at: where(id)}; project.normalize(project.find(id).clip); return args; },
      slack: () => { const [id] = some(1); if (!id) return; return {at: where(id), room: project.slack(project.find(id).clip)}; }
    };
    const out = [];
    for (let n = 0; n < 60; n++) {
      s = 1000 + n;
      begin();
      const before = state(), steps = [];
      for (let i = 0; i < 6; i++) { const op = among(Object.keys(OPS)), args = OPS[op](); if (args) steps.push({op, ...args}); }
      // and at the end some blocks as one, where nothing has to be written for that
      const c = among(project.channels), ids = c.type === 'midi' ? some(3, [c]) : c.clips.map(k => k.id).filter((_, i) => i < 2);
      if (ids.length > 1) {
        const list = project.blocks(ids), sorted = list.map(x => x.clip).sort((a, b) => a.start - b.start);
        if (c.type === 'midi' || sorted.every((k, i) => !i || Blocks.joined(sorted[i - 1], k))) { const args = {ids: ids.map(where)}, made = await project.fuse(list); project.removeBlocks(list); c.clips.push(made); steps.push({op: 'fuse', ...args}); }
      }
      out.push({before, steps, after: named()});
    }
    return {rate, sounds: LONG, list: out};
  });

  // what comes of files that are brought in, with the answers to what is asked about them
  const files = Object.fromEntries(Object.entries(FILES).map(([n, b]) => [n, b.toString('base64')])), landed = [];
  for (const [names, one, chain, busy] of [[['Plain.mid'], false, false], [['Moves.mid'], true, false], [['Moves.mid'], false, false], [['Many.mid'], true, false, true], [['Setup.mid', 'Plain.mid'], true, true], [['Plain.mid', 'Moves.mid'], true, false], [['Cut short.mid'], false, false, true], [['Setup.mid'], false, false]]) {
    await page.evaluate(busy => { const {project} = DAW; project.edit(() => project.fresh('Landing')); if (busy) { const c = project.addChannel('midi', 'Busy'); c.clips.push({id: 'x', kind: 'notes', name: 'x', start: 0, offset: 0, length: 1, notes: [{t: 0, d: .5, note: 60, vel: 90}]}); project.addChannel('midi', 'Channel 7'); } project.changed(); }, !!busy);
    const had = await page.evaluate(() => DAW.project.past.length);
    await page.setInputFiles('#import', names.map(name => ({name, mimeType: 'audio/midi', buffer: FILES[name]})));
    await page.waitForFunction(had => document.querySelector('#parts').open || DAW.project.past.length > had, had);
    if (await page.evaluate(() => document.querySelector('#parts').open)) {
      const choose = async (label, value) => { const all = page.locator('#parts-options').getByText(value, {exact: true}); if (await all.count() && await all.first().isVisible()) await all.first().click(); };
      await choose('one', one ? 'One track' : 'A track for each part'); if (names.length > 1 && one) await choose('chain', chain ? 'One after another' : 'Together');
      await page.locator('#parts button[value=yes]').click();
      await page.waitForFunction(had => DAW.project.past.length > had, had);
    }
    landed.push({files: names, one, chain, busy: !!busy, ...await page.evaluate(() => {
      const d = DAW.project.toJSON(), parts = c => new Map((c.sources.midi?.parts ?? []).map((p, i) => [p.id, i]));
      return {bpm: d.bpm, meter: d.meter.map(({bar, beats, unit}) => [bar, beats, unit]), tracks: d.channels.map(c => ({name: c.name, type: c.type, pan: c.strip.pan, left: c.strip.left, right: c.strip.right, parts: (c.sources.midi?.parts ?? []).map(({name, preset, params: {program, level}}) => ({name, preset, program, level})), clips: c.clips.map(({id, notes, ...k}) => ({...k, notes: notes.map(({v, ...n}) => ({...n, ...v !== undefined && {v: parts(c).get(v)}}))}))}))};
    })});
  }

  // what automation can move, and what comes of a recording
  const moves = await page.evaluate(() => {
    const {project, Lanes} = DAW, {engine} = project;
    let s = 7;
    const chance = () => { s = s + 0x6d2b79f5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
    project.fresh('Moves');
    const add = (type, name, effects = [], strip = {}) => { const c = project.addChannel(type, name); for (const e of effects) c.addEffect(e); Object.assign(c.strip, strip); return c; }, bus = project.addBus([], 'Bus');
    const kinds = ['graphic', 'gain', 'width', 'compressor', 'multiband', 'gate', 'maximizer', 'reverb', 'saturation', 'distortion', 'phaser', 'flanger', 'chorus', 'delay', 'ring', 'rotary', 'space', 'phase'].filter(k => DAW.effects[k]);
    for (const [i, type] of ['audio', 'waveform', 'synth', 'additive', 'midi', 'drums'].entries()) {
      const c = add(type, 'Track ' + type, kinds.filter((_, k) => k % 6 === i), i ? {} : {stereo: true, split: true});
      c.setSends([{to: bus.id, level: -9, pre: false}]);
      if (type !== 'audio' && type !== 'midi' && type !== 'drums') c.source.loadPreset(DAW.types[type].presets[2]);
      if (type === 'drums') { c.source.addPad({note: 37, name: 'Rim', kind: 'synth'}); c.source.addPad({note: 39, name: 'Clap', kind: 'bank'}); const d = c.kit[0]; d.addEffect('eq'); d.addEffect('compressor'); d.setSends([{to: bus.id, level: -3}]); }
      if (type === 'midi') c.source.setParts([DAW.types.midi.part(3), DAW.types.midi.part(40)]);
      for (const e of c.effects) { const all = e.constructor.presets ?? []; if (all.length > 2 && e.usePreset) e.usePreset(all[Math.floor(chance() * all.length)]); }
    }
    { const e = project.channels[0].effects.find(e => e.bands) ?? project.channels[0].addEffect('eq'); Object.assign(e.bands[2], {on: true, place: 'left', key: project.channels[1].id, duck: 6}); Object.assign(e.bands[8], {on: true, place: 'right', key: project.channels[1].id, duck: 6, freq: 900}); Object.assign(e.bands[3], {on: true, type: 'notch'}); }
    for (const e of [...project.channels.flatMap(c => c.effects), ...engine.main.effects]) e.settle?.();
    const chains = [...project.channels, ...engine.buses ?? [], engine.main], data = project.toJSON();
    const list = chains.map(c => ({id: c === engine.main ? '' : c.id, groups: Lanes.choices(c).map(g => ({name: g.group, items: g.items.map(p => ({id: p.id, hold: p.hold, at: [.1, .37, .8].map(x => Lanes.valueAt(p, x))}))}))}));
    const c = project.channels[0], specs = ['volume', 'left', 'trimL', ...c.effects.slice(0, 3).flatMap(e => [`fx.${e.id}.on`, ...Lanes.choices(c).find(g => g.items[0].id === `fx.${e.id}.on`).items.slice(1, 4).map(p => p.id)])], takes = [];
    for (let n = 0; n < 120; n++) {
      const id = specs[Math.floor(chance() * specs.length)], p = Lanes.spec(c, id), line = (from, k) => { let t = from; return Array.from({length: k}, () => [t += +(chance() * .6).toFixed(3), Lanes.valueAt(p, +chance().toFixed(3))]); };
      const old = n % 4 ? line(0, 2 + Math.floor(chance() * 9)) : [], points = line(+(chance() * 3).toFixed(3), 1 + Math.floor(chance() * 14)), held = chance() < .3, end = points.at(-1)[0] + +(chance() * .4).toFixed(3);
      let out = old;
      DAW.Automation.prototype.commit.call({chains: {includes: () => true}, onlanes() {}, change: (_, __, points) => { out = points; }}, {chain: Object.assign(Object.create(c), {lanes: old.length ? [{id, points: old}] : []}), id, spec: p, points, held}, end);
      if (!out) out = old;
      takes.push({id, old, points, held, end, out, some: [.3, 1.11, 2.5].map(t => old.length ? Lanes.at(p, old, t) : null)});
    }
    return {project: data, list, first: c.id, takes};
  });

  // which files are two sides of one recording
  const names = [['Piano L.wav', 'Piano R.wav'], ['Drums_left.aif', 'Vox.wav', 'Drums_right.aif'], ['GuitarL.wav', 'GuitarR.wav'], ['Take (L) 2.wav', 'Take (R) 2.wav'], ['L.wav', 'R.wav'], ['Real.wav', 'Rear.wav'], ['Pad.L.mp3', 'Pad.R.mp3', 'Pad.R.wav'], ['Left hand.wav', 'Right hand.wav'], ['bell.wav', 'bear.wav'], ['Amp1L.wav', 'Amp1R.wav', 'Amp2 R.wav', 'Amp2 L.wav'], ['no end L', 'no end R']];
  const sides = await page.evaluate(names => names.map(list => ({names: list, found: DAW.findSides(list)})), names);

  // how loud some made-up sounds are, and what comes of them at a loudness that was asked for
  const loud = await page.evaluate(async list => {
    const out = [];
    for (const [rate, seconds, tone, hits, goal] of list) {
      const n = rate * seconds, left = new Float32Array(n), right = new Float32Array(n);
      for (let i = 0; i < n; i++) {
        const t = i / rate, hit = hits * Math.exp(-40 * (t % .5)) * Math.sin(2 * Math.PI * 1900 * t), quiet = t % 4 < 3 ? 1 : .05;
        left[i] = quiet * (tone * Math.sin(2 * Math.PI * 110 * t) + hit); right[i] = quiet * (tone * Math.sin(2 * Math.PI * 165 * t) - .5 * hit);
      }
      const mix = {left, right, rate}, lufs = await DAW.loudness(mix), peak = await DAW.truePeak(mix), {short, ...made} = await DAW.master(mix, {lufs: goal});
      out.push({rate, seconds, tone, hits, goal, lufs, peak, master: {...made, short: !!short}, some: [...Array(40)].map((_, i) => { const at = Math.round((i + .5) * n / 40); return [at, left[at], right[at]]; })});
    }
    return out;
  }, [[44100, 5, .05, .1, -14], [48000, 6, .3, .6, -9], [44100, 7, .02, .9, -9], [48000, 5, .5, 0, -16]]);
  const all = {cases, files, landed, sides, loud, moves}, to = path.join(__dirname, '../tests/edits.json');
  const short = (_, v) => typeof v === 'number' && !Number.isInteger(v) ? +v.toPrecision(13) : v;
  fs.writeFileSync(to, JSON.stringify(all, short).replace(/,"(before|steps|after|cases|files|landed|sides|loud|moves)"/g, ',\n"$1"').replace(/\},\{"(files|names|before|rate)"/g, '},\n{"$1"') + '\n');
  await browser.close(); server.close();
  console.log(`${cases.list.length} cases with ${cases.list.reduce((n, c) => n + c.steps.length, 0)} edits, ${landed.length} imports, ${fs.statSync(to).size >> 10} KB`);
})().catch(e => { console.error(e); process.exit(1); });
