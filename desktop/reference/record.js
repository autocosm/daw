#!/usr/bin/env node
'use strict';
/* Renders the references that the desktop version is measured against, in the Chrome version:

     node desktop/reference/record.js                 all of it
     node desktop/reference/record.js engine songs    only some of: engine, effects, instruments, songs, catalog, demos
     --only=pan      only what has this in its name
     --out=folder    where to, instead of desktop/reference/out
     --jobs=4        how many windows work at the same time
     --samples=folder   real recordings for the Sampler, instead of made-up ones

   out/engine/<test>/         a project folder, the same as a zip, and its renders. See shared/test-projects.js
   out/engine/tests.json      what the desktop tests go through
   out/effects/<type>/        every preset of every effect on the same sound
   out/instruments/<type>/    every preset of every sound source, playing the same notes
   out/samples/               made-up recordings for the Sampler
   out/songs/<name>/          made-up songs, as a project and as a mix
   out/levels.json            how long and how loud each of them is
   shared/catalog.json        all settings and presets. This one belongs into the repository,
   shared/demos/              and so do the demo songs as finished projects, for the desktop app, and their list

   Random numbers are the same every time, so the same browser on the same computer gives the same files. */
const fs = require('fs'), path = require('path'), http = require('http'), os = require('os'), zlib = require('zlib');
const {chromium} = require('playwright');
const {tests, chord, noise, after, wav} = require('../../shared/test-projects.js');

const ROOT = path.resolve(__dirname, '../..'), args = process.argv.slice(2), option = (name, other) => args.find(a => a.startsWith(`--${name}=`))?.slice(name.length + 3) ?? other;
const OUT = path.resolve(option('out', path.join(__dirname, 'out'))), ONLY = option('only', ''), JOBS = +option('jobs', Math.max(1, Math.min(4, os.cpus().length)));
const PARTS = ['engine', 'effects', 'instruments', 'songs', 'catalog', 'demos'], asked = args.filter(a => !a.startsWith('--')), parts = asked.length ? asked : PARTS;
for (const a of args) if (a.startsWith('--') && !/^--(only|out|jobs|samples)=/.test(a)) { console.error(`There is no option ${a}. See the top of this file.`); process.exit(2); }
for (const a of parts) if (!PARTS.includes(a)) { console.error(`There is no part "${a}". Choose from ${PARTS.join(', ')}.`); process.exit(2); }

const write = (file, bytes) => { const to = path.resolve(OUT, file); if (!to.startsWith(OUT + path.sep)) throw new Error('Outside of the folder: ' + file); fs.mkdirSync(path.dirname(to), {recursive: true}); fs.writeFileSync(to, bytes); };

/* A zip as the Finder makes them: packed, and with files of its own in between. */
const zip = files => {
  const body = [], index = [];
  let at = 0;
  for (const {name, data} of files) {
    const label = Buffer.from(name.normalize('NFD')), packed = zlib.deflateRawSync(data), head = Buffer.alloc(30), entry = Buffer.alloc(46);
    const fill = (b, p) => { b.writeUInt16LE(20, p); b.writeUInt16LE(0x800, p + 2); b.writeUInt16LE(8, p + 4); b.writeUInt32LE(0x21 << 16, p + 6); b.writeUInt32LE(zlib.crc32(data), p + 10); b.writeUInt32LE(packed.length, p + 14); b.writeUInt32LE(data.length, p + 18); b.writeUInt16LE(label.length, p + 22); };
    head.writeUInt32LE(0x04034b50, 0); fill(head, 4);
    entry.writeUInt32LE(0x02014b50, 0); entry.writeUInt16LE(20, 4); fill(entry, 6); entry.writeUInt32LE(at, 42);
    body.push(head, label, packed); index.push(entry, label);
    at += 30 + label.length + packed.length;
  }
  const size = index.reduce((n, b) => n + b.length, 0), end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0); end.writeUInt16LE(files.length, 8); end.writeUInt16LE(files.length, 10); end.writeUInt32LE(size, 12); end.writeUInt32LE(at, 16);
  return Buffer.concat([...body, ...index, end]);
};

