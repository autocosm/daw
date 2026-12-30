# Stunts

Developer notes. What it does is in [Stunts](../play/stunts.md). The map of the code is in [`src/`](../../src/README.md).

- `src/stunts.js`: the eight kinds with their settings (`KINDS`), `project.stunts` (pads and blocks), and the sound. `src/stunt-play.js`: boxes, keys, writing. `src/stunts-view.js`: the page. `src/stunt-lane.js`: the lane in Arrange.
- The sound is made in a `Box`, an AudioWorklet that keeps the last 10 seconds of what comes in. The song is never stopped or moved. The box is told in frames of the audio clock when each stunt begins and ends, so live playing, playback and exports agree sample for sample (checked for all kinds, also when effects delay the mix).
- What a stunt plays `u` beats after its start comes from `piece` and `where` alone. The picture uses the same functions. A new kind needs a line there, in `Voice.place` and `Voice.loud`, in `CUTS`, and in `KINDS`.
- A box sits on a strip between its effects and its pan (`Strip.setBox`), or on the master before its effects (`Main.setBox`). So a track's own reverb is taken along, a reverb on a bus rings on by itself, and the Maximizer stays last. There is no box while no stunt needs one.
- **Reverb tails.** Where a stunt cuts the sound off, a small reverb that has been listening all along is opened for the length of Tail (`Ring`, and `CUTS` for which kinds). The song's own tails are still there on landing, since they kept running.
- A key that comes up to 130 ms after a line of the grid counts from that line: the box still has the sound.
- `ctx` in an export: boxes get all events when they are made (`StuntPlay.still`), as messages could come too late. Bus files and stems get a box each for stunts on the whole mix, so together they still add up. Only Halve differs a little between stems, because it chooses its grains by the sound.
- A window that allows no AudioWorklet can't run stunts, and the page says so.
- Blocks are undo steps, what the keys do is not. `stunts` is saved only when used; the project version stays 24. The desktop app opens such songs and ignores the stunts.
- Not built: "Carry on from here" from the first idea, which would move the rest of the song.
- What is written: only stunts that were held while `StuntPlay.keeps` was true, see `StuntPlay.record`. Files from before this have a `write` field, which is ignored.
- The lane takes part in the tools of `src/tools.js`: `tricks` are the stunts a command is about, `area.stunts` puts the marquee over the lane, and `press` is given null for the channel there. `StuntLane.chosen` is the selection, kept beside `Timeline.chosen`; `Tools.select` sets both.
