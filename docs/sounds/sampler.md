# Sampler

[Sound modules](README.md) · Code: [`sampler.js`](../../src/sampler.js), [`sampler-library.js`](../../src/sampler-library.js) and [`sampler-view.js`](../../src/sampler-view.js)

Plays recorded instruments. There are three so far: a Yamaha grand piano, a lo-fi piano and a Wurlitzer 200A electric piano.

![The Sampler panel](../images/sampler.png)

| Instrument | Recorded | To load | In memory |
| --- | --- | --- | --- |
| Grand piano | 14 keys in 6 strengths of touch, stereo | 5.0 MB | 83 MB |
| Lo-fi piano | 23 keys in one strength, mono | 1.9 MB | 23 MB |
| Wurlitzer | 42 recordings in 4 strengths, mono | 1.4 MB | 18 MB |

The recordings are not part of the app. Those of an instrument load the first time a track needs them, and stay in this browser for the next time. The middle layer comes first, so you can play before all of it is there.

They come from [Open Samples](https://github.com/pumodi/open-samples), which is free to use in music. They are not in this repository, so a copy of the DAW from here has no Sampler sounds until you [make them](../development/sounds.md#the-sampler).

### In the desktop app

Press **Get the recordings** in the Sampler's panel. The app downloads the 149 files it needs from Open Samples, 47 MB, and gets them ready on your computer. That happens once. If it stops halfway, press it again and it goes on from there. Without the recordings those tracks are silent, and the app says so, with the same button, when a project opens.

They are kept in the folder "Samples" in "Homemade DAW" in your Music folder, with a folder each for `grand`, `lofi` and `wurlitzer`. To use recordings in another place, press **Folder…**.

## The panel

In the **Graph** view:

- **Instrument**: which one plays, and how far it is loaded.
- **Keys and layers**: every box is one recording. Left to right are the keys, bottom to top how hard they are struck. What sounds lights up. Click the picture to play that key that hard. The yellow point is Touch: up picks harder recordings, down softer ones.
- **A note**: what the last note looks like from start to end. The blue point skips the start. The green one goes up to hold the note against its fading, until it sounds for as long as you hold the key.
- **Volume envelope**: attack, decay, sustain and release.

The views Routing and Modules are explained in [Cables and modules](cables-and-modules.md).

## Settings

<!-- settings:sampler -->

**Recording**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Softer or harder | −100% to 100% | 0% | Plays recordings of a softer or a harder touch than the key was struck with, without changing the volume. |
| Velocity to tone | 0% to 100% | 100% | How much the velocity decides which layer sounds. At 0% every note has the same tone. |
| Velocity to volume | 0% to 100% | 75% | How much softer notes are also quieter. |
| Start | 0 ms to 1.50 s | 0 ms | Skips this much of the recording. A little takes away the hammer, more leaves only the ringing. |
| Endless | 0% to 100% | 0% | Holds a note against its fading. At 100% it sounds until the key is let go. Shows for the grand piano and the Wurlitzer. |

**Pitch**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Octave | −3 to +3 | 0 | Pitch in octaves. |
| Semitones | −12 to +12 | 0 | Pitch in semitones. |
| Fine | −50 ct to +50 ct | 0 ct | Pitch in hundredths of a semitone. |

**Tone**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Brightness | 100 Hz to Open | Open | Takes away the highs above this. |
| Resonance | 0 dB to 24 dB | 0 dB | A peak at that spot. |
| Softer is darker | 0% to 100% | 0% | How much softer notes are also darker. Useful for the lo-fi piano, which has one layer. |
| Envelope | −5 oct to +5 oct | 0 oct | How far Envelope 2 opens or closes the brightness. |
| Low cut | Off to 1.0 kHz | Off | Takes away the lows below this. |

**Stereo**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Stereo width | 0% to 150% | 100% | From mono to wider than recorded. Shows for the grand piano. |
| Keys from left to right | 0% to 100% | 0% | Low keys to the left, high keys to the right. |

**Tremolo**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Tremolo | 0% to 100% | 0% | Volume that swings, as in the amplifier of a stage piano. |
| Tremolo rate | 0.1 Hz to 12 Hz | 5.6 Hz | How fast it swings. It cannot be automated. |
| Tremolo from side to side | 0% to 100% | 0% | To the right, the left and the right side take turns. |

**Envelope 2**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Attack | 1 ms to 5.00 s | 5 ms | How long the envelope takes to reach the top. |
| Decay | 1 ms to 5.00 s | 400 ms | How long it takes to fall to Sustain. |
| Sustain | 0% to 100% | 30% | Where it stays while the key is held. |
| Release | 1 ms to 5.00 s | 300 ms | How long it takes to end after the key is let go. |

**Volume envelope**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Attack | 1 ms to 5.00 s | 1 ms | How long the sound takes to reach the top. |
| Decay | 1 ms to 5.00 s | 1.00 s | How long it takes to fall to Sustain. |
| Sustain | 0% to 100% | 100% | Where it stays while the key is held. |
| Release | 15 ms to 8.00 s | 250 ms | How long it takes to end after the key is let go. |

**LFO 1 and LFO 2**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Shape | Sine, Triangle, Square, Saw | Sine | The shape of the slow wave. |
| Rate | 0.05 Hz to 20 Hz | 5 Hz | Its speed. |
| To pitch | 0 ct to 100 ct | 0 ct | Vibrato: moves the pitch up and down. |
| To filter | 0 oct to 4 oct | 0 oct | Moves the filter’s cutoff up and down. |
| To volume | 0% to 100% | 0% | Tremolo: moves the volume. |
| Shape of LFO 2 | Sine, Triangle, Square, Saw, Random steps | Sine | A second slow wave. It has no knobs of its own for where it goes: use a cable. |
| Rate of LFO 2 | 0.02 Hz to 30 Hz | 1 Hz | Its speed. |

**Effects**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Drive | 0% to 100% | 0% | Bends the wave for warmth and grit, before the other effects. |
| Chorus | 0% to 100% | 0% | Two copies, slightly late and drifting, one on each side. |
| Echo | 0% to 100% | 0% | How loud the echoes are. |
| Echo time | 30 ms to 1.20 s | 320 ms | Time between echoes. |
| Echo repeats | 0% to 90% | 35% | How much of each echo comes back as the next one. |
| Reverb | 0% to 100% | 10% | How much room is added. |
| Reverb length | 300 ms to 7.00 s | 1.80 s | How long the room rings. |

**Playing**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Notes | Chords, Single | Chords | Chords plays every key. Single plays one note at a time and slides back to a key that is still held. |
| Glide | 0 ms to 1.00 s | 0 ms | How long the pitch takes to slide from the last note. |
| Level | 0% to 150% | 80% | Volume of the module, before the effects chain. |

<!-- /settings -->

## Presets

<!-- presets:sampler -->

| Group | Presets |
| --- | --- |
| Grand piano | Concert grand, Soft grand, Bright pop grand, Mono practice room, Ballroom from afar, Bowed grand, Sequenced gate |
| Lo-fi piano | Plain lo-fi piano, Worn tape, Tape music box, Slowed-down piano |
| Wurlitzer | Stage Wurlitzer, Wurlitzer tremolo, Side-to-side tremolo, Soft Wurlitzer, Overdriven Wurlitzer, Endless reeds |

<!-- /presets -->
