'use strict';
/* Graphic EQ: ten sliders, an octave apart. The light one beside the big EQ: broad strokes late in a chain, where a sound is only leaned one
   way or another. Its editor is in graphic-view.js.

   `curve` is how the sliders act together:
   - exact: the sound ends up exactly where the sliders are. Neighbors overlap, so how far each filter really goes is worked out (`solve`).
   - punchy: a small move is broad and a big one narrow, so that a push stays on its spot. Neighbors add up a little.
   - broad: wide and soft, and neighbors add up a lot.

   Only filters that do something are in the way of the sound, so a few sliders cost less than one compressor and none cost nothing.
   A filter comes in and goes out at 0 dB, where it changes nothing, so that is not heard. */
{
  const HZ = [31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000], IDS = HZ.map(f => 'g' + Math.floor(f)), WIDE = HZ.map(f => f === 16000 ? .75 : f === 8000 ? 1.05 : 1.2), REACH = 8;
  const QS = {exact: (g, i) => WIDE[i], punchy: g => .6 + Math.abs(g) / 8, broad: () => .55};
  /* The level of the browser's bell filter at a frequency, in decibels. */
  const bell = (f0, db, q, f, rate) => {
    if (!db) return 0;
    const A = 10 ** (db / 40), w0 = 2 * Math.PI * f0 / rate, alpha = Math.sin(w0) / 2 / q, mid = -2 * Math.cos(w0), w = 2 * Math.PI * f / rate, c1 = Math.cos(w), s1 = Math.sin(w), c2 = Math.cos(2 * w), s2 = Math.sin(2 * w);
    const size = (a, b, c) => (a + b * c1 + c * c2) ** 2 + (b * s1 + c * s2) ** 2;
    return 10 * Math.log10(size(1 + alpha * A, mid, 1 - alpha * A) / size(1 + alpha / A, mid, 1 - alpha / A));
  };
  const invert = m => {
    const n = m.length, a = m.map((row, i) => [...row, ...row.map((_, j) => +(i === j))]);
    for (let i = 0; i < n; i++) { // the largest is always on the diagonal, since a filter does most at its own frequency
      const d = a[i][i];
      for (let j = 0; j < 2 * n; j++) a[i][j] /= d;
      for (let k = 0; k < n; k++) if (k !== i) { const x = a[k][i]; for (let j = 0; j < 2 * n; j++) a[k][j] -= x * a[i][j]; }
    }
    return a.map(row => row.slice(n));
  };
  const backs = new Map(); // sample rate -> which filter moves bring one slider's frequency up by a decibel and leave the others
  const back = rate => { if (!backs.has(rate)) backs.set(rate, invert(HZ.map(f => HZ.map((g, j) => bell(g, 6, WIDE[j], f, rate) / 6)))); return backs.get(rate); };

  DAW.registerEffect(class Graphic extends DAW.ParamEffect {
    static type = 'graphic';
    static label = 'Graphic EQ';
    static short = 'Graphic';
    static HZ = HZ;
    static IDS = IDS;
    static schema = [
      {id: 'curve', label: 'Curve', def: 'exact', options: [['exact', 'Exact'], ['punchy', 'Punchy'], ['broad', 'Broad']]},
      {id: 'keep', label: 'Loudness', def: 'off', options: [['off', 'As it comes'], ['on', 'Kept']]},
      ...HZ.map((f, i) => ({id: IDS[i], label: f < 1000 ? `${f} Hz` : `${f / 1000} kHz`, def: 0, min: -12, max: 12, unit: 'dB', bipolar: true, hidden: true})),
      {id: 'amount', label: 'Amount', def: 1, min: 0, max: 2, unit: '%'},
      {id: 'color', label: 'Color', def: 0, min: 0, max: 1, unit: '%'},
      {id: 'output', label: 'Output', def: 0, min: -12, max: 12, unit: 'dB', bipolar: true}
    ];
    static presets = [
      ['Flat', {}],
      ['Smile', {g31: 4, g63: 5, g125: 2.5, g500: -2, g1000: -2.5, g2000: -1, g4000: 1.5, g8000: 4, g16000: 5}],
      ['Less mud', {g125: -1, g250: -4, g500: -2}],
      ['Less boxy', {curve: 'punchy', g250: -2, g500: -5, g1000: -1.5}],
      ['Voice up front', {g31: -9, g63: -5, g250: -2, g2000: 2.5, g4000: 3, g8000: 1.5}],
      ['Kick and snap', {curve: 'punchy', g63: 6, g250: -4, g500: -3, g4000: 5}],
      ['Snare crack', {curve: 'punchy', g31: -8, g63: -4, g250: 3, g500: -3, g4000: 5, g8000: 2}],
      ['Bass on small speakers', {g31: -4, g63: 1, g125: 3, g250: 1.5, g1000: 3, g2000: 1.5, color: .4}],
      ['Guitars make room', {g31: -8, g63: -5, g250: -1.5, g2000: -2.5, g4000: -1}],
      ['Warm', {curve: 'broad', g125: 1.5, g250: 1, g4000: -1, g8000: -1.5, color: .5}],
      ['Air', {curve: 'broad', g8000: 1, g16000: 3.5}],
      ['Take off the edge', {g2000: -1.5, g4000: -3, g8000: -1.5}],
      ['Clean up a reverb', {g31: -12, g63: -10, g125: -6, g250: -3, g8000: -3, g16000: -6}],
      ['Finish a mix', {curve: 'broad', keep: 'on', g63: .8, g250: -.7, g8000: .7, g16000: 1.2, color: .15}]
    ];
    constructor(ctx) {
      super(ctx);
      const gain = v => { const g = ctx.createGain(); g.gain.value = g.gain.aimed = v; return g; };
      this.filters = HZ.map((f, i) => { const b = ctx.createBiquadFilter(); b.type = 'peaking'; b.frequency.value = Math.min(f, ctx.sampleRate * .45); b.gain.value = b.gain.aimed = 0; b.Q.value = b.Q.aimed = WIDE[i]; return b; });
      // color: a curve that bends more the further the sound is driven into it
      this.drive = gain(1 / REACH); this.shaper = ctx.createWaveShaper(); this.block = ctx.createBiquadFilter();
      this.block.type = 'highpass'; this.block.frequency.value = 6; // an uneven curve pushes the wave off center
      this.undo = gain(1); this.level = gain(1); this.clean = gain(1); this.bent = gain(0);
      this.drive.connect(this.shaper).connect(this.block).connect(this.undo).connect(this.bent).connect(this.level);
      this.clean.connect(this.level).connect(this.wet);
      this.links = []; this.has = ''; // what is in the way of the sound now
      this.look = this.glass({fftSize: 4096, smoothingTimeConstant: .75}, () => [this.output]);
      this.came = this.glass({fftSize: 4096, smoothingTimeConstant: .75}, () => [this.input]);
      this.apply();
    }
    get asked() { const p = this.params; return IDS.map(id => p[id] * p.amount); } // decibels at each slider's frequency
    get active() { const p = this.params; return this.on && (p.output !== 0 || p.color > 0 || this.asked.some(v => Math.abs(v) > .01)); }
    get tail() { return .4; }
    get heft() { return this.has.length; } // for Load: every filter costs the same
    uses() { return true; } // the sliders can all be automated, though they have no knobs
    /* What each filter has to do, in decibels. */
    solve(asked = this.asked) {
      if (this.params.curve !== 'exact') return asked;
      const {sampleRate} = this.ctx, m = back(sampleRate);
      let g = asked.map(() => 0);
      if (asked.some(v => v)) for (let n = 0; n < 3; n++) {
        const off = HZ.map((f, i) => asked[i] - g.reduce((sum, v, j) => sum + bell(HZ[j], v, WIDE[j], f, sampleRate), 0));
        g = g.map((v, i) => v + m[i].reduce((sum, x, j) => sum + x * off[j], 0));
      }
      return g.map(v => Math.abs(v) < .08 ? 0 : v);
    }
    /* The level at a frequency, in decibels, without `level`. */
    answer() { const g = this.solve(), q = g.map(QS[this.params.curve]), {sampleRate} = this.ctx; return f => g.reduce((sum, v, i) => sum + bell(HZ[i], v, q[i], f, sampleRate), 0); }
    /* By how much Loudness turns everything, so that music with an even spectrum stays as loud. Decibels. */
    get evened() {
      if (this.params.keep !== 'on') return 0;
      const db = this.answer();
      let sum = 0, n = 0;
      for (let f = 50; f < 12000; f *= 1.26, n++) sum += 10 ** (db(f) / 10);
      return -10 * Math.log10(sum / n);
    }
    settle() { if (this.links) this.thread(); super.settle(); }
    apply() {
      if (!this.links) return; // still being made
      const p = this.params, g = this.solve(), d = .08 + 1.4 * p.color;
      this.thread(g);
      g.forEach((v, i) => { const {gain, Q} = this.filters[i]; if (gain.aimed !== v) this.aim(gain, v); const q = QS[p.curve](v, i); if (Q.aimed !== q) this.aim(Q, q); });
      this.aim(this.drive.gain, d / REACH); this.aim(this.undo.gain, 1 / d);
      this.aim(this.clean.gain, p.color > 0 ? 0 : 1); this.aim(this.bent.gain, p.color > 0 ? 1 : 0);
      this.aim(this.level.gain, 10 ** ((p.output + this.evened) / 20));
    }
    /* Lets the sound through the filters that are needed. One that is no longer needed stays until its gain has come down. */
    thread(g = this.solve()) {
      const {moved, ctx} = this, all = !!moved && ['amount', 'curve', ...IDS].some(id => moved.has(id)), late = g.map((v, i) => !!v || all || Math.abs(this.filters[i].gain.value) > .01 && this.has.includes(i));
      const wants = this.params.color > 0 || !!moved?.has('color'), color = wants || this.has.includes('c') && this.bent.gain.value > .001, has = late.map((on, i) => on ? i : '').join('') + (color ? 'c' : '');
      if (color && !wants || late.some((on, i) => on && !g[i] && !all)) { DAW.forget(this.later); this.later = DAW.after(ctx, .2, () => { this.later = null; this.thread(); }); }
      if (has === this.has && this.links.length) return;
      this.has = has;
      if (color && !this.shaper.curve) this.shaper.curve = Graphic.bend ??= Float32Array.from({length: 32769}, (_, i) => { const x = (i / 16384 - 1) * REACH, y = x / Math.sqrt(1 + (.4 * x) ** 2); return y + .15 * y * y; });
      const links = [];
      let from = this.body;
      this.filters.forEach((f, i) => { if (late[i]) { links.push([from, f]); from = f; } });
      links.push([from, this.clean]);
      if (color) links.push([from, this.drive]);
      const same = ([a, b], list) => list.some(([x, y]) => x === a && y === b);
      for (const l of this.links) if (!same(l, links)) l[0].disconnect(l[1]);
      for (const l of links) if (!same(l, this.links)) l[0].connect(l[1]);
      this.links = links;
    }
    dispose() { super.dispose(); DAW.forget(this.later); }
  });
}
