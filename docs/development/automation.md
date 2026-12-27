# Automation

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Automation

Two kinds of things move by themselves:

- **Lanes** belong to a channel, a bus or the master, and stay where they are in the song when blocks are moved. Volume, pan, every
  setting of the sound and every setting of the effects can have one: `chain.lanes = [{id, points: [[seconds, value], ...]}]`, with ids
  such as `volume`, `snd.synth.cutoff` or `fx.<effect id>.b2.gain` (the top of src/automation.js lists them). Mute, solo and routing cannot.
- **The sustain pedal, pitch bend and modulation wheel** belong to the notes: `clip.ctl = {sustain, bend, mod}`, in seconds inside the
  block, so they move, copy, split and delete with it. Bend is in semitones, the other two go from 0 to 1.

On screen:

- The Write automation button beside Record: while it is on and the song plays, turning any knob, fader or effect node records it from when it is
  touched until it is let go, then the old curve takes over again. The pedal and wheels are recorded into the blocks under the playhead.
  Everything written between Play and Stop is one undo step. With Write off, a setting that has a lane follows it, and
  turning it by hand while the song plays only says so.
- Record also keeps the pedal and wheels with the notes, without Write.
- The button beside M and S above the tracks, or the A key, shows the lanes. "Add automation" lists everything that can move, what was turned
  last first. In a lane: click for a point, drag to move, Shift to frame several, double-click or Delete to remove, ⌘C and ⌘V, arrow keys.
- Pedal and wheels are left of the piano keys (right-click Bend for its range). While playing from the computer keyboard, Tab is the pedal, 1 and 2 bend,
  3 to 8 set the wheel. A MIDI keyboard's pedal (CC 64), wheel (CC 1) and bend arrive as they are; CC 7 and CC 10 move the track's volume and pan.
- The wheel adds vibrato, except in the two synths once a cable leads from Mod wheel (Routing view): then it does what the cable says.

For code:

- Use `DAW.auto.change(chain, id, points)` for an undoable edit. Lists of lanes, lanes and points are replaced, never changed.
- A new setting in a `schema` can be automated without more work if it reaches its AudioParam through `DAW.aim` or `DAW.put`, which look at `ctx.ahead`:
  changes are handed over a moment before they are heard. A setting set by plain `param.value = x` would jump early. Give a setting that
  is dear to change a line in `COARSE`.
- Say in `tail` how long an effect rings with the settings it has; prints ask for it at every point of a lane.
- A setting with a lane is saved as the lane's first value, so that a project does not differ by where the playhead stands.
- Live playback, prints, Freeze and exports all go through the same `Automation`, an offline one with its own clock (see `DAW.renderMix`).
