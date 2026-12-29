#!/usr/bin/env python3
"""Makes the Sampler's sounds: samples/ and src/sampler-library.js.

    git clone --depth 1 https://github.com/pumodi/open-samples.git ../open-samples   (about 8 GB)
    python3 docs/tools/samples.py ../open-samples

Needs numpy and ffmpeg. The recordings are Open Samples by Jeffrey Brice and others (https://github.com/pumodi/open-samples), free to use in music,
not to be sold as samples or in a sampler. samples/ is not part of this repository for that reason, see .gitignore.

For every recording: silence before it is cut, its loudness and pitch are measured, and if it still rings where it ends, its last part is made into a
loop. The loop is brought to an even level, and the library says how fast the sound was dying away (`fall`, in decibels a second), so that the Sampler
lets it go on doing so. What comes out is an MP3 for each recording and one line about each in the library."""
import hashlib, json, os, re, struct, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
from glob import glob
import numpy as np

RATE = 44100
HERE = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
db = lambda x: 20 * np.log10(max(float(x), 1e-9))

def ncw(path):
    """Reads NCW, the compressed format of Kontakt: blocks of 512 samples, most of them stored as differences of as few bits as will do."""
    with open(path, 'rb') as f: d = f.read()
    sides, bits, rate, length, table, data, _ = struct.unpack_from('<HHIIIII', d, 8)
    out = []
    for o in struct.unpack_from(f'<{(data - table) // 4}I', d, table)[:-1]:
        p, block, both = data + o, [], 0
        for _ in range(sides):
            magic, base, width, both, _ = struct.unpack_from('<IihHI', d, p)
            if magic != 0x3E9A0C16 and magic != 0x160C9A3E: raise ValueError(f'{path}: not a block of NCW')
            w = abs(width) or bits
            v = (np.unpackbits(np.frombuffer(d, np.uint8, w * 64, p + 16), bitorder='little').reshape(512, w).astype(np.int64) << np.arange(w)).sum(1)
            v = np.where(v >= 1 << (w - 1), v - (1 << w), v)
            block.append(np.concatenate(([base], base + np.cumsum(v)[:-1])) if width > 0 else v)
            p += 16 + w * 64
        if sides == 2 and both & 1: block = [block[0] + block[1], block[0] - block[1]]
        out.append(np.stack(block))
    return rate, np.concatenate(out, 1)[:, :length] / float(1 << (bits - 1))

def read(path):
    if path.endswith('.ncw'): return ncw(path)
    ask = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'stream=sample_rate,channels', '-of', 'csv=p=0', path], capture_output=True, text=True, check=True).stdout
    rate, sides = map(int, ask.strip().split(',')[:2])
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    return rate, np.frombuffer(raw, np.float32).reshape(-1, sides).T.astype(float)

def cents(x, key):
    """How far a sound is from its key, from the strongest peak near the lowest harmonic and near the second."""
    seg = x.mean(0)[int(.08 * RATE):int(1.0 * RATE)]
    size = 1 << 19
    f = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), size))
    best = []
    for n in (1, 2):
        want = 440 * 2 ** ((key - 69) / 12) * n
        a, b = (int(want * 2 ** (s / 1200) * size / RATE) for s in (-60, 60))
        i = a + int(np.argmax(f[a:b])); l, m, r = np.log(f[i - 1:i + 2] + 1e-12); i += .5 * (l - r) / (l - 2 * m + r)
        best.append((f[a:b].max(), 1200 * np.log2(i * RATE / size / want)))
    return max(best)[1]

def loud(x):
    """Loudness of the first 0.4 seconds, with the lows turned down the way ears do."""
    seg = x[:, :int(.4 * RATE)]
    f = np.fft.rfftfreq(seg.shape[1], 1 / RATE) + 1e-6
    a = 12194 ** 2 * f ** 4 / ((f ** 2 + 20.6 ** 2) * np.sqrt((f ** 2 + 107.7 ** 2) * (f ** 2 + 737.9 ** 2)) * (f ** 2 + 12194 ** 2)) * 1.2589
    return 10 * np.log10((np.abs(np.fft.rfft(seg) * a) ** 2).sum() * 2 / seg.shape[1] ** 2 / x.shape[0] + 1e-12)

