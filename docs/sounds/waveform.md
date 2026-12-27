# Waveform

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 40 · Code: [`waveform.js`](../../src/waveform.js)

One plain oscillator with a volume envelope. For chip sounds, simple plucks, sub tones and test tones. Very light on the computer.

![The Waveform panel](../images/waveform.png)

## The eight shapes

| Shape | What it is like |
| --- | --- |
| Sine | One pure tone, no overtones |
| Triangle | Soft. Odd overtones that fade fast |
| Sawtooth | Bright and full. Every overtone |
| Falling saw | The same sound, turned round |
| Square | Hollow. Odd overtones only |
| Pulse | Nasal and thin when narrow |
| White noise | Hiss, with even energy. Hats and wind |
| Pink noise | Softer hiss with more low end. Surf |

## Settings

<!-- settings:waveform -->

**Shape**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Shape | Sine, Triangle, Sawtooth, Falling saw, Square, Pulse, White noise, Pink noise | Sine | The wave the oscillator repeats. |

**Pitch**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Pulse width | 5% to 95% | 25% | How much of each turn a Pulse spends up. 50% is a square. Shows for Pulse only. |
| Octave | −3 to +3 | 0 | Pitch in octaves. |
| Semitones | −12 to +12 | 0 | Pitch in semitones. |
| Fine | −50 ct to +50 ct | 0 ct | Pitch in hundredths of a semitone. |

**Volume envelope**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Attack | 1 ms to 5.00 s | 5 ms | How long the sound takes to reach the top. |
| Decay | 1 ms to 5.00 s | 200 ms | How long it takes to fall to Sustain. |
| Sustain | 0% to 100% | 80% | Where it stays while the key is held. |
| Release | 1 ms to 8.00 s | 120 ms | How long it takes to end after the key is let go. |

**Output**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Level | 0% to 150% | 80% | Volume of the module, before the effects chain. |

<!-- /settings -->

## Presets

<!-- presets:waveform -->

| Group | Presets |
| --- | --- |
| Plain | Sine, Triangle, Sawtooth, Square |
| Shaped | Test tone, Chip lead, Soft swell, Saw pluck, Low hum, Hi-hat tick, Surf |

<!-- /presets -->

## Good to know

It has no filter, cables or effects of its own. Use [Subtractive](subtractive.md) when a sound should move.
