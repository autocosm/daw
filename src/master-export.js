'use strict';
/* The Export window of Mastering. The file is made from the same sound as the numbers on the meters: the song as it comes to the Maximizer, then the Maximizer over it, then the master volume.
   For another sample rate the song is changed before the Maximizer, so that no peak comes out over the ceiling. */
{
  const breathe = () => new Promise(r => { const m = new MessageChannel(); m.port1.onmessage = () => { m.port1.close(); r(); }; m.port2.postMessage(0); });
  const minus = (v, n = 1) => (Math.abs(v) < .05 ? 0 : v).toFixed(n).replace('-', '−'), dB = x => 20 * Math.log10(x + 1e-9);
  class Stopped extends Error {}

  /* A sound at another sample rate, by a filter that keeps all up to 20 kHz. */
  DAW.resample = async (d, from, to, stopped = () => false) => {
    if (from === to) return d;
    const HALF = 48, STEPS = 512, k = Math.min(1, to / from), wide = Math.ceil(HALF / k), n = Math.round(d.length * to / from), out = new Float32Array(n), size = wide * 2, table = new Float32Array((STEPS + 1) * size), cut = k * .5 * (to < from ? .955 : .97) * 2;
    const bessel = x => { let s = 1, t = 1; for (let i = 1; i < 30; i++) { t *= (x / 2 / i) ** 2; s += t; } return s; }, B = 9, top = bessel(B);
    for (let p = 0; p <= STEPS; p++) {
      let sum = 0;
      for (let i = 0; i < size; i++) { const x = i - wide + 1 - p / STEPS, u = x / wide; sum += table[p * size + i] = Math.abs(u) >= 1 ? 0 : (x ? Math.sin(Math.PI * x * cut) / (Math.PI * x) : cut) * bessel(B * Math.sqrt(1 - u * u)) / top; }
      for (let i = 0; i < size; i++) table[p * size + i] /= sum;
    }
    const step = from / to;
    for (let i = 0; i < n; i++) {
      const t = i * step, at = Math.floor(t), f = (t - at) * STEPS, p = Math.floor(f), w = f - p, a = p * size, b = a + size, first = at - wide + 1;
      let s = 0;
      for (let j = Math.max(0, -first), e = Math.min(size, d.length - first); j < e; j++) s += d[first + j] * (table[a + j] + w * (table[b + j] - table[a + j]));
      out[i] = s;
      if (!(i & 32767)) { await breathe(); if (stopped()) return null; }
    }
    return out;
  };

  DAW.masterExporter = ({mastering, project, say, remember}) => {
    const {h} = DAW, $ = id => document.getElementById(id), box = $('master-out'), set = {format: 'wav', bits: 24, kbps: 320, rate: 44100, ...remember()};
    let run = null, named = null;
    const pick = (id, label, options) => DAW.choice({id, label, group: 'Export', options}, () => set[id], v => { set[id] = v; remember(set); draw(); });
    const rows = {
      format: pick('format', 'Format', [['wav', 'WAV'], ['mp3', 'MP3']]), bits: pick('bits', 'Quality', [[16, '16-bit'], [24, '24-bit'], [32, '32-bit float']]),
      kbps: pick('kbps', 'Quality', [[128, '128 kbps'], [192, '192'], [256, '256'], [320, '320']]), rate: pick('rate', 'Sample rate', [[44100, '44.1 kHz'], [48000, '48 kHz']])
    }, about = h('p', {id: 'master-about'});
    $('master-options').append(...Object.values(rows), about);
    const tell = (...kids) => $('master-note').replaceChildren(...kids);
    function draw() {
      const mp3 = set.format === 'mp3';
      rows.bits.hidden = mp3; rows.kbps.hidden = !mp3;
      for (const r of Object.values(rows)) r.sync();
      $('master-options').disabled = $('master-go').hidden = !!run;
      $('master-bar').hidden = !run; $('master-close').textContent = run ? 'Stop' : 'Close';
      const {stats, stale} = mastering, soloed = mastering.stems.some(c => c.strip.solo), quiet = mastering.stems.filter(c => c.strip.mute).map(c => c.name), add = stats?.fixed ? dB(mastering.desk.project.volume) : 0;
      about.textContent = [stats && !stale ? `The master is at ${minus(stats.lufs + add)} LUFS with peaks at ${minus(dB(stats.peak) + add)} dB.` : 'The whole song with your mastering chain.',
        !mastering.tail && stats && dB(stats.peak) + add > .05 && (mp3 || set.bits !== 32) ? 'Peaks over the limit will distort. Add the Maximizer first, or choose 32-bit float.' : '',
        project.mastering.back ? `The earlier ${project.mastering.bounce.stems ? 'stems are' : 'bounce is'} playing, so the file is made from ${project.mastering.bounce.stems ? 'them' : 'it'}.` : '', mastering.tail?.on ? '' : 'There is no Maximizer at work, so it stays as loud as it is.', soloed ? 'Solo is only for listening, so every stem is in the file.' : '', quiet.length ? `${new Intl.ListFormat('en').format(quiet)} ${quiet.length === 1 ? 'is' : 'are'} muted and left out.` : ''].filter(Boolean).slice(0, 3).join(' ');
    }
    async function go() {
      const me = run = {}, stopped = () => run !== me, bar = $('master-bar'), mp3 = set.format === 'mp3', file = DAW.fileName($('master-name').value, 'Master'), check = x => { if (stopped() || x === null || x === false) throw new Stopped(); return x; };
      mastering.desk.transport.pause();
      bar.value = 0; tell('Preparing…'); draw();
      const tick = setInterval(() => { if (mastering.making) bar.value = mastering.making.part * .6; }, 200);
      try {
        const place = await DAW.desktop.canSave();
        check();
        tell('Playing the song through the chain…');
        const {mix} = check(await mastering.source({stopped, rush: true})), {tail} = mastering;
        clearInterval(tick); bar.value = .6;
        let from = mix;
        if (set.rate !== mix.rate) { tell('Changing the sample rate…'); from = {left: check(await DAW.resample(mix.left, mix.rate, set.rate, stopped)), right: check(await DAW.resample(mix.right, mix.rate, set.rate, stopped)), rate: set.rate}; bar.value = .7; }
        tell(tail?.on ? 'Limiting…' : 'Finishing…');
        const n = from.left.length, out = {left: new Float32Array(n), right: new Float32Array(n), rate: set.rate};
        let most = 0;
        check(await mastering.finish(from, (l, r, at, taken) => { out.left.set(l, at); out.right.set(r, at); for (const v of taken) if (v > most) most = v; }, {stopped, progress: x => { bar.value = .7 + x * .12; }}));
        // what a peak between samples may still be over by is taken off the whole, less than anybody hears
        const roof = tail?.on ? 10 ** (tail.params.ceiling / 20) * (typeof mastering.level === 'number' ? mastering.level : 1) : Infinity;
        const survey = async () => { const s = new DAW.Survey(set.rate); for (let i = 0; i < n; i += 65536) { s.add(out.left.subarray(i, i + 65536), out.right.subarray(i, i + 65536)); await breathe(); check(); } return s.end(); };
        let got = await survey();
        if (got.peak > roof) { const k = roof / got.peak; for (const d of [out.left, out.right]) for (let i = 0; i < n; i++) d[i] *= k; got = {...got, peak: roof, lufs: got.lufs + dB(k)}; }
        if (!(got.peak > 0)) throw new Error('The master is silent, so there is nothing to export. Check for muted stems.');
        bar.value = .86;
        tell(mp3 ? 'Making the MP3…' : 'Making the WAV…');
        await new Promise(r => setTimeout(r, 30));
        const data = mp3 ? await DAW.writeMp3(out, set.kbps, 1, x => { bar.value = .86 + x * .13; }, stopped) : DAW.writeWav(out, set.bits);
        check(); bar.value = 1; tell('Saving…');
        const saved = await DAW.desktop.save(`${file}.${set.format}`, data, place);
        if (stopped()) return;
        const [, name, aim] = DAW.GOALS.find(([id]) => id === mastering.goal), off = got.lufs - aim, over = dB(got.peak) > .05 && (mp3 || set.bits !== 32);
        me.done = {lufs: got.lufs, peak: dB(got.peak)};
        tell(h('b', {}, saved.text), ` Its loudness is ${minus(got.lufs)} LUFS${Math.abs(off) < .15 ? `, right on ${name}` : `, ${Math.abs(off).toFixed(1)} LU ${off > 0 ? 'over' : 'under'} ${name}`}, and its peak ${minus(dB(got.peak))} dB.${tail?.on ? ` The limiter took up to ${(-dB(1 - Math.min(.9999, most))).toFixed(1)} dB off the peaks.` : ''}${over ? ' That is over the limit, so the loudest moments are distorted.' : ''}`,
          ...saved.show ? [h('button', {type: 'button', onclick: () => saved.show().catch(() => {})}, 'Show in folder')] : []);
      } catch (e) { if (!(e instanceof Stopped) && !stopped()) { console.error(e); tell(h('b', {}, 'The master was not exported. '), e.message || 'Something went wrong while saving.'); } }
      finally { clearInterval(tick); if (run === me) { run = null; draw(); } }
    }
    const stop = () => { run = null; tell('Stopped. No file was made.'); draw(); };
    $('master-form').addEventListener('submit', e => { e.preventDefault(); if (!run) go(); });
    $('master-close').onclick = () => { if (run) stop(); else box.close(); };
    box.addEventListener('cancel', e => { if (run) { e.preventDefault(); stop(); } });
    return () => {
      const name = project.name === DAW.Project.UNNAMED ? 'Master' : `${project.name} master`;
      if (!remember()) set.rate = project.mastering.bounce.rate === 48000 ? 48000 : 44100;
      if (named !== name || !$('master-name').value) $('master-name').value = named = name;
      tell(); draw(); box.showModal();
    };
  };
}
