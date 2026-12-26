'use strict';
/* Asks Claude for a mastering chain. It works as for the mix (see mix-writer.js), whose names, reading, words and undo step are used here too: the
   stems are T1, T2 and so on, and M is the chain of the whole song. Claude cannot hear, so it gets every setting, the numbers for the whole song, and how the
   sound of the loudest parts is spread over the frequencies, before and after the chain, for each stem, and for the reference if there is one.
   There are no buses, pans or sends here, and how far the Maximizer turns the song up is worked out by measuring, not by Claude. */
{
  const {clamp} = DAW, KINDS = new Set(['volume', 'eq', 'add', 'set', 'switch', 'move', 'remove']), USEFUL = ['graphic', 'compressor', 'multiband', 'saturation', 'width', 'reverb', 'gain', 'maximizer'];
  const n1 = v => Number.isFinite(v) ? v.toFixed(1) : 'unknown', wide = v => v < -50 ? 'none (mono)' : `${v.toFixed(0)} dB against the middle`, bands = list => list.map(b => Math.round(b)).join(' ');

  /* Measures the song and writes down what there is: a job for `prompt` and `read`, or null when it was stopped. */
  async function look(mastering, ask, {stopped, progress}) {
    const {desk, project} = mastering, board = desk.project, M = DAW.mixWriter, {stems} = mastering, rate = project.mastering.bounce.rate;
    const {before, after, spots} = await mastering.parts(stopped, x => progress(x * .4)), heard = {strips: new Map(), mix: await M.measure(after), asked: new Set(stems.map(c => c.id))}, raw = await M.measure(before);
    if (stopped()) return null;
    if (stems.length) {
      const [from, to] = spots.at(Math.floor(spots.length / 2)), all = {...mastering.data(false)};
      await DAW.renderBuses(all, stems.map(c => ({id: c.id, strips: [c.id]})), async p => { heard.strips.set(p.id, await M.measure(p)); }, {from, to, rate, volume: 1, stopped, progress: x => progress(.4 + x * .3)});
      if (stopped()) return null;
    }
    while (mastering.stale && mastering.run && !stopped()) await new Promise(r => setTimeout(r, 200)); // the numbers for the whole song are on their way
    if (stopped()) return null;
    const {stats} = mastering, volume = 20 * Math.log10(board.volume || 1e-6), {refs, text} = M.describe(board, heard, volume), add = stats?.fixed ? volume : 0, ref = mastering.reference.now, goal = DAW.GOALS.find(([id]) => id === mastering.goal);
    if (!stems.length) for (const r of Object.keys(refs)) if (/^T/.test(r)) delete refs[r];
    const lines = [
      stats ? `The whole song after the chain: ${n1(stats.lufs + add)} LUFS, true peak ${n1(20 * Math.log10(stats.peak + 1e-9) + add)} dB, loudness range ${n1(stats.range)} LU.` : '',
      raw ? `Its loudest parts before the chain: ${n1(raw.lufs)} LUFS there, peaks ${raw.crest.toFixed(0)} dB over the average, sides ${wide(raw.side)}; bands ${bands(raw.bands)}` : '',
      ref?.bands ? `The loudest part of a finished song the musician likes: the whole song is at ${n1(ref.lufs)} LUFS; sides ${ref.side === null ? 'unknown' : wide(ref.side)}; bands ${bands(ref.bands)}` : ''
    ].filter(Boolean).join('\n');
    return {ask, refs, version: mastering.version, project: project.id, stems: stems.length, goal, reference: !!ref?.bands, limiter: !!desk.chain.effects.some(e => e.constructor.last),
      kinds: [...new Set([...USEFUL, ...[desk.chain, ...stems].flatMap(c => c.effects.map(e => e.constructor.type))])].filter(t => t !== 'eq'), context: `${stems.length ? text : text.slice(text.lastIndexOf('\nM "') + 1)}\n\n${lines}`};
  }

  const prompt = j => `You are a mastering engineer working in a digital audio workstation. You cannot hear it, but you get every setting and measurements. The mix is finished${j.stems ? ' and comes as a few stems, which together are the mix' : ' and comes as one stereo file'}. Suggest what its mastering chain needs.
${j.ask ? `\nThe musician asks:\n<request>\n${j.ask}\n</request>\n` : ''}
"bands" are nine levels in decibels against the strongest band of that sound, for 20-60, 60-120, 120-250, 250-500, 500-1000, 1000-2000, 2000-4000, 4000-8000, 8000-16000 Hz. A finished song usually falls slowly and evenly toward the highs.
<song>
${j.context}
</song>

The goal is ${j.goal[1]}: ${j.goal[2]} LUFS for the whole song, with peaks under -1 dB.${j.reference ? ' Use the musician’s finished song as a direction for balance and width, not as something to copy exactly.' : ''}

Mastering is small moves: EQ of 0.5 to 2 dB with a wide Q, one or two dB of compression, nothing that changes the character of the mix. Do only what the numbers or the request give a reason for. A good order is EQ, compression, saturation, width, and the maximizer last. ${j.stems ? 'Work on M first. Change a single stem only when the trouble is in that one, such as muddy lows or a sound that sticks out. ' : ''}Use what is in the chain before adding a second effect of the same kind. ${j.limiter ? '' : 'There is no maximizer yet. Add one on M, unless the request says otherwise. '}Leave its "gain" alone: the DAW measures the whole song and sets that so the goal is reached.

Reply with only one JSON object:
{"title": "2 to 5 words", "summary": "one to three plain sentences for the musician: what the numbers show and what this does", "changes": [ ... ]}
Each change has "on" (${j.stems ? '"M" for the whole song, or a stem such as "T1"' : '"M"'}), "do", what that needs, and "why" (up to 12 plain words). The kinds:
{"on": "M", "do": "eq", "effect": "E1", "bands": {"low cut": {"on": true, "freq": 28, "slope": 24}, "2": {"type": "bell", "freq": 280, "gain": -1, "q": 0.8}}}
{"on": "M", "do": "add", "effect": "compressor", "preset": "Glue for the master", "settings": {"threshold": -16}}   at the end of the chain, but before the maximizer, or "at": its place from 0
{"on": "M", "do": "set", "effect": "E2", "settings": {"threshold": -18}}
{"on": "M", "do": "switch", "effect": "E2", "active": false}
{"on": "M", "do": "move", "effect": "E2", "to": 0}
{"on": "M", "do": "remove", "effect": "E2"}   only when asked to; otherwise switch it off${j.stems ? `
{"on": "T1", "do": "volume", "db": -1}   the trim of a stem, -${DAW.TRIM_MOST} to ${DAW.TRIM_MOST}` : ''}

An EQ has these bands, each at most once: "low cut" and "high cut" (slope 12, 24 or 48), "low shelf" and "high shelf" (gain), and "1" to "4" (type "bell" or "notch"; q 0.1 to 30). freq is 20 to 20000, gain -24 to 24. Give only what changes; other bands stay. "place" can be "both", "left", "right", "mid" or "side". Leave out "effect" to use the first EQ of that chain, or to get a new one at its start.
In the effect "multiband", every setting that ends in a number belongs to that band. A band works from "low" to "high" Hz (20 and 20000 leave an end open); set "on" to "on" for each band you use, and to "none" to take one away. "range" is the most its gain moves: below 0 it turns down, above 0 it turns up. Use ratios up to 2.5 and ranges up to 4, and set thresholds by the measured levels.
The effect "width" has 1 to 4 "bands" beside each other, from the lowest, which meet at "split1", "split2" and "split3" Hz. "width1" to "width4" set how far the sides of a band spread: 0 is mono, 1 leaves them, up to 2. "spread1" to "spread4" add new width, also to a mono sound (0 to 1; 0.3 is clear), and "under" makes everything below that frequency mono. Mono below about 120 Hz is common. On the master stay between 0.7 and 1.4 above that and spread by 0.2 at most.

The other effects and their settings:
${DAW.mixWriter.manual(j.kinds.map(t => DAW.effects[t]).filter(Boolean))}`;

  /* The answer, with only what can be done here. */
  function read(d, j) {
    const list = d?.changes;
    const fit = x => {
      if (!x || !KINDS.has(x.do) || x.do === 'volume' && x.on === 'M') return [];
      const {reacts_to, ...c} = x, C = DAW.effects[c.effect];
      if (c.do === 'add' && c.effect === 'eq' && c.bands) { c.do = 'eq'; delete c.effect; } // a likely slip: a new EQ is asked for as 'eq'
      if (c.do === 'add' && C?.last && (c.on !== 'M' || j.limiter)) return [];
      if (c.do === 'volume') c.db = clamp(+c.db, -DAW.TRIM_MOST, DAW.TRIM_MOST);
      if (c.do === 'eq' && c.bands && typeof c.bands === 'object') c.bands = Object.fromEntries(Object.entries(c.bands).map(([k, b]) => { const {duck, reacts_to, ...rest} = b ?? {}; return [k, rest]; }));
      if (c.settings && typeof c.settings === 'object' && (C?.last || c.do === 'set' && 'ceiling' in c.settings)) { const {gain, ...rest} = c.settings; c.settings = rest; }
      return [c];
    };
    return DAW.mixWriter.read({...d, changes: Array.isArray(list) ? list.flatMap(fit) : list}, j);
  }
  /* Makes the changes picked, as one undo step on the desk. The Maximizer stays last. */
  function apply(mastering, j, picks) {
    const {project: board, chain} = mastering.desk;
    board.changed = () => {}; // once, when the order is right
    let n;
    try {
      n = DAW.mixWriter.apply(board, j, picks, {get: () => 0, set() {}});
      const last = chain.effects.filter(e => e.constructor.last);
      if (last.length && chain.effects.at(-1) !== last.at(-1)) chain.setEffects([...chain.effects.filter(e => !last.includes(e)), ...last]);
    } finally { delete board.changed; }
    board.changed();
    return n;
  }
  const WHY = {not_granted: 'Claude was not allowed for this app.', session_expired: 'You are signed out of Claude. Sign in again and ask once more.', sampling_disabled: 'Claude is not available to apps on this account.', refused: 'Claude declined this request. Try describing it another way.'};
  const why = e => e?.code === 'rate_limited' ? e.reason === 'usage_limit' ? 'You have reached your Claude usage limit. Ask again once it resets.' : 'Claude is busy with other requests from you. Ask again in a few minutes.' : WHY[e?.code] ?? (e?.message === 'mix' || e?.code === 'invalid_json' ? 'Claude’s answer could not be read. Ask again.' : 'The connection to Claude was lost. Ask again.');
  DAW.masterWriter = {look, prompt, read, apply, why};
}
