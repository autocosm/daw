# The Field

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## The Field (a visualizer)

One picture, used twice: `MixView` puts every channel over the timeline's lanes (Tracks | Field in the ribbon), and the
EQ of a channel shows that channel alone when its View is Field instead of Curve (`host.field` in `src/app.js`; not for the master). Frequency runs up, pan runs across. How far a body
reaches to each side is its stereo width; a mono sound is a compact body. Brightness, place in front and a little extra
fullness are its loudness at that frequency, decided row by row.

- `DAW.placement.shape(channel, rest)` gives `{level, pan, wide, duck}`, 120 numbers each, a twelfth of an octave apart.
  `rest` 0 is the live sound, 1 its average. It taps `channel.tap`, after the effects, and works out pan and volume itself.
- `duck` is what EQ bands and compressors keyed by other channels take off now. It is drawn as a faint trace of the full size.
- Moving a sound sideways sets the strip's pan, keeping a stereo channel's width. Moving it up or down tilts its first EQ
  that is on: the low shelf one way and the high shelf the other, up to 12 dB each.
- L and R beside the selected sound are the pan knob's two nodes (`strip.left`, `strip.right`). They move together about the
  middle, or one at a time with Option. Pulling one on a mono channel makes it stereo.
- The selected sound's EQ stands on its side at the right end of the picture, always, in a strip that no sound reaches into
  (`end` to the edge in `SoundMap.fit`): cut is left, boost is right, one node a band. Clicking a spot on the body picks the
  nearest band (`eq.pick`, shared with the EQ editor), and the arrow keys then change its gain. Pulling an edge sets the
  nearest band's gain and frequency, or a free band's. Scrolling on a node changes its Q.
- `project.mark(placed)` lists channels whose pan belongs to the change, so that Undo restores it. Other pan moves are not undoable.
- Colors are the tracks' own: `DAW.glow(strip)`.
