#!/usr/bin/env node
'use strict';
/* Fills in the tables of settings and presets in docs/sounds, docs/effects, docs/mix and docs/mastering.md, read from the code of the Chrome version.

     cd desktop/reference && npm install && npx playwright install chromium-headless-shell      once
     node docs/tools/reference.js               after a change to settings or presets
     node docs/tools/reference.js --check       changes nothing, and fails if a page is out of date

   Only what stands between two marks is written, such as <!-- settings:reverb --> and <!-- /settings -->. Everything around them
   is written by hand. What a setting does is in words.js. */
const fs = require('fs'), path = require('path'), {pathToFileURL} = require('url');
const ROOT = path.resolve(__dirname, '../..'), CHECK = process.argv.includes('--check');
const {chromium} = require(require.resolve('playwright', {paths: [path.join(ROOT, 'desktop/reference'), __dirname]}));
const WORDS = require('./words.js');

/* Runs in the page of the DAW. Gives settings and presets as text. */
const read = () => {
  const number = (q, v) => q.unit === 'Hz' && Math.abs(v) < 1 && v ? `${+v.toFixed(2)} Hz` : DAW.format(q, v).replace(/^-/, '−');
  const Hz = v => number({unit: 'Hz'}, v), dB = v => number({unit: 'dB', bipolar: true}, v), percent = v => `${Math.round(v * 100)}%`;
  const option = (q, v) => String((q.options.find(o => o[0] === v) ?? [0, v])[1]);
  const lower = text => text.replace(/^\w/, c => c.toLowerCase());
  const settings = C => (C.schema ?? []).filter(q => !q.hidden).map(q => ({
    id: q.id, label: q.label, group: q.group ?? '', start: q.options ? option(q, q.def) : number(q, q.def),
    range: q.options ? q.options.map(o => o[1]).join(', ') : q.names ? `${q.names[q.min]} to ${q.names[q.max]}` : `${number(q, q.min)} to ${number(q, q.max)}`
  }));

  /* What a preset changes, for effects whose settings say little one by one. `p` is the preset, `full` all settings with it, `plain` the usual list. */
  const between = (low, high) => low <= 20 ? high >= 20000 ? 'everything' : `below ${Hz(high)}` : high >= 20000 ? `above ${Hz(low)}` : `${Hz(low)} to ${Hz(high)}`;
  const part = place => ({mid: ' in the middle', side: ' on the sides'}[place] ?? '');
  const special = {
    room(C, p, full, plain) { // the walls with their names, and not one by one
      const walls = Object.keys(C.SURFACES ?? {}).map(i => C.SURFACES[i][0]), what = {}, names = new Set(walls.map(w => option(C.schema.find(q => q.id === w), full[w])));
      if (!walls.some(w => p[w])) return plain;
      for (const w of walls) (what[option(C.schema.find(q => q.id === w), full[w]).toLowerCase()] ??= []).push(w);
      return [...plain.filter(x => !names.has(x)), ...Object.entries(what).map(([k, list]) => `${k} (${list.join(', ')})`)];
    },
    space(C, p, full, plain) {
      for (const k of Object.keys(p)) {
        const [, what, i] = k.match(/^(band|eqGain|eqFreq)(\d)$/) ?? [], side = {1: 'below', 2: 'below', 6: 'above'};
        if (what === 'band') plain.push(`decay ${i === '2' ? 'at' : side[i] ?? 'at'} ${Hz(full['bandFreq' + i])} ${percent(p[k])}`);
        else if (what === 'eqGain') plain.push(`EQ ${dB(p[k])} ${side[i] ?? 'at'} ${Hz(full['eqFreq' + i])}${part(full['eqPlace' + i])}`);
        else if (i === '1' || i === '7') plain.push(`${i === '1' ? 'low' : 'high'} cut ${Hz(p[k])}`);
      }
      return plain;
    },
    multiband(C, p, full) {
      const kinds = {};
      for (const n of [1, 2, 3, 4, 5, 6]) {
        if (p['on' + n] !== 'on') continue;
        const of = k => full[k + n], where = between(of('low'), of('high')) + part(of('place')), range = of('range');
        const parts = (of('mode') === 'compress') === (range < 0) ? 'loud' : 'quiet';
        if (range) (kinds[`${parts} parts ${range < 0 ? 'down' : 'up'}`] ??= []).push(`${where} by ${Math.round(Math.abs(range) * 10) / 10} dB`);
        if (of('gain')) (kinds[of('gain') < 0 ? 'always down' : 'always up'] ??= []).push(`${where} by ${Math.abs(of('gain'))} dB`);
      }
      const out = [Object.entries(kinds).map(([kind, list]) => `${kind}: ${list.join(', ')}`).join('; ') || 'no bands yet. Double-click the picture to make one'];
      if (p.phase) out.push(`${option(C.schema.find(q => q.id === 'phase'), p.phase).toLowerCase().replace(',', ' phase,')}`);
      if (p.ahead) out.push(`look-ahead ${Math.round(p.ahead * 1000)} ms`);
      return [out.join('; ')];
    },
    distortion(C, p, full, plain) {
      if (!Object.keys(p).length) return [];
      const out = [C.VOICES[full.voice].label.toLowerCase()], cab = p.cab && p.cab !== 'none' && C.CABS[p.cab].label;
      if (cab) out.push(`${/\d/.test(cab) ? cab : cab.toLowerCase()} cabinet`);
      out.push(`drive ${number({unit: 'dB'}, full.drive)}`);
      if ('tight' in p) out.push(`tight ${Hz(full.tight)}`);
      for (const k of ['focus', 'low', 'mid', 'high']) if (p[k]) out.push(`${k} ${dB(p[k])} at ${Hz(full[k + 'Freq'])}`);
      if ('top' in p) out.push(`top ${Hz(full.top)}`);
      return [...out, ...plain.filter(x => /^(lean|clean|gate|mic|mix)/.test(x))];
    },
    width(C, p, full) {
      const bands = C.has(full).map(n => [n, full.bands === 1 ? 'everything' : between(n === 1 ? 20 : C.ends(full, n)[0], n === full.bands ? 20000 : C.ends(full, n)[1])]), out = [];
      const wide = bands.filter(([n]) => full['width' + n] !== 1).map(([n, where]) => `${where} ${full['width' + n] ? percent(full['width' + n]) : 'mono'}`);
      const spread = bands.filter(([n]) => full['spread' + n]).map(([n, where]) => `${where} ${percent(full['spread' + n])}`);
      if (wide.length) out.push('width: ' + wide.join(', '));
      if (spread.length) out.push('spread: ' + spread.join(', '));
      if (p.style === 'delay') out.push(`by a delay of ${Math.round(full.delay * 1000)} ms`);
      if (p.under) out.push(`mono below ${Hz(p.under)}`);
      return out.length ? [out.join('; ')] : [];
    },
    gate(C, p, full) {
      const names = {gate: 'closes', expand: 'expander', duck: 'ducker'}, ms = v => v < .01 ? `${+(v * 1000).toFixed(1)} ms` : v < 1 ? `${Math.round(v * 1000)} ms` : `${v} s`;
      const out = [`${names[full.mode]}${full.mode === 'duck' ? ', down' : ''} ${full.range === C.SILENT ? 'to silence' : `by ${full.mode === 'expand' ? 'up to ' : ''}${full.range} dB`}`, `threshold ${number({unit: 'dB'}, full.threshold)}`];
      if (full.mode === 'expand') out.push(`ratio ${full.ratio}:1`);
      out.push(`attack ${ms(full.attack)}`, ...full.mode === 'expand' ? [] : [`hold ${ms(full.hold)}`], `release ${ms(full.release)}`);
      if (full.low > 20 || full.high < 20000) out.push(`reacts to ${between(full.low, full.high)}`);
      if (p.ahead) out.push(`look-ahead ${ms(p.ahead)}`);
      return out;
    },
    envelope(C, p, full) {
      const ms = v => `${Math.round(v * 1000)} ms`, vowel = (f1, f2) => C.VOWELS.reduce((a, b) => Math.hypot(Math.log(b[1] / f1), Math.log(b[2] / f2)) < Math.hypot(Math.log(a[1] / f1), Math.log(a[2] / f2)) ? b : a)[0], hand = full.mode === 'pedal';
      const out = [`${option(C.schema.find(q => q.id === 'mode'), full.mode).toLowerCase()}, ${option(C.schema.find(q => q.id === 'type'), full.type).toLowerCase()} ${full.slope} dB`];
      out.push(full.type === 'talk' ? `from "${vowel(full.f1a, full.f2a)}" to "${vowel(full.f1b, full.f2b)}"` : `${Hz(full.rest)} to ${Hz(full.open)}`, `resonance ${number({unit: 'dB'}, full.res)}`);
      if (hand) out.push(`pedal at ${percent(full.pedal)}`);
      else out.push(full.mode === 'follow' ? `from ${number({unit: 'dB'}, full.start)} to ${number({unit: 'dB'}, full.full)}` : `over ${number({unit: 'dB'}, full.start)}`, `attack ${ms(full.attack)}`, ...full.mode === 'follow' ? [] : [`hold ${ms(full.hold)}`], `release ${ms(full.release)}`);
      if (p.drive) out.push(`drive ${number({unit: 'dB'}, p.drive)}${full.place === 'after' ? ' after the filter' : ''}`);
      if (p.wobble) out.push(`wobble ${percent(p.wobble)} ${full.sync === 'tempo' ? `every ${C.schema.find(q => q.id === 'note').names[full.note]}` : `at ${full.rate} Hz`}`);
      if (p.spread) out.push(`spread ${p.spread} octave${p.spread === 1 ? '' : 's'}`);
      if (p.lowCut) out.push(`low cut ${Hz(p.lowCut)}`);
      if (full.low > 20 || full.high < 20000) out.push(`reacts to ${between(full.low, full.high)}`);
      if (p.mix) out.push(`mix ${percent(p.mix)}`);
      return out;
    },
    debleed(C, p, full) {
      const ms = v => `${Math.round(v * 1000)} ms`, out = [p.cancel === 0 ? 'no cancel' : `cancel over ${ms(full.length)}`];
      if (!full.duck) out.push('no duck');
      else out.push(`duck ${number({unit: 'dB'}, full.duck)}`, ...p.sense ? [`sensitivity ${dB(p.sense)}`] : [], `smoothing ${percent(full.smooth)}`, `release ${ms(full.release)}`, `tail ${ms(full.tail)}`);
      if (full.low > 20 || full.high < 20000) out.push(`works ${between(full.low, full.high)}`);
      for (const n of [1, 2, 3]) if (p['amount' + n]) out.push(`${dB(p['amount' + n])} around ${Hz(full['freq' + n])}`);
      if (full.detail === 'fast') out.push('fast');
      return out;
    },
    graphic(C, p, full, plain) {
      const sliders = C.schema.filter(q => /^g\d/.test(q.id) && p[q.id]).map(q => `${q.label} ${dB(p[q.id])}`);
      return [...p.curve ? [`curve ${p.curve}`] : [], ...p.keep === 'on' ? ['loudness kept'] : [], ...sliders, ...plain.filter(x => !['Punchy', 'Broad', 'Kept'].includes(x))];
    },
    gain: (C, p, full, plain) => plain.map(x => ({Mono: 'mono', 'Flip both': 'polarity flipped on both sides', 'Flip R': 'polarity flipped on the right', Swapped: 'left and right change places', 'L on both': 'the left on both speakers', 'R on both': 'the right on both speakers'}[x] ?? x)),
    maximizer: (C, p, full, plain) => plain.map(x => x.replace('look-ahead None', 'no look-ahead').replace('link l/r', 'link')),
    phase(C, p, full, plain) {
      const out = [...p.place ? [{left: 'left side only', right: 'right side only', mid: 'middle only', side: 'sides only'}[p.place]] : [], ...p.flip ? ['polarity flipped'] : [], ...plain.filter(x => !['Flipped', 'L', 'R', 'M', 'S'].includes(x))];
      for (const i of [1, 2, 3, 4]) if (p['turn' + i]) out.push(`turn ${number({unit: '°', bipolar: true}, p['turn' + i])} ${{1: 'below', 4: 'above'}[i] ?? 'at'} ${Hz(full['freq' + i])}`);
      return out;
    }
  };
  const bands = p => Object.entries(p).map(([i, b]) => `${{0: 'low cut', 1: 'low shelf', 6: 'high shelf', 7: 'high cut'}[i] ?? `band ${i - 1}`} ${Hz(b.freq)}${b.gain ? ` ${dB(b.gain)}` : ''}${b.slope ? `, ${b.slope} dB per octave` : ''}${b.place ? ` on the ${b.place === 'side' ? 'sides' : b.place}` : ''}`).join('; ') || 'every band at rest';
  const changes = (C, p) => {
    if (C.type === 'eq') return bands(p);
    const full = Object.fromEntries(C.schema.map(q => [q.id, p[q.id] ?? q.def]));
    const plain = C.schema.filter(q => !q.hidden && q.id in p && p[q.id] !== q.def && (!q.when || q.when(full))).map(q =>
      !q.options ? `${(q.called ? q.called(full) : q.label).toLowerCase()} ${number(q, p[q.id])}`
      : q.id === 'sync' ? p.sync === 'tempo' ? 'in tempo' : ''
      : ['stages', 'voices'].includes(q.id) ? `${p[q.id]} ${p[q.id] === 1 ? q.id.slice(0, -1) : q.id}`
      : option(q, p[q.id])).filter(Boolean);
    const list = special[C.type] ? special[C.type](C, p, full, plain) : plain;
    return lower(list.join(', ')) || 'the settings a new one starts with';
  };
  const D = DAW.types.drums, pan = v => !v ? 'center' : `${Math.round(Math.abs(v) * 100)} ${v < 0 ? 'L' : 'R'}`;
  return {
    settings: Object.fromEntries([...Object.entries(DAW.types), ...Object.entries(DAW.effects)].map(([type, C]) => [type, settings(C)])),
    sounds: Object.fromEntries(Object.entries(DAW.types).map(([type, C]) => [type, (C.presets ?? []).map(p => [p.cat, p.name])])),
    presets: Object.fromEntries(Object.entries(DAW.effects).map(([type, C]) => [type, C.presets.map(([name, p, use]) => [use ?? '', name, changes(C, p)])])),
    chains: new DAW.Chains().built.map(c => [c.name, c.goal === null ? 'Your goal' : typeof c.goal === 'number' ? DAW.Goal.text(c.goal) : 'None added', c.text, c.effects.map(e => DAW.effects[e.type].label).join(', ')]),
    kits: D.kits.map(k => [k, D.inKit(k).map(d => `${d.name} (${{synth: 'synth', file: 'file'}[d.kind] ?? 'MIDI'}, ${pan(d.pan)})`).join(', ')])
  };
};

