# Effects

Tracks, buses and the master can hold any number of effects, in any order. Each has a tab of its own below the tracks, after Sound and Piano roll, and the sound goes through them from left to right. **+** adds one, dragging a tab moves it, the dot on a tab switches it off and on, and the presets are listed on the left. In the Mixer the same chain runs from top to bottom. To give several tracks the same reverb or delay, put it on an effects bus and send some of each track there.

| | Effect | What it is for | Presets |
| --- | --- | --- | --- |
| **Tone** | [EQ](eq.md) | Eight bands on a graph, by side, linear phase, ducking | 12 |
| | [Graphic EQ](graphic-eq.md) | Ten sliders for broad strokes | 14 |
| **Level** | [Gain Stage](gain-stage.md) | Gain, polarity, mono, low cut, at the front of the chain | 11 |
| | [Compressor](compressor.md) | Five flavors, and it can react to another track | 12 |
| | [Multiband](multiband.md) | Up to six bands that compress or expand, up or down | 25 |
| | [Noise Gate](noise-gate.md) | Closes on hum and spill; also an expander and a ducker | 19 |
| | [Maximizer](maximizer.md) | Loudness to a goal, with true peaks under a ceiling | 11 |
| **Stereo and phase** | [Width](width.md) | Width, spread and pan in up to four bands | 22 |
| | [Phase Control](phase-control.md) | Lines up two microphones or tracks | 14 |
| | [De-Bleed](de-bleed.md) | Takes the sound of one microphone out of another | 22 |
| **Color** | [Saturation](saturation.md) | Eleven kinds of gentle warmth and grit | 15 |
| | [Distortion](distortion.md) | Nine voices and six cabinets, like a guitar rig | 28 |
| **Space** | [Reverb](reverb.md) | Room, hall and plate with a few knobs | 8 |
| | [Advanced Reverb](advanced-reverb.md) | Decay by frequency, gated, reversed, frozen | 15 |
| | [Delay](delay.md) | Echo, ping-pong, left/right, slapback, steps | 18 |
| **Movement** | [Envelope Filter](envelope-filter.md) | Auto-wah, wah pedal, talking vowels: a filter moved by the playing | 26 |
| | [Phaser](phaser.md) | Moving notches | 11 |
| | [Flanger](flanger.md) | A moving comb, up to a jet plane | 11 |
| | [Chorus](chorus.md) | One to six drifting copies | 11 |
| | [Rotary](rotary.md) | A turning horn and drum | 12 |
| | [Ring Modulator](ring-modulator.md) | Bells, robots, radios and tremolo | 13 |

## Hear one band alone

In EQ, Multiband, Width, the Noise Gate, the Envelope Filter and De-Bleed, an **S** appears in the picture beside the band you pick. Click it to hear only that band (in De-Bleed, what is taken out there), and click again to stop. Or hold it down to listen for that long, and move sideways to sweep the band through the sound. It is only for listening, and is never saved or exported.

## Words that come up often

- **Mix** is how much of an effect you hear. In Compressor, Saturation and Distortion it is a blend. In the others the dry sound stays full up to 50%.
- **Low cut** in Phaser, Flanger, Chorus and the Envelope Filter leaves everything below it alone, so the bass stays solid. In the reverbs, Delay and Ring Modulator it thins only the effect.
- **Tempo** makes sweeps and echoes follow the song in note lengths. "dot" is half as long again, and "trip" is a triplet.

**In the desktop app** 18 effects and their presets sound as they do in Chrome, and every setting has a plain knob. The Noise Gate, the Envelope Filter and De-Bleed are in the Chrome version only: the desktop app keeps them in the song, plays the track without them and says so. The pictures with points to drag are from the Chrome version. They come to the desktop app in [phase 5](../../README.md#status).

The settings and presets on these pages are read from the code. See [how to update them](../README.md#keeping-these-pages-up-to-date). For how the effects are built and how to add one, see the [developer notes](../development/effects.md).
