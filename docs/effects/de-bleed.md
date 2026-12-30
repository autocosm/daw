# De-Bleed

[Effects](README.md) · Code: [`debleed.js`](../../src/debleed.js), [`debleed-view.js`](../../src/debleed-view.js), [`debleed-learn.js`](../../src/debleed-learn.js) and [`debleed-core.js`](../../src/debleed-core.js)

Takes the sound of one microphone out of another. For a vocal mic that also hears the room, a snare mic full of hi-hat, or two people talking in one room.

![The De-Bleed panel](../images/de-bleed.png)

## Take one microphone out of another

1. Put De-Bleed on the track to clean up.
2. Choose the other microphone under **Take out**. It listens to both tracks and learns how the other sound arrives here. That takes a few seconds to half a minute, and you can go on working.
3. Press Play and switch between **With** and **Without**.
4. If too much bleed is left, raise Duck or Sensitivity. If your own sound gets thin, lower them.

It learns from moments where only the bleed is heard, so the track needs a few pauses. With the loop on, it learns from the loop: set it around a part with pauses in it. Otherwise it uses the first two minutes. The other track may be muted or turned down, and it is still heard here.

Click **Learn again** after you change the recording, or an effect that comes before De-Bleed on either track.

## The two steps

- **Cancel** rebuilds the bleed from the other microphone, with the same delay, color and reflections, and subtracts it. What belongs to this microphone stays as it is. It works best on something that stays in one place, such as an amplifier, a drum or a loudspeaker.
- **Duck** turns down what is left, one frequency at a time, wherever the sound is mostly bleed. It does most of the work for room noise that comes from everywhere at once, and for microphones that moved.

## Solo and A/B

- **Solo** plays **This mic**, the **Other mic** or **Both** together, without the rest of the song. These are the same solos as the S buttons on the tracks.
- **A/B** plays the sound **With** the effect or **Without** it. Both are lined up in time, so switching makes no jump. Use it with Solo on Both to hear the two microphones together before and after.
- **Hear removed** plays only what is taken out. If you hear your own sound in there, lower Sensitivity or Duck.

A/B and Hear removed are only for listening, and are never saved or exported.

## The picture

- **Left**: gray is this microphone, pink the bleed in it, green what is left. The yellow line is Sensitivity by frequency. Drag its three points up to take out more around them, or down for less, and the handle at the right end moves the whole line. The **S** beside a point plays what is taken out there: click it, or hold it down.
- **The strip below**: drag the two ends to take out bleed only between them.
- **Upper right**: Duck. Drag the middle down for more, the left point for Release and the right one for Tail.
- **Lower right**: how the other microphone arrives here: how late, and with which reflections. Drag the point sideways for Length and up or down for Cancel.

## Settings

<!-- settings:debleed -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Cancel | Off to 100% | 100% | How much of the first step is used: the bleed is rebuilt from the other microphone and taken away, and what belongs to this one stays as it is. |
| Length | 3 ms to 150 ms | 80 ms | How much of the way between the two is rebuilt. Short is the direct sound only, long also takes reflections from the room. |
| Duck | Off to 40 dB | 12 dB | The second step: how far it may turn down what is left, frequency by frequency. Off leaves it out. |
| Sensitivity | −24 dB to +24 dB | 0 dB | Up takes more for bleed, down less. Turn it down when your own sound gets thin. |
| Smoothing | 0% to 100% | 70% | Evens Duck out over time and between frequencies. Up when you hear chirping, down for drums. |
| Release | 5 ms to 1.00 s | 80 ms | How long Duck takes to turn down again after your own sound stops. Long keeps its endings, short clears the bleed sooner. |
| Tail | None to 1.00 s | 50 ms | Keeps Duck working after the other sound stops, for a room that rings on. |
| From | 20 Hz to 20.0 kHz | 20 Hz | Bleed below this stays. |
| Up to | 20 Hz to 20.0 kHz | 20.0 kHz | Bleed above this stays. |
| Output | −24 dB to +24 dB | 0 dB | Volume at the end. |
| Detail | Fine, Fast | Fine | Fine tells frequencies apart better, for voices and instruments. Fast follows hits better, for drums. Both take equally long. |

<!-- /settings -->

## Presets

<!-- presets:debleed -->

