# Saturation

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 96 · Code: [`saturation.js`](../../src/saturation.js) and [`fx-views.js`](../../src/fx-views.js)

Bends the wave, which adds overtones. From a little warmth through tape and tube color to fuzz and folded waves.

![The Saturation panel](../images/saturation.png)

## The eleven types

| Type | What it is like |
| --- | --- |
| Glass | One new overtone only, an octave up. Clean shine |
| Tape | Soft and round |
| Iron | A transformer. Low notes bend first |
| Valve | Uneven, so it adds the warm octave |
| Pentode | A fast corner, as in a guitar amp |
| Clip | Clean up to a point, then soft |
| Diode | Gives way slowly. A drive pedal |
| Fuzz | Square and rough |
| Hard | Cut off flat at the top |
| Fold | Too loud turns back on itself. Metallic |
| Kernel | The octave stays in the lows, the third in the highs |

Try Tape or Iron first on a bus or the master, Valve on voices, Clip or Diode on bass, and Pentode on guitars.

## Settings

<!-- settings:saturation -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Type | Glass, Tape, Iron, Valve, Pentode, Clip, Diode, Fuzz, Hard, Fold, Kernel | Tape | The curve that bends the wave. |
| Drive | 0 dB to 40 dB | 6 dB | How hard the sound is pushed into the curve. The level is evened out, so more drive is not simply louder. |
| Tone | 500 Hz to 18.0 kHz | 18.0 kHz | A low-pass filter after the curve, to tame fizz. |
| Level | −24 dB to +12 dB | 0 dB | Volume of the bent sound. |
| Mix | 0% to 100% | 100% | Below 100%, the clean sound plays alongside, lined up in time. |

<!-- /settings -->

## Presets

<!-- presets:saturation -->

| Preset | What it sets |
| --- | --- |
| Warm tape | the settings a new one starts with |
| Tube glow | valve, drive 9 dB, tone 14.0 kHz |
| Vocal edge | valve, drive 15 dB, tone 9.0 kHz, mix 35% |
| Bass grit | clip, drive 16 dB, tone 4.5 kHz, mix 50% |
| Drum smash | drive 20 dB, tone 12.0 kHz, mix 45% |
| Overdrive | clip, drive 26 dB, tone 5.5 kHz |
| Fuzz box | fuzz, drive 34 dB, tone 4.2 kHz, level −3 dB |
| Master warmth | drive 3 dB, mix 60% |
| Glass sheen | glass, drive 18 dB, mix 70% |
| Iron preamp | iron, drive 8 dB |
| Guitar amp | pentode, drive 24 dB, tone 5.0 kHz |
| Drive pedal | diode, drive 26 dB, tone 4.5 kHz |
| Kernel color | kernel, drive 9 dB |
| Hard ceiling | hard, drive 10 dB |
| Wavefolder | fold, drive 22 dB, tone 9.0 kHz |

<!-- /presets -->

## Good to know

It works at four times the sample rate inside, which keeps new overtones from folding back as harsh tones. For the crunch of amplifiers and pedals, use [Distortion](distortion.md).
