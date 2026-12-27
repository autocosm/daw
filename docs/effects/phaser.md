# Phaser

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 104 · Code: [`modulation.js`](../../src/modulation.js) and [`modulation-view.js`](../../src/modulation-view.js)

Sweeps a row of notches through the sound. A soft swirl on keys and guitars, or a vowel-like sweep with feedback.

![The Phaser panel](../images/phaser.png)

The sweep takes its place from the song, so a bar sounds the same every time and in the export. A phaser has a few notches where it wants them. A [flanger](flanger.md) has an even comb.

## Settings

<!-- settings:phaser -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Stages | 2, 4, 6, 8, 12 | 4 | Two stages make one notch, so 12 make six. |
| Speed | Free, Tempo | Free | Free sets the speed in Hz, Tempo in note lengths. |
| Shape | Sine, Triangle | Sine | Sine lingers at the ends, Triangle moves evenly. |
| Speed | 0.02 Hz to 10 Hz | 0.3 Hz | Sweeps per second. Shows with Free. |
| One sweep | 8/1 to 1/16 | 1/1 | How long one sweep takes. Shows with Tempo. |
| From | 40 Hz to 12.0 kHz | 250 Hz | One end of the sweep. |
| To | 40 Hz to 12.0 kHz | 2.5 kHz | The other end. |
| Feedback | −95% to 95% | 30% | Sends the result round again for sharper peaks. Below zero, the peaks fall elsewhere. |
| Stereo | 0° to 180° | 60° | How far the right side runs ahead of the left. |
| Low cut | 20 Hz to 1.0 kHz | 20 Hz | Everything below this is left alone. |
| Mix | 0% to 100% | 50% | 50% gives the deepest notches. At 100% only the moving part is left. |

<!-- /settings -->

## Presets

<!-- presets:phaser -->

| Preset | What it sets |
| --- | --- |
| Slow drift | the settings a new one starts with |
| Four-stage pedal | speed 0.55 Hz, from 350 Hz, to 3.2 kHz, feedback 0%, stereo 0° |
| Script guitar | triangle, speed 0.8 Hz, from 500 Hz, to 2.6 kHz, feedback 15%, stereo 0° |
| Electric piano swirl | 6 stages, speed 0.9 Hz, from 300 Hz, to 3.6 kHz, feedback 35%, stereo 150°, low cut 120 Hz |
| Deep twelve-stage | 12 stages, speed 0.12 Hz, from 180 Hz, to 3.0 kHz, feedback 45%, stereo 90° |
| Resonant sweep | 8 stages, Triangle, speed 0.15 Hz, from 200 Hz, to 5.0 kHz, feedback 80%, stereo 40°, low cut 100 Hz |
| Narrow notches | 8 stages, speed 0.25 Hz, from 300 Hz, to 4.0 kHz, feedback −70%, stereo 90° |
| Two-bar wash | 6 stages, in tempo, one sweep 2/1, to 6.0 kHz, feedback 50%, stereo 120°, low cut 150 Hz |
| Pulse in eighths | in tempo, one sweep 1/8, from 400 Hz, to 2.8 kHz, feedback 40%, stereo 90° |
| Fast wobble | speed 5.5 Hz, from 600 Hz, to 1.8 kHz, feedback 20%, stereo 180°, mix 100% |
| Air on cymbals | 6 stages, speed 0.2 Hz, from 3.0 kHz, to 11.0 kHz, stereo 120°, low cut 900 Hz, mix 35% |

<!-- /presets -->
