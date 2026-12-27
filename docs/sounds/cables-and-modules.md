# Cables and modules

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 52 · Code: [`routing.js`](../../src/routing.js) and [`synth-view.js`](../../src/synth-view.js)

Both synths, [Subtractive](subtractive.md) and [Additive](additive.md), have a patch bay. A cable lets one thing move another, as on a modular synth. Step sequencers and macro knobs are extra sources to patch from. Each sound has up to 8 cables and 4 modules.

## Routing

![Routing: sources on the left, destinations on the right, cables between them](../images/cables.png)

Drag from a source to a destination to plug in a cable, and drag the bead on it to set how much. Below zero it works the other way round. Dotted lines are connections that have a knob of their own.

| Source | What it does |
| --- | --- |
| LFO 1, LFO 2 | Slow waves. LFO 2 can also jump at random |
| Envelope 2 | From 0 up, with each note |
| Volume envelope | The same, following the loudness |
| Velocity | How hard the key was played |
| Key | Higher or lower than middle C |
| Mod wheel | While it is cabled, it adds no vibrato |
| Random | A new value for each note |
| Oscillator B | As fast as sound. Subtractive only |
| Steps, Knob | Your modules |

A full cable moves a destination this far:

| Subtractive | | Additive | |
| --- | --- | --- | --- |
| Pitch, Pitch of B | ±24 semitones | Pitch | ±24 semitones |
| Pulse width | ±45% | Morph | ±100% |
| Level of A, Level of B | ±100% | Brightness | ±100% |
| B bends A | ±8 | Stretch | ±100% |
| Noise | ±100% | Breath | ±100% |
| Cutoff | ±6 octaves | Volume | ±100% |
| Resonance | ±24 dB | Pan | ±100% |
| Volume, Pan | ±100% | Rate of LFO 1 | ±4 octaves |
| Rate of LFO 1 | ±4 octaves | | |

An amount is squared, so half way up a bead is a quarter of the full reach. That leaves room for small, exact amounts.

## Modules

![Modules: a step sequencer and a macro knob](../images/modules.png)

A **step sequencer** has:

| Setting | Choices |
| --- | --- |
| Step length | From 1/32 to a whole bar of 4/4, with triplets and dotted notes |
| Number of steps | 1 to 32. Odd lengths drift against the bar |
| Shape | Hold, Glide, Fall or Rise: what a step does while it lasts |
| Levels | Semitones for melodies, Free for anything else |
| Starts | With the song, so that every bar sounds the same, or again with each note |

A **macro knob** moves several settings together, each by its own amount.

A sequencer needs a held note, since it moves a sound and does not start one. Cables stay inside one note and never reach another track.
