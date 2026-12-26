'use strict';
/* Export: renders the project to a file, faster than real time, with the same code that plays it.
   A second engine runs in an OfflineAudioContext. It pauses every tenth of a second so that notes
   are scheduled a little ahead, just as they are when playing. */
{
  const LEAD = .3; // seconds rendered and thrown away while every gain and filter settles
  const TAIL = 12; // longest time to wait for reverbs and echoes to die away
  const STEP = .1;
  const wait = ms => new Promise(r => setTimeout(r, ms));
  /* Lets the window draw. Unlike a timer, this is not slowed down when the window is hidden. */
  const breathe = () => new Promise(r => { const m = new MessageChannel(); m.port1.onmessage = () => { m.port1.close(); r(); }; m.port2.postMessage(0); });
  class Stopped extends Error {}

  const REST = 'rest'; // stands for every track that plays straight into the master
  const MEMORY = 4e8; // bytes one render may take
  /* A project's data with every effect off. */
  const bypassed = data => { for (const chain of [...data.channels, ...data.buses, data.master]) { for (const e of chain.effects) e.on = false; if (chain.lanes) chain.lanes = chain.lanes.filter(l => !l.id.startsWith('fx.')); } return data; };

  /* Resolves {left, right, rate, peak, missing}. `to` is null for the whole song, which keeps its last echoes.
     With `effects` false they are all bypassed. */
  DAW.renderMix = async (project, options) => {
    const {parts, ...rest} = await render(project, options);
    return {...parts[0], ...rest};
  };
  /* The sound of each bus by itself, in lots small enough for memory. `each` gets {id, left, right, rate, peak} one at a time and may
     take its time. They play together, so that sidechains still work, and all have the same length. The master's effects
     are left out, but not its volume, so together the buses that play into it make up the mix. */
  DAW.renderBuses = async (project, ids, each, {progress = () => {}, ...options}) => {
    const {from = 0, to = null, rate} = options, long = ((to ?? project.end) - from + TAIL) * rate, lot = Math.max(1, Math.min(16, Math.floor(MEMORY / (long * 8))));
    let missing = 0;
    for (let i = 0; i < ids.length; i += lot) {
      const mine = ids.slice(i, i + lot), done = await render(project, {...options, whole: true, buses: mine, progress: x => progress((i + x * mine.length) / ids.length)});
      missing = done.missing;
      for (const p of done.parts) await each(p);
    }
    return {missing};
  };
  /* `buses` lists what to record instead of the mix: the id of a bus, REST, or {id, strips} for several strips that play straight into the master, added up. Or `tap` is a channel to record before its pan and volume. `whole` keeps the
     full time for echoes at the end. While `busy()` gives a promise, it waits. */
  const render = async (project, {from = 0, to = null, rate, volume, effects = true, buses = null, tap = null, whole = false, busy = () => null, progress = () => {}, stopped = () => false}) => {
    const end = to ?? project.end, slow = (project.engine ?? DAW.engine)?.latency ?? 0, length = LEAD + end - from + (to === null ? TAIL : .05) + (tap ? 0 : slow * 1.5); // `slow`: the mix comes later by what its effects take
    const ctx = new OfflineAudioContext(2 * (buses?.length ?? 1), Math.ceil(length * rate), rate);
    ctx.songAt = from; // for waves that run on through the song, see the synth's chorus
    const engine = new DAW.Engine(ctx), copy = new DAW.Project(engine);
    // files already decoded at this sample rate are shared; others are decoded again from the original, which beats resampling them
    for (const [id, f] of project.pool.items) if (f.buffer?.sampleRate === rate) copy.pool.items.set(id, f);
    const data = effects ? project.toJSON() : bypassed(project.toJSON());
    if ([...data.channels, ...data.buses, data.master].some(chain => chain.effects.some(e => e.type === 'maximizer'))) await DAW.limiter.load(ctx);
    copy.fromJSON(data);
    engine.main.strip.volume = DAW.levelOf(volume);
    engine.master.gain.value = engine.master.gain.aimed = volume;
    let late = [engine.latency]; // how long after its time each part is heard
    if (buses) {
      const join = ctx.createChannelMerger(2 * buses.length), top = engine.strips.filter(s => !engine.bus(s.to));
      engine.master.disconnect(ctx.destination);
      ctx.destination.channelInterpretation = 'discrete';
      late = buses.map((x, i) => {
        const level = ctx.createGain(), sides = ctx.createChannelSplitter(2), from = x.strips ? top.filter(s => x.strips.includes(s.id)) : x === REST ? top.filter(s => s.type !== 'bus') : [engine.bus(x)];
        level.gain.value = level.gain.aimed = volume; engine.levels.push(level.gain); level.channelCount = 2; level.channelCountMode = 'explicit';
        for (const s of from) s.output.connect(level);
        level.connect(sides);
        for (const c of [0, 1]) sides.connect(join, c, 2 * i + c);
        return from[0]?.arrive ?? 0;
      });
      join.connect(ctx.destination);
    }
    const auto = new DAW.Automation(engine, copy);
    if (tap) { engine.master.disconnect(ctx.destination); engine.channels.find(c => c.id === tap).tap.connect(ctx.destination); late = [0]; }
    await Promise.all([...copy.pool.items.keys()].map(id => copy.pool.load(id)));
    for (const [id, f] of copy.pool.items) if (!f.buffer && project.pool.get(id)?.buffer) copy.pool.items.set(id, project.pool.get(id));
    for (const c of copy.channels) copy.loadFiles(c); // sources whose file was only in memory
    auto.place(from);
    await wait(0);
    const missing = copy.clips.filter(k => k.kind === 'audio' && !copy.pool.get(k.fileId)?.buffer).length;
    await wait(400); // reverbs are built a moment after they are set up
    if (stopped()) throw new Stopped();

    DAW.Rest.still(engine);
    const transport = new DAW.Transport(engine, copy);
    await transport.fetch(from, from + 2); // long sounds are read from storage as it goes, and nothing starts without them
    transport.beginRender(LEAD, from, end);
    transport.renderTo(STEP * 2.5);
    /* What cannot be planned, such as another room for a reverb, waits in ctx.jobs until its time (see DAW.after in core.js). */
    const jobs = ctx.jobs ??= [], due = t => { for (let i; (i = jobs.findIndex(j => j.at <= t + 1e-6)) >= 0;) jobs.splice(i, 1)[0].fn(); };
    const buffer = await new Promise((done, fail) => {
      let i = 1; // the next stop to plan at
      const next = t => {
        const plan = i * STEP, soon = Math.max(t + 256 / rate, Math.min(...jobs.map(j => j.at))), at = soon < plan - 512 / rate ? soon : plan; // two stops need a few blocks between them
        if (at >= length - STEP) return;
        ctx.suspend(at).then(async () => {
          if (stopped()) { fail(new Stopped()); return; } // left suspended, and forgotten
          due(at);
          if (at === plan) {
            await transport.fetch(from + at - LEAD, Math.min(end, from + at - LEAD + 2));
            await busy();
            transport.renderTo(at + STEP * 2.5);
            if (i % 5 === 0) progress(at / length);
            i++;
          }
          next(at);
          ctx.resume();
        }).catch(fail);
      };
      next(0);
      ctx.startRendering().then(done, fail);
    });
    const parts = late.map((wait, i) => {
      const start = Math.round((LEAD + wait) * rate), sides = [0, 1].map(c => buffer.getChannelData(2 * i + c));
      let stop = start + Math.round((end - from) * rate);
      if (to === null) {
        let last = Math.min(buffer.length, start + Math.round((length - LEAD - .25) * rate)) - 1;
        if (!whole) while (last > stop && Math.abs(sides[0][last]) < 1e-4 && Math.abs(sides[1][last]) < 1e-4) last--;
        stop = Math.min(buffer.length, last + Math.round(.05 * rate));
      }
      const [left, right] = sides.map(d => d.slice(start, stop));
      let peak = 0;
      for (const d of [left, right]) for (const x of d) { const a = Math.abs(x); if (a > peak) peak = a; }
      if (to === null) for (let i = 0, n = Math.min(left.length, Math.round(.02 * rate)); i < n; i++) { const g = i / n; left[left.length - 1 - i] *= g; right[right.length - 1 - i] *= g; }
      return {id: buses?.[i].id ?? buses?.[i], left, right, rate, peak};
    });
    return {parts, missing};
  };

  /* WAV bytes, mono without `right`. `bits` is 16, 24 or 32; 32 is floating point and keeps levels above full scale. */
  DAW.writeWav = ({left, right, rate}, bits, gain = 1) => {
    const sides = right ? [left, right] : [left], wide = sides.length, size = bits / 8, n = left.length, bytes = n * wide * size, head = 44, out = new DataView(new ArrayBuffer(head + bytes));
    const text = (p, s) => [...s].forEach((c, i) => out.setUint8(p + i, c.charCodeAt(0)));
    text(0, 'RIFF'); out.setUint32(4, 36 + bytes, true); text(8, 'WAVEfmt ');
    out.setUint32(16, 16, true); out.setUint16(20, bits === 32 ? 3 : 1, true); out.setUint16(22, wide, true);
    out.setUint32(24, rate, true); out.setUint32(28, rate * wide * size, true); out.setUint16(32, wide * size, true); out.setUint16(34, bits, true);
    text(36, 'data'); out.setUint32(40, bytes, true);
    let p = head;
    for (let i = 0; i < n; i++) for (const d of sides) {
      const x = d[i] * gain;
      if (bits === 32) out.setFloat32(p, x, true);
      else if (bits === 24) { const v = Math.round(DAW.clamp(x * 8388608, -8388608, 8388607)); out.setUint16(p, v & 0xffff, true); out.setInt8(p + 2, v >> 16); }
      else out.setInt16(p, whole(x), true);
      p += size;
    }
    return new Uint8Array(out.buffer);
  };
  /* To 16 bits with a touch of noise, so that quiet endings fade smoothly instead of crackling. Silence stays silent. */
  const whole = x => x === 0 ? 0 : Math.round(DAW.clamp(x * 32768 + Math.random() - Math.random(), -32768, 32767));

  DAW.writeMp3 = async ({left, right, rate}, kbps, gain = 1, progress = () => {}, stopped = () => false) => {
    const encoder = new lamejs.Mp3Encoder(2, rate, kbps), parts = [], n = left.length, size = 1152 * 40;
    for (let i = 0; i < n; i += size) {
      const [l, r] = [left, right].map(d => Int16Array.from(d.subarray(i, i + size), x => whole(x * gain)));
      parts.push(new Uint8Array(encoder.encodeBuffer(l, r)));
      progress(i / n);
      await breathe();
      if (stopped()) throw new Stopped();
    }
    parts.push(new Uint8Array(encoder.flush()));
    return new Uint8Array(await new Blob(parts).arrayBuffer());
  };

  /* A zip holding files as they are: [{name, data}]. */
  const TABLE = Uint32Array.from({length: 256}, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ n >>> 1 : n >>> 1; return n; });
  const pack = fields => { const v = new DataView(new ArrayBuffer(fields.reduce((s, [n]) => s + n, 0))); let p = 0; for (const [n, x] of fields) { if (n === 2) v.setUint16(p, x, true); else v.setUint32(p, x, true); p += n; } return new Uint8Array(v.buffer); };
  DAW.zip = files => {
    const now = new Date(), time = now.getHours() << 11 | now.getMinutes() << 5 | now.getSeconds() >> 1, day = now.getFullYear() - 1980 << 9 | now.getMonth() + 1 << 5 | now.getDate();
    const body = [], index = [];
    let at = 0, size = 0;
    for (const {name, data} of files) {
      let crc = ~0;
      for (let i = 0; i < data.length; i++) crc = TABLE[(crc ^ data[i]) & 255] ^ crc >>> 8;
      crc = ~crc >>> 0;
      const label = new TextEncoder().encode(name), shared = [[2, 20], [2, 0x800], [2, 0], [2, time], [2, day], [4, crc], [4, data.length], [4, data.length], [2, label.length], [2, 0]];
      const local = pack([[4, 0x04034b50], ...shared]), central = pack([[4, 0x02014b50], [2, 20], ...shared, [2, 0], [2, 0], [2, 0], [4, 0], [4, at]]);
      body.push(local, label, data); index.push(central, label);
      at += local.length + label.length + data.length; size += central.length + label.length;
    }
    return new Blob([...body, ...index, pack([[4, 0x06054b50], [2, 0], [2, 0], [2, files.length], [2, files.length], [4, size], [4, at], [2, 0]])]);
  };

  /* How loud to make a finished mix, and what each level is good for. Services' levels as published or measured in 2026. */
  const LEVELS = [
    ['open', 'Open', -16, 'Quiet and loud parts stay far apart. Apple Music plays at this level. Suits acoustic, classical, jazz and film music.'],
    ['stream', 'Streaming', -14, 'What Spotify, YouTube, Tidal and SoundCloud turn everything to, so they leave it as it is. The usual choice for a release.'],
    ['loud', 'Loud', -9, 'Holds its own beside other records where nothing evens them out: CDs, downloads and DJ sets. Streaming services turn it down.'],
    ['mix', 'As mixed', null, 'Leaves the volume alone. For more work later, or for a mastering engineer.']
  ];
  /* The ones to aim for: [id, name, LUFS]. */
  DAW.GOALS = LEVELS.filter(l => l[2]).map(l => l.slice(0, 3));
  const minus = (v, places = 1) => v.toFixed(places).replace('-', '−'), dB = v => minus(20 * Math.log10(v));
  /* `text` as a file name. */
  const clean = DAW.fileName = (text, other) => (text.trim() || other).replace(/[\/\\:*?"<>|\x00-\x1f]/g, '-').replace(/^\.+/, '').slice(0, 80) || other;

  /* The Export window. */
  DAW.exporter = ({project, transport, volume, name, remember}) => {
    const {h} = DAW, $ = id => document.getElementById(id), box = $('export');
    const set = {format: 'wav', bits: 24, kbps: 320, rate: 44100, range: 'song', level: 'mix', files: 'mix', effects: 'on', ...remember()};
    if (!LEVELS.some(([id]) => id === set.level)) set.level = 'mix'; // an older choice
    let run = null, named = null; // the export under way, and the name that was last offered
    const pick = (id, label, options) => DAW.choice({id, label, group: 'Export', options}, () => set[id], v => { set[id] = v; remember(set); draw(); });
    const levels = LEVELS.map(([id, label, lufs, use]) => {
      const input = h('input', {type: 'radio', name: 'level', value: id, onchange: () => { set.level = id; remember(set); }});
      return h('label', {}, input, h('b', {}, label), h('span', {}, lufs ? `${minus(lufs, 0)} LUFS` : ''), h('small', {}, use));
    });
    const rows = {
      files: pick('files', 'Files', [['mix', 'One mix'], ['buses', 'One for each bus']]),
      format: pick('format', 'Format', [['wav', 'WAV'], ['mp3', 'MP3']]),
      bits: pick('bits', 'Quality', [[16, '16-bit'], [24, '24-bit'], [32, '32-bit float']]),
      kbps: pick('kbps', 'Quality', [[128, '128 kbps'], [192, '192'], [256, '256'], [320, '320']]),
      rate: pick('rate', 'Sample rate', [[44100, '44.1 kHz'], [48000, '48 kHz']]),
      range: pick('range', 'Length', [['song', 'Whole song'], ['loop', 'Loop range']]),
      effects: pick('effects', 'Effects', [['on', 'Apply all'], ['off', 'Bypass all']])
    };
    const level = h('div', {className: 'levels-pick', role: 'radiogroup', 'aria-labelledby': 'level-title'}, h('b', {id: 'level-title'}, 'Mastering level'), levels);
    const about = h('p', {id: 'export-about'});
    $('export-options').append(...Object.values(rows), level, about);
    const looped = () => project.loop.end - project.loop.start >= .1, some = (n, what) => `${n} ${what}${n === 1 ? '' : 's'}`;
    /* The files to make for "One for each bus": every bus, and the tracks that are on none. */
    const plan = () => {
      const loose = project.channels.filter(c => !c.to && c.tape.length + c.clips.length);
      return [...project.buses.map(b => ({id: b.id, name: b.name})), ...loose.length ? [{id: REST, name: 'Not on a bus'}] : []];
    };
    function draw() {
      const each = set.files === 'buses', {buses} = project, inner = buses.filter(b => b.to);
      rows.bits.hidden = set.format !== 'wav'; rows.kbps.hidden = set.format !== 'mp3';
      rows.range.hidden = !looped();
      level.hidden = each; about.hidden = !each;
      about.textContent = !buses.length ? 'This project has no buses yet. Add one in the Mixer with the + beside the master.'
        : `${some(plan().length, 'file')}: ${new Intl.ListFormat('en').format(plan().map(p => p.name))}. They keep the levels of the mix and start together. The master’s effects are left out${inner.length ? '' : ', so played together they add up to the mix'}.${inner.map(b => ` ${b.name} plays into ${project.strip(b.to).name}, so it is in both files.`).join('')}`;
      for (const r of Object.values(rows)) r.sync();
      for (const l of levels) l.firstChild.checked = l.firstChild.value === set.level;
      $('export-options').disabled = $('export-go').hidden = !!run;
      $('export-go').disabled = !project.end || (each && !buses.length);
      $('export-bar').hidden = !run;
      $('export-close').textContent = run ? 'Stop' : 'Close';
    }
    const tell = (...kids) => $('export-note').replaceChildren(...kids);
    const go = async () => {
      const me = run = {}, stopped = () => run !== me, bar = $('export-bar'), each = set.files === 'buses', mp3 = set.format === 'mp3';
      const file = clean($('export-name').value, 'Mix'), check = () => { if (stopped()) throw new Stopped(); };
      transport.pause();
      bar.value = 0;
      tell('Preparing…'); draw();
      try {
        const place = await DAW.desktop.canSave();
        check();
        const loop = set.range === 'loop' && looped() ? project.loop : null;
        const options = {from: loop?.start ?? 0, to: loop?.end ?? null, rate: set.rate, volume: volume(), effects: set.effects === 'on', stopped};
        const encode = (mix, progress) => mp3 ? DAW.writeMp3(mix, set.kbps, 1, progress, stopped) : DAW.writeWav(mix, set.bits);
        const over = peak => 20 * Math.log10(peak) > .05 && (mp3 || set.bits !== 32), left = n => n ? ` ${n} ${n === 1 ? 'block was' : 'blocks were'} left out because the audio file is missing.` : '';
        let saved, note;
        if (each) {
          const list = plan(), silent = [], hot = [], files = [], used = new Set();
          let n = 0;
          const folder = await DAW.desktop.folder(`${file} buses`, place);
          tell('Mixing each bus…');
          const {missing} = await DAW.renderBuses(project, list.map(p => p.id), async mix => {
            check();
            const p = list.find(p => p.id === mix.id);
            n++;
            if (!mix.peak) { silent.push(p.name); return; }
            if (over(mix.peak)) hot.push(p.name);
            let title = clean(p.name, 'Bus');
            for (let i = 2; used.has(title.toLowerCase()); i++) title = `${clean(p.name, 'Bus')} ${i}`;
            used.add(title.toLowerCase());
            tell(`Writing ${p.name} (${n} of ${list.length})…`);
            await wait(30);
            const data = await encode(mix);
            check();
            await folder.add(`${file} - ${title}.${set.format}`, data);
            files.push(title);
          }, {...options, progress: x => { bar.value = x * .95; }});
          check();
          if (!files.length) throw new Error('Every bus is silent, so there is nothing to export. Check for muted tracks.');
          tell('Saving…');
          saved = await folder.close();
          const lists = new Intl.ListFormat('en');
          note = `${files.length === 1 ? 'It holds' : 'They are'} ${lists.format(files)}.${silent.length ? ` ${lists.format(silent)} ${silent.length === 1 ? 'is' : 'are'} silent and left out.` : ''}${hot.length ? ` ${lists.format(hot)} ${hot.length === 1 ? 'goes' : 'go'} over the limit, so the loudest moments are distorted. Turn the bus down, or choose 32-bit float.` : ''}${left(missing)}`;
        } else {
          const goal = LEVELS.find(([id]) => id === set.level)[2], share = goal ? mp3 ? .4 : .7 : mp3 ? .5 : .95, then = goal ? share + (mp3 ? .15 : .25) : share;
          tell('Mixing…');
          const mix = await DAW.renderMix(project, {...options, progress: x => { bar.value = x * share; }});
          if (!mix.peak) throw new Error('The mix is silent, so there is nothing to export. Check for muted tracks.');
          bar.value = share;
          let told;
          if (goal) {
            tell('Setting the loudness…');
            await wait(30);
            const m = await DAW.master(mix, {lufs: goal, stopped, progress: x => { bar.value = share + x * (then - share); }});
            check();
            told = `Its loudness is ${minus(m.lufs)} LUFS and its peak ${dB(m.peak)} dB.${m.limited > .1 ? ` The limiter took up to ${m.limited.toFixed(1)} dB off the peaks.` : ''}${m.short ? ` That is as loud as it goes without being crushed. To reach ${minus(goal, 0)}, even out the peaks in the mix first, with a compressor on the drums or the master.` : ''}`;
          } else told = `Its peak is ${dB(mix.peak)} dB.${over(mix.peak) ? ' That is over the limit, so the loudest moments are distorted. Turn the master down, or choose one of the mastering levels.' : ''}`;
          tell(mp3 ? 'Making the MP3…' : 'Making the WAV…');
          await wait(30);
          const data = await encode(mix, x => { bar.value = then + x * (1 - then); });
          check();
          bar.value = 1;
          tell('Saving…');
          saved = await DAW.desktop.save(`${file}.${set.format}`, data, place);
          note = told + left(mix.missing);
        }
        if (stopped()) return;
        const show = saved.show && h('button', {type: 'button', onclick: () => saved.show().catch(() => {})}, 'Show in folder');
        tell(h('b', {}, saved.text), ` ${note}`, ...(show ? [show] : []));
      } catch (e) {
        if (!(e instanceof Stopped) && !stopped()) tell(h('b', {}, each ? 'The buses were not exported. ' : 'The mix was not exported. '), e.message || 'Something went wrong while saving.');
      } finally { if (run === me) { run = null; draw(); } }
    };
    const stop = () => { run = null; tell(set.files === 'buses' ? 'Stopped.' : 'Stopped. No file was made.'); draw(); };
    $('export-form').addEventListener('submit', e => { e.preventDefault(); if (!run) go(); });
    $('export-close').onclick = () => { if (run) stop(); else box.close(); };
    box.addEventListener('cancel', e => { if (run) { e.preventDefault(); stop(); } });
    return () => {
      if (!project.end) tell('There is nothing on the timeline yet.');
      else if (project.engine.main.effects.some(e => e.on && e.params?.sound === 'mono')) tell('The master is in mono: Mono is on in its Gain Stage.'); // left on after a check, perhaps
      else tell();
      if (!looped()) set.range = 'song';
      if (named !== name() || !$('export-name').value) $('export-name').value = named = name(); // a name typed here stays until the project's changes
      draw();
      box.showModal();
    };
  };
}