def level(x, step=.05):
    h = int(step * RATE); k = x.shape[1] // h
    return 10 * np.log10((x[:, :k * h].reshape(x.shape[0], k, h) ** 2).mean((0, 2)) + 1e-12)

def loop(x):
    """[x with a loop at its end, where the loop starts, where it ends, decibels a second], or None if the sound is over by itself."""
    lv = level(x); top = lv.max()
    if lv[-3:].mean() < top - 52: return None
    n = x.shape[1]; end = n - int(.03 * RATE); fade = int(min(.35, .3 * n / RATE) * RATE)
    while level(x[:, :end])[-1] < level(x[:, :end])[-4] - 3 and end > max(n - .4 * RATE, .8 * n): end -= int(.02 * RATE)   # recordings that were faded out
    span = lv[int(max(0, end / RATE - 1.8) / .05):int(end / RATE / .05)]
    fall = float(max(.8, -np.polyfit(np.arange(len(span)) * .05, span, 1)[0]))
    t = np.arange(n) / RATE
    y = x.sum(0) * 10 ** (fall * t / 20)
    even = [10 * np.log10(np.convolve(c ** 2, np.ones(2205) / 2205, 'same')[::441] + 1e-12) for c in x * 10 ** (fall * t / 20)]   # each side's level every 10 ms, if it did not fall
    best = None
    for last in range(end, max(end - int(1.5 * RATE), int(.75 * n)) - 1, -int(.12 * RATE)):
        lo, hi = max(fade + int(.25 * RATE), last - int(2.0 * RATE)), last - int(.7 * RATE)
        if hi <= lo: hi = last - fade; lo = max(fade, hi - int(.1 * RATE))   # a short recording gets a short loop
        # how like the last stretch every possible lead-in is, worked out with an FFT
        b = y[last - fade:last]; a = y[lo - fade:hi]; size = 1 << int(np.ceil(np.log2(len(a) + len(b))))
        dots = np.fft.irfft(np.fft.rfft(a, size) * np.conj(np.fft.rfft(b, size)), size)[:hi - lo]
        power = np.concatenate(([0], np.cumsum(a ** 2))); own = power[fade:fade + hi - lo] - power[:hi - lo]
        r = dots / np.sqrt(own * (b ** 2).sum() + 1e-12)
        # strings beat, and a loop that goes through that would pulse: a loop with an even level is worth more than a perfect match
        tops, lows = ([f(c[(lo // 441):(last // 441)][::-1])[::-1] for c in even] for f in (np.maximum.accumulate, np.minimum.accumulate))
        swing = np.mean([u - v for u, v in zip(tops, lows)], 0); score = r - .035 * np.interp(np.arange(hi - lo), np.arange(len(swing)) * 441, swing)
        i = int(np.argmax(score))
        if best is None or score[i] > best[0] + .01: best = score[i], lo + i, last, float(r[i])
    _, start, end, like = best
    power = lambda to: 10 * np.log10((x[:, to - fade:to] ** 2).mean() + 1e-12)
    lean = (power(start) - power(end)) / ((end - start) / RATE)   # what takes the end of this loop to the level of its start
    even = x.copy(); even[:, start:] *= 10 ** (lean * (t[start:] - t[start]) / 20)
    was = x[:, start - fade:start] * 10 ** (lean * (t[start - fade:start] - t[start]) / 20)   # as loud as it is at the start of the loop
    u = (np.arange(fade) + .5) / fade; p, q = np.cos(u * np.pi / 2) ** 2, np.sin(u * np.pi / 2) ** 2
    keep = 1 / np.sqrt(p * p + q * q + 2 * p * q * max(like, 0))   # neither a dip nor a bump while one fades into the other
    even[:, end - fade:end] = (even[:, end - fade:end] * p + was * q) * keep
    # what is left of the beating is evened out slowly, from the level at the loop's start round to there again
    h = int(.05 * RATE); k = (end - start) // h
    lv = 10 * np.log10((even[:, start:start + k * h].reshape(len(x), k, h) ** 2).mean((0, 2)) + 1e-12); lv = (np.roll(lv, 1) + lv + np.roll(lv, -1)) / 3
    if lv.max() - lv.min() > 1:
        at = np.concatenate(([0], (np.arange(k) + .5) * h, [end - start])); rim = (lv[0] + lv[-1]) / 2
        even[:, start:end] *= 10 ** (np.interp(np.arange(end - start), at, np.concatenate(([0], np.clip(rim - lv, -6, 6), [0]))) / 20)
    after = int(.05 * RATE)                                       # a little of the loop's start again, so that the MP3 has no edge there
    return np.concatenate((even[:, :end], even[:, start:start + after]), 1), start, end, fall, like

NOTE = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}
def named(text):
    m = re.match(r'([A-Ga-g])([b#]?)(\d)', text)
    return NOTE[m[1].lower()] + {'': 0, '#': 1, 'b': -1}[m[2]] + 12 * (int(m[3]) + 1)

def grand(root):
    for f in glob(root + '/Pianos/Yamaha Grand Piano/Yamaha Grand PIano Samples/Grand*.ncw'):
        m = re.search(r'-(\d\d)-Velocity (\d+)-(\d+)--', f); yield f, int(m[3]), int(m[1])
def wurlitzer(root):
    for f in glob(root + '/Keyboards/Electric Pianos/Samples/Wurlitzer*/raw/*.wav'):
        note, how = os.path.basename(f)[:-4].split('_'); yield f, named(note), ['pp', 'mp', 'f', 'ff'].index(how)
def lofi(root):
    for f in glob(root + '/Pianos/Archive LoFi Piano/Samples/key*.wav'): yield f, 40 + int(re.search(r'key(\d+)', f)[1]), 0

# id, name, files, highest velocity of each layer, whether to correct the pitch, the lowest key without a damper
SETS = [('grand', 'Grand piano', grand, [20, 41, 63, 84, 105, 127], False, 89), ('lofi', 'Lo-fi piano', lofi, [127], True, 128), ('wurlitzer', 'Wurlitzer', wurlitzer, [40, 75, 105, 127], True, 128)]

def stamp(name):
    """Changes whenever a sound does, so that a browser that kept the old ones gets the new."""
    sha = hashlib.sha256()
    for f in sorted(glob(os.path.join(HERE, 'samples', name, '*.mp3'))):
        with open(f, 'rb') as x: sha.update(x.read())
    return sha.hexdigest()[:8]

def one(job):
    name, path, key, layer, tune = job
    rate, x = read(path)
    if rate != RATE: raise ValueError(f'{path}: {rate} Hz')
    if len(x) == 2:   # microphones apart hear single keys far to one side, and the next recorded key on the other: that is brought most of the way to the middle
        lean = 10 * np.log10((x[0, :2 * RATE] ** 2).mean() / (x[1, :2 * RATE] ** 2).mean()) * .7
        x = x * 10 ** (np.array([[-lean / 2], [lean / 2]]) / 20)
    peak = np.abs(x).max(); first = max(0, int(np.argmax(np.abs(x).max(0) > peak * .012)) - int(.001 * RATE)); x = x[:, first:]
    x = x / peak * .7
    off = cents(x, key); lu = loud(x); found = loop(x); zone = {'key': key, 'layer': layer, 'loud': lu, 'cents': off if tune else 0, 'off': off}
    if found:
        x, a, b, fall, like = found; zone |= {'loop': [a / RATE, b / RATE], 'fall': fall, 'like': like}
        big = np.abs(x).max()
        if big > .95: x = x * .95 / big; zone['loud'] += db(.95 / big)
    else:
        lv = level(x); last = np.nonzero(lv > lv.max() - 66)[0][-1]; x = x[:, :int((last + 2) * .05 * RATE)].copy()
        n = min(int(.08 * RATE), x.shape[1]); x[:, -n:] *= np.linspace(1, 0, n)
    n = int(.0007 * RATE); x[:, :n] *= np.linspace(0, 1, n)
    file = f'{key}-{layer}.mp3'; out = os.path.join(HERE, 'samples', name, file)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(RATE), '-ac', str(x.shape[0]), '-i', '-', '-map_metadata', '-1', '-c:a', 'libmp3lame', '-q:a', '2' if len(x) == 2 else '0', out], input=x.T.astype(np.float32).tobytes(), check=True)
    return zone | {'size': os.path.getsize(out), 'time': x.shape[1] / RATE, 'sides': x.shape[0]}

def main(root):
    library, report = [], []
    for name, label, files, tops, tune, free in SETS:
        os.makedirs(os.path.join(HERE, 'samples', name), exist_ok=True)
        jobs = [(name, f, key, layer, tune) for f, key, layer in sorted(files(root), key=lambda j: j[1:])]
        if not jobs: sys.exit(f'No recordings of {label} in {root}')
        with ProcessPoolExecutor() as pool: zones = list(pool.map(one, jobs))
        # Every recording was as loud as could be. Keys get a smooth course of loudness instead, the same for all layers: the Sampler sets how loud a velocity is.
        keys = np.array([z['key'] for z in zones]); course = np.polyfit(keys / 60 - 1, [z['loud'] for z in zones], 2); middle = np.polyval(course, 0)
        for z in zones: z['gain'] = float(np.clip(np.polyval(course, z['key'] / 60 - 1) - z['loud'], -12, 12)) - middle - 22
        # How fast a sound dies away wavers from one recording to the next, as its strings beat, so that follows a smooth course over the keys as well.
        ring = [z for z in zones if 'loop' in z]
        if ring:
            course = np.polyfit([z['key'] / 60 - 1 for z in ring], np.log([max(z['fall'], 1.5) for z in ring]), 2)
            for z in ring: z['fall'] = float(np.exp(np.polyval(course, z['key'] / 60 - 1)))
        library.append({'id': name, 'name': label, 'tops': tops, 'free': free, 'sides': zones[0]['sides'], 'bytes': sum(z['size'] for z in zones), 'rev': stamp(name),
            'zones': [[z['key'], z['layer'], round(z['gain'], 1), round(-z['cents'], 1), *([round(z['loop'][0], 6), round(z['loop'][1], 6), round(z['fall'], 2)] if 'loop' in z else [])] for z in zones]})
        report.append((label, zones))
    with open(os.path.join(HERE, 'src', 'sampler-library.js'), 'w') as f:
        f.write("'use strict';\n/* What the Sampler has to play. Made by docs/tools/samples.py from Open Samples (https://github.com/pumodi/open-samples), do not edit by hand.\n"
                "   `tops` is the highest velocity of each layer, `free` the lowest key without a damper, and `rev` changes with the sounds. A zone is\n"
                "   [key, layer, decibels, cents] of samples/<id>/<key>-<layer>.mp3, and for one that is to go on after its end [..., start of its loop, end of its loop, decibels a second it goes on falling]. */\nDAW.samplerLibrary = [\n")
        f.write(',\n'.join('  ' + json.dumps({k: v for k, v in s.items() if k != 'zones'})[:-1].replace('"id"', 'id').replace('"name"', 'name').replace('"tops"', 'tops').replace('"sides"', 'sides').replace('"free"', 'free').replace('"bytes"', 'bytes').replace('"rev"', 'rev').replace('"', "'") + ', zones: [\n    '
                + ',\n    '.join(', '.join(json.dumps(z) for z in s['zones'][i:i + 5]) for i in range(0, len(s['zones']), 5)) + ']}' for s in library) + '\n];\n')
    for label, zones in report:
        print(f"{label}: {len(zones)} files, {sum(z['size'] for z in zones) / 1e6:.1f} MB, {sum(z['time'] * z['sides'] for z in zones) * RATE * 4 / 1e6:.0f} MB in memory")
        for z in zones: print(f"  key {z['key']} layer {z['layer']}: {z['time']:.1f} s, {z['off']:+.0f} cents, gain {z['gain']:+.1f}" + (f", loop {z['loop'][1] - z['loop'][0]:.2f} s, falls {z['fall']:.1f} dB/s, alike {z['like']:.2f}" if 'loop' in z else ', ends by itself'))

if __name__ == '__main__':
    if len(sys.argv) != 2: sys.exit(__doc__)
    main(sys.argv[1].rstrip('/'))
