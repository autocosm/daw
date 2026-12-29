# Width

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 70 · Code: [`width.js`](../../src/width.js) and [`width-view.js`](../../src/width-view.js)

Sets how far the sound spreads between the speakers, in up to four bands beside each other. For the master, a bus or a single track.

![The Width panel](../images/width.png)

**Width** turns the sides of a band up or down. **Spread** makes new sides out of the middle, so a mono sound can become wide. The middle itself never changes, so the song sounds the same on a single speaker whatever you set.

## Settings of a band

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Width | 0% to 200% | 100% | How strong the sides are. 0% is mono. |
| Spread | 0% to 100% | 0% | New sides, made from the middle. |
| Pan | Left to right | Center | Moves only this band. |
| Borders | 30 Hz to 16 kHz | 150 Hz and 4 kHz | Where the bands meet. It starts with three bands. |

## Two buttons that listen

- **Set borders** listens for 5 seconds and puts the borders where the sound has the least, so that no instrument is cut in half.
- **Make mono-safe** listens for 5 seconds and narrows the bands that lose too much in mono.

To hear one band alone, click the **S** beside it in the picture, or hold it down for as long as you want to listen.

## Settings

<!-- settings:width -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| All | 0% to 200% | 100% | Scales the width and the spread of every band together. 0% is mono. |
| Mono below | Off to 500 Hz | Off | Everything below this goes to the middle, whatever the bands say. |
| Spread by | Smooth, Delay | Smooth | How Spread makes new width: by turning phases, or with a short delay. |
| Delay | 1 ms to 30 ms | 12 ms | How late the delayed copy is. Longer is wider, and in the end you hear it as a double. Shows with Delay. |

<!-- /settings -->

## Presets

<!-- presets:width -->

| Preset | What it sets |
| --- | --- |
| Neutral | the settings a new one starts with |

**Master**

| Preset | What it sets |
| --- | --- |
| Gentle master | width: below 120 Hz mono, above 4.0 kHz 115% |
| Wide master | width: below 150 Hz mono, 150 Hz to 4.0 kHz 112%, above 4.0 kHz 135% |
| Modern and wide | width: below 110 Hz mono, 110 Hz to 600 Hz 95%, 600 Hz to 5.0 kHz 120%, above 5.0 kHz 145%; spread: above 5.0 kHz 10% |
| Open highs | width: above 5.0 kHz 140% |
| Firm center | width: below 120 Hz mono, 120 Hz to 900 Hz 80%, above 5.0 kHz 120% |

**Repair**

| Preset | What it sets |
| --- | --- |
| Mono lows | mono below 120 Hz |
| Safe for vinyl | width: below 250 Hz mono, 250 Hz to 5.0 kHz 95%, above 5.0 kHz 85%; mono below 150 Hz |
| Safe for clubs | width: below 200 Hz mono, 200 Hz to 4.0 kHz 90%; mono below 120 Hz |
| Calm the highs | width: above 5.0 kHz 65% |
| Mix that is too wide | width: below 150 Hz 30%, 150 Hz to 4.0 kHz 75%, above 4.0 kHz 70% |
| Mono | width: everything mono |

**Make it wide**

| Preset | What it sets |
| --- | --- |
| Mono sound, now stereo | spread: 150 Hz to 4.0 kHz 45%, above 4.0 kHz 60% |
| Doubled by a delay | spread: 200 Hz to 4.0 kHz 50%, above 4.0 kHz 50%; by a delay of 16 ms |
| Air around it | spread: above 6.0 kHz 50% |

**Voice**

| Preset | What it sets |
| --- | --- |
| Lead voice, a little wider | width: below 250 Hz mono; spread: 250 Hz to 5.0 kHz 10%, above 5.0 kHz 25% |
| Backing voices to the sides | width: below 250 Hz 30%, 250 Hz to 4.0 kHz 160%, above 4.0 kHz 180%; spread: 250 Hz to 4.0 kHz 20%, above 4.0 kHz 30% |

**Instruments**

| Preset | What it sets |
| --- | --- |
| Drums, wide cymbals | width: below 200 Hz mono, above 5.0 kHz 150% |
| Bass, wide on top | width: below 200 Hz mono; spread: 200 Hz to 1.5 kHz 15%, above 1.5 kHz 40%; mono below 150 Hz |
| Guitar wall | width: below 180 Hz 40%, 180 Hz to 5.0 kHz 150%, above 5.0 kHz 130%; spread: 180 Hz to 5.0 kHz 15% |
| Pad all around | width: below 200 Hz 60%, 200 Hz to 4.0 kHz 150%, above 4.0 kHz 170%; spread: 200 Hz to 4.0 kHz 25%, above 4.0 kHz 35% |
| Piano, not so wide | width: below 200 Hz 20%, 200 Hz to 4.0 kHz 65%, above 4.0 kHz 75% |

<!-- /presets -->

## Good to know

**Smooth** stays clean and has no echo, which suits a master, voices and pads. **Delay** sounds like a second player at 10 to 20 ms, and can add a small echo to drums. **Hear in mono** and **Listen** are only for listening, and are never saved or exported.
