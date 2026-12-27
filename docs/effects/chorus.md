# Chorus

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 108 · Code: [`modulation.js`](../../src/modulation.js) and [`modulation-view.js`](../../src/modulation-view.js)

Adds copies that drift slightly late and out of tune, as if several people played the same part. Widens and thickens.

![The Chorus panel](../images/chorus.png)

With two voices, one goes up as the other goes down, one on each side. More voices are spread evenly from left to right. One voice at a Mix of 100% is vibrato.

## Settings

<!-- settings:chorus -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Voices | 1, 2, 3, 4, 6 | 2 | How many copies there are. |
| Speed | Free, Tempo | Free | Free sets the speed in Hz, Tempo in note lengths. |
| Shape | Sine, Triangle | Sine | Sine lingers at the ends, Triangle moves evenly. |
| Speed | 0.02 Hz to 8 Hz | 0.6 Hz | Sweeps per second. Shows with Free. |
| One sweep | 8/1 to 1/16 | 1/1 | How long one sweep takes. Shows with Tempo. |
| Delay | 2 ms to 45 ms | 12 ms | How late the copies are on average. |
| Depth | 0 ms to 10 ms | 2 ms | How far they drift around that. More depth or speed is more out of tune. |
| Width | 0% to 100% | 100% | How far the copies spread to left and right. |
| Low cut | 20 Hz to 1.0 kHz | 20 Hz | Everything below this stays plain and centered. |
| High cut | 1.0 kHz to 20.0 kHz | 12.0 kHz | Darkens the copies. |
| Mix | 0% to 100% | 50% | Up to 50% the dry sound stays full. At 100% only the copies are left, which with one voice is vibrato. |

<!-- /settings -->

## Presets

<!-- presets:chorus -->

| Preset | What it sets |
| --- | --- |
| Two wide voices | the settings a new one starts with |
| Lush six | 6 voices, speed 0.35 Hz, delay 18 ms, depth 3.5 ms, low cut 120 Hz |
| Clean guitar | speed 0.9 Hz, delay 8 ms, depth 1.6 ms, high cut 9.0 kHz |
| Vocal thickener | 4 voices, speed 0.25 Hz, delay 24 ms, depth 1.6 ms, low cut 250 Hz, high cut 9.0 kHz, mix 30% |
| Bass, lows kept | speed 0.5 Hz, delay 11 ms, low cut 300 Hz, high cut 6.0 kHz, mix 40% |
| String machine | 3 voices, speed 0.7 Hz, delay 9 ms, depth 2.8 ms, high cut 10.0 kHz, mix 60% |
| Widen the pad | 6 voices, speed 0.12 Hz, delay 30 ms, depth 6 ms, low cut 200 Hz |
| Doubled take | 1 voice, speed 0.2 Hz, delay 30 ms, low cut 100 Hz, mix 40% |
| Bar-long waves | 4 voices, in tempo, delay 15 ms, depth 4 ms |
| Vibrato | 1 voice, speed 5.2 Hz, delay 5 ms, depth 0.6 ms, high cut 20.0 kHz, mix 100% |
| Out of tune | 3 voices, Triangle, speed 1.6 Hz, delay 14 ms, depth 4 ms, mix 55% |

<!-- /presets -->
