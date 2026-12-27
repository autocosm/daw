# The Stage

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## The Stage: cues for lights, signs, pages and MIDI

`project.cues` (src/cues.js) holds messages at points in the song: `{id, t, kind: 'light' | 'sign' | 'page' | 'midi', ...}`, the lights there are (`rig`) and
the set list (`pages`). It is saved as `cues`, left out while nothing in it was used. `setBpm` moves cues along with the bars.

- `cues.look(t, settled)`, `cues.sign(t)` and `cues.pageAt(t)` work out the stage at a time from the cues before it. Nothing is remembered between calls, so
  scrubbing, loops and playing agree. `settled` shows fades as finished, which is how a stopped song is shown.
- `cues.dmx(look, clock)` gives the 512 DMX channels; `cues.messages(cue, turns)` the MIDI bytes, with MIDI Show Control for lighting desks; `cues.writeMidi(turns)` a .mid file.
- src/cue-lane.js: the four lanes inside `#global`, under the time signature. src/stage-view.js: the Stage panel. src/cue-play.js: sending.
- `transport.oncues(from, to)` is called as notes are scheduled. Only the live transport has it, so exports and background recordings send nothing.
- MIDI goes out through Web MIDI, DMX through Web Serial to an ENTTEC DMX USB Pro or one that works like it. A page inside another needs leave for both, and
  Claude is not known to give it: `midiState` and `dmxState` tell. Art-Net and sACN need UDP, which no web page can send.
- The address with `#stage` at the end is a second screen (src/display.js). index.html then does not load app.js, so it never touches the project. It hears the DAW through
  Claude's `room` capability, from windows of the same person only.
- A strobe in the picture never flashes more than 3 times a second. A light with no strobe channel is flashed through its dimmer, at most about 15 times a second.
- A new kind of light command needs a line in `look`, one in `say`, and its controls in `lightCue`.
