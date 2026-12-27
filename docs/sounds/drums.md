# Drums

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 55 · Code: [`drums.js`](../../src/drums.js) and [`drum-view.js`](../../src/drum-view.js) and [`kits.js`](../../src/kits.js)

A drum machine with up to 16 drums. Each can be a General MIDI instrument, a synth or a sound file. Its patterns are ordinary note blocks on the timeline.

![The Drums panel](../images/drums.png)

## The step grid

- Click a step for a hit. Drag sideways to paint, and up or down for how hard it hits.
- **Grid** sets the length of a step: 1/8, 1/16, 1/32 or triplets.
- **Roll** puts 2, 3, 4, 6 or 8 hits into one step, even, louder or softer.
- **Swing** moves every second sixteenth later. At 100% it is a triplet feel.

## The five kits

Pans are as the audience hears them. Changing the kit replaces every drum, and Undo brings the last one back. **Save…** keeps the drums as a kit of your own, in this browser.

<!-- kits -->

| Kit | Drums, each with its kind of sound and its pan |
| --- | --- |
| Studio kit | Kick (MIDI, center), Snare (MIDI, 5 R), Clap (MIDI, 15 L), Closed hat (MIDI, 30 R), Open hat (MIDI, 30 R), Low tom (MIDI, 35 L), High tom (MIDI, 25 R), Crash (MIDI, 45 R), Ride (MIDI, 45 L), Cowbell (MIDI, 20 R) |
| Analog kit | Kick (synth, center), Snare (synth, 5 R), Clap (synth, 15 L), Closed hat (synth, 25 R), Open hat (synth, 25 R), Low tom (synth, 40 L), High tom (synth, 35 R), Side stick (synth, 30 L), Cowbell (synth, 40 R), Crash (synth, 20 L) |
| Mixed kit | Kick (synth, center), Snare (MIDI, 5 R), Clap (synth, 20 L), Closed hat (MIDI, 25 R), Open hat (MIDI, 25 R), Low tom (synth, 40 L), High tom (synth, 35 R), Crash (MIDI, 40 R), Tambourine (MIDI, 35 L), Cowbell (MIDI, 25 L) |
| Trap kit | Sub kick (synth, center), Snare (synth, center), Clap (synth, 10 L), Closed hat (synth, 15 R), Low hat (synth, 20 L), Open hat (synth, 15 R), Side stick (synth, 40 L), Wood tap (synth, 45 R), Low tom (synth, 30 L), High tom (synth, 30 R), Crash (synth, 30 R) |
| Percussion kit | Frame drum (synth, center), Open conga (synth, 20 L), Muted conga (synth, 20 L), Shaker (synth, 50 R), Tambourine (MIDI, 50 L), Low conga (synth, 35 L), Low bongo (synth, 25 R), High bongo (synth, 35 R), Woodblock (synth, 15 R), Claves (synth, 10 L), Bell (synth, 60 R) |

<!-- /kits -->

## The sounds of synth drums

Deep kick, Punchy kick, Tight snare, Noise clap, Synth closed hat, Synth open hat, Synth low tom, Synth high tom, Synth cowbell, Rim click, Long sub kick, Snap snare, Crisp hat, Synth cymbal, Hand drum, Wood tap, Synth shaker and Zap. Any preset of [Subtractive](subtractive.md) works as a drum too.

## The Mix view

![The Mix view of the drum machine](../images/drums-mix.png)

**Mix** shows a row of volume, pan, output and sends for each drum in place of the steps. A drum can play into a bus of its own, or be split out to a track of its own.

## Settings of a drum

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Volume | −∞ to +6 dB | 0 dB | How loud this drum is. |
| Pan | 100 L to 100 R | By kit | Where it sits between left and right. |
| Pitch | −24 st to +24 st | 0 st | Tuning. A sound file also gets shorter or longer. |
| Decay | 20 ms to 4 s, then Full | Full | Cuts the sound short. |
| Drop | 0 st to 60 st | By sound | Synth only. How far the pitch falls at the start, as in a kick or a tom. |
| Time | 5 ms to 500 ms | By sound | Synth only. How long that fall takes. |
| Start, End | 0% to 100% | 0%, 100% | Sound file only. Which part of the file plays. |
| Cuts off | None, Group 1 to 3 | By kit | Drums of one group stop each other. |
| MIDI note | C−1 to G9 | By kit | The note that plays it. |
| Plays into | The machine or a bus | The machine | On a bus the drum has the effects of that bus, not those of the track. |
| Send | −∞ to +6 dB | −12 dB | How much also goes to another bus. |

## Settings of the machine

<!-- settings:drums -->

**Machine**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Swing | 0% to 100% | 0% | How late every second sixteenth comes, for the whole track. At 100% it is a triplet feel. |
| Level | 0% to 150% | 80% | Volume of the machine, before the effects chain. |

<!-- /settings -->
