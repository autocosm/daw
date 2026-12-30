# Envelope Filter

[Effects](README.md) · Code: [`envelope.js`](../../src/envelope.js) and [`envelope-view.js`](../../src/envelope-view.js)

A filter that opens and closes with the playing: dig in and it opens, let the note ring and it closes. On a guitar or a clavinet that is an auto-wah. It also has a pedal to move by hand, for a classic wah, and vowels, so that a track seems to talk.

![The Envelope Filter panel](../images/envelope-filter.png)

## What moves it

| Mode | What it does | Good for |
| --- | --- | --- |
| Follow | The louder the sound, the further it opens | Auto-wah on guitar, bass and keys |
| Hits | Every new hit opens it once, even while the last note still rings | Synth plucks, loops, fast lines |
| Trigger | Opens for whatever is louder than Start, and stays open while it lasts | Swells, sounds opened by another track |
| Pedal | Stays where you put it | Wah pedal, by hand or as automation |

## The filters

| Filter | Sounds like |
| --- | --- |
| Low-pass | Dark to bright, the classic synth and funk bass sweep |
| Band-pass | Thin and nasal, closest to a wah pedal |
| High-pass | Takes the low end away |
| Notch | A moving gap, a little like a phaser |
| Peak | The whole sound, with one part pushed forward |
| Talk | Vowels, from one mouth shape to another |

**Slope** is 12 or 24 dB for each octave. 24 is steeper and more like a synth.

## The picture

- **Left**: the filter over the sound. The blue point is Rest, where it stands in silence, and the yellow one is Peak, where it goes. Drag them sideways to change the frequency, up and down for the resonance. The white line is the filter right now. Put Peak below Rest and it closes with each note instead. With Pedal, drag the pink point along its line.
- **Left, with Talk**: a map of vowels. Drag the blue and the yellow point to the vowels it should move between.
- **The strip below**: what it reacts to. Drag the two ends so that it hears only what should open it. The **S** plays that part of the sound: click it, or hold it down.
- **Upper right**: the last seconds. Gray is how loud the sound is, and green is how far the filter went. Drag the line Start to where it should begin to move, and Full to where it should be all the way.
- **Lower right**: the envelope, with points for Attack, Hold and Release. Beside it is how loudness becomes movement. Drag the middle for Bend, which makes it move early or late, and with Hits or Trigger the left end for Dynamics. **Wobble** shows the slow wave instead: across is its speed, up is how far it goes.

## Buttons

- **Set levels** listens for 5 seconds while the song plays, then sets Start and Full to fit the track.
- **Other track** picks a track that moves the filter instead.
- **L+R** moves both sides together. **L, R apart** lets each side follow its own level.
- **Drive before** pushes the sound before the filter, which gives it more to sweep through. **After** makes the resonance growl.
- **Free** or **Tempo** sets the speed of Wobble in Hz or in note lengths.

## Playing the wah pedal

1. Choose a preset from the group **Wah pedal**.
2. Turn on **Write** at the top, press Play, and drag the pink point as your foot would move. The moves are recorded with the song.
3. Edit them as a curve under the track, like any other [automation](../development/automation.md).

For a pedal that rocks in time by itself, choose **Foot on the beat**.

## Settings

