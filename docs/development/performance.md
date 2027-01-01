# Freeze and heavy projects

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Freeze

`project.record(channel)` renders the notes before the effects and resolves audio clips; `project.freeze(channel, clips)` plays them in
place of the notes, `unfreeze` goes back, and `accept` turns them into ordinary audio clips (on more than one track if drums go a way of their own). `channel.tape` is all the audio a channel plays.
While `channel.frozen` is set its notes cannot be edited. Changing the tempo unfreezes. Silent bars are left out and a sound that is
the same on both sides is kept as mono, to save memory. Recordings have ids starting `ice-`; at the next start `project.sweep` deletes
stored ones that the project no longer mentions. `project.trim()` lets go of decoded sounds that nothing uses.

The snowflake button of a track shows both this and the background recordings below (`DAW.viewFreeze` in src/controls.js). Plain: it plays
live. A turning circle: it is being recorded in the
background (`Prints.making`). Half frosted: it plays from a background recording for now, and a click freezes it as usual. Frosted: frozen by hand. Audio tracks
cannot be frozen, so theirs shows only the two states that come by themselves and cannot be pressed. In rows folded into one line (`.slim`)
a hidden one keeps its place, so that the other buttons line up. The Load window shows the same mark beside its count.

## Heavy projects

The browser works through every node that leads to the speakers, whether or not anything comes through it. So whatever nobody
hears is taken off:

- An effect that is off, or changes nothing, is unplugged a few seconds later (`Effect.settle`). Sound goes past it through `dry`.
- A channel that is muted, or left out by a solo, becomes `idle` after 3 seconds: its notes and clips are not played. When it is
  heard again it joins in at once, where the song is. A channel that a sidechain listens to plays on.
- A strip with nothing to play sleeps once its echoes are over (`Chain.sleep`), and wakes with the next note or clip. When
  nothing plays, everything sleeps, the master too.

An AnalyserNode keeps all that leads to it at work. Read levels and spectra through `effect.glass(...)`, which is connected only
while somebody reads it. Audio clips are handed to the browser a second ahead, not all at the start.

Decoded sound takes 23 MB a minute in stereo. A file of 30 seconds or more is decoded once, stored that way (keys starting `reel-`,
which can always be made again), and from then on read a few seconds ahead. In the pool its `buffer` is then a `DAW.Reel` instead of
an AudioBuffer. Both have `duration`, `length`, `sampleRate` and `numberOfChannels`, but only `await DAW.inMemory(buffer)` is sure to
have `getChannelData`. Exports read the same way, so they fit in memory too.

When what a project needs passes half a processor core, or it drops out, `DAW.prints` records its heaviest tracks in the background,
effects included, and plays the recordings instead (`channel.print`). They take over at `channel.tap`, before pan and volume, so
those stay live, and so do buses, the master and the selected track. A print is kept under a fingerprint of everything the sound
depends on (`Prints.recipe`, `events`, and `moves` for the stretch of each lane that a part hears), so any change makes the track live again within a quarter of a second, however it was
made. If you add something that changes a channel's sound and is not in its source, effects or clips, add it to `recipe`. If you
change how existing settings sound in code that is neither an effect or source class nor a function on `DAW`, raise `SOUND`.
Exports never use prints. While something plays, recording waits as long as the sound drops out, unless waiting does not help either.

Prints are made in parts that must join in the middle of a note or an echo. So `tail` has to cover all that rings on, and a wave
that runs on between notes takes its place from the song: from the clock in `follow`, or in a source from `ctx.songAt` (the time in
the song where an offline recording begins, unset when playing live). The browser lets such a wave stand still in a pause unless it
also leads, unheard, to a node that plays on: see `idle` in `Sweep` and the synth's chorus. Chance comes from `DAW.chance`, which
gives the same number for the same note and place in every offline recording. `Prints.ring` says how long an instrument's notes sound
after their end, so a new instrument needs a line there. Tracks whose echoes last over a minute are not printed.

`DAW.load.list()` tells what every strip costs, as a part of one core. A new effect or source is measured by itself.

A recording must start on a whole sample (`DAW.whole`), or the browser averages neighboring samples and treble is lost.
