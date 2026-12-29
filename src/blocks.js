'use strict';
/* What a block can have besides its place in the song, and the edits that are made on blocks. All of it is optional, and left out
   of a block when it would do nothing:
     mute              true: it is not heard
     gain              decibels, on audio
     curve             [[t, dB], ...], on audio: points of the gain line. Between them it is straight as it is drawn, as in the automation lanes (`place`). `t` is a time in the file, so
                       that the line stays with the sound when a block is cut, trimmed or slipped. The dB come on top of `gain`, and the
                       first point has 0, so `gain` is the level there
     fadeIn, fadeOut   seconds, on audio, measured from the edges of the block
     bendIn, bendOut   the shape of a fade: 0 is a straight line, up to 1 rises early, down to -1 rises late. At .5 the power
                       of two sounds that fade into each other stays level
   A crossfade is two blocks that overlap, where the fades of both are as long as the overlap (`crossed`). */
{
  const {clamp, uid} = DAW;
  const LEAST = .002, SAME = 1e-4, LONGEST = 600, POINTS = 257, NEAR = .003; // LEAST: no fade is shorter; SAME: two times this close are one; NEAR: a point this close to an edge is on it
  const Blocks = DAW.Blocks = {
    GAIN: {id: 'gain', group: 'Block', label: 'Gain', def: 0, min: -36, max: 24, unit: 'dB', bipolar: true},
    EVEN: .5,
    end: k => k.start + k.length,
    rise: (x, bend = 0) => x <= 0 ? 0 : x >= 1 ? 1 : bend ? x ** 2 ** (-2 * bend) : x,
    gain: k => k.gain ? 10 ** (k.gain / 20) : 1,
    sayDb: v => { v = Math.round(v * 10) / 10; return v ? (v > 0 ? '+' : '−') + Math.abs(v).toFixed(1) : '0'; },
    /* The gain of a block in words, or how far its line goes. */
    sayGain: k => { const all = Blocks.corners(k).map(p => p.v), [lo, hi] = [Math.min(...all), Math.max(...all)].map(Blocks.sayDb); return lo === hi ? lo : `${lo} to ${hi}`; },
    /* Where a gain in dB lies on the scale that the line is drawn and heard on, with more room for small changes, and back. */
    place: db => Math.asinh(db / 6),
    from: x => 6 * Math.sinh(x),
    /* The gain line, in dB, at a time after the start of the block. */
    db(k, t) {
      const {curve: c, gain = 0} = k;
      if (!c) return gain;
      t += k.offset;
      if (t <= c[0][0]) return gain + c[0][1];
      for (let i = 1; i < c.length; i++) if (t < c[i][0]) { const [a, v] = c[i - 1], [b, w] = c[i], x = Blocks.place(gain + v); return v === w ? gain + v : Blocks.from(x + (Blocks.place(gain + w) - x) * (t - a) / (b - a)); }
      return gain + c.at(-1)[1];
    },
    /* The points of the line with their whole gain, those outside the block too. */
    points: k => (k.curve ?? []).map(([t, v]) => [t, v + (k.gain ?? 0)]),
    /* What can be taken hold of on the line: {t, v, edge}, `t` in the file. There is always one at each edge, a point or not. */
    corners(k) {
      const a = k.offset, b = k.offset + k.length, on = Blocks.points(k).filter(([t]) => t > a + NEAR && t < b - NEAR).map(([t, v]) => ({t, v}));
      return [{t: a, v: Blocks.db(k, 0), edge: 'l'}, ...on, {t: b, v: Blocks.db(k, k.length), edge: 'r'}];
    },
    /* Gives the line other points, [[t, whole gain], ...]. A flat line needs none, unless there are points between its ends. */
    line(k, points) {
      const {min, max} = Blocks.GAIN, all = points.map(([t, v]) => [t, clamp(v, min, max)]).sort((a, b) => a[0] - b[0]), first = all[0]?.[1] ?? k.gain ?? 0;
      delete k.curve;
      Blocks.set(k, 'gain', first);
      if (all.length > 2 || all.some(p => Math.abs(p[1] - first) > .005)) k.curve = all.map(([t, v]) => [t, Math.round((v - (k.gain ?? 0)) * 100) / 100]);
    },
    /* The points of the line with one at `t`, and its place among them. The first point on a flat line comes with one at each edge. */
    withPoint(k, t) {
      const list = Blocks.points(k), put = t => { if (!list.some(p => Math.abs(p[0] - t) <= NEAR)) list.push([t, Blocks.db(k, t - k.offset)]); };
      if (!list.length) { put(k.offset); put(k.offset + k.length); }
      put(t);
      list.sort((a, b) => a[0] - b[0]);
      return {list, i: list.findIndex(p => Math.abs(p[0] - t) <= NEAR)};
    },
    plain: k => !k.gain && !k.curve && !k.fadeIn && !k.fadeOut,
    /* How loud a block is `t` seconds after its start, as a gain. */
    level: (k, t) => (k.curve ? 10 ** (Blocks.db(k, t) / 20) : Blocks.gain(k)) * (t < k.fadeIn ? Blocks.rise(t / k.fadeIn, k.bendIn) : 1) * (k.length - t < k.fadeOut ? Blocks.rise((k.length - t) / k.fadeOut, k.bendOut) : 1),
    /* Has a gain follow that, for `length` seconds of a block, beginning `from` seconds in, at clock time `when`. */
    ride(param, k, from, length, when) {
      const end = from + length, z = k.length - (k.fadeOut ?? 0), at = t => when + t - from;
      const leg = (a, b) => {
        const mid = (a + b) / 2, bend = mid < k.fadeIn ? k.bendIn ?? 0 : mid > z ? k.bendOut ?? 0 : null, slope = Math.abs(Blocks.db(k, b) - Blocks.db(k, a)) > 1e-6;
        if (bend === null && !slope) return;
        if (a > from) param.setValueAtTime(Blocks.level(k, a), at(a));
        if (!bend && !slope) { param.linearRampToValueAtTime(Blocks.level(k, b), at(b)); return; }
        param.setValueCurveAtTime(Float32Array.from({length: POINTS}, (_, i) => Blocks.level(k, a + (b - a) * i / (POINTS - 1))), at(a), b - a - 1e-6); // a hair short, since nothing may be set while a curve runs
      };
      param.value = Blocks.level(k, from);
      param.setValueAtTime(param.value, when);
      const cuts = [k.fadeIn ?? 0, z, ...(k.curve ?? []).map(p => p[0] - k.offset)].filter(t => t > from + SAME && t < end - SAME).sort((a, b) => a - b);
      let a = from;
      for (const b of [...cuts, end]) if (b - a >= SAME) { leg(a, b); a = b; }
    },
    /* Whether `b` goes on exactly where `a` ends, so that nothing should be heard of the cut between them. */
    joined: (a, b) => a.kind === 'audio' && b.kind === 'audio' && a.fileId === b.fileId && Math.abs(Blocks.end(a) - b.start) < SAME && Math.abs(a.offset + a.length - b.offset) < SAME && !a.mute && !b.mute && !a.fadeOut && !b.fadeIn && (a.gain ?? 0) === (b.gain ?? 0) && JSON.stringify(a.curve) === JSON.stringify(b.curve),
    /* Sets one of the fields above. One that does nothing is taken out. */
    set(k, key, v) {
      if (key === 'mute') v = !!v;
      else if (key === 'gain') v = Math.round(clamp(v, Blocks.GAIN.min, Blocks.GAIN.max) * 100) / 100;
      else if (key === 'fadeIn' || key === 'fadeOut') v = Math.min(v, k.length - (k[key === 'fadeIn' ? 'fadeOut' : 'fadeIn'] ?? 0)); // the two never meet
      else v = Math.round(clamp(v, -1, 1) * 100) / 100;
      if (!v || key.startsWith('fade') && v < LEAST) { delete k[key]; if (key === 'fadeIn') delete k.bendIn; if (key === 'fadeOut') delete k.bendOut; }
      else k[key] = v;
    },
    /* Shortens fades that no longer fit into a block. */
    fit(k) { for (const key of ['fadeIn', 'fadeOut']) if (k[key]) Blocks.set(k, key, k[key]); return k; },
    /* A block from a file, without anything impossible. Fields that are not known here stay. */
    clean(k) {
      for (const key of ['gain', 'fadeIn', 'fadeOut', 'bendIn', 'bendOut']) if (key in k && (k.kind !== 'audio' || !Number.isFinite(k[key]))) delete k[key];
      if ('mute' in k) Blocks.set(k, 'mute', k.mute === true);
      if (k.gain) Blocks.set(k, 'gain', k.gain);
      if ('curve' in k) {
        const all = k.kind === 'audio' && Array.isArray(k.curve) ? k.curve.filter(p => Array.isArray(p) && p.length === 2 && p.every(Number.isFinite)).sort((a, b) => a[0] - b[0]).filter((p, i, l) => !i || p[0] - l[i - 1][0] > SAME) : [];
        delete k.curve;
        if (all.length) k.curve = all.map(([t, v]) => [t, clamp(v, -60, 60)]);
      }
      for (const key of ['fadeIn', 'fadeOut']) if (key in k) Blocks.set(k, key, clamp(k[key], 0, LONGEST));
      for (const key of ['bendIn', 'bendOut']) if (key in k) Blocks.set(k, key, k[key]);
      return k;
    },
    /* A copy of the part of a block between two times in the song, or null if it has none there. */
    slice(k, from, to) {
      const a = Math.max(from, k.start), b = Math.min(to, Blocks.end(k));
      if (b - a < .001) return null;
      const out = {...structuredClone(k), id: uid(), start: a, offset: k.offset + a - k.start, length: b - a};
      if (a > k.start) Blocks.set(out, 'fadeIn', 0);
      if (b < Blocks.end(k)) Blocks.set(out, 'fadeOut', 0);
      return Blocks.fit(out);
    },
    /* The highest sample that a block of audio plays, before its gain, or with its gain line. */
    peak(k, item, shaped = false) {
      if (!item?.buffer) return 0;
      const per = item.buffer.sampleRate / DAW.PEAK_BLOCK, a = Math.floor(k.offset * per), b = Math.ceil((k.offset + k.length) * per);
      let top = 0;
      for (const {lo, hi} of item.peaks) for (let i = a; i < Math.min(b, hi.length); i++) top = Math.max(top, Math.max(hi[i], -lo[i]) * (shaped ? 10 ** (Blocks.db(k, i / per - k.offset) / 20) : 1));
      return top;
    }
  };
  const {end} = Blocks;

  Object.assign(DAW.Project.prototype, {
    /* Blocks and their channels, from ids: [{channel, clip}]. */
    blocks(ids) { return [...ids].map(id => this.find(id)).filter(Boolean); },
    /* Cuts the blocks of some channels at both ends of a stretch of time, and returns those inside. Frozen channels are left alone. */
    isolate(channels, from, to) {
      const open = channels.filter(c => !c.frozen);
      for (const c of open) for (const t of [from, to]) for (const k of [...c.clips]) if (k.start < t && end(k) > t) this.split(k.id, t);
      return open.flatMap(channel => channel.clips.filter(k => k.start > from - .011 && end(k) < to + .011).map(clip => ({channel, clip}))); // `split` does not cut off slivers
    },
    removeBlocks(list) { const gone = new Set(list.map(x => x.clip)); for (const c of new Set(list.map(x => x.channel))) c.clips = c.clips.filter(k => !gone.has(k)); },
    /* Moves what comes on a channel from a time on. */
    shift(channel, from, by) { for (const k of channel.clips) if (k.start > from - SAME) k.start = Math.max(0, k.start + by); },
    /* Deletes blocks and has the rest of their tracks move up. */
    removeAndClose(list) {
      for (const {channel, clip} of list.toSorted((a, b) => b.clip.start - a.clip.start)) { this.removeBlocks([{channel, clip}]); this.shift(channel, end(clip), -clip.length); }
    },

    // ---------- crossfades
    /* The blocks of a channel that fade into each other: [[earlier, later], ...]. */
    crossed(c) {
      const list = c.clips.filter(k => k.kind === 'audio' && (k.fadeIn || k.fadeOut)).sort((a, b) => a.start - b.start), out = [];
      for (const a of list) for (const b of list) { const over = end(a) - b.start; if (a !== b && a.start < b.start && over > 0 && Math.abs((a.fadeOut ?? 0) - over) < LEAST && Math.abs((b.fadeIn ?? 0) - over) < LEAST) out.push([a, b]); }
      return out;
    },
    /* Call after blocks were moved or trimmed, with the pairs that were crossed before: their fades stay as long as they overlap. */
    recross(pairs) {
      for (const pair of pairs) {
        const [a, b] = pair, over = this.find(a.id)?.channel === this.find(b.id)?.channel && a.start < b.start && end(b) > end(a) ? end(a) - b.start : 0;
        const bends = pair[2] ??= [a.bendOut, b.bendIn]; // so that they come back when the blocks were apart for a moment
        Blocks.set(a, 'fadeOut', 0); Blocks.set(b, 'fadeIn', 0);
        if (over < LEAST) continue;
        Blocks.set(a, 'fadeOut', over); Blocks.set(b, 'fadeIn', over);
        if (bends[0]) a.bendOut = bends[0];
        if (bends[1]) b.bendIn = bends[1];
      }
    },
    /* Has one block of audio fade into the next, from one time to another. Each is made longer as far as its file goes.
       Returns the seconds it takes, or 0 where the files have nothing more to play. */
    crossfade(a, b, from, to) {
      const most = k => this.pool.get(k.fileId)?.buffer?.duration ?? k.offset + k.length, same = a.fileId === b.fileId && Math.abs(a.start - a.offset - b.start + b.offset) < SAME;
      const lo = clamp(from, Math.max(a.start + (a.fadeIn ?? 0), b.start - b.offset, 0), end(b) - .01), hi = Math.min(to, a.start + most(a) - a.offset, end(b) - (b.fadeOut ?? 0));
      if (hi - lo < LEAST) return 0;
      const bends = a.fadeOut && b.fadeIn ? [a.bendOut ?? 0, b.bendIn ?? 0] : Array(2).fill(same ? 0 : Blocks.EVEN); // the two halves of one sound add up, two sounds do not
      b.offset += lo - b.start; b.length += b.start - lo; b.start = lo;
      a.length = hi - a.start;
      Blocks.set(a, 'fadeOut', hi - lo); Blocks.set(b, 'fadeIn', hi - lo);
      Blocks.set(a, 'bendOut', bends[0]); Blocks.set(b, 'bendIn', bends[1]);
      return hi - lo;
    },
    /* The pairs among some blocks of audio that follow each other closely enough to fade into each other. */
    meeting(clips) {
      const list = clips.filter(k => k.kind === 'audio').sort((a, b) => a.start - b.start);
      return list.slice(1).map((b, i) => [list[i], b]).filter(([a, b]) => b.start - end(a) < .02 && end(b) > end(a) && b.start > a.start);
    },

    // ---------- several blocks as one
    /* Why blocks cannot be made one, or ''. */
    apart(list) {
      if (list.length < 2) return 'Select two or more blocks on one track to join them.';
      if (list.some(x => x.channel !== list[0].channel)) return 'Only blocks on the same track can be joined.';
      if (list.some(x => x.clip.kind !== list[0].clip.kind)) return 'Audio and notes can’t be joined in one block.';
      return list.some(x => x.clip.kind === 'audio' && !this.pool.get(x.clip.fileId)?.buffer) ? 'One of these blocks has lost its sound.' : '';
    },
    /* The block that joins some of one channel. Pieces of one recording that follow each other are only put back together. Other audio is
       written to a new sound, with its gains and fades in it. What was muted is left out. Resolves the block without placing it. */
    async fuse(list) {
      const all = list.map(x => x.clip).sort((a, b) => a.start - b.start), first = all[0], last = all.at(-1), heard = all.some(k => !k.mute) ? all.filter(k => !k.mute) : all;
      const start = first.start, length = Math.max(...all.map(end)) - start, base = {id: uid(), kind: first.kind, name: first.name, start, offset: 0, length, ...all.every(k => k.mute) && {mute: true}};
      if (first.kind === 'notes') {
        const notes = heard.flatMap(k => k.notes.filter(n => n.t >= k.offset - 1e-6 && n.t < k.offset + k.length).map(n => ({...structuredClone(n), t: k.start + n.t - k.offset - start, d: Math.min(n.d, k.offset + k.length - n.t)}))).sort((a, b) => a.t - b.t), ctl = {};
        for (const k of heard) {
          const cut = DAW.Ctl.cut(k.ctl ?? {}, k.offset, k.offset + k.length) ?? {}, at = k.start - start;
          for (const kind of new Set([...Object.keys(cut), ...Object.keys(ctl)])) { // each block begins with what its own pedal and wheels did
            const mine = (cut[kind] ?? []).map(([t, v]) => [t + at, v]), was = ctl[kind]?.at(-1)?.[1] ?? 0;
            if (was && mine[0]?.[0] !== at) mine.unshift([at, 0]);
            if (was && kind !== 'sustain') mine.unshift([at - 1e-3, was]);
            if (mine.length) ctl[kind] = [...(ctl[kind] ?? []).filter(p => p[0] < at - 1e-3), ...mine];
          }
        }
        return {...base, notes, ...Object.keys(ctl).length && {ctl}};
      }
      if (all.every((k, i) => !i || Blocks.joined(all[i - 1], k))) return Blocks.fit({...structuredClone(first), id: uid(), length, ...last.fadeOut && {fadeOut: last.fadeOut}, ...last.bendOut && {bendOut: last.bendOut}});
      const sounds = await Promise.all(heard.map(k => DAW.inMemory(this.pool.get(k.fileId).buffer))), rate = this.engine.ctx.sampleRate, sides = Math.min(2, Math.max(...sounds.map(b => b.numberOfChannels)));
      const ctx = new OfflineAudioContext(sides, Math.max(1, Math.round(length * rate)), rate);
      heard.forEach((k, i) => {
        const src = ctx.createBufferSource(), g = ctx.createGain(), edge = ctx.createGain(), at = DAW.whole(k.start - start, rate), long = Math.min(k.length, sounds[i].duration - k.offset), f = Math.min(DAW.Transport.FADE, long / 2);
        const [into, out] = [heard.some(x => Blocks.joined(x, k)), heard.some(x => Blocks.joined(k, x))];
        if (!into) { edge.gain.value = 0; edge.gain.setValueAtTime(0, at); edge.gain.linearRampToValueAtTime(1, at + f); }
        if (!out) { edge.gain.setValueAtTime(1, at + long - f); edge.gain.linearRampToValueAtTime(0, at + long); }
        src.buffer = sounds[i];
        Blocks.ride(g.gain, k, 0, long, at);
        src.connect(edge).connect(g).connect(ctx.destination);
        src.start(at, DAW.whole(k.offset, rate), DAW.whole(long, rate));
      });
      const buffer = await ctx.startRendering(), [left, right] = Array.from({length: sides}, (_, c) => buffer.getChannelData(c));
      const item = await this.pool.make(uid(), first.name, buffer, () => DAW.writeWav({left, right, rate}, 32).buffer);
      return {...base, fileId: item.id, length: Math.min(length, buffer.duration)};
    },

    // ---------- what a block plays
    /* How far, and which way, the content of a block can be moved inside it: its least and its greatest `offset`. */
    slack(k) { return [0, k.kind === 'audio' ? Math.max(k.offset, (this.pool.get(k.fileId)?.buffer?.duration ?? 0) - k.length) : Math.max(k.offset, ...k.notes.map(n => n.t))]; },
    /* Brings the highest peak of a block to 0 dB with its gain. False if it is silent. */
    normalize(k) {
      const item = this.pool.get(k.fileId);
      if (Blocks.peak(k, item) < 1e-4) return false;
      Blocks.set(k, 'gain', (k.gain ?? 0) - 20 * Math.log10(Blocks.peak(k, item, true)));
      return true;
    },
    /* Plays a block backward, `item` being its file backward (Pool.reverse). What it plays stays the same part. */
    reverse(k, item) {
      if (k.curve) Blocks.line(k, Blocks.points(k).map(([t, v]) => [item.buffer.duration - t, v]));
      k.offset = Math.max(0, item.buffer.duration - k.offset - k.length); k.fileId = item.id;
    }
  });
}
