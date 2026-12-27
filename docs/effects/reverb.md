# Reverb

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 90 · Code: [`reverb.js`](../../src/reverb.js) and [`fx-views.js`](../../src/fx-views.js)

Puts the sound in a space. Rooms, halls and plates from a fifth of a second to ten seconds long.

![The Reverb panel](../images/reverb.png)

## The three spaces

| Space | What it is like |
| --- | --- |
| Room | Close walls. The first echoes come at once and give a sense of place |
| Hall | Distant walls. The echoes are spread out and the sound swells in |
| Plate | No walls. Dense from the first moment, which suits voices and snares |

## Settings

<!-- settings:reverb -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Space | Room, Hall, Plate | Hall | Room has close early echoes, Hall builds up slowly with distant ones, Plate is dense at once with none. |
| Decay | 200 ms to 10.00 s | 2.20 s | How long it takes to fall by 60 dB. |
| Pre-delay | 0 ms to 200 ms | 15 ms | Silence before the room answers. It keeps words and hits clear. |
| Brightness | 800 Hz to 18.0 kHz | 6.0 kHz | How much treble the room has. It also darkens as it dies away. |
| Low cut | 20 Hz to 800 Hz | 120 Hz | Keeps bass out of the room, which is where mud comes from. |
| Width | 0% to 100% | 100% | From mono to fully wide. |
| Mix | 0% to 100% | 25% | Up to 50% the dry sound stays full and the room is added. Above that the dry sound fades out. |

<!-- /settings -->

## Presets

<!-- presets:reverb -->

| Preset | What it sets |
| --- | --- |
| Hall | the settings a new one starts with |
| Small room | room, decay 500 ms, pre-delay 0 ms, brightness 7.0 kHz, low cut 150 Hz, mix 20% |
| Drum room | room, decay 900 ms, pre-delay 4 ms, brightness 9.0 kHz, low cut 200 Hz, mix 18% |
| Vocal plate | plate, decay 1.60 s, pre-delay 30 ms, brightness 9.5 kHz, low cut 220 Hz, mix 22% |
| Bright plate | plate, decay 2.80 s, pre-delay 10 ms, brightness 15.0 kHz, low cut 300 Hz |
| Cathedral | decay 6.50 s, pre-delay 40 ms, brightness 4.2 kHz, low cut 160 Hz, mix 35% |
| Endless wash | decay 10.00 s, pre-delay 60 ms, brightness 3.0 kHz, low cut 250 Hz, mix 60% |
| Air for the master | room, decay 700 ms, pre-delay 8 ms, brightness 12.0 kHz, low cut 400 Hz, mix 7% |

<!-- /presets -->

## Good to know

For a decay that differs by frequency, or gated, reversed and frozen tails, use the [Advanced Reverb](advanced-reverb.md).
