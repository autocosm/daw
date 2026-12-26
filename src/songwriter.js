'use strict';
/* Asks Claude, on the person's own account, to write music, and turns the answer into tracks.

   A request ("job") is answered in stages, so that a long song fits and each part knows the ones before it:
   first a plan (tempo, sections, chords, tracks), then drums and bass, then harmony, then melody.
   Every finished track is stored at once, so a job that stops half-way goes on from there.

     job   {id, made, ask, make: 'song' | 'tracks', count, fit, length, care, auto, status, plan, texts, error, dropped, taken,
            and for fit: bar, bars, bpm, beats, unit, context}
     status 'waiting' (for the job before it), 'working', 'ready' or 'stopped'
     song  {title, bpm, beats, unit, bar, sections: [{name, bars, start}], tracks: [{name, program, volume, pan, notes, source, …}]}
     `source` says what plays a track: 'midi' (with `program`), 'drums' (with kit, swing, drums, and `blocks` instead of one for each section),
     or another kind of sound source (with preset and settings). `program` is always there, for .mid files and for plain MIDI.
   Notes are {s, t, d, note, vel}: `s` is the section, and times are quarter notes from its start. Seconds come in only
   when a song is placed, so it follows the tempo of the project it goes into. */
{
  const {clamp} = DAW, DRUMS = 128, KEY = 'songs';
  const STEPS = {C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11}, NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  const KIT = {kick: 36, snare: 38, rim: 37, clap: 39, hat: 42, pedal: 44, open: 46, lowtom: 45, midtom: 47, hightom: 50, crash: 49, ride: 51, bell: 53, tambourine: 54, cowbell: 56, shaker: 70, conga: 63, lowconga: 64, bongo: 60, woodblock: 76, triangle: 81};
  const GROUPS = [['drums', 'bass'], ['harmony'], ['melody']];
  const LENGTHS = {loop: '8 bars, as one section', short: 'about 1 minute, in 2 to 4 sections', full: 'about 3 minutes, a complete song in 5 to 9 sections'};
  const toNote = s => { const m = s.match(/^([A-G])([#b♯♭]?)(-?\d)$/i); return m ? (+m[3] + 1) * 12 + STEPS[m[1].toUpperCase()] + ({'#': 1, '♯': 1, b: -1, '♭': -1}[m[2]] ?? 0) : null; };
  const named = n => NAMES[n % 12] + (Math.floor(n / 12) - 1), short = x => +x.toFixed(2);

  // ---------- the DAW's own instruments
  /* The sound sources a track can have besides MIDI and the drum machine: all that have settings and presets. */
  const synths = () => Object.values(DAW.types).filter(C => !['audio', 'midi', 'drums'].includes(C.type) && C.schema.length && C.presets.length);
  const soundName = t => { const C = DAW.types[t.source]; return t.source === 'drums' ? `Drum machine, ${t.kit}` : t.source && t.source !== 'midi' && C ? `${C.label}${t.preset ? `, ${t.preset}` : ''}` : t.program === DRUMS ? 'Drum kit' : DAW.gm[t.program].name; };
  const sequenced = () => synths().flatMap(C => C.presets).filter(p => p.cat === 'Sequenced').map(p => `"${p.name}"`).join(', ');
  const wordOf = note => Object.keys(KIT).find(k => KIT[k] === note);
  const sources = () => {
    const D = DAW.types.drums, kit = name => D.inKit(name).filter(p => wordOf(p.note)).map(p => `${wordOf(p.note)} (${p.name === D.NAMES[p.note] ? p.kind === 'synth' ? p.synth.preset : p.bank.preset : p.name})`).join(', ');
    return `For each track, consider what should play it, and set "source":
- "midi": sampled General MIDI instruments. Best for acoustic and played instruments: piano, guitar, strings, brass, upright bass, a live drum kit.
- "drums": a drum machine with a step grid the musician can edit. Best for programmed beats, such as hip-hop, house, techno, pop or trap.
${synths().map(C => `- "${C.type}": ${C.about ?? 'A synthesizer with filter, envelopes and effects, for electronic basses, leads, pads, plucks and keys.'}`).join('\n')}
Choose what the style and the part call for, not one kind for everything. A synth bass, an analog pad or a programmed beat belongs in its own instrument; a jazz trio is all "midi". If the musician names a kind of sound, use it.

A "drums" track also takes "kit", "swing" (0 straight to 1 full triplet swing, on sixteenths), and "drums" for sounds that should differ from the kit:
{"name": "Beat", "group": "drums", "source": "drums", "program": 128, "kit": "Analog kit", "swing": 0.2, "drums": {"kick": {"sound": "Deep kick", "tune": -2, "decay": 0.6, "volume": 1}, "clap": {"sound": "Noise clap", "pan": 0.1}}, "volume": -4, "pan": 0, "idea": "…"}
Kits: ${D.kits.map(k => `"${k}": ${kit(k)}`).join('; ')}.
Drums: ${Object.keys(KIT).join(', ')}. A kit has its own balance and panning already, so give a drum only what the song wants otherwise. One that is not in the kit is added, with the sampled sound unless you name another.
Sounds: ${[...D.sounds.synth, ...D.sounds.bank].map(s => `"${s.name}"`).join(', ')}. "tune" is -24 to 24 semitones, "decay" is .02 to 4 seconds and shortens the sound, "volume" is -24 to 6 dB, "pan" -1 to 1.

A synth track also takes "preset", and "settings" for what should differ from the preset, shaped to the song:
{"name": "Bass", "group": "bass", "source": "synth", "program": 38, "preset": "Rubber bass", "settings": {"cutoff": 420, "fDecay": 0.25}, "volume": -3, "pan": 0, "idea": "…"}
Many voices in long chords are heavy on the computer, so keep them modest.${sequenced() ? ` These presets play a pattern by themselves, in time with the song, while a note is held: ${sequenced()}. Give them long notes, and say in "idea" that the sound is sequenced.` : ''} Settings and presets:
${DAW.mixWriter.manual(synths().map(({type, presets, schema}) => ({type, presets, schema: schema.filter(p => !p.hidden && !p.late)})))}`;
  };

  // ---------- what Claude is told
  const TASTE = `Write original music. If the request names an artist or a song, take only its general style, never its melody or riffs.
Write like a good arranger: parts leave room for each other, sit in the range of their instrument, and voice chords with smooth movement between them. Later sections develop earlier ones instead of repeating them exactly. Vary velocities by musical accent.`;
  const planPrompt = j => `You are planning music for a digital audio workstation. It will be played by the workstation's own instruments and edited by a musician.
${TASTE}

The musician's request:
<request>
${j.ask}
</request>

${j.make === 'song' ? `Plan a new song, ${LENGTHS[j.length]}. Use 4 to 9 tracks, whichever the style needs.`
    : `Plan exactly ${j.count} ${j.count === 1 ? 'track' : 'tracks'}, not a full arrangement.${j.fit ? '' : ` Length: ${LENGTHS[j.length]}.`}`}
${j.fit ? `The new music plays together with a project that exists already. It is fixed at ${short(j.bpm)} BPM and ${j.beats}/${j.unit}. The sections must add up to exactly ${j.bars} ${j.bars === 1 ? 'bar' : 'bars'}. Work out the key and chords from the notes below, fit them, and do not double what is there unless asked to.
<project>
${j.context}
</project>
` : ''}
Reply with only one JSON object of this shape:
{"title": "short title", "bpm": 92, "beats": 4, "unit": 4, "key": "A minor", "feel": "one sentence on groove and mood",
 "sections": [{"name": "Verse 1", "bars": 8, "chords": "Am9 | Fmaj7 | C | G/B", "idea": "a few words on what happens here"}],
 "tracks": [{"name": "Bass", "group": "bass", "source": "midi", "program": 33, "volume": -4, "pan": 0, "idea": "a few words on its part"}]}
- "beats" and "unit" are the time signature; "unit" is 2, 4, 8 or 16.
- "chords" gives one chord or more for each bar, with bars divided by |. A shorter list repeats.
- "group" is "drums", "bass", "harmony" (chords, pads, arpeggios) or "melody" (leads, vocal lines, counter-melodies).
- "program" is the General MIDI number counted from 0 (0 acoustic grand piano, 33 fingered bass, 48 strings). Give the nearest one even when another source plays the track. A drum kit is 128; put all drums on one track unless asked otherwise.
- "volume" is decibels from -24 to 0, "pan" is from -1 (left) to 1 (right). Keep kick, bass and lead near the middle.
- Track names are plain, such as "Bass" or "Electric piano".

${sources()}`;
  const mono = t => t.settings?.mono ?? DAW.types[t.source]?.presets?.find(p => p.name === t.preset)?.params.mono ?? false;
  const planText = p => `Title: ${p.title}\nTempo: ${short(p.bpm)} BPM, ${p.beats}/${p.unit}, ${p.key}\nFeel: ${p.feel}\nSections:\n${p.sections.map((s, i) => `S${i + 1} "${s.name}", ${s.bars} bars: ${s.chords}${s.idea ? ` (${s.idea})` : ''}`).join('\n')}\nTracks:\n${p.tracks.map((t, i) => `TRACK ${i + 1} "${t.name}", ${t.group}, ${soundName(t)}${mono(t) ? ', one note at a time' : ''}${DAW.types[t.source]?.presets?.some(p => p.name === t.preset && p.cat === 'Sequenced') ? ', plays a pattern by itself, so write long held notes' : ''}: ${t.idea}`).join('\n')}`;
  const partsPrompt = (j, list) => {
    const p = j.plan, bar = short(p.beats * 4 / p.unit), done = Object.entries(j.texts), kit = list.some(i => p.tracks[i].program === DRUMS), tuned = list.some(i => p.tracks[i].program !== DRUMS), machine = list.filter(i => p.tracks[i].source === 'drums');
    return `You are writing MIDI parts for a digital audio workstation.
${TASTE}

The musician's request:
<request>
${j.ask}
</request>

The plan:
${planText(p)}
${j.fit ? `\nThe project the parts play along with, with its bars counted from the start of S1:\n<project>\n${j.context}\n</project>\n` : ''}${done.length ? `\nParts written so far, in the format described below. Lock in with them.\n${done.map(([, t]) => t).join('\n')}\n` : ''}
Now write ${list.map(i => `TRACK ${i + 1} "${p.tracks[i].name}"`).join(' and ')}, and nothing else.

Format, for each track:
TRACK <number>
PATTERN A
<the pattern's bars>
PATTERN B
<its bars>
S1: A A B
S2: -4 C
END

- A pattern is 1 to 8 bars long. Name patterns with one or two letters. Make as many as the music needs, with fills and variations, and reuse them.
- A line such as S1: lists the patterns that play one after another in that section. -4 is four bars of rest. Leave a section out if the track is silent there. The bars must add up to the length of the section.
${tuned ? `- A bar of notes is one line: the number of the bar in the pattern, then |, then notes divided by ; and each note is: start length pitch velocity
  Start and length are in quarter notes, and start counts from 0 at the beginning of the bar. A bar is ${bar} quarter notes long. Pitches are like C4 (middle C), F#3 or Bb2. Join the notes of a chord with +. Velocity is 1 to 127. A note may ring into the next bar. An empty bar has nothing after the |.
  Example of two bars:
  1| 0 1.5 C3+E3+G3 84; 2 0.5 A3 70; 2.5 1.5 G3 78
  2| 0 3.5 F2+C3+A3 80
` : ''}${kit ? `- A bar of drums is steps, not notes. Each line is one drum, with its bars divided by |, and each bar has the same number of steps: usually ${p.beats * 16 / p.unit} for sixteenths, or ${p.beats * 12 / p.unit} for triplets and swing. x is a hit, X an accent, o a soft hit and . a rest.
  Example of two bars:
  kick x...x...x...x...|x...x...x...x.x.
  hat  x.o.x.o.x.o.x.o.|x.o.x.o.x.o.x.x.
  Drums: ${Object.keys(KIT).join(', ')}.
` : ''}${machine.map(i => `- TRACK ${i + 1} plays on a drum machine, where each pattern becomes a block on its step grid. Keep patterns to 1 or 2 bars.${p.tracks[i].swing ? ' The machine adds the swing, so write straight sixteenths.' : ''} There a 2, 3, 4, 6 or 8 in place of x is a roll: that many hits within the step, for hi-hat rolls and snare fills.\n`).join('')}- Give only this format: no comments and no Markdown.`;
  };

  // ---------- reading the answers
  const line = (v, most, rest = '') => String(v ?? rest).replace(/\s+/g, ' ').trim().slice(0, most) || rest;
  const num = (v, lo, hi, rest) => Number.isFinite(+v) && v !== null && v !== '' ? clamp(+v, lo, hi) : rest;
  /* What plays a track, with only what the DAW knows. Anything unclear is plain MIDI. */
  const readSound = (t, beat) => {
    const D = DAW.types.drums, C = synths().find(C => C.type === t.source);
    if (beat && t.source === 'drums') {
      const drums = {};
      for (const [word, d] of Object.entries(t.drums && typeof t.drums === 'object' ? t.drums : {})) {
        if (!KIT[word] || !d || typeof d !== 'object') continue;
        const out = drums[word] = {}, same = s => s.name.toLowerCase() === String(d.sound).toLowerCase();
        for (const kind of ['synth', 'bank']) { const s = D.sounds[kind].find(same); if (s && !out.sound) Object.assign(out, {kind, sound: s.name}); }
        for (const [k, lo, hi] of [['volume', -24, 6], ['pan', -1, 1], ['tune', -24, 24], ['decay', .02, D.LONG]]) { const v = num(d[k], lo, hi, null); if (v !== null) out[k] = v; }
      }
      return {source: 'drums', kit: D.kits.includes(t.kit) ? t.kit : D.kits[0], swing: num(t.swing, 0, 1, 0), drums};
    }
    if (beat || !C) return {source: 'midi'};
    return {source: C.type, preset: C.presets.find(p => p.name === t.preset)?.name ?? '', settings: DAW.mixWriter.settle(C, t.settings)};
  };
  /* Checks a plan, and makes it hold to what the request fixed. Throws when there is nothing to work with. */
  const readPlan = (d, j) => {
    const list = x => Array.isArray(x) ? x.filter(y => y && typeof y === 'object') : [];
    const unit = [2, 4, 8, 16].includes(+d?.unit) ? +d.unit : 4;
    const p = {title: line(d?.title, 60, 'New song'), bpm: Math.round(num(d?.bpm, 20, 300, 120) * 100) / 100, beats: Math.round(num(d?.beats, 1, 32, 4)), unit, key: line(d?.key, 40, 'C major'), feel: line(d?.feel, 300),
      sections: list(d?.sections).slice(0, 24).map((s, i) => ({name: line(s.name, 40, `Section ${i + 1}`), bars: Math.round(num(s.bars, 1, 64, 8)), chords: line(s.chords, 600), idea: line(s.idea, 200)})),
      tracks: list(d?.tracks).slice(0, j.make === 'tracks' ? j.count : 12).map((t, i) => {
        const program = Math.round(num(t.program, 0, DRUMS, 0)), drums = program === DRUMS || t.group === 'drums' || t.source === 'drums';
        return {...readSound(t, drums), name: line(t.name, 40, `Track ${i + 1}`), group: drums ? 'drums' : GROUPS.flat().includes(t.group) ? t.group : 'melody', program: drums ? DRUMS : program, volume: num(t.volume, -24, 3, -6), pan: num(t.pan, -1, 1, 0), idea: line(t.idea, 200)};
      })};
    if (!p.sections.length || !p.tracks.length) throw new Error('plan');
    if (j.fit) {
      Object.assign(p, {bpm: j.bpm, beats: j.beats, unit: j.unit});
      let left = j.bars; // the sections fill the bars asked for, neither more nor fewer
      p.sections = p.sections.filter(s => { s.bars = Math.min(s.bars, left); left -= s.bars; return s.bars; });
      p.sections.at(-1).bars += left;
    }
    return p;
  };
  /* The tracks that are whole in an answer: Map of track number (from 0) to its text. */
  const splitTracks = text => new Map(text.split(/^(?=[ \t*#]*TRACK\s+\d)/m).flatMap(t => {
    const m = t.match(/TRACK\s+(\d+)/), end = t.search(/^[ \t]*END\b/m);
    return m && end > 0 ? [[m[1] - 1, `${t.slice(t.indexOf('TRACK'), end).trimEnd()}\nEND`]] : [];
  }));
  /* The notes of one track's text, pattern by pattern: [{s, name, t, d, notes}], where `t` counts from the start of section `s`, and notes from `t`. */
  const readBlocks = (text, plan) => {
    const bar = plan.beats * 4 / plan.unit, patterns = new Map(), orders = new Map();
    let now = null;
    for (const raw of text.split('\n')) {
      const l = raw.trim();
      let m;
      if (m = l.match(/^PATTERN\s+([A-Za-z]\w*)/i)) patterns.set(m[1].toUpperCase(), now = {bars: 0, notes: []});
      else if (m = l.match(/^S(\d+)\s*:\s*(.*)$/i)) orders.set(m[1] - 1, m[2].split(/[\s,]+/).filter(Boolean));
      else if (now && (m = l.match(/^(\d+)\s*\|(.*)$/))) {
        const at = m[1] - 1;
        if (at < 0 || at > 63) continue;
        now.bars = Math.max(now.bars, at + 1);
        for (const bit of m[2].split(';')) {
          const [start, long, pitch, vel] = bit.trim().split(/\s+/);
          if (!pitch || !(+start >= 0) || !(+long > 0)) continue;
          for (const n of pitch.split('+').map(toNote)) if (n !== null && n >= 0 && n <= 127) now.notes.push({t: at * bar + +start, d: +long, note: n, vel: Math.round(num(vel, 1, 127, 80))});
        }
      } else if (now && (m = l.match(/^([a-z]+)\s*:?\s+([|xXoO23468.\s-]+)$/)) && KIT[m[1]]) {
        m[2].trim().replace(/^\||\|$/g, '').split('|').forEach((b, at) => {
          const steps = b.replace(/\s/g, '');
          now.bars = Math.max(now.bars, at + 1);
          [...steps].forEach((c, i) => { const vel = {x: 92, X: 116, o: 52, O: 52}[c] ?? (c > 1 ? 84 : 0), many = +c || 1, step = bar / steps.length; if (vel) for (let k = 0; k < many; k++) now.notes.push({t: (at + i / steps.length) * bar + k * step / many, d: Math.min(.25, step / many), note: KIT[m[1]], vel, ...k ? {roll: k} : {}}); });
        });
      }
    }
    const blocks = [];
    plan.sections.forEach(({bars}, s) => {
      const order = orders.get(s) ?? [];
      let at = 0;
      // an order that comes out short goes round again, and one that is too long is cut
      while (at < bars) {
        const before = at;
        for (const name of order) {
          const p = patterns.get(name.toUpperCase());
          if (at < bars && p?.bars) blocks.push({s, name: name.toUpperCase(), t: at * bar, d: Math.min(p.bars, bars - at) * bar, notes: p.notes.filter(n => at * bar + n.t < bars * bar - 1e-6).map(n => ({...n, d: Math.min(n.d, (bars - at) * bar - n.t)}))});
          at += p ? p.bars : Math.max(0, +name.match(/^-(\d*)$/)?.[1] || (name === '-' ? 1 : 0));
        }
        if (at === before) break;
      }
    });
    return blocks;
  };
  /* The same as one list of notes, timed from the start of their section. */
  const readTrack = (text, plan) => readBlocks(text, plan).flatMap(b => b.notes.map(n => ({s: b.s, t: b.t + n.t, d: n.d, note: n.note, vel: n.vel}))).sort((a, b) => a.s - b.s || a.t - b.t || a.note - b.note);
  /* A finished job as a song. */
  const compile = j => {
    const {plan: p} = j, bar = p.beats * 4 / p.unit;
    let start = 0;
    const sections = p.sections.map(({name, bars}) => { const s = {name, bars, start}; start += bars * bar; return s; });
    return {title: p.title, bpm: p.bpm, beats: p.beats, unit: p.unit, key: p.key, bar, sections, length: start,
      tracks: p.tracks.flatMap((t, i) => j.texts[i] ? [{...t, notes: readTrack(j.texts[i], p), ...(t.source === 'drums' ? {blocks: readBlocks(j.texts[i], p).filter(b => b.notes.length)} : {})}] : [])};
  };

  // ---------- the project, as Claude reads it
  /* The bars new tracks are written for: the loop range when it is on, or else the whole song. They stop where the time signature changes. */
  const span = project => {
    const {meter, loop} = project, from = loop.on && loop.end > loop.start ? loop.start : 0, to = loop.on && loop.end > loop.start ? loop.end : project.end;
    const first = meter.where(from), end = meter.where(meter.barAfter(to)).bar, next = meter.list.find(m => m.bar > first.bar)?.bar ?? Infinity;
    return {bar: first.bar, bars: clamp(Math.min(end, next) - first.bar, 1, 128), beats: first.span.beats, unit: first.span.unit, bpm: project.bpm};
  };
  const describe = (project, {bar, bars, beats, unit}, room = 60000) => {
    const {meter, beat} = project, from = meter.timeOf(bar), len = beats * 4 / unit, out = [], deaf = [];
    const all = project.channels.filter(c => c.clips.length);
    for (const c of all) {
      const rows = Array.from({length: bars}, () => new Map()), many = c.type === 'midi' && c.source.parts.length > 1;
      let kit = c.type === 'drums', any = false;
      for (const k of c.clips) if (k.kind === 'notes' && !k.mute) for (const n of k.notes) {
        if (n.t < k.offset - 1e-6 || n.t >= k.offset + k.length) continue;
        const q = (k.start + n.t - k.offset - from) / beat, at = Math.floor((q + 1e-4) / len);
        if (at < 0 || at >= bars) continue;
        const hit = kit || (c.type === 'midi' && c.source.part(n).params.program === DRUMS), t = short(Math.max(0, q - at * len)), d = short(Math.min(n.d, k.offset + k.length - n.t) / beat);
        const key = hit ? DAW.types.drums.NAMES[n.note] ?? named(n.note) : `${t} ${d}`, row = rows[at];
        any = true;
        if (!row.has(key)) row.set(key, {hit, bits: [], vel: n.vel});
        row.get(key).bits.push(hit ? t : named(n.note));
      }
      if (!any) { if (c.clips.some(k => k.kind === 'audio')) deaf.push(line(c.name, 40)); continue; }
      const sound = c.type === 'drums' ? 'drum machine' : many ? c.source.parts.map(p => p.preset).join(', ') : c.source.preset || DAW.types[c.type].label;
      const lines = rows.flatMap((r, i) => r.size ? [`${i + 1}| ${[...r].map(([key, {hit, bits, vel}]) => hit ? `${key} at ${bits.join(' ')}` : `${key} ${bits.join('+')} ${Math.round(vel)}`).join('; ')}`] : []);
      let text = `Track "${line(c.name, 40)}" (${sound}), as bar| start length pitch velocity:\n`;
      const share = room / all.length;
      for (const [i, l] of lines.entries()) { if (text.length + l.length > share) { text += `(${lines.length - i} more bars left out)\n`; break; } text += l + '\n'; }
      out.push(text);
    }
    if (deaf.length) out.push(`Audio recordings you cannot hear: ${deaf.join(', ')}.`);
    return out.join('\n') || 'It has no notes in these bars.';
  };

  // ---------- into the project, or a file
  /* Sets a drum machine up for a track: its kit, the drums its notes need, and their sounds. */
  const setDrums = (s, t) => {
    const D = DAW.types.drums, used = new Set(t.notes.map(n => n.note)), missing = () => [...used].filter(n => !s.pad(n));
    s.loadKit(t.kit);
    const room = D.MOST - missing().length; // drums nobody plays make way when there are too many
    let spare = s.pads.length - room;
    if (spare > 0) s.setPads(s.pads.filter(p => used.has(p.note) || spare-- <= 0));
    for (const note of missing().sort((a, b) => a - b)) s.addPad({note, name: D.NAMES[note], group: note === KIT.pedal ? 1 : 0, bank: {program: DRUMS, key: note, preset: D.NAMES[note]}});
    for (const [word, {kind, sound, ...rest}] of Object.entries(t.drums)) {
      const p = s.pad(KIT[word]);
      if (!p) continue;
      Object.assign(p, rest);
      if (!sound) continue;
      const {name, cat, params, key, program, ...more} = D.sounds[kind].find(x => x.name === sound);
      p.kind = kind;
      if (kind === 'synth') p.synth = {...more, key, preset: name, params: {...DAW.types.synth.defaults(), ...params}};
      else p.bank = {program, key, preset: name};
    }
    s.params.swing = t.swing;
    s.now = s.pads[0].id;
    s.apply();
  };
  const rolled = (notes, n) => n.roll > 0 || notes.some(x => x.roll === 1 && x.note === n.note && x.t > n.t && x.t - n.t < .25);
  /* Puts tracks of a song on new tracks from `time`: a block for each section, or for each pattern on a drum machine. `plain` makes them
     all MIDI tracks. Returns the channels. */
  const place = (project, song, picks, time, plain) => picks.map(i => {
    const t = song.tracks[i], {beat} = project, C = !plain && t.source !== 'midi' && DAW.types[t.source];
    if (C) {
      const c = project.addChannel(C.type, t.name), clip = (name, start, length, notes) => ({id: DAW.uid(), kind: 'notes', name, start: time + start * beat, offset: 0, length: length * beat, notes: notes.map(n => ({t: n.t * beat, d: n.d * beat, note: n.note, vel: n.vel, ...n.roll ? {roll: n.roll} : {}}))});
      if (t.source === 'drums') {
        setDrums(c.source, t);
        const late = q => { const k = Math.round(q * 4); return k & 1 && Math.abs(q * 4 - k) < 1e-3 ? q + t.swing / 12 : q; }; // as the grid does
        const bent = q => { const e = Math.floor(q * 2 + 1e-6) / 2, x = (q - e) * 4, first = 1 + t.swing / 3; return e + (x < 1 ? x * first : first + (x - 1) * (2 - first)) / 4; }; // the same for all that is between, so that rolls fill their steps
        c.clips = t.blocks.map(b => clip(`${t.name} ${b.name}`, song.sections[b.s].start + b.t, b.d, b.notes.map(n => ({...n, t: rolled(b.notes, n) ? bent(n.t) : late(n.t)}))));
      } else {
        c.source.loadPreset({name: t.preset, params: {...C.presets.find(p => p.name === t.preset)?.params, ...t.settings}});
        c.clips = song.sections.flatMap((s, k) => { const mine = t.notes.filter(n => n.s === k); return mine.length ? [clip(s.name, s.start, s.bars * song.bar, mine)] : []; });
      }
      c.setStrip({volume: t.volume, stereo: false, pan: t.pan});
      c.setMode('stereo'); // its own width and the drums' places stay, around that pan
      return c;
    }
    const c = project.addChannel('midi', t.name), {id, ...voice} = DAW.types.midi.part(t.program);
    project.pour(c, [{...voice, name: t.name, notes: t.notes.map(({s, t, d, note, vel}) => ({k: s, t: t * beat, d: d * beat, note, vel}))}],
      song.sections.map(s => ({name: s.name, start: time + s.start * beat, length: s.bars * song.bar * beat})), true);
    c.setStrip({volume: t.volume, stereo: false, pan: t.pan});
    return c;
  });
  /* A standard MIDI file with a track for each part, and the sections as markers. */
  const writeMidi = (song, picks = song.tracks.map((_, i) => i)) => {
    const TICKS = 480, text = s => [...new TextEncoder().encode(s)], u32 = n => [n >>> 24, n >>> 16 & 255, n >>> 8 & 255, n & 255];
    const varint = n => { const out = [n & 127]; while (n >>= 7) out.unshift(n & 127 | 128); return out; };
    const meta = (type, data) => [255, type, ...varint(data.length), ...data];
    const track = events => { // [tick, order, bytes]
      let at = 0;
      const body = events.sort((a, b) => a[0] - b[0] || a[1] - b[1]).flatMap(([t, , bytes]) => { const out = [...varint(t - at), ...bytes]; at = t; return out; });
      body.push(0, ...meta(0x2f, []));
      return [...text('MTrk'), ...u32(body.length), ...body];
    };
    const us = Math.round(6e7 / song.bpm);
    const chunks = [track([[0, 0, meta(3, text(song.title))], [0, 1, meta(0x51, u32(us).slice(1))], [0, 1, meta(0x58, [song.beats, Math.log2(song.unit), 24, 8])], ...song.sections.map(s => [Math.round(s.start * TICKS), 2, meta(6, text(s.name))])])];
    let free = 0;
    for (const i of picks) {
      const t = song.tracks[i], drums = t.program === DRUMS, ch = drums ? 9 : free;
      if (!drums) free = free === 15 ? 0 : free + 1 + (free === 8); // channel 10 is for drums
      const setup = [meta(3, text(t.name)), ...(drums ? [] : [[0xc0 | ch, t.program]]), [0xb0 | ch, 7, clamp(Math.round(100 * 10 ** (t.volume / 40)), 0, 127)], [0xb0 | ch, 10, Math.round(64 + t.pan * 63)]];
      chunks.push(track([...setup.map(b => [0, 0, b]), ...t.notes.flatMap(n => {
        const from = Math.round((song.sections[n.s].start + n.t) * TICKS), to = Math.max(from + 1, Math.round((song.sections[n.s].start + n.t + n.d) * TICKS));
        return [[from, 2, [0x90 | ch, n.note, n.vel]], [to, 1, [0x80 | ch, n.note, 0]]];
      })]));
    }
    return new Uint8Array([...text('MThd'), 0, 0, 0, 6, 0, 1, 0, chunks.length, TICKS >> 8, TICKS & 255, ...chunks.flat()]);
  };

  // ---------- the queue
  const WHY = {
    not_granted: 'Claude was not allowed for this app. Go on to be asked again; if nothing asks, open the app again first.', session_expired: 'You are signed out of Claude. Sign in again, then go on.',
    sampling_disabled: 'Claude is not available to apps on this account.', refused: 'Claude declined this request. Try describing it another way.', plan: 'Claude’s plan could not be read. Go on to ask again.',
    invalid_json: 'Claude’s answer could not be read. Go on to ask again.', mix: 'Claude’s answer could not be read. Go on to ask again.', tracks: 'The tracks this was about are gone from the project.', empty_completion: 'Claude sent nothing back. Go on to ask again.', prompt_too_large: 'There is too much in this project for one request. Turn on a loop range to work on fewer bars.'
  };
  const why = e => e?.code === 'rate_limited' ? e.reason === 'usage_limit' ? 'You have reached your Claude usage limit. Go on once it resets.' : 'Claude is busy with other requests from you. Go on in a few minutes.' : WHY[e?.code ?? e?.message] ?? 'The connection to Claude was lost. Go on to pick up where it stopped.';
  const wrong = code => Object.assign(new Error(code), {code});

  DAW.Songwriter = class {
    /* `project` and `level`, which gives the master fader in decibels, are only needed for work on the mix. */
    constructor(project, level) { Object.assign(this, {project, level}); this.jobs = []; this.onchange = null; this.onready = null; this.busy = null; this.share = 0; }
    /* Whether this window can ask Claude: null while that is not known. */
    async open() {
      const saved = await DAW.files.get(KEY);
      if (Array.isArray(saved)) this.jobs = [...this.jobs, ...saved.filter(j => j?.id && j.texts)];
      for (const j of this.jobs) if (j.status === 'working' || j.status === 'waiting') Object.assign(j, {status: 'stopped', error: 'The app was closed before this was finished. Go on to pick up where it stopped.'});
      this.changed();
      try { this.claude = await window.claude?.use?.('sample') ?? null; } catch { this.claude = null; }
      this.able = !!this.claude;
      this.changed();
    }
    changed() { this.onchange?.(); }
    store() { return DAW.files.put(KEY, structuredClone(this.jobs)); }
    job(id) { return this.jobs.find(j => j.id === id); }
    song(j) { return compile(j); }
    add(ask) {
      const j = {id: DAW.uid(), made: Date.now(), status: 'waiting', plan: null, texts: {}, dropped: [], error: '', taken: 0, ...ask};
      this.jobs.unshift(j);
      this.next();
      return j;
    }
    resume(j) { Object.assign(j, {status: 'waiting', error: ''}); this.next(); }
    stop(j) {
      const error = 'Stopped. Go on to finish it.';
      if (this.busy === j) this.control.abort();
      Object.assign(j, {status: 'stopped', error});
      this.store(); this.changed();
    }
    remove(j) { if (this.busy === j) this.control.abort(); this.jobs = this.jobs.filter(x => x !== j); this.store(); this.changed(); }
    /* Starts the oldest job that waits, one at a time. */
    async next() {
      this.store(); this.changed();
      const j = this.busy ? null : this.jobs.findLast(x => x.status === 'waiting');
      if (!j) return;
      const {signal} = this.control = new AbortController();
      this.busy = j; j.status = 'working'; this.share = 0; this.doing = j.make === 'mix' ? 'Measuring the tracks' : 'Planning the music'; this.changed();
      let done = false;
      try { await (j.make === 'mix' ? this.mix(j, signal) : this.write(j, signal)); done = !signal.aborted; }
      catch (e) { if (!signal.aborted) { if (!e?.code && !WHY[e?.message]) console.error(e); Object.assign(j, {status: 'stopped', error: why(e)}); } }
      this.busy = null;
      if (done) j.status = 'ready';
      this.next();
      if (done) this.onready?.(j);
    }
    /* Measures the project as it is now, and asks for changes to the mix. See src/mix-writer.js. */
    async mix(j, signal) {
      const {project} = this, {mixWriter: M} = DAW, step = (share, doing) => { this.share = share; this.doing = doing; this.changed(); };
      if (j.plan) return;
      while (DAW.transport?.recording) { await new Promise(r => setTimeout(r, 500)); if (signal.aborted) return; } // a take comes first
      const level = this.level(), channels = project.channels.filter(c => c.clips.length);
      const heard = await M.listen(project, channels, 10 ** (level / 20), {stopped: () => signal.aborted, progress: p => step(p * .5, 'Measuring the tracks')});
      if (signal.aborted) return;
      const {refs, text} = M.describe(project, {...heard, asked: new Set(channels.map(c => c.id))}, level), wanted = j.strips && new Set(j.strips);
      Object.assign(j, {refs, context: text, bpm: project.bpm, project: project.id, only: wanted && Object.keys(refs).filter(r => wanted.has(refs[r]))});
      if (j.only && !j.only.length) throw wrong('tracks');
      step(.55, 'Thinking about the mix');
      const answer = await this.claude.json(M.prompt(j), {signal, cache: false, modelTier: j.care === 'quick' ? 'default' : 'complex', onText: ({text}) => step(.6 + .38 * (1 - Math.exp(-text.length / 2500)), 'Writing the changes')});
      if (signal.aborted) return;
      const plan = M.read(answer, j);
      j.plan = {...plan, changes: plan.changes.filter(c => M.explain(project, {...j, plan}, c, level) !== undefined)}; // without those that change nothing
      delete j.context;
    }
    async write(j, signal) {
      const ask = {signal, cache: false, modelTier: j.care === 'quick' ? 'default' : 'complex'};
      const step = (share, doing) => { this.share = share; this.doing = doing; this.changed(); };
      if (!j.plan) {
        const plan = readPlan(await this.claude.json(planPrompt(j), ask), j);
        if (signal.aborted) return;
        j.plan = plan;
        this.store();
      }
      const {tracks} = j.plan, left = list => list.filter(i => !j.texts[i] && !j.dropped.includes(i)), total = tracks.length + 1;
      for (const group of GROUPS) {
        const list = tracks.flatMap((t, i) => group.includes(t.group) ? [i] : []);
        for (let tries = 0; left(list).length; ) {
          const want = left(list), have = Object.keys(j.texts).length + 1, names = new Intl.ListFormat('en').format(want.map(i => tracks[i].name));
          step(have / total, `Writing ${names}`);
          const {text} = await this.claude(partsPrompt(j, want), {...ask, onText: ({text}) => step((have + Math.min(want.length - .1, (text.match(/^END/gm) ?? []).length + .5)) / total, `Writing ${names}`)});
          if (signal.aborted) return;
          for (const [i, t] of splitTracks(text)) if (want.includes(i) && readTrack(t, j.plan).length) j.texts[i] = t;
          this.store();
          if (left(list).length === want.length && ++tries > 1) j.dropped.push(...want); // asked twice, and nothing to use
        }
      }
      if (!Object.keys(j.texts).length) { j.dropped = []; throw wrong('empty_completion'); }
    }
  };
  Object.assign(DAW.Songwriter, {soundName, readPlan, readTrack, splitTracks, compile, span, describe, place, writeMidi, planPrompt, partsPrompt});
}