<!-- settings:envelope -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Start | −70 dB to −3 dB | −40 dB | How loud the sound has to be before the filter begins to move. For Hits and Trigger, what is louder than this opens it. |
| Full | −60 dB to 6 dB | −12 dB | How loud it has to be for the filter to go all the way. |
| Dynamics | 0% to 100% | 0% | Hits and Trigger only. At 0% every hit opens it equally far, at 100% a soft hit opens it only a little. |
| Pedal | 0% to 100% | 0% | Pedal only. Where the filter stands, from Rest to Peak. Record or draw it as automation. |
| Attack | 2 ms to 500 ms | 10 ms | How long it takes to open. Short snaps, long swells. |
| Hold | 5 ms to 1.00 s | 30 ms | Hits and Trigger only. How long it stays open at least. |
| Release | 20 ms to 1.00 s | 250 ms | How long it takes to close again. |
| Rest | 30 Hz to 16.0 kHz | 200 Hz | Where the filter stands when nothing opens it. |
| Peak | 30 Hz to 16.0 kHz | 3.0 kHz | Where it goes. Below Rest, it closes instead of opening. |
| Resonance | 0 dB to 30 dB | 9 dB | How much it stresses the frequency where it stands. More sounds more like a wah, and a lot whistles. |
| Drive | 0 dB to 36 dB | 0 dB | Overdrive, before or after the filter. The loudness is evened out. |
| Wobble | 0% to 100% | 0% | A slow wave on top of the movement, half to either side. |
| Speed | 0.05 Hz to 20 Hz | 2 Hz | Wobbles per second. Shows with Free. |
| One wobble | 8/1 to 1/16 | 1/4 | The same in note lengths. Shows with Tempo. |
| Spread | 0 oct to 2 oct | 0 oct | Octaves between the filter on the left and the one on the right. |
| Low cut | 20 Hz to 1.0 kHz | 20 Hz | Everything below this goes past the filter and stays as it is. For bass and drums. |
| Reacts from | 20 Hz to 20.0 kHz | 20 Hz | It ignores what is below this. The sound itself is not cut. |
| Reacts up to | 20 Hz to 20.0 kHz | 20.0 kHz | It ignores what is above this. The sound itself is not cut. |
| Mix | 0% to 100% | 100% | Below 100%, the clean sound plays alongside, lined up in time. |
| Output | −24 dB to +24 dB | 0 dB | Volume at the end. |

<!-- /settings -->

## Presets

<!-- presets:envelope -->

| Preset | What it sets |
| --- | --- |
| Funky auto-wah | follow, band-pass 12 dB, 320 Hz to 2.2 kHz, resonance 14 dB, from −36 dB to −10 dB, attack 12 ms, release 220 ms |

**Auto-wah**

| Preset | What it sets |
| --- | --- |
| Clavinet quack | follow, band-pass 24 dB, 420 Hz to 3.2 kHz, resonance 17 dB, from −34 dB to −12 dB, attack 4 ms, release 140 ms |
| Rubber envelope | follow, low-pass 12 dB, 180 Hz to 2.6 kHz, resonance 18 dB, from −38 dB to −10 dB, attack 20 ms, release 400 ms |
| Slow and round | follow, band-pass 12 dB, 300 Hz to 1.5 kHz, resonance 10 dB, from −42 dB to −14 dB, attack 90 ms, release 700 ms, mix 85% |
| Backwards wah | follow, band-pass 12 dB, 2.4 kHz to 380 Hz, resonance 14 dB, from −36 dB to −12 dB, attack 15 ms, release 300 ms |
| Gritty wah | follow, band-pass 12 dB, 380 Hz to 2.4 kHz, resonance 13 dB, from −38 dB to −12 dB, attack 10 ms, release 250 ms, drive 16 dB |

**Wah pedal**

| Preset | What it sets |
| --- | --- |
| Classic wah pedal | pedal, band-pass 12 dB, 380 Hz to 2.2 kHz, resonance 16 dB, pedal at 40% |
| Wide lead wah | pedal, peak 12 dB, 300 Hz to 3.4 kHz, resonance 16 dB, pedal at 50%, drive 8 dB |
| Bass wah pedal | pedal, band-pass 12 dB, 200 Hz to 1.4 kHz, resonance 12 dB, pedal at 40%, low cut 140 Hz |
| Parked wah | pedal, band-pass 12 dB, 380 Hz to 2.2 kHz, resonance 17 dB, pedal at 55%, drive 10 dB |
| Foot on the beat | pedal, band-pass 12 dB, 380 Hz to 2.2 kHz, resonance 15 dB, pedal at 50%, wobble 90% every 1/4 |