const table = (head, rows) => [head, head.map(() => '---'), ...rows].map(r => `| ${r.map(x => String(x).replaceAll('|', '\\|')).join(' | ')} |`).join('\n');
const grouped = (list, key) => list.reduce((map, x) => map.set(key(x), [...map.get(key(x)) ?? [], x]), new Map());

const parts = data => ({
  settings: type => [...grouped(data.settings[type], q => q.group)].map(([group, list]) => (group ? `**${group === 'LFO 1' ? 'LFO 1 and LFO 2' : group}**\n\n` : '') + table(['Setting', 'Range', 'Starts at', 'What it does'], list.map(q => {
    const words = WORDS[type]?.[q.id];
    if (!words) throw new Error(`docs/tools/words.js says nothing about "${q.id}" of ${type}.`);
    return [q.label, q.range, q.start, words];
  }))).join('\n\n'),
  presets: type => data.sounds[type] ? table(['Group', 'Presets'], [...grouped(data.sounds[type], p => p[0])].map(([group, list]) => [group, list.map(p => p[1]).join(', ')]))
    : [...grouped(data.presets[type], p => p[0])].map(([group, list]) => (group ? `**${group}**\n\n` : '') + table(['Preset', 'What it sets'], list.map(([, name, text]) => [name, text]))).join('\n\n'),
  chains: () => table(['Chain', 'Loudness, LUFS', 'What it is for', 'Effects, in order'], data.chains),
  kits: () => table(['Kit', 'Drums, each with its kind of sound and its pan'], data.kits)
});

