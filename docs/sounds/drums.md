# Drums

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 55 (the older layout, with the steps in the bottom panel) · Code: [`drums.js`](../../src/drums.js), [`drum-view.js`](../../src/drum-view.js), [`play-drums.js`](../../src/play-drums.js) and [`kits.js`](../../src/kits.js)

A group of up to 16 drums, each a track of its own with its volume, pan, mute, solo, effects and sends. A drum can be a General MIDI instrument, a synth or a sound file. The patterns are ordinary note blocks on the timeline.

![Drums in the Play view](../images/drums.png)

## Patterns and steps, in Play

Open **Play**, then **Drums**, or double-click a block of drums in Arrange.

- The strip on top shows the blocks in the song. Blocks that play the same have the same letter. Click one to open it, right-click it to repeat, delete or find it in Arrange. **+** makes a new pattern.
- Click a step for a hit. Drag sideways to paint, and up or down for how hard it hits.
- A change goes to every block with the same letter. Choose **Only this block** to make a variation, which gets a letter of its own.
- The steps show 2, 4 or 8 bars of the song, as many as fit the window, with a letter where each block begins. The block you click in is the one the buttons above work on. A click in an empty part makes a new block there.
- **Follow** keeps the block that plays in view. While you edit it waits a few seconds, and turned off it leaves the steps where they are.
- **Grid** sets the length of a step: 1/8, 1/16, 1/32 or triplets.
- **A click makes** one hit, or a roll of 2, 3, 4, 6 or 8, even, louder or softer. With the pointer on a step, the keys 1, 2, 3, 4, 6 and 8 do the same.
- **Swing** moves every second sixteenth later. At 100% it is a triplet feel.
- The name of a drum chooses it. The panel below then shows its sound, notes and effects. A double-click on the name edits it, and a right-click has the rest, such as **Fill every 2 steps** or **Split out as an audio track**.
- Drag a drum up or down by its name to put it in another place. Its steps, sound and color go along.

## In Arrange and in the Mixer

The group is one row until you open it with the arrow on its left. Then every drum has a slim row with its hits, and a strip in the Mixer, beside **All drums** for the whole group.

![The drums in the Mixer](../images/drums-mix.png)

- Effects on one drum work on that drum only, before its pan and volume. Effects on the group work on all of them together.
- **Solo** on a drum leaves out the other drums and the other tracks.
- Another track's compressor or EQ can react to a single drum, such as **Drums: Kick**.
- A drum can play into a bus of its own instead of the group, and send to reverbs and delays on effects buses.
- The drums of a group have light colors, one hue after the other from the color of the group. Right-click a drum to give it another.
- Drag a drum's row up or down in Arrange, or its strip left or right in the Mixer. The order is the same everywhere.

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
| Plays into | The group or a bus | The group | On a bus the drum has the effects of that bus, not those of the group. |
| Send | −∞ to +6 dB | −12 dB | How much also goes to an effects bus. |

## Settings of the whole group

<!-- settings:drums -->

**Machine**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Swing | 0% to 100% | 0% | How late every second sixteenth comes, for the whole track. At 100% it is a triplet feel. |
| Level | 0% to 150% | 80% | Volume of the machine, before the effects chain. |

<!-- /settings -->
