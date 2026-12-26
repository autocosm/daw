'use strict';
/* Presets for the whole chain of the master: ready-made ones, and those somebody has saved, for every project in this browser. The latter are in DAW.files
   under 'chains', and can go to a file and come back from one.

   A chain is {name, at, goal, effects}:
   - `effects` are as in a project (see Effect.toJSON), without ids and without other tracks they react to.
   - `at` is how loud the bounce was that it was made for, in LUFS. What a compressor or a saturation does depends on the level, so `fit` turns another
     song up or down to it first, with a Gain Stage at the start. null when that makes no difference.
   - `goal` is one of DAW.GOALS, 'keep' to leave the Maximizer as it was saved, or null for whatever goal is set.
   The ready-made ones also have `text`, and `does`: what each effect is there for. */
{
  const {clamp} = DAW, KEY = 'chains', KIND = 'homemade-daw-chain', AT = -18, MOST = 24; // effects in a file
  const FEELS = new Set(['compressor', 'multiband', 'saturation', 'distortion']); // whose sound depends on the level

  /* An effect as it is saved, from its settings alone: a preset's, and `more`. For the EQ, `more` is {band: changes}. */
  const make = (type, preset, more = {}) => {
    const C = DAW.effects[type], found = preset ? C.presets.find(p => p[0] === preset)?.[1] : {};
    if (!found) throw new Error(`${C.label} has no preset ${preset}.`);
    if (type === 'eq') { const bands = C.flat(); for (const set of [found, more]) for (const i in set) Object.assign(bands[i], set[i]); return {type, on: true, gain: 0, preset: '', bands}; }
    return {type, on: true, preset: Object.keys(more).length ? '' : preset ?? '', params: {...Object.fromEntries(C.schema.map(p => [p.id, p.def])), ...found, ...more}};
  };
  // the bands of the EQ: 0 low cut, 1 low shelf, 2 to 5 the numbered ones, 6 high shelf, 7 high cut
  const cut = (freq, slope = 24) => ({0: {on: true, freq, slope}}), bell = (freq, gain, q = .8, more) => ({freq, gain, q, ...more});
  const BUILT = [
    ['Clean and natural', null, 'Small moves that nobody notices, and a careful limiter. A good place to start with a mix that is already right.', [
      ['eq', , {...cut(25), 2: bell(280, -.6, .7), 6: {freq: 11000, gain: .8}}, 'Takes out rumble, opens the top a little'],
      ['compressor', 'Glue for the master', {threshold: -20, ratio: 1.5, makeup: 0}, 'About 1 dB in loud parts'],
      ['maximizer', 'Gentle master', , 'Brings it to the goal, slowly and cleanly']]],
    ['Streaming all-round', 'stream', 'The common chain, in the usual order: balance, glue, warmth, width, loudness. Fits most songs that go to streaming services.', [
      ['eq', 'Gentle master lift', cut(28), 'Fuller lows, less mud, more air'],
      ['compressor', 'Smooth bus glue', {threshold: -22, makeup: 0}, 'Holds the mix together'],
      ['saturation', 'Master warmth', , 'A touch of tape'],
      ['width', 'Gentle master', , 'Mono lows, slightly wider highs'],
      ['maximizer', 'Balanced master', , 'Brings it to the goal']]],
    ['Warm and analog', null, 'Round and thick, like a desk with tubes and tape. For mixes that sound thin, cold or too digital.', [
      ['eq', , {...cut(24, 12), 1: {freq: 95, gain: 1.2}, 5: bell(3400, -.8, .7), 6: {freq: 12000, gain: .6}}, 'Fuller lows, softer upper middle'],
      ['compressor', 'Vari-Mu master', {threshold: -22, makeup: 0, color: .7}, 'Slow, soft leveling with some color'],
      ['saturation', 'Warm tape', {drive: 5, tone: 16000, mix: .75}, 'Tape rounds off the edges'],
      ['width', 'Gentle master', , 'Mono lows, slightly wider highs'],
      ['maximizer', 'Gentle master', , 'Brings it to the goal without an edge']]],
    ['Loud and punchy', 'loud', 'Dense and up front, while drums still hit. For CDs, downloads and DJ sets. Streaming services turn it down.', [
      ['eq', , {...cut(30), 2: bell(260, -1, .8), 5: bell(4200, .8, .7), 6: {freq: 11000, gain: 1}}, 'Makes room below, adds bite'],
      ['multiband', 'Glue in four bands', {amount: .6, output: 2}, 'Evens out each range by itself'],
      ['compressor', 'Smooth bus glue', {threshold: -20, attack: .03, release: .1, makeup: 0}, 'Lets the hits through, then holds on'],
      ['saturation', 'Hard ceiling', {drive: 7, level: -2}, 'Cuts off the highest peaks, so that the limiter has less to do'],
      ['width', 'Wide master', , 'Mono lows, open highs'],
      ['maximizer', 'Punchy master', , 'Loud, with the drums in front']]],
    ['Hip-hop and electronic, big lows', 'loud', 'Heavy, steady lows in the middle, and wide above. For music that lives on kick and bass.', [
      ['eq', , {...cut(25, 24), 1: {freq: 62, gain: 1.5}, 2: bell(320, -1.2, .8), 6: {freq: 10000, gain: 1.2}}, 'Deeper lows, less mud, crisp top'],
      ['multiband', 'Kick and bass apart', , 'Keeps kick and bass steady without touching the rest'],
      ['saturation', 'Tube glow', {drive: 5, tone: 16000, mix: .35}, 'Overtones, so that small speakers show the bass'],
      ['width', 'Modern and wide', , 'Lows in the middle, the rest wide'],
      ['maximizer', 'Electronic, hard and loud', , 'Hard and loud']]],
    ['Pop, bright and wide', 'stream', 'Shine and space, with highs that never sting. For pop, synths and layered voices.', [
      ['eq', , {...cut(30), 2: bell(300, -1, .8), 4: bell(1100, -.5, .7), 6: {freq: 10500, gain: 1.4}}, 'Cleaner low middle, more air'],
      ['multiband', 'Sparkle that never hurts', {threshold1: -34}, 'Lifts the top, and holds it back when it gets sharp'],
      ['compressor', 'Glue for the master', {threshold: -20, makeup: 0}, 'Holds the mix together'],
      ['width', 'Modern and wide', , 'Lows in the middle, the rest wide'],
      ['maximizer', 'Balanced master', , 'Brings it to the goal']]],
    ['Rock and band', null, 'Firm drums and guitars that push together. For bands recorded in a room, and anything with loud guitars.', [
      ['eq', , {...cut(32), 1: {freq: 80, gain: .8}, 2: bell(380, -1.2, .8), 5: bell(3000, .8, .7)}, 'Firmer lows, less boxy, more attack'],
      ['compressor', 'Smooth bus glue', {threshold: -21, ratio: 4, attack: .03, release: .1, makeup: 0}, 'The sound of a bus compressor on a desk'],
      ['saturation', 'Iron preamp', {drive: 5, mix: .6}, 'Weight from a transformer'],
      ['width', 'Wide master', , 'Mono lows, open cymbals'],
      ['maximizer', 'Punchy master', , 'Loud, with the drums in front']]],
    ['Acoustic and open', 'open', 'Keeps quiet parts quiet and loud parts loud. For acoustic, classical, jazz and film music.', [
      ['eq', , {...cut(28, 12), 2: bell(240, -.8, .8), 6: {freq: 12000, gain: 1}}, 'Less boom, a little air'],
      ['compressor', 'Opto vocal', {threshold: -19, ratio: 1.6, knee: 20, makeup: 0, color: .3, mix: .7}, 'Hardly there, only in the loudest parts'],
      ['maximizer', 'Acoustic and open', , 'Only as much limiting as the goal needs']]],
    ['Voice in front', null, 'Brings the middle forward, where the voice is, and softens harsh consonants. For singer-songwriters, and mixes with the voice too low.', [
      ['eq', , {...cut(30), 2: bell(260, -1, .8), 4: bell(2200, 1.3, .7, {place: 'mid'}), 6: {freq: 12000, gain: .6}}, 'Lifts the middle where words are, not the sides'],
      ['multiband', 'Less harsh', {threshold1: -27}, 'Steps in only when the voice gets sharp'],
      ['compressor', 'Opto vocal', {threshold: -17, ratio: 2, makeup: 0, color: .3}, 'Keeps the voice steady'],
      ['width', 'Firm center', , 'Clears the middle for the voice'],
      ['maximizer', 'Balanced master', , 'Brings it to the goal']]],
    ['Ready for vinyl', 'keep', 'What a cutting engineer likes to get: lows in mono, calm highs, and no loudness squeezed in.', [
      ['eq', , {...cut(30), 7: {on: true, freq: 16000, slope: 12}}, 'Nothing below 30 Hz or far above 16 kHz'],
      ['multiband', 'Less harsh', {threshold1: -28}, 'Calms s sounds, which distort on a record'],
      ['width', 'Safe for vinyl', , 'Everything low in the middle'],
      ['maximizer', 'Only catch peaks', {ceiling: -3}, 'Peaks under −3 dB, and nothing louder']]],
    ['Only make it loud', null, 'Just the Maximizer, set to the goal. For a mix that needs nothing else.', [
      ['maximizer', 'Balanced master', , 'Brings it to the goal']]]
  ];

  /* What makes a chain sound the way it does, to tell whether it is still the same one. Two things depend on the song and are left out: how far the Maximizer
     turns it up, and a Gain Stage at the start that only turns the song up or down. */
  const round = v => typeof v === 'number' ? +v.toPrecision(4) : v;
  const plainGain = e => e?.type === 'gain' && e.on !== false && DAW.effects.gain.schema.every(p => p.id === 'gain' || e.params[p.id] === p.def);
  const mark = effects => JSON.stringify((plainGain(effects[0]) ? effects.slice(1) : effects).map(e => {
    if (e.type !== 'eq') return [e.type, e.on !== false, Object.entries(e.params ?? {}).filter(([k]) => e.type !== 'maximizer' || k !== 'gain').sort(([a], [b]) => a < b ? -1 : 1).map(([k, v]) => [k, round(v)])];
    const {isCut, hasGain} = DAW.effects.eq;
    return [e.type, e.on !== false, round(e.gain || 0), e.linear || '', e.bands.filter(b => b.on && (!hasGain(b) || Math.abs(b.gain) > .01 || b.duck > 0)).map(b => [b.type, round(b.freq), isCut(b) ? b.slope : [round(b.gain), round(b.q)], b.place, round(b.duck || 0)])];
  }));

  /* A chain from storage or a file, with only what can be used here, or null. */
  const clean = d => {
    if (typeof d?.name !== 'string' || !d.name.trim() || !Array.isArray(d.effects)) return null;
    const effects = d.effects.slice(0, MOST).filter(e => DAW.effects[e?.type]).flatMap(e => DAW.effects[e.type].update?.(e) ?? [e]).filter(e => e.type === 'eq' ? Array.isArray(e.bands) : e.params && typeof e.params === 'object').map(({id, key, show, ...e}) => structuredClone(e));
    if (!effects.length) return null;
    const last = effects.filter(e => DAW.effects[e.type].last).slice(-1); // one Maximizer, at the end
    return {name: d.name.trim().slice(0, 60), at: Number.isFinite(d.at) ? clamp(d.at, -60, 0) : null, goal: d.goal === 'keep' || DAW.GOALS.some(([id]) => id === d.goal) ? d.goal : null, effects: [...effects.filter(e => !DAW.effects[e.type].last), ...last]};
  };

  class Chains {
    list = []; onchange = () => {};
    constructor() { this.ready = this.read(); }
    /* The ready-made ones. */
    get built() {
      return this.made ??= BUILT.map(([name, goal, text, parts]) => ({name, goal, text, at: AT, effects: parts.map(([type, preset, more]) => make(type, preset, more)), does: parts.map(p => p[3])}));
    }
    find(name) { const same = c => c.name.toLowerCase() === name.trim().toLowerCase(); return this.list.find(same) ?? this.built.find(same); }
    /* The chain that these effects are, if any. */
    match(effects) {
      if (!effects.length) return null;
      const now = mark(effects.map(e => e.toJSON()));
      return [...this.list, ...this.built].find(c => (c.mark ??= mark(c.effects)) === now) ?? null;
    }
    /* Read again before every change: another tab may have saved one too. */
    async read() { const saved = await DAW.files.get(KEY); this.list = (Array.isArray(saved) ? saved : []).map(clean).filter(Boolean); this.onchange(); }
    async write(list) {
      list = list.map(({mark, ...c}) => c).sort((a, b) => a.name.localeCompare(b.name));
      if (await DAW.files.put(KEY, list) === undefined) return false;
      this.list = list; this.onchange();
      return true;
    }
    /* Keeps a chain, in place of one with that name. Resolves false when this browser stores nothing. */
    async save(c) { const it = clean(c); await this.read(); return this.write([...this.list.filter(x => x.name.toLowerCase() !== it.name.toLowerCase()), it]); }
    async remove(name) { await this.read(); return this.write(this.list.filter(c => c.name !== name)); }
    /* A chain as a file, and back. */
    toFile({name, at, goal, effects}) { return JSON.stringify({kind: KIND, version: 1, name, at, goal, effects}, null, 1); }
    fromFile(text) {
      let d = null;
      try { d = JSON.parse(text); } catch { /* not one */ }
      return d?.kind === KIND ? clean(d) : null;
    }
    /* The effects for a song whose bounce is at `lufs`, and by how many decibels it is turned up first. `keep` says that the Maximizer stays as it was saved. */
    fit({at, effects}, lufs, keep) {
      const list = structuredClone(effects), by = at === null || !Number.isFinite(lufs) || !list.some(e => FEELS.has(e.type) || keep && e.type === 'maximizer') ? 0 : Math.round(clamp(at - lufs, -24, 24) * 10) / 10;
      if (Math.abs(by) < .5) return {effects: list, by: 0};
      if (list[0].type === 'gain' && list[0].on !== false) { list[0].params.gain = clamp(list[0].params.gain + by, -36, 36); list[0].preset = ''; }
      else list.unshift(make('gain', undefined, {gain: by}));
      return {effects: list, by};
    }
  }
  Chains.mark = mark;
  DAW.Chains = Chains;
}