(async () => {
  const browser = await chromium.launch(), page = await browser.newPage(), files = ['sounds', 'effects', 'mix'].flatMap(d => fs.readdirSync(path.join(ROOT, 'docs', d)).map(f => `docs/${d}/${f}`)).concat('docs/mastering.md').filter(f => f.endsWith('.md'));
  const data = await page.goto(pathToFileURL(path.join(ROOT, 'index.html')).href).then(() => page.waitForFunction(() => window.DAW?.Chains && window.DAW?.project)).then(() => page.evaluate(read)).finally(() => browser.close());
  const make = parts(data), old = [];
  for (const file of files) {
    const text = fs.readFileSync(path.join(ROOT, file), 'utf8');
    const now = text.replace(/(<!-- (settings|presets|chains|kits)(?::(\w+))? -->)[^]*?(<!-- \/\2 -->)/g, (all, start, what, type, end) => `${start}\n\n${make[what](type)}\n\n${end}`);
    if (now === text) continue;
    old.push(file);
    if (!CHECK) fs.writeFileSync(path.join(ROOT, file), now);
  }
  console.log(old.length ? `${CHECK ? 'Out of date' : 'Written'}: ${old.join(', ')}` : 'Everything is up to date.');
  if (CHECK && old.length) process.exitCode = 1;
})().catch(e => { console.error(e.message); process.exit(1); });
