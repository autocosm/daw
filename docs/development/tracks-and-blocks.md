# Tracks and blocks

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Several instruments on one MIDI track

Every MIDI channel holds 1 to 16 instruments, `source.parts`, all going through the channel's one effects chain, pan and
volume. `source.get`, `set` and `loadPreset` work on the one selected in the panel, `source.current`.
A note names its instrument in `v`, a part's id. Notes without one play the first.

- `project.pour(channel, voices, clips, fresh)` adds instruments with their notes. Importing uses it.
- `project.consolidate(channels)` replaces several MIDI channels with one.
- `project.adopt(clip, from, to)` brings a moved clip's instruments along.
- `noteOn` and `noteOff` take the timeline's note as a last argument, `how`. Other sources can ignore it.

## Track colors

A channel has a `color`, saved in the project: a number from 0 to 71, for 18 hues in 4 lightnesses, worked out in OKLCH in
src/colors.js. `project.dyed` counts the tracks made so far, and a new one takes `DAW.nthColor(dyed)`: the next hue, and after
18 the next lightness. Color is never tied to the kind of sound. Put `DAW.tint(el, strip)` on anything a track's color should
reach: it sets `--paint` and the inks that read on it. The colored edge of a track header opens the matrix.
Buses count by themselves, see [Buses and the Mixer](mixer-and-buses.md), and so do single drums, see [How the sound modules work](sounds.md).

## The order of tracks

A row is dragged up or down by any plain part of its header, a strip in the Mixer left or right, and a drum in Play by its name's row. Option and an arrow do the
same when the name has the focus. Tracks and the Mixer show one order, `engine.channels`. A track takes its automation and its open drums along. Buses move
among buses and effects buses among effects buses, so those stay beside the master (`engine.peers(strip)`).

- `DAW.carry(grip, {me, list, move...})` in src/controls.js is the dragging, for strips of any size that stay in the page. `DAW.reorder` is for lists that are built anew, such as effects.
- `engine.place(strip, to)` moves it. `place` in src/app.js makes that an undo step. No sound changes, so a playing song plays on (`heardNow`).
- Drums keep their colors when they move: `pad.hue` holds the place a drum had at first. It is only there once a drum of the group was moved. `source.heard` is the
  group's data without the order, which background recordings and Mastering compare.

## Copying, and right-click menus

`project.addCopy(saved, at)` adds a track from its saved form, with sound, effects, blocks and color. The clipboard in src/app.js
holds tracks, blocks or notes, whichever was copied last. `DAW.menu(event, items, label)` opens a menu; call it when
`DAW.forMenu(event)` is true, which includes Ctrl-click on a Mac. For that reason, adding to a selection asks `DAW.adds(event)`.

## Editing blocks in Arrange

- **Fields.** Besides its place, a block (`clip`) may have `mute`, and on audio `gain` (dB), `curve` (points of the gain line), `fadeIn`, `fadeOut` (seconds) and `bendIn`,
  `bendOut` (their curves). They are left out when they do nothing, and set with `DAW.Blocks.set(clip, key, value)`, which keeps the two
  fades of a block from meeting. `Blocks.level(clip, t)` is the one place that says how loud a block is at a time: playing
  (`Blocks.ride`), exports, background recordings and the drawing all come from it. Project version 16.
- **Crossfades** are two overlapping blocks whose fades are as long as the overlap. Nothing else marks them. `project.crossed(channel)` finds
  them; call it before moving or trimming and `project.recross(pairs)` after, and the fades follow the overlap. Two different sounds
  start with equal power curves (`Blocks.EVEN`), two parts of one recording with straight lines, since those add up.
- **Cuts are silent.** A block normally starts and ends with a fade of a few milliseconds against clicks. Between two pieces that go on
  where the other stops (`Blocks.joined`), both are left out, and the audio is cut on whole samples, so a recording that was cut in
  pieces plays exactly as before.
- **Selection.** `timeline.chosen` has the ids of the selected blocks, and `timeline.selected` the one taken last, which the panels below show.
  `timeline.choose(id)` selects one, `timeline.chooseAll(ids)` several.
- **Tools** (`DAW.tools`, class `Tools`). A press on a row goes to the tool in use, or while Command (Control elsewhere) is held to the second one.
  Each tool is a method that returns `{move, up}`. T opens the list, then a letter picks one, as in Logic. Escape goes back to the pointer.
  The pointer's own work, the handles included, is in `Timeline.makeClip`.
- **The marquee** (`tools.area = {from, to, ids}`) is a stretch of time on some tracks. Commands then act on what is inside and cut the
  blocks at its edges first. To add a command, call `tools.edit(got => ...)`: it gets `[{channel, clip}]` either way, is one undo step, and leaves
  out frozen tracks.
- **Joining** pieces of one recording only puts them back together. Other audio is written to a new sound, with its gains and fades in it
  (`project.fuse`). Undo gives the pieces back.
- **Reverse** makes a second sound from a file and points the block at it. Only the fact that it is reversed is stored
  (`{back: id}`), so it takes no space on disk, and reversing it again is the first file.
- **The gain line** of an audio block is drawn on its waveform all the time (`Timeline.drawGain`), with a point at each edge and those that were
  added. It has no elements of its own: `onLine` says what is under the pointer. Dragging the line (`slide`) moves the gain of all selected
  blocks by as much, dragging a point (`shape`) bends the line, double-click adds or removes a point (`dot`), Shift is slower. A drag is heard
  while it goes on. A selected block shows its
  gain as a number in its lower left corner (`showGain`), which can be dragged too, and double-click there puts everything back to 0 dB.
  Option and up or down moves the selected blocks by 1 dB, or 0.1 with Shift (`louder`).
- **With automation on show**, the gain has a lane of its own under each track with audio blocks (`GainLine` in src/automation-view.js), and the blocks
  show no line and no number. The points are the same ones. Pressing beside the line adds a point there, as in the other lanes.
- **Points are stored** in `clip.curve`, `[[time in the file, dB on top of gain], ...]`, only once the line isn't flat. Since times are those of the
  file, cuts, trims and slips leave the line on its sound. `Blocks.db(clip, t)` is the line in dB. Between points it is straight as drawn, as in the
  automation lanes (`Blocks.place`), not straight in dB. The project version stays 24, so the desktop app still opens such
  projects, but until it knows `curve` it plays them with the gain of the first point.
- The handles for fades are made once a block is pointed at or selected: with hundreds of audio blocks, four more elements on each made scrolling slower.

## Stop

Stop leaves the playhead where it is. Stop again, while nothing plays, goes to the beginning.
