# Noise Gate

[Effects](README.md) · Code: [`gate.js`](../../src/gate.js) and [`gate-view.js`](../../src/gate-view.js)

Closes when a track goes quiet, so that hum, hiss and spill from other instruments are gone between the notes. It is also an expander, which does this gently, and a ducker, which turns a track down while another one plays.

![The Noise Gate panel](../images/noise-gate.png)

## Three modes

| Mode | What it does | Good for |
| --- | --- | --- |
| Gate | Open over the threshold, closed below it | Drums, high-gain guitars, noisy rooms |
| Expander | Turns down the more, the quieter it gets | Voices and clean guitars, where a gate would be heard |
| Ducker | Turns down while it hears something | Music under a voice, bass under a kick |

An open gate changes nothing: every sample comes out as it went in.

## The picture

- **Left**: the last seconds. Gray is the sound that comes in, green is what gets through, and the blue line is what it reacts to, when that is something else. The yellow line is where it opens, and the orange one where it closes. Drag either. Double-click to put the threshold there. The strip at the top is green while it is open.
- **Upper right**: how it opens and closes. Drag the points for Attack, Hold, Release and Range. For the Expander this is its curve.
- **Lower right**: the sound it reacts to. Drag the two ends so that it hears only what should open it. For a snare, that leaves out the hi-hat above and the kick below. The **S** plays what it reacts to: click it, or hold it down.

## Buttons

- **Set threshold** listens for 5 seconds while the song plays, and puts the threshold between the loud and the quiet moments.
- **Other track** picks a track that opens the gate, or that makes the ducker turn down.
- **L+R** moves both sides together, so that the stereo picture stands still. **L, R apart** gives each side a gate of its own.
- **Hear removed** plays only what is taken away. If words or notes are in there, lower the threshold or the Range.

## Settings

<!-- settings:gate -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Threshold | −80 dB to 0 dB | −40 dB | The level that opens it. For the Expander, the level below which it starts to turn down. |
| Hysteresis | 0 dB to 24 dB | 4 dB | How far below the threshold the sound has to fall before it closes. On the panel it is called Closes. It keeps the gate from chattering on a long tail. |
| Ratio | 1.1:1 to 20:1 | 2:1 | Expander only. At 2:1, a sound 5 dB below the threshold comes out 10 dB below it. |
| Range | 0 dB to 80 dB | 40 dB | The most it turns down. 80 dB is silence. A small Range keeps some of the room. |
| Knee | 0 dB to 24 dB | 6 dB | Expander only. How gradually it starts around the threshold. |
| Attack | 0.1 ms to 200 ms | 1 ms | How long it takes to open. Very short keeps the hit whole, a little longer avoids a tick on low sounds. |
| Hold | 5 ms to 1.00 s | 40 ms | How long it stays open at least, once the sound has fallen. |
| Release | 5 ms to 1.70 s | 120 ms | How long it takes to close. |
| Reacts from | 20 Hz to 20.0 kHz | 20 Hz | It ignores what is below this. The sound itself is not filtered. |
| Reacts up to | 20 Hz to 20.0 kHz | 20.0 kHz | It ignores what is above this. The sound itself is not filtered. |
| Look-ahead | 0 ms to 10 ms | 0 ms | The sound waits this long and the levels do not, so the gate is already open when a hit arrives. Other tracks wait along. |
| Output | −24 dB to +24 dB | 0 dB | Volume at the end. |

<!-- /settings -->

## Presets

<!-- presets:gate -->

| Preset | What it sets |
| --- | --- |
| Clean up | closes by 30 dB, threshold −40 dB, attack 1 ms, hold 40 ms, release 200 ms |

**Drums**

| Preset | What it sets |
| --- | --- |
| Kick, tight | closes to silence, threshold −20 dB, attack 0.5 ms, hold 60 ms, release 120 ms, reacts to below 250 Hz, look-ahead 2 ms |
| Snare without the hi-hat | closes by 30 dB, threshold −20 dB, attack 0.3 ms, hold 80 ms, release 160 ms, reacts to 140 Hz to 1.8 kHz, look-ahead 2 ms |
| Toms that ring out | closes by 36 dB, threshold −22 dB, attack 0.5 ms, hold 180 ms, release 450 ms, reacts to 60 Hz to 600 Hz, look-ahead 2 ms |
| Less spill | expander by up to 14 dB, threshold −30 dB, ratio 2:1, attack 1 ms, release 150 ms |
| Dry room | closes to silence, threshold −18 dB, attack 0.5 ms, hold 50 ms, release 60 ms, look-ahead 1 ms |
| Gated reverb | closes to silence, threshold −26 dB, attack 1 ms, hold 220 ms, release 40 ms |

**Voice**

| Preset | What it sets |
| --- | --- |
| Quiet between the lines | expander by up to 18 dB, threshold −42 dB, ratio 2:1, attack 4 ms, release 300 ms, reacts to 120 Hz to 6.0 kHz, look-ahead 5 ms |
| Softer breaths | expander by up to 8 dB, threshold −30 dB, ratio 1.6:1, attack 3 ms, release 120 ms, reacts to 150 Hz to 1.5 kHz, look-ahead 5 ms |
| Speech in a noisy room | closes by 24 dB, threshold −38 dB, attack 3 ms, hold 250 ms, release 350 ms, reacts to 150 Hz to 5.0 kHz, look-ahead 8 ms |

**Guitar and bass**

| Preset | What it sets |
| --- | --- |
| High gain, no hum | closes to silence, threshold −46 dB, attack 1 ms, hold 50 ms, release 180 ms, reacts to above 100 Hz, look-ahead 1 ms |
| Tight palm mutes | closes to silence, threshold −30 dB, attack 0.5 ms, hold 30 ms, release 50 ms, reacts to above 80 Hz, look-ahead 1 ms |
| Clean guitar, less hiss | expander by up to 20 dB, threshold −48 dB, ratio 2:1, attack 3 ms, release 500 ms |
| Bass, no string noise | expander by up to 26 dB, threshold −40 dB, ratio 2.5:1, attack 4 ms, release 250 ms, reacts to below 400 Hz, look-ahead 3 ms |

**With another track**

| Preset | What it sets |
| --- | --- |
| Music under a voice | ducker, down by 9 dB, threshold −36 dB, attack 30 ms, hold 350 ms, release 700 ms, reacts to 150 Hz to 6.0 kHz |
| Pump with the kick | ducker, down by 14 dB, threshold −24 dB, attack 2 ms, hold 30 ms, release 240 ms, reacts to below 200 Hz |
| Bass makes room for the kick | ducker, down by 5 dB, threshold −24 dB, attack 2 ms, hold 40 ms, release 100 ms, reacts to below 160 Hz |
| Chopped by the drums | closes to silence, threshold −30 dB, attack 1 ms, hold 60 ms, release 70 ms |
| Deep note under the kick | closes to silence, threshold −24 dB, attack 1 ms, hold 120 ms, release 220 ms, reacts to below 200 Hz |

<!-- /presets -->

## Good to know

Thresholds depend on how loud the track is, so press **Set threshold** after choosing a preset. Look-ahead can't be automated, because it changes how late the sound is. The presets in the last group do nothing useful until you pick the other track.

The Noise Gate is in the Chrome version. The desktop app doesn't have it yet: it keeps the effect in the song, and plays the track without it.
