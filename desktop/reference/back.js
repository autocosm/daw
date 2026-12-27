#!/usr/bin/env node
'use strict';
/* Has Chrome open the songs that `daw-tests songs` has edited and saved, export them, and compares that with what the app exported:

     node desktop/reference/record.js songs    once
     build/daw-tests songs
     node desktop/reference/back.js */
const fs = require('fs'), path = require('path'), http = require('http');
const {chromium} = require('playwright');
const ROOT = path.resolve(__dirname, '../..'), SONGS = path.join(__dirname, 'out/songs'), TYPES = {'.js': 'text/javascript', '.css': 'text/css', '.html': 'text/html', '.svg': 'image/svg+xml'};

const filesOf = folder => fs.readdirSync(folder, {recursive: true, withFileTypes: true}).filter(e => e.isFile()).map(e => path.relative(folder, path.join(e.parentPath, e.name)).split(path.sep).join('/'));
const server = http.createServer((q, r) => {
  const name = decodeURIComponent(new URL(q.url, 'http://localhost').pathname), [base, rest] = name.startsWith('/songs/') ? [SONGS, name.slice(7)] : [ROOT, name === '/' ? 'index.html' : name.slice(1)], file = path.resolve(base, rest);
  if (!file.startsWith(base + path.sep)) { r.writeHead(403).end(); return; }
  fs.readFile(file, (e, d) => { r.writeHead(e ? 404 : 200, {'content-type': TYPES[path.extname(file)] ?? 'application/octet-stream'}); r.end(d ?? ''); });
});

(async () => {
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const here = `http://127.0.0.1:${server.address().port}/`, browser = await chromium.launch();
  for (const song of fs.readdirSync(SONGS).filter(s => fs.existsSync(path.join(SONGS, s, 'edited.wav')))) {
    const page = await browser.newPage();
    await page.route(url => !url.href.startsWith(here), route => route.abort());
    page.on('pageerror', e => { console.error('In the page:', e.message); process.exitCode = 1; });
    await page.goto(here);
    await page.waitForFunction(() => window.DAW?.placement);
    const x = await page.evaluate(async ([song, files]) => {
      const bytes = async name => new Uint8Array(await (await fetch('/songs/' + song + '/' + name.split('/').map(encodeURIComponent).join('/'))).arrayBuffer());
      const zip = DAW.zip(await Promise.all(files.map(async name => ({name: song + '/' + name, data: await bytes('edited/' + name)}))));
      const {project} = DAW, lost = await DAW.openZip(project, new File([zip], 'project.zip'), () => {});
      const mix = await DAW.renderMix(project, {rate: 44100, volume: project.volume ?? 1}), wav = new DataView((await bytes('edited.wav')).buffer);
      let at = 12; while (wav.getUint32(at) !== 0x64617461) at += 8 + wav.getUint32(at + 4, true); // "data"
      const ours = new Float32Array(wav.buffer.slice(at + 8, at + 8 + wav.getUint32(at + 4, true))), n = Math.min(ours.length / 2, mix.left.length);
      let most = 0, sum = 0, all = 0;
      [mix.left, mix.right].forEach((d, c) => { for (let i = 0; i < n; i++) { const off = Math.abs(d[i] - ours[2 * i + c]); most = Math.max(most, off); sum += off * off; all += d[i] * d[i]; } });
      const dB = v => +(20 * Math.log10(v)).toFixed(1);
      return {tracks: project.channels.length, clips: project.clips.length, missing: mix.missing, late: ours.length / 2 - mix.left.length, most: dB(most), average: dB(Math.sqrt(sum / all))};
    }, [song, filesOf(path.join(SONGS, song, 'edited'))]);
    const fine = !x.missing && x.average < -60 && Math.abs(x.late) < 441;
    console.log(`${song}: ${x.clips} blocks on ${x.tracks} tracks, ${x.missing} missing, off by at most ${x.most} dB, on average ${x.average} dB of the song's own loudness, ${x.late} samples longer${fine ? '' : '  <-- not the same'}`);
    if (!fine) process.exitCode = 1;
    await page.close();
  }
  await browser.close(); server.close();
})().catch(e => { console.error(e); process.exit(1); });
