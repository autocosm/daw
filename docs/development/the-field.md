# The Mix view

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Modules

The ribbon has Play | Arrange | Mix. Mix (`DAW.MixView`, `src/mix-view.js`) takes the place of the lanes and shows one module, with a tab for each:
Field, Room, Clash. `DAW.Mix.register({id, label, make(on)})` adds one, and the top of that file says what `make` gives back and what `on` holds.
A module can have a panel, which gets a tab of its own at the bottom. Every change goes `on.begin(key)`, change, `on.changed()`: one drag is one undo step.
The names inside are older than the ones on screen: `ui.main` is `tracks` for Arrange and `field` for Mix.

## The Field

One picture, used twice: the Mix view puts every channel over the timeline's lanes, and the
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

## Clash

`src/clash.js` compares the shapes of all channels (`DAW.placement.shape`) and lists where one hides another; `src/clash-view.js` draws it.

- What is loud hides what is near it in frequency, more so above it than below, and less so when the two are panned apart. A row counts only if it matters to
  the hidden track. `marks` holds the worst eight: `{under, over, row, from, to, db}`.
- Now follows what plays. Loop and Whole song work on pieces of two seconds that are remembered as the song plays, a few milliseconds each frame.
  `passed` counts how much of each piece was played, and slivers under half a second at the ends of the range are left out.
- Every repair is an ordinary setting: Duck is an EQ band keyed by the other track, Carve an EQ cut, Move apart the two pans, Shift the start of the blocks.
  Nothing of Clash itself is saved. `note` and `recall` serve Before and After.

## Room

`src/room.js` is the effect (type `room`), `src/room-view.js` the plan. Inside it is an effect on an effects bus, so it saves, renders and sleeps like one, but it is not an effect
to the musician: `static mix = 'room'` keeps it out of `DAW.offered()`, which every list of effects uses, and `bus.mix` keeps its bus out of the lists for sends and outputs.
The strip in the Mixer opens the module. Do the same for later modules that make sound. A Room on a single track (possible on 2026-12-30 only) loads and plays on.

- Sounds are mirrored at the walls up to four times (`ways`). That gives an early part per sound, a stereo recording of 120 ms or less for a convolver, in seven bands. The tail
  is one for the whole room: noise shaped by a decay for each band, from size and surfaces (Eyring's formula), as alike left and right as the two microphones would hear it.
- An effect can take each send by itself: `admit(key)` gives the input for one sender and `callers(keys, others)` says who is there. `Send.into` in `core.js` asks for it. It only
  works for the first effect of an effects bus. Elsewhere the Room hears one sound, whose key is ''.
- `places` maps a sender's id to `{x, y, z, turn, kind}`, with x and y as shares of the room. They are saved with the effect. A place stays when its send is taken out.
- Places are not automated. All settings in `schema` are, and automation makes a new recording at most about six times a second.
