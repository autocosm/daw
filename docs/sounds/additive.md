# Additive

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 47 · Code: [`additive.js`](../../src/additive.js) and [`synth-view.js`](../../src/synth-view.js)

Builds a sound from up to 32 harmonics, each with a level of its own, and morphs between two such sounds. For organs, bells, mallets, glassy pads and vowels.

![The Additive panel](../images/additive.png)

Draw the harmonics of **Tone A** and **Tone B** in the picture, or start from one of twelve: One sine, Saw, Square, Triangle, Pulse, Organ, Octaves, Bell, All alike, Nasal, Hollow or Glassy. **Morph** blends the two. The views Routing and Modules are explained in [Cables and modules](cables-and-modules.md).

## Settings

<!-- settings:additive -->

**Harmonics**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Morph | 0% to 100% | 0% | Where the sound is between Tone A and Tone B. |
| Harmonics | 1 to 32 | 32 | How many harmonics sound. Fewer is darker. |
| Tilt, dB per octave | −12 dB to +6 dB | 0 dB | Lowers or raises the harmonics more the higher they are. |
| Odd only | −100% to 100% | 0% | To the right the even harmonics fade out, for a hollow sound. To the left the odd ones do. |
| Stretch | 0% to 100% | 0% | Pulls the harmonics away from their places, from a stiff string to a bell or a gong. |

**Over time**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Highs fade | 0% to 100% | 0% | Higher harmonics die away sooner, as on a struck string. |
| Highs enter | 10 ms to 5.00 s | 10 ms | Higher harmonics come in later, as in a slow bow. |
| Velocity to brightness | 0% to 100% | 30% | How much softer notes are also darker. |
| Envelope 2 to morph | −100% to 100% | 0% | How far Envelope 2 moves the morph. |
| Envelope 2 to brightness | −100% to 100% | 0% | How far Envelope 2 moves the brightness. |

**Pitch and unison**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Octave | −3 to +3 | 0 | Pitch in octaves. |
| Semitones | −12 to +12 | 0 | Pitch in semitones. |
| Fine | −50 ct to +50 ct | 0 ct | Pitch in hundredths of a semitone. |
| Voices | 1 to 4 | 1 | How many copies of each note sound at once. |
| Detune | 0 ct to 60 ct | 12 ct | How far the copies are out of tune with each other. |
| Stereo | 0% to 100% | 70% | How far the copies spread to left and right. |
| Breath | 0% to 100% | 0% | Breath: noise around the note. |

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
| To morph | 0% to 100% | 0% | Moves between Tone A and Tone B. |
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

<!-- presets:additive -->

| Group | Presets |
| --- | --- |
| Keys | Drawbar organ, Vibraphone, Tine piano |
| Struck | Marimba bar, Glass bell, Temple gong, Harp |
| Bass | Hollow bass, Morphing bass |
| Lead | Clarinet, Brass swell, Vowel lead |
| Pad | Slow morph, Blooming strings, Choir |
| Patched | Bending metal |
| Sequenced | Harmonic sequence, Pulsing glass |
| Plain | One sine, Saw to square |

<!-- /presets -->

## Good to know

With Stretch, the strongest harmonics become single sine waves, up to 24 a note. That makes gongs and bells the heaviest sounds for the computer.
