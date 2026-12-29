# Maximizer

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 87 · Code: [`maximizer.js`](../../src/maximizer.js) and [`limiter.js`](../../src/limiter.js)

Makes a song as loud as its goal and keeps every peak under a ceiling. The last effect of a master, and it goes to the end of the chain by itself.

![The Maximizer panel](../images/maximizer.png)

## The three characters

| Character | What it does |
| --- | --- |
| Clean | Comes back slowly after a long loud stretch, so that the level never pumps |
| Balanced | Always comes back at the speed of Release. A good start for most songs |
| Punchy | Leaves the first moment of a hit to a second, very quick limiter, so drums keep their snap |

## Set to goal

In Mastering it measures the whole song and sets Loudness. In the mix it listens for about ten seconds, so play the loudest part. It stops at 12 dB of limiting and says so, or at 24 dB when the goal is in the Smashed range. The goal is any loudness from −18 to −8 LUFS, see [the goals](../mastering.md#the-goals).

## Settings

<!-- settings:maximizer -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Character | Clean, Balanced, Punchy | Balanced | How it turns down and comes back. |
| Loudness | −12 dB to +24 dB | 0 dB | How much is added before the limiter. More is louder and denser. Set to goal finds it for you. |
| Ceiling | −12 dB to 0 dB | −1 dB | No peak gets over this, not even between samples. −1 dB suits most releases. |
| Look-ahead | None to 8 ms | 4 ms | How long before a peak it starts to turn down. Longer is smoother, shorter keeps more snap. At 0 it is rough. |
| Release | 10 ms to 1.00 s | 90 ms | How soon it lets go. Short is louder and can distort the bass. Long is calmer. |
| Link L/R | 0% to 100% | 100% | At 100%, both sides turn down together and the picture stays still. Lower is a little louder and wider. |

<!-- /settings -->

## Presets

<!-- presets:maximizer -->

| Preset | What it sets |
| --- | --- |
| Only catch peaks | the settings a new one starts with |
| Gentle master | clean, loudness +3 dB, look-ahead 6 ms, release 200 ms |
| Balanced master | loudness +5 dB |
| Loud and dense | loudness +9 dB, release 50 ms |
| Punchy master | punchy, loudness +6 dB, release 70 ms |
| Acoustic and open | clean, loudness +2 dB, look-ahead 8 ms, release 350 ms |
| Electronic, hard and loud | punchy, loudness +10 dB, look-ahead 1.5 ms, release 30 ms |
| Wide stereo | loudness +5 dB, link 50% |
| Safe for MP3 and AAC | loudness +5 dB, ceiling −2 dB |
| Drums hit harder | punchy, loudness +5 dB, look-ahead 0.5 ms, release 40 ms, link 70% |
| Rough edge, no look-ahead | punchy, loudness +6 dB, no look-ahead, release 20 ms |

<!-- /presets -->

## Good to know

The sound is always about 10 ms late, whatever you set, and the other tracks wait. Up to 3 dB taken off now and then is hard to hear. **Same loudness** takes the added volume off while you listen, so that you hear only the limiting.
