# Buses and the Mixer

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Buses and the Mixer

A channel and a bus are both a `Strip`: effects, pan, volume, mute, solo, and `to`, the id of the bus it plays into
('' for the master, `engine.main`). `engine.strips` lists the channels and then the buses.

- A mono strip stays one channel unless an effect on it makes stereo. An effect says so with `widens` (Reverb, and an EQ with left or
  right bands). `strip.single` tells which, and the Mixer's meter shows one bar or two by it.
- `project.addBus(strips, name)` makes a bus and routes those strips to it; `engine.send(strips, id)` routes to one that exists.
- A bus can play into another bus. `engine.canSend` refuses a route that would come back to itself.
- `engine.remove(bus)`: what played into it goes on to where the bus played. What was only sent to it is not.
- `strip.open` says whether a strip lets its sound go on to where it plays, `strip.opens(next)` the same for any place it goes,
  `strip.audible` whether it reaches the mix. Soloing a bus solos what plays into it; soloing a channel keeps its buses open.
- `engine.route()` joins everything and lines up strips whose effects take time, at every bus.
- Routing and adding or deleting a bus are undo steps; faders and pan are not, as on the track headers.
- **Sends** (`strip.sends`, class `Send`): some of a strip's sound also goes to an effects bus, while the strip plays on where it plays. At most
  one for each bus: `{to, level, pre}`, with `level` in decibels. It is taken after pan and volume, or with `pre` after pan and before volume.
  A mute silences both. `project.addSend(strip, id)` adds one, to an effects bus only, and `strip.setSends(list)` replaces them; loops are refused by the same `canSend`.
  Projects from before 2026-12-30 can have sends to other buses. They load, sound and can be turned or deleted as before, but no new ones can be made.
  `strip.goes` lists everywhere a strip's sound goes, `bus.senders` what sends to it, `bus.feeds` what plays into it. Code that asks what
  a bus depends on needs both. Adding, deleting and `pre` are undo steps; the level is not, like volume. Its lane is `send.<bus id>`.
- **Effects buses** (`bus.fx`) are buses made for sends: `project.addEffectsBus(type, strips)`. The first effect starts at Mix 100% and presets
  leave it there. While that effect is off, what is sent stays out (`Bus.works`), or switching a reverb off would only add a louder dry copy.
  In the Mixer a strip's sends are under its effects; the outlined ones go to the selected bus. The Field shows effects buses as sounds of their own.
- If the first effect of an effects bus wants to know who is sending, each send goes into a door of its own (`Send.into`), see [Room](the-field.md#room).
- Solo: a soloed channel keeps its sends, and a soloed effects bus is heard without the channels themselves.
- One reverb on an effects bus with 24 tracks sending to it renders almost five times as fast as a reverb on each track.
- In src/app.js `strip()` is what is selected, and `channel()` is null when that is a bus.

**Order of effects.** Any effect, the EQ too, can stand anywhere in its chain, on channels, buses and the master. It is dragged by its name, as
a tab or in the slots of a Mixer strip; Option and an arrow, or the two Move commands in its right-click menu, do the
same. `DAW.reorder(items, grips, scroller, move, across)` in src/controls.js is the dragging, for any list, down or across, with items of any size: it scrolls a long one and Escape puts things
back. Both places call `moveEffect(chain, from, to)` in src/app.js, one undo step. A move while the song plays joins the nodes anew at once, which can tick.

Picking an effect in a strip, or adding one, opens it below in the Rack. The master's effects are opened from its strip, and their tabs then take the place of the track's until a track is selected.
`ui.console` is whether the Mixer shows (the Rack/Mixer switch above the lower panel, or X). Fader, scale and meter share one scale, `DAW.toPos(DAW.VOLUME, dB)`.

Strips are a fixed width (`mixer.css`). Channels scroll on the left; buses and the master stay at the right end, after the dashed strips that add a bus or an effects bus. Effects buses
come last, beside the master, and in each of the two kinds the newest is the leftmost. `engine.buses` is in that order, and `read` in src/project.js sorts older projects into it.

A bus has a `color` like a track's, saved in the project. A new one takes `DAW.busColor(project.dyedBuses)`: the next hue of the dark row. Buses from
older projects get theirs on loading, the oldest first. The right-click menu changes it. Effects buses have no color and are dark gray everywhere.
`DAW.tint` sets `data-dyed` on what it colors, and the styles for the gray leave that out. A painted panel writes with `--on` (ink), `--off` (on that ink) and `--well`
(the ground of a list); an effects bus and dark colors swap them for light ink. Use those instead of #17161c in anything that sits on `--paint`.

### Split stereo

`strip.setMode('mono' | 'stereo' | 'split')`. Split is stereo with a level for each side: `strip.level(side)` and `setLevel(side, dB)`.
It is stored as `trimL` and `trimR`, decibels below `volume`, so the volume knob on the track header moves both. `DAW.matrix` includes
them, so whatever works out pan from the matrix (the Field, export) follows. The sides are the same `left` and `right` as the pan knob's.

### Left and right files

`pool.pair(leftId, rightId, name)` makes one stereo sound of two files. Storage keeps only which two. `DAW.findSides(names)` finds pairs by
name ("Piano L.wav", "Piano R.wav"); importing offers to join them. `project.join(left, right, await project.joined(left, right))`
does it for two audio channels whose blocks start together.
