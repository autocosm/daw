# Graphic EQ

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 64 · Code: [`graphic.js`](../../src/graphic.js) and [`graphic-view.js`](../../src/graphic-view.js)

Ten sliders, one for each octave. The quick and light equalizer, for when a sound should lean one way or another and you don't need to aim. It adds no delay.

![The Graphic EQ panel](../images/graphic-eq.png)

## The ten sliders

31.5, 63, 125, 250 and 500 Hz, and 1, 2, 4, 8 and 16 kHz, each from −12 dB to +12 dB. Drag a slider, or drag across an empty part of the picture to draw a line that the sliders follow.

## The three curves

| Curve | How neighbors act together |
| --- | --- |
| Exact | The sound ends up exactly where the sliders are |
| Punchy | Small moves are wide, big ones narrow, so a push stays on its spot |
| Broad | Wide and soft. It reaches far to both sides, and neighbors add up |

## Settings

<!-- settings:graphic -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Curve | Exact, Punchy, Broad | Exact | How neighbors act together. |
| Loudness | As it comes, Kept | As it comes | Kept turns the whole down when you boost and up when you cut, so that you compare tone and not volume. It is worked out from the curve. |
| Amount | 0% to 200% | 100% | Scales all ten sliders at once, from nothing to twice as far. |
| Color | 0% to 100% | 0% | Adds a little saturation, more on loud sounds. At 0% there is none. |
| Output | −12 dB to +12 dB | 0 dB | Level of the whole effect. |

<!-- /settings -->

## Presets

<!-- presets:graphic -->

| Preset | What it sets |
| --- | --- |
| Flat | the settings a new one starts with |
| Smile | 31.5 Hz +4 dB, 63 Hz +5 dB, 125 Hz +2.5 dB, 500 Hz −2 dB, 1 kHz −2.5 dB, 2 kHz −1 dB, 4 kHz +1.5 dB, 8 kHz +4 dB, 16 kHz +5 dB |
| Less mud | 125 Hz −1 dB, 250 Hz −4 dB, 500 Hz −2 dB |
| Less boxy | curve punchy, 250 Hz −2 dB, 500 Hz −5 dB, 1 kHz −1.5 dB |
| Voice up front | 31.5 Hz −9 dB, 63 Hz −5 dB, 250 Hz −2 dB, 2 kHz +2.5 dB, 4 kHz +3 dB, 8 kHz +1.5 dB |
| Kick and snap | curve punchy, 63 Hz +6 dB, 250 Hz −4 dB, 500 Hz −3 dB, 4 kHz +5 dB |
| Snare crack | curve punchy, 31.5 Hz −8 dB, 63 Hz −4 dB, 250 Hz +3 dB, 500 Hz −3 dB, 4 kHz +5 dB, 8 kHz +2 dB |
| Bass on small speakers | 31.5 Hz −4 dB, 63 Hz +1 dB, 125 Hz +3 dB, 250 Hz +1.5 dB, 1 kHz +3 dB, 2 kHz +1.5 dB, color 40% |
| Guitars make room | 31.5 Hz −8 dB, 63 Hz −5 dB, 250 Hz −1.5 dB, 2 kHz −2.5 dB, 4 kHz −1 dB |
| Warm | curve broad, 125 Hz +1.5 dB, 250 Hz +1 dB, 4 kHz −1 dB, 8 kHz −1.5 dB, color 50% |
| Air | curve broad, 8 kHz +1 dB, 16 kHz +3.5 dB |
| Take off the edge | 2 kHz −1.5 dB, 4 kHz −3 dB, 8 kHz −1.5 dB |
| Clean up a reverb | 31.5 Hz −12 dB, 63 Hz −10 dB, 125 Hz −6 dB, 250 Hz −3 dB, 8 kHz −3 dB, 16 kHz −6 dB |
| Finish a mix | curve broad, loudness kept, 63 Hz +0.8 dB, 250 Hz −0.7 dB, 8 kHz +0.7 dB, 16 kHz +1.2 dB, color 15% |

<!-- /presets -->

## Good to know

For steep cuts, one exact spot, separate sides or ducking, use the [EQ](eq.md).
