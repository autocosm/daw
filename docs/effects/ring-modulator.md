# Ring Modulator

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 113 · Code: [`ring.js`](../../src/ring.js) and [`ring-view.js`](../../src/ring-view.js)

Multiplies the sound with a second wave, the carrier. Every tone turns into two others, one lower and one higher. Bells, robots and radios, or a plain tremolo.

![The Ring Modulator panel](../images/ring-modulator.png)

## The five kinds

| Kind | What becomes of a tone |
| --- | --- |
| Ring | Both new tones. The old one is gone |
| AM | Both, and the old one stays. With a slow carrier this is tremolo |
| Shift up | Only the higher one |
| Shift down | Only the lower one |
| Split | Lower on the left, higher on the right |

With **Pitch** set to Note, the carrier can match the key of a part and stay in tune with it. Under **Carrier**, choose another track to multiply the two with each other, which works with Ring and AM.

## Settings

<!-- settings:ring -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Kind | Ring, AM, Shift up, Shift down, Split | Ring | What becomes of the two new tones. |
| Shape | Sine, Triangle, Square, Saw | Sine | The wave of the carrier. Any but Sine adds more tones. Shows with Ring and AM. |
| Pitch | Free, Note | Free | Free sets the carrier in Hz, Note as a key. |
| Sweep | Free, Tempo | Free | Free sets the sweep in Hz, Tempo in note lengths. |
| Frequency | 0.5 Hz to 8.0 kHz | 440 Hz | The carrier. Under about 20 Hz you hear movement, above it new tones. Shows with Free. |
| Note | C0 to C8 | A3 | The carrier as a key. Shows with Note. |
| Spread | 0 Hz to 40 Hz | 0 Hz | Sets the carrier a little apart on the left and right. |
| Sweep speed | 0.05 Hz to 20 Hz | 0.5 Hz | Sweeps per second. Shows with Free. |
| One sweep | 8/1 to 1/16 | 1/1 | How long one sweep takes. Shows with Tempo. |
| Sweep depth | 0% to 100% | 0% | How far the sweep moves the carrier. |
| Low cut | 20 Hz to 2.0 kHz | 20 Hz | Takes the lows out of the new tones only. |
| High cut | 500 Hz to 20.0 kHz | 20.0 kHz | Takes the highs out of the new tones only. |
| Mix | 0% to 100% | 50% | Up to 50% the dry sound stays full. At 100% only the new tones are left. |

<!-- /settings -->

## Presets

<!-- presets:ring -->

| Preset | What it sets |
| --- | --- |
| Metal bell | the settings a new one starts with |
| Robot voice | triangle, frequency 55 Hz, low cut 120 Hz, high cut 7.0 kHz, mix 80% |
| Angry robot | frequency 30 Hz, low cut 150 Hz, high cut 5.0 kHz, mix 100% |
| Mistuned radio | shift up, frequency 140 Hz, low cut 350 Hz, high cut 3.2 kHz, mix 100% |
| Tremolo | aM, frequency 5 Hz, mix 60% |
| Flying saucer | frequency 620 Hz, sweep speed 0.35 Hz, sweep depth 80%, high cut 9.0 kHz, mix 60% |
| Endless rise | shift up, frequency 0.5 Hz |
| Two sides apart | split, frequency 3 Hz, low cut 150 Hz, mix 40% |
| Gongs | frequency 1.1 kHz, spread 9 Hz, high cut 10.0 kHz, mix 40% |
| Clanging drums | square, frequency 310 Hz, low cut 250 Hz, high cut 8.0 kHz, mix 30% |
| In tune with A | note, mix 45% |
| Two-bar dive | in tempo, frequency 900 Hz, one sweep 2/1, sweep depth 95%, high cut 7.0 kHz |
| Broken machine | saw, frequency 95 Hz, sweep speed 7 Hz, sweep depth 55%, high cut 4.5 kHz, mix 70% |

<!-- /presets -->
