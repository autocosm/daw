# EQ

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 59 · Code: [`effects.js`](../../src/effects.js) and [`eq-view.js`](../../src/eq-view.js)

Raises and lowers parts of the sound. Eight bands on a graph, each of which can work on one side only, or step back when another track plays. Every new track starts with one.

![The EQ panel](../images/eq.png)

## Bands

| Band | What it does |
| --- | --- |
| Low cut | Removes what is below, by 12, 24 or 48 dB per octave |
| Low shelf | Lifts or lowers the whole low end |
| Bands 1 to 4 | Each a **Bell**, which lifts or lowers around one point, or a **Notch**, which takes one point out |
| High shelf | Lifts or lowers the whole high end |
| High cut | Removes what is above, by 12, 24 or 48 dB per octave |

In the graph, drag a band to move it, scroll or Alt-drag to change its width, and double-click an empty spot to put a free band there. **Field** shows the track by frequency and pan instead, with the same bands standing on end.

An **S** appears beside the picked band. Click it to hear only that part of the sound, or hold it down and move sideways to sweep through it and find a ring or a hum.

## Settings of a band

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Frequency | 20 Hz to 20 kHz | By band | Where the band works. |
| Gain | −24 dB to +24 dB | 0 dB | How much it lifts or lowers. Bells and shelves only. |
| Q | 0.1 to 30 | 1 for bands 1 to 4 | How narrow it is. On a cut, it raises or softens the corner. |
| Slope | 12, 24, 48 | 12 | How steeply a cut falls, in dB per octave. |
| Works on | Stereo, L/R, M/S | Stereo | Splits bands 1 to 4 into left and right, or middle and sides, with settings of their own. A cut or shelf works on one part: left, right, mid or side. |
| Duck when | Any other track | No track | The track that turns this band down when it plays. Bells and shelves only. |
| Duck by | 0 dB to 24 dB | 0 dB | The most it is turned down. |
| Threshold | −60 dB to 0 dB | −30 dB | How loud the other track has to be, near this band's frequency. |
| Attack | 1 ms to 200 ms | 5 ms | How fast it steps back. |
| Release | 20 ms to 1 s | 120 ms | How fast it returns. |

**Output** sets the level of the whole EQ, from −24 to +24 dB.

## Natural or linear phase

**Natural** is instant, like an ordinary equalizer, and turns the phase a little around each band. **Linear** changes only the level, but the EQ has to hear ahead, so the sound comes later and the other tracks wait. Bands that duck keep natural phase.

| Quality of Linear | Later by, at 44.1 kHz | A 60 Hz low cut at 24 dB per octave |
| --- | --- | --- |
| Low | 46 ms | 9 dB too weak at 20 Hz |
| Medium | 93 ms | 3 dB too weak at 20 Hz |
| High | 186 ms | 1 dB too weak at 20 Hz |

Natural suits most tracks, live playing, and steep cuts on drums and bass. Linear suits broad moves on the master or a bus, and different settings for left and right.

## Presets

<!-- presets:eq -->

| Preset | What it sets |
| --- | --- |
| Flat | every band at rest |
| Vocal clarity | low cut 90 Hz, 24 dB per octave; band 1 280 Hz −2.5 dB; band 4 3.8 kHz +2.5 dB; high shelf 11.0 kHz +2 dB |
| Kick punch | low cut 28 Hz, 24 dB per octave; band 1 60 Hz +3.5 dB; band 2 380 Hz −5 dB; band 4 4.2 kHz +3 dB |
| Snare snap | low cut 80 Hz, 12 dB per octave; band 1 200 Hz +2.5 dB; band 2 600 Hz −3 dB; band 4 5.0 kHz +3 dB |
| Bass definition | low cut 32 Hz, 24 dB per octave; low shelf 80 Hz +2 dB; band 1 250 Hz −3 dB; band 3 900 Hz +2.5 dB; high cut 8.0 kHz, 12 dB per octave |
| Acoustic guitar | low cut 85 Hz, 12 dB per octave; band 1 200 Hz −3 dB; band 4 5.0 kHz +2 dB; high shelf 11.0 kHz +1.5 dB |
| Make room for vocals | band 3 1.8 kHz −2 dB; band 4 3.4 kHz −3 dB |
| Rumble filter | low cut 35 Hz, 48 dB per octave |
| Telephone | low cut 420 Hz, 24 dB per octave; band 3 1.7 kHz +5 dB; high cut 3.2 kHz, 24 dB per octave |
| Mono low end | low cut 120 Hz, 24 dB per octave on the sides |
| Airy sides | high shelf 8.0 kHz +3 dB on the sides |
| Gentle master lift | low shelf 70 Hz +1 dB; band 1 300 Hz −0.8 dB; high shelf 12.0 kHz +1.5 dB |

<!-- /presets -->