/* The files of a zip whose entries are not packed, as the DAW writes them. */
const unzip = bytes => {
  const out = [];
  for (let at = bytes.readUInt32LE(bytes.length - 6), n = bytes.readUInt16LE(bytes.length - 12); n--; ) {
    const size = bytes.readUInt32LE(at + 24), name = bytes.readUInt16LE(at + 28), from = bytes.readUInt32LE(at + 42), data = from + 30 + bytes.readUInt16LE(from + 26) + bytes.readUInt16LE(from + 28);
    if (bytes.readUInt16LE(at + 10)) throw new Error('This zip is packed');
    out.push({name: bytes.toString('utf8', at + 46, at + 46 + name), data: bytes.subarray(data, data + size)});
    at += 46 + name + bytes.readUInt16LE(at + 30) + bytes.readUInt16LE(at + 32);
  }
  return out;
};

/* Writes a test project as a folder, and gives its zip. */
const make = test => {
  const files = test.sounds.map(({bytes, ...x}) => x), folder = `engine/${test.name}/project`;
  const index = Buffer.from(JSON.stringify({app: 'Homemade DAW', format: 1, name: test.name, saved: '2026-01-01T00:00:00.000Z', files, project: {...test.project, id: undefined}}));
  const all = [{name: 'project.json', data: index}, ...test.sounds.filter(s => s.bytes).map(s => ({name: `Audio/${s.file}`, data: s.bytes}))];
  for (const f of all) write(`${folder}/${f.name}`, f.data);
  const packed = zip([{name: '__MACOSX/._project.json', data: Buffer.from('not a project')}, ...all.map(f => ({name: `${test.name}/${f.name}`, data: f.data}))]);
  write(`engine/${test.name}/project.zip`, packed);
};

/* The sound that goes through the effects: hits, a chord and a rising tone, not the same on both sides. */
const signal = () => {
  const rate = 44100, n = rate * 3, hiss = noise(3, 99, {level: 1}).sides, tones = chord(1.4, [45, 57, 64, 69], {level: .5}).sides, out = [new Float32Array(n), new Float32Array(n)];
  for (let i = 0; i < n; i++) for (const c of [0, 1]) {
    const t = i / rate, hit = t % .5, kick = t < 1.5 ? Math.sin(2 * Math.PI * (45 * hit + 6 * (1 - Math.exp(-hit * 30)))) * Math.exp(-hit * 9) * .7 : 0, snare = t < 1.5 ? hiss[c][i] * Math.exp(-((t + .25) % .5) * 25) * .35 : 0;
    const chord = t > .75 && t < 2.15 ? tones[c][i - Math.round(.75 * rate)] * Math.min(1, (2.15 - t) * 20) : 0, rise = t > 2.1 && t < 2.9 ? Math.sin(2 * Math.PI * 40 * .8 / Math.log(300) * (300 ** ((t - 2.1) / .8) - 1)) * .4 * (c ? .8 : 1) * Math.min(1, (t - 2.1) * 50, (2.9 - t) * 50) : 0;
    out[c][i] = kick + snare + chord + rise;
  }
  return wav({rate, sides: out}, 32);
};

/* A made-up recording for the Sampler, since the real ones are not part of the repository: a tone with harmonics that fades, or stands still where the Sampler goes
   round. They are made when Chrome asks for them, and kept under out/samples for the desktop app. Their names say MP3, as the real ones, but they are WAV files. */
