'use strict';
/* Listens to a sound while it plays, as a loudness meter does. Every `read()` takes in what has come since the last, and between two reads it costs next to nothing.
   Only whoever shows a meter makes one, and lets go of it with `close()`. */
{
  const LONG = 16384, HOP = .1; // the most samples one read can go back, and the step in which loudness is kept
  DAW.Ear = class {
    constructor(ctx, from) {
      const all = ctx.createGain(), [[b0, b1, b2, a1, a2], [c0, c1, c2, d1, d2]] = DAW.weighting(ctx.sampleRate), split = node => { const s = ctx.createChannelSplitter(2); node.connect(s); return [0, 1].map(c => { const a = ctx.createAnalyser(); a.fftSize = LONG; s.connect(a, c); return a; }); };
      all.channelCount = 2; all.channelCountMode = 'explicit';
      const heard = all.connect(ctx.createIIRFilter([b0, b1, b2], [1, a1, a2])).connect(ctx.createIIRFilter([c0, c1, c2], [1, d1, d2]));
      Object.assign(this, {ctx, from, all, plain: split(all), weighted: split(heard), waves: [0, 1, 2, 3].map(() => new Float32Array(LONG)), at: ctx.currentTime});
      from.connect(all);
      this.clear();
    }
    clear() { this.hops = []; this.sum = this.n = 0; this.fresh = 0; }
    /* Takes in what is new: {n, power, peak: [l, r], left, right}, where the new samples are the last `n` of `left` and `right`. */
    read() {
      const {ctx, waves: [l, r, kl, kr]} = this, t = ctx.currentTime, n = Math.min(LONG, Math.round((t - this.at) * ctx.sampleRate)), hop = Math.round(HOP * ctx.sampleRate);
      this.at = t;
      this.plain.forEach((a, c) => a.getFloatTimeDomainData(c ? r : l));
      if (n) this.weighted.forEach((a, c) => a.getFloatTimeDomainData(c ? kr : kl));
      let power = 0, a = 0, b = 0;
      for (let i = LONG - n; i < LONG; i++) {
        const x = kl[i] ** 2 + kr[i] ** 2;
        power += x; this.sum += x;
        if (++this.n === hop) { this.hops.push(this.sum / hop); this.sum = this.n = 0; if (this.hops.length > 1200) this.hops.splice(0, 600); }
        const u = Math.abs(l[i]), v = Math.abs(r[i]); if (u > a) a = u; if (v > b) b = v;
      }
      return {n, power: n ? power / n : 0, peak: [a, b], left: l, right: r};
    }
    /* The loudness of the last `seconds`, in LUFS. */
    loudness(seconds = 3) { const list = this.hops.slice(-Math.round(seconds / HOP)); return list.length ? DAW.lufs(list.reduce((s, p) => s + p, 0) / list.length) : -Infinity; }
    close() { this.from.disconnect(this.all); }
  };
}
