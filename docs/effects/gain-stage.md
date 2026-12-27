# Gain Stage

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 67 · Code: [`gain.js`](../../src/gain.js) and [`gain-view.js`](../../src/gain-view.js)

What a mixing desk does to a sound before anything else: its level, its polarity, its two sides, and no rumble. When you add it, it goes to the front of the chain.

![The Gain Stage panel](../images/gain-stage.png)

## Set gain

Press Play, then **Set gain**. It listens to 5 seconds of sound, leaves out the pauses, and brings the average to −18 dB, unless that would take the peaks over −6 dB. That is the level the presets of compressors and saturation are made for.

**In mono** shows how much of the sound is lost on a single speaker.

## Settings

<!-- settings:gain -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Sound | Stereo, Mono | Stereo | Mono puts both sides together and plays them on both speakers. |
| Polarity | Normal, Flip both, Flip L, Flip R | Normal | Turns the wave of both sides, or of one side, upside down. |
| Sides | As they are, Swapped, L on both, R on both | As they are | What goes to which speaker: as recorded, left and right swapped, or one side on both. |
| Gain | −36 dB to +36 dB | 0 dB | How much louder or softer. The middle of the slider is wider, for small steps. |
| Low cut | Off to 400 Hz | Off | Takes out rumble below this, 12 dB per octave. |

<!-- /settings -->

## Presets

<!-- presets:gain -->

| Preset | What it sets |
| --- | --- |
| Neutral | the settings a new one starts with |
| Mono check | mono |
| Flip polarity | polarity flipped on both sides |
| Quiet recording | gain +12 dB |
| Room before the master | gain −6 dB |
| No rumble | low cut 30 Hz |
| Voice, no rumble | low cut 80 Hz |
| Swap sides | left and right change places |
| Repair hollow stereo | polarity flipped on the right |
| Left side only | the left on both speakers |
| Right side only | the right on both speakers |

<!-- /presets -->

## Good to know

If the master is still in mono after a check, the Export window says so. To move a sound in time or turn its phase, use [Phase Control](phase-control.md).