| Preset | What it sets |
| --- | --- |
| Balanced | cancel over 80 ms, duck 12 dB, smoothing 70%, release 80 ms, tail 50 ms |

**Voice**

| Preset | What it sets |
| --- | --- |
| Vocal mic and room mic | cancel over 150 ms, duck 14 dB, smoothing 85%, release 150 ms, tail 150 ms |
| Two singers in one room | cancel over 100 ms, duck 10 dB, smoothing 70%, release 120 ms, tail 100 ms |
| Podcast, two people | cancel over 60 ms, duck 18 dB, smoothing 80%, release 200 ms, tail 120 ms |
| Singer with a guitar | cancel over 50 ms, duck 8 dB, sensitivity −2 dB, smoothing 70%, release 120 ms, tail 50 ms |
| Headphone bleed | cancel over 20 ms, duck 12 dB, sensitivity +2 dB, smoothing 70%, release 100 ms, tail 50 ms, works above 200 Hz, +4 dB around 5.0 kHz |
| Click in the vocal | cancel over 20 ms, duck 24 dB, sensitivity +4 dB, smoothing 40%, release 30 ms, tail 30 ms, works above 300 Hz, fast |
| Stage monitors | cancel over 60 ms, duck 9 dB, sensitivity −1 dB, smoothing 70%, release 120 ms, tail 80 ms |

**Drums**

| Preset | What it sets |
| --- | --- |
| Snare without the overheads | cancel over 40 ms, duck 14 dB, smoothing 50%, release 60 ms, tail 40 ms, fast |
| Snare without the hi-hat | cancel over 20 ms, duck 18 dB, sensitivity +2 dB, smoothing 50%, release 50 ms, tail 30 ms, works above 1.5 kHz, +5 dB around 9.0 kHz, fast |
| Kick without the rest | cancel over 30 ms, duck 20 dB, sensitivity +2 dB, smoothing 50%, release 80 ms, tail 50 ms, works above 150 Hz, fast |
| Toms without the cymbals | cancel over 30 ms, duck 18 dB, sensitivity +3 dB, smoothing 60%, release 150 ms, tail 80 ms, works above 400 Hz, fast |
| Overheads without the snare | cancel over 60 ms, duck 5 dB, sensitivity −3 dB, smoothing 60%, release 50 ms, tail 50 ms, fast |
| Room mic without the kick | cancel over 150 ms, duck 8 dB, sensitivity −2 dB, smoothing 70%, release 100 ms, tail 100 ms, works below 250 Hz |

**Instruments**

| Preset | What it sets |
| --- | --- |
| Guitar mic without the voice | cancel over 60 ms, duck 9 dB, sensitivity −1 dB, smoothing 70%, release 120 ms, tail 60 ms |
| Piano without the voice | cancel over 100 ms, duck 8 dB, sensitivity −2 dB, smoothing 85%, release 200 ms, tail 100 ms |
| Amp without the drums | cancel over 80 ms, duck 12 dB, sensitivity +1 dB, smoothing 60%, release 80 ms, tail 60 ms, fast |
| Strings without the brass | cancel over 150 ms, duck 8 dB, sensitivity −2 dB, smoothing 90%, release 250 ms, tail 200 ms |

**One step only**

| Preset | What it sets |
| --- | --- |
| Cancel only, most natural | cancel over 100 ms, no duck |
| Cancel the direct sound only | cancel over 6 ms, no duck |
| Duck only, mics that moved | no cancel, duck 14 dB, smoothing 80%, release 120 ms, tail 100 ms |
| Everything out | cancel over 150 ms, duck 40 dB, sensitivity +4 dB, smoothing 80%, release 100 ms, tail 150 ms |

<!-- /presets -->

## Good to know

- **De-Bleed or Phase Control?** To keep both microphones and make them fit together, use [Phase Control](phase-control.md). To get one of them out of the other, use De-Bleed.
- Put it first in the chain, before a compressor or a gate.
- If both microphones bleed into each other, start with the one that matters more. Each can also have a De-Bleed that takes out the other.
- It needs the other microphone. For noise that is only on one track, use the [Noise Gate](noise-gate.md).
- The sound comes out about 66 ms late at 44.1 kHz, and all other tracks wait for it, so playback and export stay in time.

De-Bleed is in the Chrome version. The desktop app doesn't have it yet: it keeps the effect in the song, and plays the track without it.
