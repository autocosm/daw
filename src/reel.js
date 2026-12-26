'use strict';
/* A long sound that stays in storage. Decoded sound takes 23 MB a minute in stereo, so an album's worth of tracks does not
   fit in memory. A reel has the measurements of an AudioBuffer (duration, length, sampleRate, numberOfChannels), but its
   samples come in pieces: `at(i)` is a piece that is in memory, `load(i)` fetches one. The pieces used last stay in memory
   up to ROOM. Transport plays them one after the other, to the exact sample. */
{
  const SIZE = 65536;  // samples in a piece, 1.4 seconds
  const ROOM = 128e6;  // bytes of pieces kept in memory, for all reels together
  const near = new Set(); // pieces {reel, i, buffer, bytes, used}, the longest unused first
  let full = 0;
  const touch = p => { p.used = performance.now(); near.delete(p); near.add(p); };
  const keep = p => {
    touch(p);
    full += p.bytes;
    for (const old of near.keys()) {
      if (full <= ROOM || performance.now() - old.used < 1500) break; // what is playing is asked for all the time
      near.delete(old); old.reel.pieces[old.i] = null;
      full -= old.bytes;
    }
  };

  class Reel {
    static SIZE = SIZE;
    static LONG = 30; // seconds: anything shorter stays in memory
    static get held() { return full; } // bytes of pieces in memory now
    /* Lets go of every piece. They are read again when they are asked for. */
    static empty() { for (const p of near) p.reel.pieces[p.i] = null; near.clear(); full = 0; }
    /* `saved` is what `store` wrote: {blob, rate, length, sides, first, scale, peaks, name}. With `scale` the samples have 16 bits, and
       it holds the level of each piece. */
    constructor(saved) {
      const {rate, length, sides} = saved;
      Object.assign(this, saved, {sampleRate: rate, duration: length / rate, numberOfChannels: sides, count: Math.ceil(length / SIZE), pieces: [], waits: []});
    }
    /* Writes a sound to storage under `key`. Resolves the reel, or null when there is no room.
       `small` stores 16 bits a sample, at each piece's own level, which is enough to listen to but not to export. */
    static async store(key, buffer, {small = false, ...more} = {}) {
      const {length, sampleRate: rate, numberOfChannels: sides} = buffer, parts = [], scale = small ? [] : null;
      const data = Array.from({length: sides}, (_, c) => buffer.getChannelData(c));
      for (let a = 0; a < length; a += SIZE) {
        const piece = data.map(d => d.subarray(a, a + SIZE));
        if (!small) { parts.push(...piece); continue; }
        let top = 0;
        for (const d of piece) for (const x of d) { const v = Math.abs(x); if (v > top) top = v; }
        scale.push(top / 32767);
        for (const d of piece) { const out = new Int16Array(d.length); if (top) for (let i = 0; i < d.length; i++) out[i] = Math.round(d[i] / top * 32767); parts.push(out); }
      }
      if (await DAW.files.put(key, {...more, rate, length, sides, first: data[0][0] ?? 0, scale, blob: new Blob(parts)}) === undefined) return null;
      return Reel.open(key); // read back, since only then does the browser hold it on disk instead of in memory
    }
    static async open(key) { const saved = await DAW.files.get(key); return saved?.blob ? new Reel(saved) : null; }

    /* A piece as an AudioBuffer, or null when it is not in memory. */
    at(i) { const p = this.pieces[i]; if (!p) return null; touch(p); return p.buffer; }
    load(i) {
      const had = this.at(i);
      if (had) return Promise.resolve(had);
      return this.waits[i] ??= this.read(i, i + 1).then(buffer => {
        const p = this.pieces[i] = {reel: this, i, buffer, bytes: buffer.length * this.sides * 4};
        keep(p);
        return buffer;
      }).catch(() => { this.onlost?.(); this.onlost = null; return null; }).finally(() => { this.waits[i] = null; });
    }
    /* All of it in memory, for what cannot play from pieces. */
    whole() { return this.read(0, this.count); }
    /* Pieces `a` up to `b`, as one AudioBuffer. */
    async read(a, b) {
      const {sides, length, scale} = this, wide = scale ? 2 : 4, from = a * SIZE, to = Math.min(length, b * SIZE);
      const bytes = await this.blob.slice(from * sides * wide, to * sides * wide).arrayBuffer(), all = scale ? new Int16Array(bytes) : new Float32Array(bytes);
      const out = new AudioBuffer({numberOfChannels: sides, length: to - from, sampleRate: this.rate});
      for (let i = a, p = 0; i < b; i++) {
        const n = Math.min(SIZE, length - i * SIZE);
        for (let c = 0; c < sides; c++, p += n) {
          let d = all.subarray(p, p + n);
          if (scale) d = Float32Array.from(d, x => x * scale[i]);
          out.copyToChannel(d, c, i * SIZE - from);
        }
      }
      return out;
    }
  }
  DAW.Reel = Reel;
  /* A sound as an AudioBuffer, wherever it is. */
  DAW.inMemory = async sound => sound instanceof Reel ? sound.whole() : sound;
}
