'use strict';
/* What De-Bleed learns before it can work: how the other microphone's sound arrives in this one.

   Both sounds are recorded beforehand (see `learn` in debleed.js). This finds the filter that makes the bleed out of the other microphone's sound, with every delay and every reflection in it. It is the one that leaves the least when its
   result is taken away, over the moments in which only the bleed is heard. Those moments are found first by how loud the two are beside each other, and then again by what is left: a moment with much left has
   something of its own in it, and counts for less. It also measures how loud the bleed is at every frequency before and after, which debleed-core.js needs for what a filter cannot take away.

   The least is found with correlations: they say what the filter must be for a steady sound, and what is still left after that is corrected in a few more rounds. */
{
  const FIRST = 25, STEPS = 6, BANDS = 60, EARLY = .02, B = 2048, MOST = 180; // bands as in debleed-core.js; seconds that the bleed may come before the other sound; samples that are judged together; pieces it learns from
  const breathe = () => new Promise(r => { const m = new MessageChannel(); m.port1.onmessage = () => { m.port1.close(); r(); }; m.port2.postMessage(0); }), db = p => 10 * Math.log10(Math.max(p, 1e-12));
  const alike = ([l, r]) => { let top = 0, far = 0; for (let i = 0; i < l.length; i++) { const a = Math.abs(l[i]), d = Math.abs(l[i] - r[i]); if (a > top) top = a; if (d > far) far = d; } return far <= top * 1e-4; };
  class Stopped extends Error {}

  /* The spectra of one or two sounds that lie in the real and the imaginary part: calls fn(k, ar, ai, br, bi) for every frequency. `DAW.fft` gives the mirror image, so the signs are turned here. */
  const apart = (re, im, fn) => { const n = re.length; for (let k = 0; k <= n / 2; k++) { const m = n - k & n - 1; fn(k, (re[k] + re[m]) / 2, (im[m] - im[k]) / 2, (im[k] + im[m]) / 2, (re[k] - re[m]) / 2); } };

  /* `own` and `other` are [left, right], equally long. Resolves what is learned, or null when the other microphone is silent. */
  const learn = async ({own, other, rate}, {progress = () => {}, stopped = () => false} = {}) => {
    const pre = Math.round(EARLY * rate), taps = 8192 * (rate > 64000 ? 2 : 1), N = taps * 2, half = taps, len = own[0].length;
    const xs = alike(own) ? [own[0]] : own, rs = alike(other) ? [other[0]] : other, X = xs.length, R = rs.length;
    let last = performance.now();
    const rest = async part => { progress(part); if (performance.now() - last > 30) { await breathe(); last = performance.now(); } if (stopped()) throw new Stopped(); };

    // ---------- how loud both are, moment by moment. From here on this sound stands `pre` later than it is, so that a filter can reach back. High frequencies count for more than their level, since the low ones are much louder in most sounds
    const count = Math.floor(len / B), Ex = new Float64Array(count), Er = new Float64Array(count);
    for (const [list, E, shift] of [[xs, Ex, pre], [rs, Er, pre]]) for (const d of list) for (let b = 0; b < count; b++) { let s = 0; for (let i = Math.max(1, b * B - shift), z = (b + 1) * B - shift; i < z; i++) { const v = d[i] - .9 * d[i - 1]; s += v * v; } E[b] += s / list.length; }
    const top = Math.max(...Er);
    if (!(top > B * 1e-10)) return null;
    const live = [...Er.keys()].filter(b => Er[b] > top * 1e-5 && Er[b] > B * 1e-11 && Ex[b] > B * 1e-13);
    if (live.length < 12) return null;
    const ratios = live.map(b => Ex[b] / Er[b]).sort((a, b) => a - b), base = ratios[Math.floor(ratios.length * .1)]; // how loud the bleed is beside the other microphone when nothing else is there
    const only = b => Er[b] > top * 1e-5 && Ex[b] > B * 1e-13 && Ex[b] < Er[b] * base * 2.5;
    await rest(.02);

    const ROUNDS = 14;
    // ---------- pieces of `taps` samples, the most telling ones first
    const blocks = taps / B, w = new Float64Array(count), keep = new Float64Array(count), P = Math.floor(count / blocks), mid = live.reduce((s, b) => s + Er[b], 0) / live.length * base;
    // the other microphone's sound goes on counting for as long as the filter is, or a moment after a hit would count a thousand times as much as the hit
    const around = (E, back) => E.map((_, b) => { let m = 0; for (let k = Math.max(0, b - back); k <= Math.min(count - 1, b + 1); k++) m = Math.max(m, E[k]); return m; }), long = around(Er, blocks + 1);
    const weigh = list => { const left = around(list, 2); for (let b = 0; b < count; b++) w[b] = Er[b] > top * 1e-6 ? B / (left[b] + .01 * base * long[b] + 1e-4 * mid) : 0; guard(list); };
    /* Where this microphone has a sound of its own, that sound is in the other one too, and the filter should make as little of it as it can: `keep` weighs that. It is kept so low that it only matters where the bleed leaves a choice. */
    const guard = left => {
      let much = 0, all = 0;
      for (let b = 0; b < count; b++) { keep[b] = left[b] > 8 * base * long[b] && Er[b] > top * 1e-6 ? 1 / long[b] : 0; much += keep[b] * Er[b]; all += w[b] * Er[b]; }
      const k = much ? (R > 1 ? .02 : .008) * all / much : 0;
      for (let b = 0; b < count; b++) keep[b] *= k;
    };
    weigh(Ex.map((x, b) => Math.max(x - 1.2 * base * Er[b], .05 * base * Er[b]) * (only(b) ? 1 : 10)));
    const pieces = Array.from({length: P}, (_, p) => { let s = 0; for (let b = p * blocks; b < (p + 1) * blocks; b++) s += w[b] * Er[b]; return [p, s]; }).filter(x => x[1] > 0).sort((a, b) => b[1] - a[1]).slice(0, MOST).map(x => x[0]).sort((a, b) => a - b);
    if (!pieces.length) return null;
    const re = new Float32Array(N), im = new Float32Array(N), specs = [];
    for (const [i, p] of pieces.entries()) { // the other sound's spectra are needed again in every round
      const a = (p - 1) * taps, s = Array.from({length: R}, () => [new Float32Array(half + 1), new Float32Array(half + 1)]);
      for (let k = 0; k < N; k++) { re[k] = rs[0][a + k] ?? 0; im[k] = R > 1 ? rs[1][a + k] ?? 0 : 0; }
      DAW.fft(re, im); apart(re, im, (k, ar, ai, br, bi) => { s[0][0][k] = ar; s[0][1][k] = ai; if (R > 1) { s[1][0][k] = br; s[1][1][k] = bi; } });
      specs.push(s);
      await rest(.02 + .08 * i / pieces.length);
    }
    const spec = () => [new Float64Array(half + 1), new Float64Array(half + 1)], filters = Array.from({length: X}, () => Array.from({length: R}, () => new Float64Array(taps))), Left = Ex.slice();
    /* From a spectrum to a sound. */
    const back = ([a, b]) => { for (let k = 0; k <= half; k++) { const m = N - k & N - 1; re[k] = re[m] = a[k] / N; im[k] = b[k] / N; if (m !== k) im[m] = -im[k]; } DAW.fft(re, im); return re; };
    const forth = d => { re.fill(0); im.fill(0); for (let i = 0; i < d.length; i++) re[i] = d[i]; DAW.fft(re, im); const s = spec(); for (let k = 0; k <= half; k++) { s[0][k] = re[k]; s[1][k] = -im[k]; } return s; };
    /* One round over all pieces with some filters: what they make out of the other sound, or with `whole` what is left of this one without that. Returns how it goes together with the other sound (`cross`), and
       with `both` also how that one goes together with itself (`auto`). */
    let done = 0;
    const round = async (use, whole, both = false, each) => {
      const plain = !use, H = use?.map(list => list.map(forth)), cross = filters.map(list => list.map(spec)), auto = both && Array.from({length: R}, () => Array.from({length: R}, spec)), e = Array.from({length: X}, () => new Float32Array(taps)), made = e.map(d => d.slice());
      for (const [i, p] of pieces.entries()) {
        const a = p * taps, S = specs[i];
        if (!plain) {
          re.fill(0); im.fill(0);
          for (let k = 0; k <= half; k++) {
            const m = N - k & N - 1, y = [0, 0, 0, 0];
            for (let t = 0; t < X; t++) for (let j = 0; j < R; j++) { const [hr, hi] = H[t][j], c = hr[k], s = hi[k], u = S[j][0][k], v = S[j][1][k]; y[t * 2] += c * u - s * v; y[t * 2 + 1] += c * v + s * u; }
            const [a, b, c, d] = y; // the two results are the real and the imaginary part of one transform
            re[k] = (a - d) / N; im[k] = (b + c) / N; if (m !== k) { re[m] = (a + d) / N; im[m] = (c - b) / N; }
          }
          DAW.fft(re, im);
        }
        for (let t = 0; t < X; t++) { const y = t ? im : re, x = xs[t], to = e[t]; if (!plain) made[t].set(y.subarray(taps, N)); for (let k = 0; k < taps; k++) to[k] = whole ? (x[a + k - pre] ?? 0) - (plain ? 0 : y[taps + k]) : y[taps + k]; }
        if (whole) for (let b = 0; b < blocks; b++) { let s = 0; for (const d of e) for (let k = b * B + 1; k < (b + 1) * B; k++) { const v = d[k] - .9 * d[k - 1]; s += v * v; } Left[p * blocks + b] = s / X; }
        each?.(p, e);
        const g = (k, w) => { const at = (a + k) / B, b = Math.floor(at), u = at - b, near = Math.min(w[b], w[u < .5 ? b - 1 : b + 1] ?? w[b]), v = Math.abs(u - .5) * 2; return near * v + w[b] * (1 - v); }; // it goes from one to the next without a step, and is low as early as it can
        re.fill(0); im.fill(0);
        for (let k = 0; k < taps; k++) {
          const v = g(k, w), c = g(k, keep), of = t => whole ? e[t][k] * v - (plain ? 0 : made[t][k]) * c : e[t][k] * (v + c);
          re[taps + k] = of(0); if (X > 1) im[taps + k] = of(1);
        }
        const add = ([cr, ci], [r, i], k, ar, ai) => { cr[k] += r[k] * ar + i[k] * ai; ci[k] += r[k] * ai - i[k] * ar; };
        DAW.fft(re, im); apart(re, im, (k, ar, ai, br, bi) => { for (let j = 0; j < R; j++) { add(cross[0][j], S[j], k, ar, ai); if (X > 1) add(cross[1][j], S[j], k, br, bi); } });
        if (auto) {
          re.fill(0); im.fill(0); // softly cut out, so that no frequency comes out below nothing
          for (let k = 0; k < taps; k++) { const v = Math.sqrt(2.67 * (g(k, w) + g(k, keep))) * (.5 - .5 * Math.cos(2 * Math.PI * (k + .5) / taps)); re[k] = (rs[0][a + k] ?? 0) * v; if (R > 1) im[k] = (rs[1][a + k] ?? 0) * v; }
          DAW.fft(re, im); apart(re, im, (k, ar, ai, br, bi) => { const mine = [[ar, ai], [br, bi]]; for (let i = 0; i < R; i++) for (let j = 0; j < R; j++) { const [r, s] = mine[j]; auto[i][j][0][k] += r * mine[i][0] + s * mine[i][1]; auto[i][j][1][k] += r * mine[i][1] - s * mine[i][0]; } });
        }
        await rest(.1 + .85 * (done + i / pieces.length) / ROUNDS);
      }
      done++;
      return {cross: cross.map(list => list.map(s => Float64Array.from(back(s).subarray(0, taps)))), auto: auto && auto.map(list => list.map(s => Float64Array.from(back(s).subarray(0, taps))))};
    };
    /* For a steady sound with these correlations, solves for the filter that explains `goal` best. By conjugate gradients. */
    let toep = null, tame = null, ridge = 0;
    const steady = auto => {
      ridge = 0; for (let j = 0; j < R; j++) ridge = Math.max(ridge, auto[j][j][0]);
      ridge = Math.max(ridge * 1e-7, 30 / base);
      toep = auto.map((list, i) => list.map((q, j) => { const d = new Float64Array(N), other = auto[j][i]; for (let k = 0; k < taps; k++) d[k ? N - k : 0] = q[k]; for (let k = 1; k < taps; k++) d[k] = other[k]; return forth(d); }));
      tame = auto.map((list, j) => { const d = new Float64Array(N), q = list[j]; for (let k = 0; k < taps; k++) { const u = 1 - k / taps; d[k] = q[k] * u; if (k) d[N - k] = q[k] * u; } return Float64Array.from(forth(d)[0], v => 1 / (Math.max(0, v) + ridge)); });
    };
    const solve = goal => {
      const dot = (a, b) => { let s = 0; for (let j = 0; j < R; j++) for (let i = 0; i < taps; i++) s += a[j][i] * b[j][i]; return s; }, cut = s => Float64Array.from(back(s).subarray(0, taps));
      const times = v => { const V = v.map(forth); return v.map((own, i) => { const s = spec(); for (let j = 0; j < R; j++) { const [a, b] = toep[i][j], [c, d] = V[j]; for (let k = 0; k <= half; k++) { s[0][k] += a[k] * c[k] - b[k] * d[k]; s[1][k] += a[k] * d[k] + b[k] * c[k]; } } const y = cut(s); for (let k = 0; k < taps; k++) y[k] += ridge * own[k]; return y; }); };
      const ease = v => v.map((d, j) => { const s = forth(d); for (let k = 0; k <= half; k++) { s[0][k] *= tame[j][k]; s[1][k] *= tame[j][k]; } return cut(s); });
      const x = goal.map(() => new Float64Array(taps)), r = goal.map(d => d.slice());
      let z = ease(r), p = z.map(d => d.slice()), rz = dot(r, z);
      const goalOf = rz * 1e-7;
      for (let i = 0; i < 60 && rz > goalOf && rz > 0; i++) {
        const q = times(p), a = rz / dot(p, q);
        if (!(a > 0) || !Number.isFinite(a)) break;
        for (let j = 0; j < R; j++) for (let k = 0; k < taps; k++) { x[j][k] += a * p[j][k]; r[j][k] -= a * q[j][k]; }
        z = ease(r); const next = dot(r, z), b = next / rz; rz = next;
        for (let j = 0; j < R; j++) for (let k = 0; k < taps; k++) p[j][k] = z[j][k] + b * p[j][k];
      }
      return x;
    };
    /* What is best for a steady sound is only nearly right for a real one, so it goes there in steps: each looks at what is really left. */
    const better = async steps => {
      const {cross, auto} = await round(done ? filters : null, true, true), sum = (a, b) => a.reduce((s, d, j) => { for (let k = 0; k < taps; k++) s += d[k] * b[j][k]; return s; }, 0);
      steady(auto);
      const r = cross.map((goal, t) => goal.map((d, j) => d.map((v, k) => v - ridge * filters[t][j][k])));
      let z = r.map(solve), p = z.map(l => l.map(d => d.slice())), rz = r.map((l, t) => sum(l, z[t]));
      for (let i = 0; i < steps; i++) {
        const {cross: q} = await round(p, false);
        r.forEach((l, t) => {
          let pq = 0; l.forEach((_, j) => { const a = q[t][j], b = p[t][j]; for (let k = 0; k < taps; k++) { a[k] += ridge * b[k]; pq += a[k] * b[k]; } });
          const a = pq > 0 ? rz[t] / pq : 0;
          l.forEach((d, j) => { const f = filters[t][j]; for (let k = 0; k < taps; k++) { f[k] += a * p[t][j][k]; d[k] -= a * q[t][j][k]; } });
          if (i === steps - 1) return;
          const now = solve(l), next = sum(l, now), b = rz[t] > 0 ? next / rz[t] : 0; rz[t] = next;
          p[t] = now.map((d, j) => d.map((v, k) => v + b * p[t][j][k]));
        });
      }
    };
    
    await better(2);
    for (const steps of [2, 3]) { await round(filters, true); weigh(Left); await better(steps); }

    // ---------- what is left, and by how much it is quieter
    const F = 2048 * (rate > 64000 ? 2 : 1), hann = Float32Array.from({length: F}, (_, i) => .5 - .5 * Math.cos(2 * Math.PI * (i + .5) / F)), before = Array.from({length: BANDS}, () => []), after = before.map(() => []), fr = new Float32Array(F), fi = new Float32Array(F);
    const bandOf = Int16Array.from({length: F / 2 + 1}, (_, k) => k ? Math.round(Math.log2(k * rate / F / FIRST) * STEPS) : -1), slim = Array.from({length: BANDS}, (_, b) => Math.max(1, Math.round(FIRST * 2 ** (b / STEPS) * F / rate))); // bands that are narrower than one frequency here take the nearest
    /* The power in every band of a stretch of up to two sounds, both together. */
    const powers = (list, a) => {
      for (let k = 0; k < F; k++) { fr[k] = (list[0][a + k] ?? 0) * hann[k]; fi[k] = list[1] ? (list[1][a + k] ?? 0) * hann[k] : 0; }
      DAW.fft(fr, fi);
      const at = k => { const m = F - k & F - 1; return (fr[k] ** 2 + fi[k] ** 2 + fr[m] ** 2 + fi[m] ** 2) / 2 * (list[1] ? 1 : 2); }, sums = new Float64Array(BANDS), n = new Uint16Array(BANDS);
      for (let k = 1; k <= F / 2; k++) { const b = bandOf[k]; if (b >= 0 && b < BANDS) { sums[b] += at(k); n[b]++; } }
      for (let b = 0; b < BANDS; b++) if (n[b]) sums[b] /= n[b]; else sums[b] = at(Math.min(F / 2, slim[b]));
      return sums;
    };
    /* When the bleed comes, beside the other sound: where the filter is the strongest. */
    const loud = new Float64Array(taps); for (const list of filters) for (const f of list) for (let k = 0; k < taps; k++) loud[k] += f[k] ** 2;
    let peak = 0; for (let k = 1; k < taps - 1; k++) if (loud[k - 1] + loud[k] + loud[k + 1] > loud[peak - 1 < 0 ? 0 : peak - 1] + loud[peak] + loud[peak + 1]) peak = k;
    for (const k of [peak - 1, peak + 1]) if (loud[k] > loud[peak]) peak = k; // the strongest of the three, since the one beside it may point the other way
    const main = filters.flat().reduce((a, f) => Math.abs(f[peak]) > Math.abs(a) ? f[peak] : a, 0), sum = new Float64Array(4);
    let clean = 0;
    const measure = arrive => round(filters, true, false, (p, e) => {
      for (let b = 0; b < blocks; b++) {
        const n = p * blocks + b, a = n * B;
        if (!only(n)) continue;
        clean += B / rate; sum[0] += Ex[n]; sum[1] += Left[n];
        if ((b + 1) * B < F || rate > 64000 && !(b & 1)) continue;
        const from = a + B - F, x = powers(xs.length > 1 ? xs : [xs[0]], from - pre), r = powers(rs, from - arrive), l = powers(e, from - p * taps);
        for (let k = 0; k < BANDS; k++) if (r[k] > 1e-14) { before[k].push([r[k] * (3 - R), x[k] * (3 - X)]); after[k].push(l[k] * (3 - X)); }
      }
    });
    await measure(peak);
    const fall = db(sum[0]) - db(sum[1]), helps = fall > 1;
    /* As loud as the bleed is beside the other sound, in decibels. Where one moment has much more than the others, something else was playing. */
    const typical = pick => before.map((list, b) => {
      if (list.length < 4) return null;
      const all = list.map(([r], i) => [pick(b, i) / r, r, pick(b, i)]).sort((a, b) => a[0] - b[0]), some = all.slice(0, Math.ceil(all.length * .85));
      return db(some.reduce((s, x) => s + x[2], 0) / some.reduce((s, x) => s + x[1], 0)) + .5;
    });
    const even = list => { // a band where nothing was heard takes its neighbor's, and all are evened out a little
      const have = list.map((v, i) => v ?? list.reduce((a, x, j) => x !== null && (a === null || Math.abs(j - i) < Math.abs(a - i)) ? j : a, null)).map((v, i) => list[i] ?? (v === null ? -120 : list[v]));
      return have.map((v, i) => +Math.max(-90, ((have[i - 1] ?? v) + v * 2 + (have[i + 1] ?? v)) / 4).toFixed(1));
    };
    const first = even(typical((b, i) => before[b][i][1])), left = helps ? even(typical((b, i) => after[b][i])).map((v, i) => Math.min(v, first[i])) : first;
    let high = 0; for (const f of filters.flat()) for (const v of f) high = Math.max(high, Math.abs(v));
    const whole = new Int16Array(helps ? taps * R * X : 0);
    if (helps) filters.forEach((list, t) => list.forEach((f, j) => { const at = (t * R + j) * taps; for (let k = 0; k < taps; k++) whole[at + k] = Math.round(f[k] / high * 32767); }));
    progress(1);
    return {
      rate, refs: R, sides: X, first, left, fall: +Math.max(0, fall).toFixed(1), clean: +clean.toFixed(1), level: +(db(base)).toFixed(1),
      arrive: helps ? +((peak - pre) / rate).toFixed(6) : 0, flip: helps && main < 0, high: helps ? +high.toPrecision(5) : 0, data: pack(whole)
    };
  };
  const pack = d => { const b = new Uint8Array(d.buffer); let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192)); return btoa(s); };
  const unpack = s => { const t = atob(s), b = new Uint8Array(t.length); for (let i = 0; i < t.length; i++) b[i] = t.charCodeAt(i); return new Int16Array(b.buffer); };

  /* The filters of what was learned, at any sample rate: {pre, taps, sides: [for each side of this sound, one filter for each side of the other]}. They begin EARLY seconds before the other sound. */
  const filters = (d, rate) => {
    const whole = unpack(d.data), n = whole.length / d.refs / d.sides, own = Math.round(EARLY * d.rate), pre = Math.round(EARLY * rate), taps = 8192 * (rate > 64000 ? 2 : 1), speed = d.rate / rate, k = d.high / 32767, low = Math.min(1, 1 / speed);
    const bend = f => { // between its samples, with everything above half of the lower rate left out
      const out = new Float32Array(taps), W = 24 / low;
      for (let i = 0; i < taps; i++) {
        const x = (i - pre) * speed + own; let s = 0;
        for (let j = Math.max(0, Math.ceil(x - W)), z = Math.min(n - 1, Math.floor(x + W)); j <= z; j++) { const u = (x - j) * low, a = Math.PI * u; s += f[j] * (Math.abs(u) < 1e-9 ? 1 : Math.sin(a) / a) * (.5 + .5 * Math.cos(Math.PI * (x - j) / W)); }
        out[i] = s * k * low * speed;
      }
      return out;
    };
    return {pre, taps, sides: n ? Array.from({length: d.sides}, (_, t) => Array.from({length: d.refs}, (_, j) => { const f = whole.subarray((t * d.refs + j) * n, (t * d.refs + j + 1) * n); return speed === 1 ? Float32Array.from(f, v => v * k) : bend(f); })) : []};
  };
  /* What was learned, from a file: null when something is missing. */
  const valid = d => {
    const list = a => Array.isArray(a) && a.length === BANDS && a.every(Number.isFinite), num = (v, a, b) => Number.isFinite(v) && v >= a && v <= b;
    if (!d || !num(d.rate, 8000, 400000) || ![1, 2].includes(d.refs) || ![1, 2].includes(d.sides) || !list(d.first) || !list(d.left) || !num(d.arrive, -.1, .5) || !num(d.high, 0, 1e4) || typeof d.data !== 'string') return null;
    const n = 8192 * (d.rate > 64000 ? 2 : 1) * d.refs * d.sides * 2;
    try { const have = atob(d.data).length; if (have !== 0 && have !== n) return null; } catch { return null; }
    const {rate, refs, sides, first, left, arrive, high, data} = d;
    return {rate, refs, sides, first: [...first], left: [...left], fall: num(d.fall, 0, 200) ? d.fall : 0, clean: num(d.clean, 0, 1e5) ? d.clean : 0, level: num(d.level, -200, 100) ? d.level : 0, arrive, flip: !!d.flip, high, data};
  };
  DAW.Debleed = {learn, filters, valid, FIRST, STEPS, BANDS, EARLY, Stopped, db};
}