**Bass**

| Preset | What it sets |
| --- | --- |
| Funk bass | follow, low-pass 24 dB, 120 Hz to 1.6 kHz, resonance 15 dB, from −34 dB to −10 dB, attack 8 ms, release 200 ms, low cut 90 Hz |
| Bubbles | hits, low-pass 12 dB, 160 Hz to 1.2 kHz, resonance 20 dB, over −34 dB, attack 6 ms, hold 10 ms, release 120 ms, low cut 80 Hz |
| Growl | follow, low-pass 24 dB, 140 Hz to 900 Hz, resonance 12 dB, from −36 dB to −12 dB, attack 30 ms, release 300 ms, drive 20 dB after the filter, low cut 90 Hz |

**Keys and synths**

| Preset | What it sets |
| --- | --- |
| Synth pluck | hits, low-pass 24 dB, 160 Hz to 5.0 kHz, resonance 10 dB, over −36 dB, attack 3 ms, hold 10 ms, release 300 ms |
| Swell open | trigger, low-pass 24 dB, 220 Hz to 6.0 kHz, resonance 6 dB, over −44 dB, attack 500 ms, hold 100 ms, release 600 ms |
| Wide shimmer | follow, peak 12 dB, 700 Hz to 5.0 kHz, resonance 12 dB, from −44 dB to −16 dB, attack 50 ms, release 500 ms, wobble 20% at 0.6 Hz, spread 1 octave |
| Moving notch | follow, notch 24 dB, 300 Hz to 3.5 kHz, resonance 0 dB, from −44 dB to −12 dB, attack 40 ms, release 600 ms, wobble 25% at 0.4 Hz, spread 0.5 octaves |

**Drums**

| Preset | What it sets |
| --- | --- |
| Snap | follow, low-pass 24 dB, 900 Hz to 12.0 kHz, resonance 6 dB, from −30 dB to −8 dB, attack 2 ms, release 80 ms, mix 80% |
| Squelch loop | hits, low-pass 24 dB, 200 Hz to 3.8 kHz, resonance 20 dB, over −26 dB, attack 3 ms, hold 20 ms, release 160 ms, low cut 100 Hz |
| Thin between hits | follow, high-pass 12 dB, 700 Hz to 40 Hz, resonance 3 dB, from −30 dB to −12 dB, attack 3 ms, release 180 ms |

**Talk**

| Preset | What it sets |
| --- | --- |
| Say wow | follow, talk 24 dB, from "oo" to "ah", resonance 8 dB, from −36 dB to −12 dB, attack 40 ms, release 300 ms |
| Say yeah | follow, talk 24 dB, from "ee" to "eh", resonance 9 dB, from −36 dB to −12 dB, attack 60 ms, release 250 ms |
| Talking pedal | pedal, talk 24 dB, from "ah" to "ee", resonance 9 dB, pedal at 30%, drive 12 dB |

**With another track**

| Preset | What it sets |
| --- | --- |
| Opened by the drums | hits, low-pass 24 dB, 250 Hz to 4.0 kHz, resonance 10 dB, over −30 dB, attack 4 ms, hold 30 ms, release 250 ms |
| Dipped by the kick | follow, low-pass 12 dB, 14.0 kHz to 300 Hz, resonance 4 dB, from −30 dB to −12 dB, attack 4 ms, release 250 ms, reacts to below 200 Hz |

<!-- /presets -->

## Good to know

How far it opens depends on how loud the track is, so press **Set levels** after choosing a preset. Put it before a compressor: once the loudness is evened out, there is less for it to follow. On a bass, raise **Low cut** so that the low end stays solid while the rest moves.

The Envelope Filter is in the Chrome version. The desktop app doesn't have it yet: it keeps the effect in the song, and plays the track without it.
