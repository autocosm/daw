'use strict';
/* Lets Claude work on the mix: levels, pan, routing, EQ and effects.

   Claude cannot hear, so `listen` renders short stretches of the song and measures each track: loudness, peaks, width and how its
   sound is spread over the frequencies. `describe` writes that down with every setting. The answer is a list of changes in a fixed
   form (see `prompt`), which `read` checks, `explain` puts into words, and `apply` makes as one undo step.

   Strips and effects have short names in the conversation: T1 for a track, B1 for a bus, M for the master, E1 for an effect.
   A job keeps `refs`, from those names to ids, so changes still find their place after the project was edited. */
{
  const {clamp} = DAW, h2 = v => +v.toFixed(2), LONG = 8, MOST = 4; // seconds of a stretch, and how many
  const EDGES = [20, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 16000];
  const EQ_NAMES = {'low cut': 0, 'low shelf': 1, 1: 2, 2: 3, 3: 4, 4: 5, 'high shelf': 6, 'high cut': 7};
  const breathe = () => new Promise(r => setTimeout(r));
  const db = v => 20 * Math.log10(v + 1e-9);

  // ---------- measuring
  const SIZE = 4096, WINDOW = Float32Array.from({length: SIZE}, (_, i) => .5 - .5 * Math.cos(2 * Math.PI * i / SIZE));
  /* In place, for real input in `re` and zeros in `im`. */
  const fft = (re, im) => {
    for (let i = 1, j = 0; i < SIZE; i++) { let bit = SIZE >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { const t = re[i]; re[i] = re[j]; re[j] = t; } }
    for (let len = 2; len <= SIZE; len <<= 1) {
      const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a), half = len >> 1;
      for (let i = 0; i < SIZE; i += len) for (let k = 0, cr = 1, ci = 0; k < half; k++) {
        const p = i + k, q = p + half, xr = re[q] * cr - im[q] * ci, xi = re[q] * ci + im[q] * cr;
        re[q] = re[p] - xr; im[q] = im[p] - xi; re[p] += xr; im[p] += xi;
        const n = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = n;
      }
    }
  };
  /* {lufs, peak, crest, side, bands}: decibels. `side` is how much differs between left and right, against what they share.
     `bands` are the parts between EDGES, against the strongest. Null for silence. */
  const measure = async ({left, right, rate}) => {
    let peak = 0, sum = 0, mid = 0, side = 0;
    for (let i = 0; i < left.length; i++) {
      const l = left[i], r = right[i];
      peak = Math.max(peak, Math.abs(l), Math.abs(r));
      sum += l * l + r * r; mid += (l + r) ** 2; side += (l - r) ** 2;
    }
    if (peak < 1e-4) return null;
    const bands = EDGES.slice(1).map(() => 0), re = new Float32Array(SIZE), im = new Float32Array(SIZE);
    for (const d of [left, right]) for (let at = 0; at + SIZE <= d.length; at += SIZE * 2) {
      for (let i = 0; i < SIZE; i++) { re[i] = d[at + i] * WINDOW[i]; im[i] = 0; }
      fft(re, im);
      for (let k = 1, b = 0; k < SIZE / 2; k++) {
        const f = k * rate / SIZE;
        while (b < bands.length && f >= EDGES[b + 1]) b++;
        if (b >= bands.length) break;
        if (f >= EDGES[0]) bands[b] += re[k] ** 2 + im[k] ** 2;
      }
    }
    await breathe();
    const top = Math.max(...bands, 1e-20), lufs = await DAW.loudness({left, right, rate});
    return {lufs, peak: db(peak), crest: db(peak) - 10 * Math.log10(sum / left.length / 2 + 1e-20), side: 10 * Math.log10((side + 1e-12) / (mid + 1e-12)), bands: bands.map(b => Math.max(-60, 10 * Math.log10(b / top + 1e-9)))};
  };
  /* Up to MOST stretches in which, together, as many of `channels` as possible play: [{from, to, channels}]. A channel is in one of them. */
  const stretches = (project, channels) => {
    const {loop, meter} = project, looped = loop.on && loop.end - loop.start > .5, a = looped ? loop.start : 0, b = looped ? loop.end : project.end, starts = [];
    for (let bar = meter.where(a).bar; starts.length < 400; bar++) { const t = Math.max(a, meter.timeOf(bar)); if (t >= b - .5) break; if (!starts.length || t - starts.at(-1) >= 2) starts.push(t); }
    if (!starts.length) return [];
    /* How much of a stretch a channel fills, from 0 to 1. */
    const plays = (c, from) => {
      const to = Math.min(b, from + LONG), parts = 16, on = new Set(), fill = (s, e) => { for (let i = Math.max(0, Math.floor((s - from) / (to - from) * parts)); i < parts && from + i * (to - from) / parts < e; i++) on.add(i); };
      for (const k of c.tape) if (!k.mute && k.start < to && k.start + k.length > from) fill(k.start, k.start + k.length);
      if (!c.frozen) for (const k of c.clips) if (k.kind === 'notes' && !k.mute && k.start < to && k.start + k.length > from) for (const n of k.notes) {
        const s = k.start + n.t - k.offset;
        if (n.t >= k.offset - 1e-6 && s < Math.min(to, k.start + k.length) && s + n.d > from) fill(Math.max(s, from), s + n.d);
      }
      return on.size / parts;
    };
    const out = [];
    let left = channels;
    while (left.length && out.length < MOST) {
      let best = null;
      for (const from of starts) { const list = left.filter(c => plays(c, from) > .1), score = list.reduce((n, c) => n + .3 + plays(c, from), 0); if (list.length && (!best || score > best.score + 1e-6)) best = {from, to: Math.min(b, from + LONG), channels: list, score}; }
      if (!best) break;
      out.push(best);
      left = left.filter(c => !best.channels.includes(c));
    }
    return out;
  };
  /* Measures `channels`, the buses and the whole mix. Resolves {strips: Map of id to what `measure` gives, mix, from, to}. Nothing that plays is disturbed:
     it renders copies, as Export does. Each channel is rendered once, without the others except those its effects listen to. */
  const listen = async (project, channels, volume, {progress = () => {}, stopped = () => false} = {}) => {
    const parts = stretches(project, channels), strips = new Map(), rate = project.engine.ctx.sampleRate;
    if (!parts.length) return {strips, mix: null};
    const all = project.toJSON(), jobs = parts.length + 1 + (project.buses.length ? 1 : 0), as = data => ({end: project.end, pool: project.pool, toJSON: () => structuredClone(data)});
    let done = 0;
    const run = p => progress((done + p) / jobs), base = {rate, volume: 1, stopped, progress: run};
    for (const {from, to, channels: mine} of parts) {
      const ids = new Set(mine.map(c => c.id));
      for (const c of mine) for (const e of c.effects) if (e.key) ids.add(e.key);
      const list = all.channels.filter(c => ids.has(c.id)).map(c => ({...DAW.DrumWays.home(c), to: 'tap-' + c.id, strip: {...c.strip, solo: false, mute: false}}));
      const buses = list.map(c => ({id: 'tap-' + c.id, name: c.name, to: '', strip: {}, effects: []}));
      await DAW.renderBuses(as({...all, loop: null, master: {effects: []}, channels: list, buses}), mine.map(c => 'tap-' + c.id), async p => { strips.set(p.id.slice(4), await measure(p)); }, {...base, from, to});
      done++;
    }
    const {from, to} = parts[0];
    if (project.buses.length) { await DAW.renderBuses(as({...all, loop: null}), project.buses.map(b => b.id), async p => { strips.set(p.id, await measure(p)); }, {...base, from, to}); done++; }
    const mix = await measure(await DAW.renderMix(as({...all, loop: null}), {...base, volume, from, to}));
    return {strips, mix, from, to};
  };

  // ---------- what Claude is told
  const isRound = i => i > 1 && i !== 6 && i !== 7;
  const bandText = (eq, b, i, names) => {
    const kind = {lowcut: 'low cut', lowshelf: 'low shelf', highshelf: 'high shelf', highcut: 'high cut'}[b.type];
    return `${isRound(i) ? `${i > 7 ? i - 7 : i - 1} ${b.type}` : kind}${b.place === 'both' ? '' : ` (${b.place})`} ${Math.round(b.freq)} Hz${/cut/.test(b.type) ? ` ${b.slope} dB/oct` : b.type === 'notch' ? '' : ` ${h2(b.gain)} dB`}${isRound(i) ? ` Q ${h2(b.q)}` : ''}${b.duck && names.has(b.key) ? ` ducks up to ${h2(b.duck)} dB when ${names.get(b.key)} plays` : ''}`;
  };
  const acts = (eq, b, i) => b.on && (/cut|notch/.test(b.type) || Math.abs(b.gain) > .01 || eq.constructor.dips(b)) && (i < 8 || eq.exists(i));
  /* The text about the project, and the names used in it. */
  const describe = (project, heard, volume) => {
    const refs = {}, names = new Map(), {channels, buses, engine: {main}} = project, out = [];
    channels.forEach((c, i) => { refs[`T${i + 1}`] = c.id; names.set(c.id, `T${i + 1}`); });
    buses.forEach((b, i) => { refs[`B${i + 1}`] = b.id; names.set(b.id, `B${i + 1}`); });
    refs.M = 'main';
    let n = 0;
    const chain = c => c.effects.filter(e => !e.constructor.mix).map(e => {
      const ref = `E${++n}`, key = names.get(e.key), {constructor: {type, schema}} = e;
      refs[ref] = e.id;
      const set = type === 'eq' ? [...e.bands.flatMap((b, i) => acts(e, b, i) ? [bandText(e, b, i, names)] : []), ...e.gain ? [`output ${h2(e.gain)} dB`] : [], ...e.linear ? ['linear phase'] : []].join('; ') || 'flat'
        : schema.filter(p => (p.when?.(e.params) ?? true) && (e.uses ? !p.hidden || e.uses(p.id) : !stepped(p) || e.params.mode === 'steps' && stepped(p) <= e.params.steps)).map(p => `${p.id} ${typeof e.params[p.id] === 'number' ? +e.params[p.id].toPrecision(3) : e.params[p.id]}`).join(', ');
      return `  ${ref} ${type}${e.on ? '' : ' (switched off)'}: ${set}${key ? `; reacts to ${key}` : ''}`;
    });
    const sound = m => `  measured: ${m.lufs === -Infinity ? 'very quiet' : `${m.lufs.toFixed(1)} LUFS`}, peak ${m.peak.toFixed(1)} dB, peaks ${m.crest.toFixed(0)} dB over the average, sides ${m.side < -50 ? 'none (mono)' : `${m.side.toFixed(0)} dB against the middle`}; bands ${m.bands.map(b => Math.round(b)).join(' ')}`;
    const text = (s, what) => {
      const {strip} = s, place = strip.stereo ? `stereo, left at ${h2(strip.left)}, right at ${h2(strip.right)}` : `mono, pan ${h2(strip.pan)}`, m = heard.strips.get(s.id);
      return [`${names.get(s.id)} "${String(s.name).replace(/\s+/g, ' ').slice(0, 40)}" (${what}): volume ${h2(strip.volume)} dB, ${place}, plays into ${names.get(s.to) ?? 'M'}${s.sends.map(x => `, sends to ${names.get(x.to)} at ${h2(x.level)} dB${x.pre ? ' from before its fader' : ''}`).join('')}${strip.mute ? ', muted' : ''}${strip.solo ? ', soloed' : ''}`,
        m ? sound(m) : s.type === 'bus' || heard.asked?.has(s.id) ? '  silent where it was measured' : '  not measured', ...chain(s)].join('\n');
    };
    /* Drums of a machine that go a way of their own. */
    const ways = c => c.type !== 'drums' ? [] : c.source.pads.filter(p => p.out || p.sends.length).map(p => `  its drum "${p.name.replace(/\s+/g, ' ')}"${p.out ? ` plays into ${names.get(p.out)} by itself, past the effects, pan and volume of ${names.get(c.id)}` : ''}${p.sends.map((d, i) => `${i || p.out ? ',' : ''} sends to ${names.get(d.to)} at ${h2(d.level)} dB`).join('')}`);
    for (const c of channels) out.push(text(c, c.type === 'audio' ? 'audio' : c.type === 'drums' ? 'drum machine' : `${c.type === 'midi' ? 'instrument' : 'synth'} ${c.source.preset ?? ''}`.trim()), ...ways(c));
    for (const b of buses) out.push(text(b, b.mix ? `effects bus of the ${b.mix.constructor.label} in the Mix view, which only the musician can set up` : b.fx ? 'effects bus' : 'bus'));
    out.push([`M "Master": volume ${h2(volume)} dB`, heard.mix ? sound(heard.mix) : '  not measured', ...chain(main)].join('\n'));
    return {refs, text: out.join('\n')};
  };
  const stepped = p => /^(level|pan)\d+$/.test(p.id) && +/\d+$/.exec(p.id)[0]; // which step of a delay a setting is for
  /* The settings of an effect. Numbered ones with the same range, such as level1 to level16, share a place in the list. */
  const settings = C => C.schema.flatMap(p => {
    const [, name] = p.id.match(/^(\D+)(\d+)$/) ?? [], row = name ? C.schema.filter(q => q.id.replace(/\d+$/, '') === name && q.min === p.min && q.max === p.max) : [];
    return row.length < 3 ? [p] : row[0] === p ? [{...p, id: `${p.id} to ${row.at(-1).id}, each${stepped(p) ? ', only for mode "steps",' : ''}`}] : [];
  });
  /* The settings and presets of effects or sound sources, one to a line. */
  const manual = list => list.map(C => `${C.type}: ${settings(C).map(p => p.options ? `${p.id} (${p.options.map(o => JSON.stringify(o[0])).join(' ')})` : p.names ? `${p.id} (number of: ${p.names.map((x, i) => `${i} ${x}`).join(', ')})` : `${p.id} ${p.min} to ${p.max}${{'%': ' (a share: 1 is 100%)', s: ' s', Hz: ' Hz', dB: ' dB', ':1': ':1', '°': '°', ct: ' cents', oct: ' octaves'}[p.unit] ?? ''}`).join(', ')}. Presets: ${C.presets.map(p => `"${p.name ?? p[0]}"`).join(', ')}.`).join('\n');
  const prompt = j => `You are a mixing engineer working in a digital audio workstation. You cannot hear it, but you get every setting, and measurements of a few seconds of each track.

The musician asks:
<request>
${j.ask}
</request>
${j.only ? `\nChange only ${j.only.join(', ')}, and nothing on the others.\n` : ''}
The project, at ${h2(j.bpm)} BPM. "bands" are nine levels in decibels against that track's strongest band, for ${EDGES.slice(1).map((e, i) => `${EDGES[i]}-${e}`).join(', ')} Hz. Tracks and buses are measured after their effects, pan and volume, and M after everything.
<project>
${j.context}
</project>

Do what is asked, and no more than it needs. Prefer small moves, cuts before boosts, and using what is there before adding effects. Leave headroom: peaks on M should stay under -1 dB. Keep what makes a track special. If the request cannot be done with these tools, say so in the summary and make no changes.

Reply with only one JSON object:
{"title": "2 to 5 words", "summary": "one to three plain sentences for the musician: what you found and what this does", "changes": [ ... ]}
Each change has "on" (such as "T1", "B1" or "M"), "do", what that needs, and "why" (up to 12 plain words). The kinds:
{"on": "T1", "do": "volume", "db": -6}   the new volume, -60 to 6
{"on": "T1", "do": "pan", "pan": -0.3}   mono, -1 left to 1 right; for a stereo strip give "left" and "right" instead
{"on": "T1", "do": "mode", "mode": "mono"}   or "stereo"
{"on": "T1", "do": "mute", "mute": true}
{"on": "T1", "do": "eq", "effect": "E1", "bands": {"low cut": {"on": true, "freq": 80, "slope": 24}, "2": {"type": "bell", "freq": 280, "gain": -3, "q": 1.2}}}
{"on": "T1", "do": "add", "effect": "reverb", "preset": "Vocal plate", "settings": {"mix": 0.15}}   at the end of the chain, or "at": its place from 0
{"on": "T1", "do": "set", "effect": "E3", "settings": {"threshold": -24}}
{"on": "T1", "do": "switch", "effect": "E3", "active": false}
{"on": "T1", "do": "move", "effect": "E3", "to": 0}
{"on": "T1", "do": "remove", "effect": "E3"}   only when asked to; otherwise switch it off
{"do": "bus", "bus": "N1", "name": "Drums", "tracks": ["T1", "T2"]}   a new bus; later changes can be on "N1"
{"on": "T1", "do": "route", "to": "B1"}   or "M"
{"do": "effects bus", "bus": "N2", "name": "Plate", "effect": "reverb", "preset": "Vocal plate", "settings": {}, "tracks": ["T1", "T2"], "db": -12}   a new bus with only that effect, all wet, which the tracks send to at that level while they go on playing where they play: the way to give several tracks one reverb or delay
{"on": "T1", "do": "send", "to": "B1", "db": -15}   how much of it also goes to an effects bus, -60 to 6 dB; "stop": true ends that. Only what is called an effects bus takes sends; use "route" for the others. On an effects bus keep "mix" at 1
M takes volume and effects only.

An EQ has these bands, each at most once: "low cut" and "high cut" (slope 12, 24 or 48), "low shelf" and "high shelf" (gain), and "1" to "4" (type "bell" or "notch"; q 0.1 to 30). freq is 20 to 20000, gain -24 to 24. Give only what changes; other bands stay. "place" can be "both", "left", "right", "mid" or "side". With "duck": dB and "reacts_to": "T2" inside a band, that band alone turns down while T2 plays; each band can have its own. "output" is the EQ's own level in dB. "phase": "linear" beside "do" keeps every frequency's place in time, good on parallel tracks, layered drums and the master, but it makes the whole song react about 90 ms later while playing live and can smear a sharp hit; "natural" goes back. Leave out "effect" to use the strip's first EQ, or to get a new one.
"reacts_to": "T2" beside "do" makes a compressor, a gate or an envelope filter react to T2, with add or set. For the effect "phase" it names the track to compare with, which changes no sound. Its delay is in milliseconds, below 0 for earlier. You cannot hear whether two tracks are out of phase, so only use it when the musician asks, and say that Align time and Match phase in that effect listen and find the settings.
In the effect "multiband", every setting that ends in a number belongs to that band. A band works from "low" to "high" Hz (20 and 20000 leave an end open); set "on" to "on" for each band you use, and to "none" to take one away. "range" is the most its gain moves: below 0 it turns down, above 0 it turns up. So mode "compress" with a range of -4 tames what is above the threshold, "compress" with 4 lifts what is below it, "expand" with -10 turns down what is below it, and "expand" with 3 gives loud moments more punch. Use as few bands as the job needs, on M with ratios up to 2.5 and ranges up to 4, and set thresholds by the measured levels.
The effect "gate" is a noise gate. Mode "gate" opens over "threshold" and closes "close" dB lower, "expand" turns quiet parts down softly by "ratio", and "duck" turns the sound down while it, or the track it reacts to, is loud. "range" is the most it takes away; 80 is silence. "low" and "high" are the frequencies it reacts to. Set the threshold between the loud and the quiet of that track, and keep a range of 10 to 30 where silence would sound cut off.
The effect "envelope" is an envelope filter. Mode "follow" moves it from "rest" to "open" Hz as the level goes from "start" to "full" dB, which is an auto-wah; set these two from the measured levels of that track. "hits" opens it once per hit, "trigger" for whatever is over "start", and "pedal" keeps it where "pedal" (0 to 1) says, for a wah pedal the musician plays or automates. On a bass keep the lows with "lowCut" around 90.
The effect "debleed" takes the sound of another microphone, which "reacts_to" must name, out of the track it is on: a room mic out of a vocal, overheads out of a snare. It does nothing until the musician has opened it and pressed Learn, so say that whenever you add it. "cancel" (0 to 1) subtracts the bleed, "duck" (dB) turns down what is left where the wanted sound does not stand out, and "sense" makes it do so more or less. Use "phase" instead when both microphones should stay and only have to line up.
The effect "width" has 1 to 4 "bands" beside each other, from the lowest, which meet at "split1", "split2" and "split3" Hz. "width1" to "width4" set how far the sides of a band spread: 0 is mono, 1 leaves them, up to 2. "spread1" to "spread4" add new width, also to a mono sound (0 to 1; 0.3 is clear), and "under" makes everything below that frequency mono.
The effect "maximizer" is a limiter that keeps peaks under "ceiling" (dB). It goes last, normally on M. "gain" turns the sound up into it, so raise that only as far as the measured loudness needs, and keep the ceiling at -1 or lower.

The other effects and their settings:
${manual(DAW.offered().filter(C => C.type !== 'eq'))}`;

  // ---------- reading the answer
  const DO = new Set(['volume', 'pan', 'mode', 'mute', 'eq', 'add', 'set', 'switch', 'move', 'remove', 'bus', 'route', 'effects bus', 'send']);
  const line = (v, most) => String(v ?? '').replace(/\s+/g, ' ').trim().slice(0, most), num = v => v !== null && v !== '' && typeof v !== 'boolean' && Number.isFinite(+v);
  /* Checks settings against a schema and returns those that hold. */
  const settle = (C, given) => {
    const out = {};
    for (const p of C.schema) {
      const v = given?.[p.id];
      if (v === undefined) continue;
      if (p.options) { const o = p.options.find(o => String(o[0]) === String(v)); if (o) out[p.id] = o[0]; }
      else if (num(v)) out[p.id] = clamp(p.step ? Math.round(+v / p.step) * p.step : +v, p.min, p.max);
    }
    return out;
  };
  const band = (name, g, key) => {
    const i = EQ_NAMES[String(name).toLowerCase().replace(/_/g, ' ')], out = {};
    if (i === undefined || !g || typeof g !== 'object') return null;
    for (const [k, [lo, hi]] of Object.entries(DAW.effects.eq.RANGE)) if (num(g[k])) out[k] = clamp(+g[k], lo, hi);
    if (!isRound(i)) delete out.q;
    if (i === 0 || i === 7) { delete out.gain; delete out.duck; delete out.key; if ([12, 24, 48].includes(+g.slope)) out.slope = +g.slope; }
    if (isRound(i) && ['bell', 'notch'].includes(g.type)) out.type = g.type;
    if (DAW.effects.eq.PLACES.some(p => p[0] === g.place)) out.place = g.place;
    if (out.duck || 'reacts_to' in g) { const to = key(g.reacts_to); if (to) out.key = to; }
    if (!Object.keys(out).length && typeof g.on !== 'boolean') return null;
    return {i, set: {...out, on: g.on !== false}};
  };
  /* {title, summary, changes}, with only changes that can be made on what `j.refs` names. Throws if it is no answer at all. */
  const read = (d, j) => {
    if (!d || typeof d !== 'object' || (!Array.isArray(d.changes) && !d.summary)) throw new Error('mix');
    const {refs} = j, only = j.only && new Set(j.only), fresh = new Set(), strip = r => (/^[TB]\d+$/.test(r) && r in refs) || fresh.has(r), changes = [];
    for (const x of Array.isArray(d.changes) ? d.changes.slice(0, 200) : []) {
      if (!x || !DO.has(x.do)) continue;
      const c = {do: x.do, on: String(x.on ?? ''), why: line(x.why, 120)}, main = c.on === 'M', e = String(x.effect ?? '');
      const making = c.do === 'bus' || c.do === 'effects bus';
      if (only && !making && !only.has(c.on) && !fresh.has(c.on)) continue;
      if (!making && !main && !strip(c.on)) continue;
      if (main && ['pan', 'mode', 'mute', 'route', 'send'].includes(c.do)) continue;
      const has = /^E\d+$/.test(e) && e in refs, key = strip(String(x.reacts_to)) && x.reacts_to !== c.on ? {key: x.reacts_to} : {};
      if (c.do === 'volume') { if (!num(x.db)) continue; c.db = clamp(+x.db, -60, 6); }
      if (c.do === 'pan') {
        for (const k of ['pan', 'left', 'right']) if (num(x[k])) c[k] = clamp(+x[k], -1, 1);
        if (!('pan' in c) && !('left' in c && 'right' in c)) continue;
      }
      if (c.do === 'mode') { if (!['mono', 'stereo'].includes(x.mode)) continue; c.mode = x.mode; }
      if (c.do === 'mute') c.mute = x.mute !== false;
      if (c.do === 'eq') {
        c.bands = Object.entries(x.bands ?? {}).map(([k, g]) => band(k, g, r => strip(String(r)) && r !== c.on ? r : key.key)).filter(Boolean).sort((a, b) => a.i - b.i);
        if (num(x.output)) c.output = clamp(+x.output, -24, 24);
        if (['linear', 'natural'].includes(x.phase)) c.phase = x.phase;
        if (!c.bands.length && !('output' in c) && !c.phase) continue;
        Object.assign(c, has && {effect: e});
      }
      if (c.do === 'add') {
        const C = DAW.effects[e];
        if (!C || C.mix || e === 'eq') continue;
        Object.assign(c, {effect: e, settings: settle(C, x.settings)}, C.reacts && key, C.presets.some(p => p[0] === x.preset) && {preset: x.preset}, num(x.at) && {at: Math.max(0, Math.round(x.at))});
      }
      if (['set', 'switch', 'move', 'remove'].includes(c.do)) { if (!has) continue; c.effect = e; }
      if (c.do === 'set') { c.settings = x.settings && typeof x.settings === 'object' ? x.settings : {}; Object.assign(c, key); } // checked in `find`, where the effect's kind is known
      if (c.do === 'switch') c.active = x.active !== false;
      if (c.do === 'move') { if (!num(x.to)) continue; c.to = Math.max(0, Math.round(x.to)); }
      if (c.do === 'effects bus') {
        const C = DAW.effects[e];
        if (!C || C.mix || e === 'eq') continue;
        Object.assign(c, {effect: e, settings: settle(C, x.settings), db: num(x.db) ? clamp(+x.db, -60, 6) : DAW.SEND.def}, C.presets.some(p => p[0] === x.preset) && {preset: x.preset});
      }
      if (c.do === 'send') {
        if (!strip(String(x.to)) || !/^[BN]/.test(x.to) || x.to === c.on || (x.stop !== true && !num(x.db))) continue;
        c.to = x.to;
        if (x.stop === true) c.stop = true; else c.db = clamp(+x.db, -60, 6);
      }
      if (making) {
        c.tracks = (Array.isArray(x.tracks) ? x.tracks : []).filter(t => strip(t) && (!only || only.has(t)));
        if (!/^N\d+$/.test(x.bus) || fresh.has(x.bus) || !c.tracks.length) continue;
        c.on = x.bus; c.name = line(x.name, 40) || DAW.effects[c.effect]?.label || 'Bus'; fresh.add(x.bus);
      }
      if (c.do === 'route') { if (x.to !== 'M' && !strip(x.to)) continue; c.to = x.to; }
      changes.push(c);
    }
    return {title: line(d.title, 60) || 'Mix changes', summary: line(d.summary, 600), changes};
  };

  // ---------- in words, and in the project
  /* What a change is about in the project now: {strip, effect}, or null when it is gone. `made` maps names of new buses to them. */
  const find = (project, j, c, made = new Map()) => {
    const id = j.refs[c.on], strip = c.on === 'M' ? project.engine.main : made.get(c.on) ?? project.strip(id);
    if (!strip) return null;
    if (!c.effect || c.do === 'add') return {strip, effect: c.do === 'eq' ? strip.effects.find(e => e.constructor.type === 'eq') ?? null : null};
    const effect = strip.effects.find(e => e.id === j.refs[c.effect]);
    if (!effect || (c.do === 'eq') !== (effect.constructor.type === 'eq') && ['eq', 'set'].includes(c.do)) return null;
    return {strip, effect};
  };
  const called = (project, j, r) => r === 'M' ? 'Master' : j.plan.changes.find(c => c.tracks && c.on === r)?.name ?? project.strip(j.refs[r])?.name ?? r;
  const setting = (C, k, v) => { const p = C.schema.find(p => p.id === k); return `${p.label} ${p.options ? p.options.find(o => o[0] === v)?.[1] : p.names ? p.names[v] : DAW.format(p, v)}`; };
  const VOLUME = {unit: 'vol'}, PAN = {unit: 'pan'}, hz = f => DAW.format({unit: 'Hz'}, f), dB = v => DAW.format({unit: 'dB', bipolar: true}, v);
  /* Whether what `r` names is an effects bus, there already or in the plan. Only those get new sends. */
  const takes = (project, j, r) => j.plan.changes.some(c => c.on === r && c.do === 'effects bus') || !!project.strip(j.refs[r])?.fx;
  /* A change in words, {strip, text}. Null when it can no longer be made, undefined when it would change nothing. */
  const explain = (project, j, c, volume) => {
    if (c.tracks) { // a new bus
      const t = c.tracks.filter(r => project.strip(j.refs[r]) || /^N/.test(r)), who = new Intl.ListFormat('en').format(t.map(r => called(project, j, r))), C = c.do === 'effects bus' && DAW.effects[c.effect];
      const set = C && Object.entries(c.settings).map(([k, v]) => setting(C, k, v));
      return !t.length ? null : C ? {strip: `${c.name}, a new effects bus`, text: `${C.label}${c.preset ? ` “${c.preset}”` : ''}${set.length ? `: ${set.join(', ')}` : ''}. ${who} ${t.length === 1 ? 'sends' : 'send'} to it at ${DAW.format(VOLUME, c.db)}`} : {strip: `${c.name}, a new bus`, text: `New bus for ${who}`};
    }
    const fresh = /^N/.test(c.on), at = fresh ? {strip: {strip: DAW.STRIP, effects: []}, effect: null} : find(project, j, c);
    if (!at) return null;
    const {strip: s, effect: e} = at, label = e?.constructor.label, key = c.key ? `, reacting to ${called(project, j, c.key)}` : '', say = text => ({strip: `${called(project, j, c.on)}${fresh ? ', a new bus' : ''}`, text}), near = (a, b, by = .05) => Math.abs(a - b) < by;
    const pan = v => DAW.format(PAN, v);
    switch (c.do) {
      case 'volume': if (near(c.db, c.on === 'M' ? volume : s.strip.volume)) return; return say(`Volume ${DAW.format(VOLUME, c.on === 'M' ? volume : s.strip.volume)} to ${DAW.format(VOLUME, c.db)}`);
      case 'pan': if (!s.strip.stereo && near(s.strip.pan, c.pan ?? (c.left + c.right) / 2, .005) || s.strip.stereo && 'left' in c && near(s.strip.left, c.left, .005) && near(s.strip.right, c.right, .005)) return; return say('left' in c && 'right' in c ? `Pan left side ${pan(c.left)}, right side ${pan(c.right)}` : `Pan ${s.strip.stereo ? '' : `${pan(s.strip.pan)} `}to ${pan(c.pan)}`);
      case 'mode': if ((c.mode === 'stereo') === s.strip.stereo) return; return say(c.mode === 'mono' ? 'Switch to mono' : 'Switch to stereo');
      case 'mute': if (c.mute === s.strip.mute) return; return say(c.mute ? 'Mute' : 'Unmute');
      case 'eq': return say(`${e ? '' : 'New '}EQ: ${[...c.bands.map(({i, set: b}) => {
        const name = isRound(i) ? `band ${i - 1}${b.type ? `, ${b.type}` : ''}` : Object.keys(EQ_NAMES).find(k => EQ_NAMES[k] === i), was = e?.bands[i];
        if (!b.on) return `${name} off`;
        return [name, b.place && b.place !== 'both' ? `on the ${b.place}` : '', hz(b.freq ?? was?.freq ?? DAW.effects.eq.flat()[i].freq), 'gain' in b && (b.gain || was?.gain) ? `${was && Math.abs(was.gain) > .05 ? `${dB(was.gain)} to ` : ''}${dB(b.gain)}` : '', b.slope ? `${b.slope} dB per octave` : '', 'q' in b ? `Q ${h2(b.q)}` : '', b.duck ? `ducking up to ${h2(b.duck)} dB` : '', keyOf(c, b) ? `when ${called(project, j, keyOf(c, b))} plays` : ''].filter(Boolean).join(' ');
      }), ...'output' in c ? [`output ${dB(c.output)}`] : [], ...c.phase ? [`${c.phase} phase`] : []].join('; ')}`);
      case 'add': { const C = DAW.effects[c.effect], set = Object.entries(c.settings).map(([k, v]) => setting(C, k, v)); return say(`Add ${C.label}${c.preset ? ` “${c.preset}”` : ''}${set.length ? `: ${set.join(', ')}` : ''}${key}`); }
      case 'set': { const C = e.constructor, set = Object.entries(settle(C, c.settings)).map(([k, v]) => setting(C, k, v)); return set.length || key && C.reacts ? say(`${label}: ${set.join(', ')}${C.reacts ? key : ''}`) : null; }
      case 'switch': if (c.active === e.on) return; return say(`Switch ${label} ${c.active ? 'on' : 'off'}`);
      case 'move': return say(`Move ${label} to place ${Math.min(c.to, s.effects.length - 1) + 1} in the chain`);
      case 'remove': return say(`Remove ${label}`);
      case 'route': return say(`Play into ${called(project, j, c.to)}`);
      case 'send': {
        const had = s.sends?.find(x => x.to === j.refs[c.to]), to = called(project, j, c.to);
        if (c.stop ? !had : had ? near(had.level, c.db) : !takes(project, j, c.to)) return;
        return say(c.stop ? `Stop sending to ${to}` : `Send to ${to}${had ? ` ${DAW.format(VOLUME, had.level)} to` : ' at'} ${DAW.format(VOLUME, c.db)}`);
      }
    }
  };
  /* What turns down a band that a plan changes. In plans from before version 12 it is said once for the whole EQ. */
  const keyOf = (c, set) => set.key ?? (set.duck ? c.key : undefined);
  /* Makes changes, by their numbers in the plan, as one undo step that also covers volume and pan. `master` is {get, set}, in decibels. Returns how many were made. */
  const apply = (project, j, picks, master) => {
    const list = picks.map(i => j.plan.changes[i]), made = new Map(), {engine} = project;
    const levels = [...new Set(list.filter(c => ['volume', 'pan', 'mode', 'mute', 'send'].includes(c.do)).map(c => j.refs[c.on]).filter(Boolean))];
    let count = 0;
    project.mark(null, levels);
    for (const c of list) {
      if (c.tracks) {
        const strips = c.tracks.map(r => made.get(r) ?? project.strip(j.refs[r])).filter(Boolean);
        if (!strips.length) continue;
        const b = c.do === 'bus' ? project.addBus(strips, c.name) : project.addEffectsBus(c.effect, strips), [x] = b.effects;
        if (c.do !== 'bus') {
          b.name = c.name;
          if (c.preset) x.usePreset(x.constructor.presets.find(p => p[0] === c.preset));
          for (const [k, v] of Object.entries(c.settings)) x.set(k, v);
          for (const s of strips) s.sendTo(b.id)?.set({level: c.db});
        }
        made.set(c.on, b); count++;
        continue;
      }
      const at = find(project, j, c, made);
      if (!at) continue;
      const {strip: s, effect: e} = at, key = c.key && (made.get(c.key) ?? project.strip(j.refs[c.key]));
      if (c.do === 'volume') { if (c.on === 'M') master.set(c.db); else s.setStrip({volume: c.db}); }
      if (c.do === 'pan') {
        const {pan, left, right} = c, room = 1 - Math.abs(pan ?? 0);
        if (!s.strip.stereo) s.setStrip({pan: pan ?? (left + right) / 2});
        else if (left !== undefined && right !== undefined) s.setStrip({left, right});
        else s.setStrip({left: pan - room, right: pan + room});
      }
      if (c.do === 'mode') { if ((c.mode === 'mono') === s.strip.stereo) s.setMode(c.mode); }
      if (c.do === 'mute') s.setStrip({mute: c.mute});
      if (c.do === 'eq') {
        const eq = e ?? s.addEffect('eq', null, 0);
        if (!eq.on) eq.setOn(true);
        for (const {i, set: {key, ...set}} of c.bands) {
          const r = keyOf(c, {key, ...set}), by = r && (made.get(r) ?? project.strip(j.refs[r]));
          eq.setBand(i, {...set, ...by && by !== s && {key: by.id}});
        }
        if ('output' in c) eq.setGain(c.output);
        if (c.phase && (c.phase === 'linear') !== !!eq.linear) eq.setLinear(c.phase === 'linear' ? 'medium' : '');
      }
      if (c.do === 'add') {
        const x = s.addEffect(c.effect, null, c.at === undefined ? undefined : Math.min(c.at, s.effects.length));
        if (c.preset) x.usePreset(x.constructor.presets.find(p => p[0] === c.preset));
        for (const [k, v] of Object.entries(c.settings)) x.set(k, v);
        if (key) x.key = key.id;
      }
      if (c.do === 'set') { for (const [k, v] of Object.entries(settle(e.constructor, c.settings))) e.set(k, v); if (key && e.constructor.reacts) e.key = key.id; }
      if (c.do === 'switch') e.setOn(c.active);
      if (c.do === 'move') { const l = s.effects.filter(x => x !== e); l.splice(c.to, 0, e); s.setEffects(l); }
      if (c.do === 'remove') s.setEffects(s.effects.filter(x => x !== e));
      if (c.do === 'route') engine.send([s], c.to === 'M' ? '' : (made.get(c.to) ?? project.strip(j.refs[c.to]))?.id ?? s.to);
      if (c.do === 'send') {
        const b = made.get(c.to) ?? project.strip(j.refs[c.to]);
        if (!b || !c.stop && !b.fx && !s.sendTo(b.id)) continue;
        if (c.stop) s.setSends(s.sends.filter(x => x.to !== b.id)); else { project.addSend(s, b.id); s.sendTo(b.id)?.set({level: c.db}); }
      }
      count++;
    }
    engine.route();
    project.changed();
    return count;
  };
  DAW.mixWriter = {settle, manual, listen, describe, prompt, read, explain, apply, stretches, measure};
}
