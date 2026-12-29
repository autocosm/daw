# Multiband

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 81 · Code: [`multiband.js`](../../src/multiband.js) and [`multiband-view.js`](../../src/multiband-view.js)

A compressor for each part of the sound. Up to six bands turn loud parts down, lift quiet ones, or do the opposite, each in its own range. Made for the master, and useful on any track.

![The Multiband panel](../images/multiband.png)

## Four ways to react

| Choice | What happens | Good for |
| --- | --- | --- |
| Compress, Down | Loud parts down | Peaks, harshness and boom |
| Compress, Up | Quiet parts up | Detail and room, while the peaks stay |
| Expand, Down | Quiet parts down | Hum, spill and long tails |
| Expand, Up | Loud parts up | Hits in a mix that was squeezed |

At an Amount of 100%, a band never moves by more than its **Range**.

## Settings of a band

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Works on | Stereo, L and R apart, Mid, Side | Stereo | What the band changes. |
| Threshold | −80 dB to 0 dB | −24 dB | The level where the band starts to react. |
| Range | −30 dB to +30 dB | −6 dB | The most it moves the sound. |
| Ratio | 1:1 to 20:1 | 2:1 | How strongly it reacts past the threshold. |
| Knee | 0 dB to 30 dB | 8 dB | How gradually it starts around the threshold. |
| Gain | −18 dB to +18 dB | 0 dB | Turns the band up or down all the time. |
| Attack | 0.2 ms to 300 ms | 20 ms | How soon it reacts. Slower lets the hit through. |
| Release | 10 ms to 1 s | 150 ms | How soon it lets go. Too short can make the bass rough. |
| Reacts to | Own band, A range, Other track | Own band | What the band listens to. |
| Follows | Peaks, Average | Peaks | Peaks catches every hit. Average moves with the loudness. |
| Slope | 12, 24 or 48 dB | 24 dB | How steep the edges are, in dB per octave. |

## Two buttons that listen

- **Set thresholds**, pressed while the loudest part plays, puts each threshold where the band does about half of its Range.
- **Match level** sets Output so that the effect is as loud as without it, for a fair comparison.

## Hear one band

Pick a band, and an **S** appears beside it in the picture. Click it to hear only that band as it comes out, after compression. Hold it down to listen for that long, and move sideways to sweep the band. **Listen** does the same, but when the band reacts to another range or another track, it plays what the band reacts to.

## Natural or linear phase

Natural is instant, with soft edges. Linear has exact edges, but the sound comes 46, 93 or 186 ms later, and the other tracks wait.

## Settings

<!-- settings:multiband -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Amount | 0% to 200% | 100% | Scales the Range of every band at once. 0% stops all of them, 200% doubles them. The quickest way to do less or more. |
| Look-ahead | 0 ms to 20 ms | 0 ms | The sound waits this long and the levels do not, so a band has already moved when a peak arrives. Other tracks wait along. |
| Output | −24 dB to +24 dB | 0 dB | Volume at the end. Match level sets it for you. |

<!-- /settings -->

## Presets

<!-- presets:multiband -->

| Preset | What it sets |
| --- | --- |
| Gentle master | loud parts down: below 120 Hz by 4 dB, 120 Hz to 1.0 kHz by 3 dB, 1.0 kHz to 6.0 kHz by 3 dB, above 6.0 kHz by 3 dB |
| Empty | no bands yet. Double-click the picture to make one |

**Master**

| Preset | What it sets |
| --- | --- |
| Glue in four bands | loud parts down: below 150 Hz by 6 dB, 150 Hz to 1.2 kHz by 5 dB, 1.2 kHz to 7.0 kHz by 5 dB, above 7.0 kHz by 5 dB |
| Lift the quiet parts | quiet parts up: below 150 Hz by 3 dB, 150 Hz to 1.2 kHz by 4 dB, 1.2 kHz to 7.0 kHz by 4 dB, above 7.0 kHz by 5 dB |
| Dense and loud | quiet parts up: below 110 Hz by 8 dB, 110 Hz to 2.5 kHz by 9 dB, above 2.5 kHz by 10 dB; look-ahead 5 ms |
| Firm low end | loud parts down: below 110 Hz by 6 dB |
| Kick and bass apart | loud parts down: below 60 Hz by 3 dB, 60 Hz to 180 Hz by 6 dB |
| Less harsh | loud parts down: 2.2 kHz to 5.5 kHz by 5 dB |
| Sparkle that never hurts | loud parts down: above 8.0 kHz by 5 dB; always up: above 8.0 kHz by 2.5 dB |
| Punch back | loud parts up: below 140 Hz by 3 dB, 140 Hz to 4.0 kHz by 2 dB, above 4.0 kHz by 3 dB |
| Firm middle, open sides | always down: below 140 Hz on the sides by 12 dB; loud parts down: 140 Hz to 5.0 kHz in the middle by 3 dB; quiet parts up: above 2.5 kHz on the sides by 4 dB |
| Exact, linear phase | loud parts down: below 100 Hz by 4 dB, 100 Hz to 800 Hz by 3 dB, 800 Hz to 5.0 kHz by 3 dB, above 5.0 kHz by 3 dB; linear phase, medium; look-ahead 3 ms |

**Voice**

| Preset | What it sets |
| --- | --- |
| De-esser | loud parts down: 5.0 kHz to 10.5 kHz by 10 dB |
| Even voice | loud parts down: 90 Hz to 280 Hz by 6 dB, 280 Hz to 2.5 kHz by 5 dB, 2.5 kHz to 9.0 kHz by 5 dB |
| Too close to the microphone | loud parts down: 60 Hz to 260 Hz by 9 dB |
| Breath and air | quiet parts up: above 7.0 kHz by 6 dB |

**Drums**

| Preset | What it sets |
| --- | --- |
| Drum punch | loud parts up: below 120 Hz by 4 dB, 120 Hz to 1.5 kHz by 3 dB, above 1.5 kHz by 3 dB |
| Cymbals step back | loud parts down: above 5.0 kHz by 8 dB |
| Bring up the room | quiet parts up: below 200 Hz by 4 dB, 200 Hz to 4.0 kHz by 9 dB, above 4.0 kHz by 7 dB; look-ahead 4 ms |
| Shorter kick and toms | quiet parts down: below 180 Hz by 12 dB |

**Bass, guitar and keys**

| Preset | What it sets |
| --- | --- |
| Steady bass | loud parts down: below 160 Hz by 8 dB, 160 Hz to 900 Hz by 5 dB |
| Quieter strings and frets | loud parts down: 1.2 kHz to 6.0 kHz by 6 dB |
| Tight palm mutes | loud parts down: 70 Hz to 220 Hz by 8 dB |
| Less mud | loud parts down: 180 Hz to 480 Hz by 6 dB |
| Fuller keys | quiet parts up: 80 Hz to 500 Hz by 4 dB, 500 Hz to 5.0 kHz by 5 dB |

<!-- /presets -->

## Good to know

Phase and Look-ahead can't be automated, because they change how late the sound is.