const {samplerLibrary: kits} = (() => { const DAW = {}; new Function('DAW', fs.readFileSync(path.join(ROOT, 'src/sampler-library.js'), 'utf8'))(DAW); return DAW; })();
const recording = (id, name) => {
  const kit = kits.find(k => k.id === id), [key, layer] = name.split('-').map(Number), zone = kit?.zones.find(z => z[0] === key && z[1] === layer);
  if (!zone) return null;
  const rate = 44100, [, , , cents, from, to, fall = 0] = zone, n = Math.round(rate * (to ? to + .02 : 2.5)), hz = 440 * 2 ** ((key - 69 + cents / 100) / 12), sides = [];
  for (let c = 0; c < kit.sides; c++) {
    const d = new Float32Array(n);
    for (let h = 1; h <= 4 + layer && h * hz < 16000; h++) for (let i = 0; i < n; i++) {
      const t = i / rate;
      d[i] += Math.sin(2 * Math.PI * hz * h * t + h * c * .4) * .4 / h * 10 ** (-(to ? fall * Math.min(t, from) : 24 * t) / 20) * Math.min(1, t * 400, (n - i) / 200);
    }
    sides.push(d);
  }
  return wav({rate, sides}, 16);
};

const TYPES = {'.js': 'text/javascript', '.css': 'text/css', '.html': 'text/html', '.svg': 'image/svg+xml', '.json': 'application/json'};
/* Gives the browser the DAW, and what is under OUT as /made/. Takes the renders. */
const server = http.createServer((q, r) => {
  const url = new URL(q.url, 'http://localhost'), name = decodeURIComponent(url.pathname);
  if (name === '/save') {
    const got = [];
    q.on('data', d => got.push(d)).on('end', () => { try { write(url.searchParams.get('to'), Buffer.concat(got)); r.end(); } catch (e) { r.writeHead(400).end(e.message); } });
    return;
  }
  if (name.startsWith('/samples/')) {
    const [id, file] = name.slice(9).split('/'), real = option('samples', '');
    const bytes = real ? fs.readFileSync(path.join(real, id, path.basename(file))) : recording(id, path.parse(file).name);
    if (!bytes) { r.writeHead(404).end(); return; }
    if (!real) write(`samples/${id}/${file}`, bytes);
    r.writeHead(200, {'content-type': 'audio/mpeg'}); r.end(bytes);
    return;
  }
  const [base, rest] = name.startsWith('/made/') ? [OUT, name.slice(6)] : [ROOT, name === '/' ? 'index.html' : name.slice(1)], file = path.resolve(base, rest);
  if (!file.startsWith(base + path.sep)) { r.writeHead(403).end(); return; }
  fs.readFile(file, (e, d) => { r.writeHead(e ? 404 : 200, {'content-type': TYPES[path.extname(file)] ?? 'application/octet-stream'}); r.end(d ?? ''); });
});

