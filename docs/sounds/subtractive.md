# Subtractive

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 42 · Code: [`synth.js`](../../src/synth.js) and [`synth-view.js`](../../src/synth-view.js) and [`voice.js`](../../src/voice.js)

Starts with bright waves and takes away from them with a filter. The all-round synth, for basses, leads, plucks, brass, strings and noise.

![The Subtractive panel](../images/subtractive.png)

Two oscillators, a sub, noise and up to 7 copies of each note go through the filter, the volume envelope and the synth's own effects. After that comes the track's effects chain. The panel shows the same sound in four views: Graph, Knobs, Routing and Modules. The last two are explained in [Cables and modules](cables-and-modules.md).

## Settings

<!-- settings:synth -->

**Oscillator A**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Shape | Sine, Triangle, Saw, Square, Pulse | Saw | The wave of oscillator A. |
| Octave | −3 to +3 | 0 | Pitch in octaves. |
| Semitones | −12 to +12 | 0 | Pitch in semitones. |
| Fine | −50 ct to +50 ct | 0 ct | Pitch in hundredths of a semitone. |
| Pulse width | 5% to 95% | 50% | The width of a Pulse. Shows for Pulse only. |
| Level | 0% to 100% | 80% | How loud A is. At 0% A is silent, but noise and sub can still sound. |

**Oscillator B**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Shape | Sine, Triangle, Saw, Square, Pulse | Saw | The wave of oscillator B. |
| Octave | −3 to +3 | 0 | Pitch in octaves. |
| Semitones | −12 to +12 | 0 | Pitch in semitones. |
| Fine | −50 ct to +50 ct | 0 ct | A few hundredths away from A makes a slow beating. |
| Pulse width | 5% to 95% | 50% | The width of a Pulse. Shows for Pulse only. |
| Level | 0% to 100% | 0% | How loud B is. B can bend A even when it is silent itself. |

**Mix and unison**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Voices | 1 to 7 | 1 | How many copies of each note sound at once. |
| Detune | 0 ct to 60 ct | 12 ct | How far the copies are out of tune with each other. |
| Stereo | 0% to 100% | 70% | How far the copies spread to left and right. |
| Sub | 0% to 100% | 0% | A sine one octave below the note, for weight. |
| Noise | 0% to 100% | 0% | White noise, for breath and air. |
| B bends A | 0 to 8 | 0 | Frequency modulation: B moves A’s frequency very fast, for bells and metal. |

**Filter**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Type | Low-pass, Band, High-pass | Low-pass | Low-pass keeps what is below the cutoff, High-pass what is above, Band what is around it. |
| dB per octave | 12, 24 | 12 | How steeply the filter falls. 24 is darker and closer to a classic ladder filter. |
| Cutoff | 30 Hz to 18.0 kHz | 6.0 kHz | Where the filter begins to work. |
| Resonance | 0 dB to 24 dB | 1 dB | A peak at the cutoff. High values whistle. |
| Envelope | −5 oct to +5 oct | 0 oct | How far Envelope 2 moves the cutoff, up or down. |
| Key follow | 0% to 100% | 30% | Higher notes open the filter. At 100% it follows the keys exactly. |
| Velocity | 0% to 100% | 30% | How much softer playing shrinks Envelope 2’s effect on the filter. |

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
| Attack | 1 ms to 5.00 s | 5 ms | How long the sound takes to reach the top. |
| Decay | 1 ms to 5.00 s | 400 ms | How long it takes to fall to Sustain. |
| Sustain | 0% to 100% | 70% | Where it stays while the key is held. |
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

<!-- presets:synth -->

| Group | Presets |
| --- | --- |
| Keys | Soft electric piano, Glass keys, Drawbar organ, Clavinet |
| Bass | Round sub, Acid line, Rubber bass, Growl |
| Lead | Wide saw lead, Solo square, Whistle, Metal bite |
| Pad | Warm strings, Slow tide, Choir of air, Frozen glass |
| Pluck | Muted pluck, Kalimba, Trance pluck, Bell tower |
| Brass and wind | Analog brass, Breathy flute |
| Effects | Laser drop, Wind machine |
| Patched | Breathing pulse, Ladder bass, Random steps, Torn metal, Dub siren, Scattered plucks, Unsteady tape |
| Sequenced | Acid pattern, Gated strings, Bouncing arpeggio |

<!-- /presets -->

## Good to know

Patched sounds use cables, and Sequenced ones use step sequencers. Hold a key to hear their patterns. In the code and in saved projects this module is called `synth`.
