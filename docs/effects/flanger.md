# Flanger

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 106 · Code: [`modulation.js`](../../src/modulation.js) and [`modulation-view.js`](../../src/modulation-view.js)

Mixes the sound with a copy a few thousandths of a second late, and moves that delay. From a gentle shimmer to a jet plane.

![The Flanger panel](../images/flanger.png)

**Normal** keeps the bass. **Inverted** puts the notches where the peaks were, so the bass thins. Feedback sharpens the peaks until they ring.

## Settings

<!-- settings:flanger -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Phase | Normal, Inverted | Normal | Normal reinforces the bass. Inverted cancels it, for a hollow sound. |
| Speed | Free, Tempo | Free | Free sets the speed in Hz, Tempo in note lengths. |
| Shape | Sine, Triangle | Sine | Sine lingers at the ends, Triangle moves evenly. |
| Speed | 0.02 Hz to 8 Hz | 0.2 Hz | Sweeps per second. Shows with Free. |
| One sweep | 8/1 to 1/16 | 1/1 | How long one sweep takes. Shows with Tempo. |
| From | 0.2 ms to 15 ms | 0.4 ms | The shortest delay, where the notches sit highest. |
| To | 0.2 ms to 15 ms | 5 ms | The longest delay. |
| Feedback | −95% to 95% | 40% | Makes the notches ring, up to a metallic whistle. |
| Stereo | 0° to 180° | 60° | How far the right side runs ahead of the left. |
| Low cut | 20 Hz to 1.0 kHz | 20 Hz | Everything below this is left alone. |
| Mix | 0% to 100% | 50% | 50% gives the deepest notches. At 100% only the delayed sound is left. |

<!-- /settings -->

## Presets

<!-- presets:flanger -->

| Preset | What it sets |
| --- | --- |
| Slow sweep | the settings a new one starts with |
| Jet plane | triangle, speed 0.08 Hz, from 0.2 ms, to 8 ms, feedback 75%, stereo 40°, low cut 80 Hz |
| Tape against tape | triangle, speed 0.1 Hz, from 0.2 ms, to 4 ms, feedback 0%, stereo 0° |
| Hollow tube | inverted, speed 0.12 Hz, from 0.6 ms, to 4.5 ms, feedback 70%, stereo 90° |
| Metal ring | speed 0.05 Hz, from 1.2 ms, to 3 ms, feedback 90%, low cut 200 Hz, mix 40% |
| Clean guitar | speed 0.35 Hz, from 0.8 ms, to 4.5 ms, feedback 25%, stereo 120°, low cut 100 Hz, mix 40% |
| Bass, lows kept | speed 0.18 Hz, from 0.5 ms, to 6 ms, feedback 45%, stereo 90°, low cut 280 Hz |
| Cymbal shimmer | speed 0.5 Hz, from 0.2 ms, to 1.4 ms, feedback 50%, stereo 150°, low cut 800 Hz, mix 40% |
| Four-bar rise | in tempo, Triangle, one sweep 4/1, from 0.3 ms, to 9 ms, feedback 65%, stereo 30°, low cut 100 Hz |
| Quick warble | speed 5 Hz, from 1 ms, to 2 ms, feedback 0%, stereo 180°, mix 100% |
| Barely there | speed 0.15 Hz, from 0.8 ms, to 3 ms, feedback 0%, stereo 90°, low cut 200 Hz, mix 20% |

<!-- /presets -->