(async () => {
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const here = `http://127.0.0.1:${server.address().port}/`, browser = await chromium.launch(), began = Date.now();
  /* A window with the DAW in it, whose random numbers can be set. */
  const window = async () => {
    const context = await browser.newContext(), page = await context.newPage();
    await page.route(url => !url.href.startsWith(here), route => route.abort()); // the font
    page.on('pageerror', e => { console.error('In the page:', e.message); process.exitCode = 1; });
    await page.addInitScript(() => {
      let s = 1;
      Math.seed = n => { s = n; };
      Math.random = () => { s = s + 0x6d2b79f5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
    });
    await page.goto(here);
    await page.waitForFunction(() => window.DAW?.placement);
    for (const file of ['songs.js', 'page.js']) await page.addScriptTag({path: path.join(__dirname, file)});
    return page;
  };

  const first = await window(), list = await first.evaluate(() => Reference.list()), wanted = name => name.toLowerCase().includes(ONLY.toLowerCase()), work = [], levels = {}, all = tests();
  const plan = (name, run, more) => { if (wanted(name)) work.push({name, run, ...more}); };
  if (parts.includes('catalog')) fs.writeFileSync(path.join(ROOT, 'shared/catalog.json'), JSON.stringify(await first.evaluate(() => Reference.catalog()), null, 1) + '\n');
  if (parts.includes('demos')) {
    const to = path.join(ROOT, 'shared/demos'), list = [];
    fs.mkdirSync(to, {recursive: true});
    for (const id of await first.evaluate(() => DAW.demos.map(d => d.id))) {
      const page = await window(), {zip: packed, ...about} = await page.evaluate(id => Reference.demo(id), id);
      fs.writeFileSync(path.join(to, id + '.zip'), zip(unzip(Buffer.from(packed, 'base64')).map(({name, data}) => ({name, data: name.endsWith('.json') ? Buffer.from(data.toString().replace(/"saved": ?"[^"]*"/, '"saved":"2027-01-01T00:00:00.000Z"')) : data}))));
      list.push(about);
      await page.context().close();
    }
    fs.writeFileSync(path.join(to, 'demos.json'), JSON.stringify(list, null, 1) + '\n');
  }
  if (parts.includes('engine')) for (const test of all) plan('engine/' + test.name, async page => {
    make(test);
    if (test.bank) { write(`engine/${test.name}/bank.dls`, test.bank); await page.evaluate(p => Reference.bank(p), `/made/engine/${test.name}/bank.dls`); }
    await page.evaluate(p => Reference.open(p), `/made/engine/${test.name}/project.zip`);
    const out = {};
    for (const r of test.renders) out[r.as] = await page.evaluate(([f, r]) => Reference.test(f, r), [`engine/${test.name}`, r]);
    return out;
  }, {last: !!test.bank}); // the next ones play without a bank, in a new window
  if (parts.includes('effects')) {
    write('signal.wav', signal());
    for (const [type, names] of Object.entries(list.effects)) names.forEach((n, i) => plan(`effects/${type}/${n}`, page => page.evaluate(([t, i]) => Reference.effect(t, i), [type, i])));
  }
  if (parts.includes('instruments')) {
    write('signal.wav', signal());
    for (const [type, names] of Object.entries(list.instruments)) names.forEach((n, i) => plan(`instruments/${type}/${n}`, page => page.evaluate(([t, i]) => Reference.instrument(t, i), [type, i])));
    list.kits.forEach((n, i) => plan(`instruments/drums/${n}`, page => page.evaluate(i => Reference.kit(i), i)));
  }
  if (parts.includes('songs')) for (const n of ['example', 'band', 'machine', 'sloped', 'drums', 'spill', 'plucked', 'sodium', 'lanterns', 'tide', 'snap']) plan('songs/' + n, page => page.evaluate(n => Reference.song(n), n));

  const {length} = work;
  let done = 0;
  await Promise.all(Array.from({length: Math.min(JOBS, length)}, async (_, i) => {
    let page = i ? await window() : first, used = 0;
    if (parts.some(p => p === 'effects' || p === 'instruments')) await page.evaluate(() => Reference.signal());
    for (let x; x = work.shift(); ) {
      if (used < 0 || used++ > 40) { await page.context().close(); page = await window(); if (parts.some(p => p === 'effects' || p === 'instruments')) await page.evaluate(() => Reference.signal()); used = 1; } // renders leave memory behind
      try { levels[x.name] = await x.run(page); }
      catch (e) { console.error(`${x.name} failed: ${e.message.split('\n')[0]}`); process.exitCode = 1; }
      if (x.last) used = -1;
      if (++done % 25 === 0 || !work.length) console.log(`${done} of ${length}, ${Math.round((Date.now() - began) / 1000)} s`);
    }
  }));

  const kept = path.join(OUT, 'levels.json'), old = fs.existsSync(kept) ? JSON.parse(fs.readFileSync(kept)).levels : {};
  write('levels.json', JSON.stringify({chrome: browser.version(), levels: Object.fromEntries(Object.entries({...old, ...levels}).sort(([a], [b]) => a < b ? -1 : 1))}, null, 1) + '\n');
  if (parts.includes('engine')) write('engine/tests.json', JSON.stringify(all.map(({name, about, renders}) => ({name, about, renders})), null, 1) + '\n');
  await browser.close();
  server.close();
  console.log(`Chrome ${browser.version()}: ${done} renders in ${path.relative(process.cwd(), OUT) || '.'}`);
})().catch(e => { console.error(e); process.exit(1); });
