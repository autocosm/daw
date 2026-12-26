# Homemade DAW

Claude-aided digital audio workstation (DAW)

This is the source of the app that installs from the Claude desktop app. It is plain JavaScript with
no build step, so `index.html` also opens in Chrome for development.

A desktop version for Mac, Windows and Linux is being built in [`desktop/`](desktop/README.md), in C++. `shared/` holds what both use.

## Where things are

- `src/core.js`: the source contract, channels, buses and the engine
- `src/audio.js`, `src/midi.js`, `src/waveform.js`, `src/synth.js`, `src/additive.js`: the sound sources. `synth` is called Subtractive on screen
- `src/voice.js`: what every sounding note has (`DAW.Note`), and the oscillator note shared by Waveform, Subtractive and the MIDI stand-in sounds
- `src/routing.js`: cables and source modules (step sequencer, macro knob) inside the two synths; `src/synth-view.js`: their graphs, patch bay and modules
- `src/dls.js`: reads and plays the Mac's General MIDI sound bank
- `src/gm.js`: General MIDI names and stand-in sounds
- `src/effects.js`: the effect contract, level detection and the EQ's sound; `src/eq-view.js`: the EQ's editor
- `src/compressor.js`, `src/reverb.js`, `src/saturation.js`: the other effects; `src/fx-views.js`: their editors
- `src/multiband.js`, `src/multiband-view.js`: the multiband compressor and its picture
- `src/distortion.js`, `src/distortion-view.js`: Distortion and its picture
- `src/graphic.js`, `src/gain.js`: Graphic EQ and Gain Stage; `src/graphic-view.js`, `src/gain-view.js`: their pictures
- `src/modulation.js`: phaser, flanger and chorus; `src/modulation-view.js`: their pictures, with points to drag
- `src/delay.js`: the delay; `src/delay-view.js`: its picture
- `src/ring.js`, `src/rotary.js`, `src/space.js`: Ring Modulator, Rotary and Advanced Reverb (type `space`); `src/phase.js`, `src/phase-view.js`: Phase Control; `src/ring-view.js`, `src/rotary-view.js`, `src/space-view.js`: their pictures
- `src/meter.js`: time signatures, bar lines, the grid and snapping. Kept by bar: `project.meter.list = [{bar: 0, beats: 4, unit: 4}, ...]`, with bars counted from 0. Use `meter.lines`, `meter.snap` and `meter.where` instead of assuming four beats to a bar
- `src/project.js`: tempo, loop, clips, undo, autosave and the pool of loaded audio files
- `src/reel.js`: long sounds, kept in storage and played from there in pieces
- `src/transport.js`: play, pause, stop, count-in, looping, note scheduling, scrubbing and note recording
- `src/automation.js`: settings that move through the song: plays and records them, and the pedal and wheels kept in blocks; `src/automation-view.js`, `automation.css`: the lanes under the tracks
- `src/rest.js`: puts to sleep what nobody hears, see Heavy projects
- `src/load.js`: measures what effects and instruments cost on this computer, and notices dropouts; `src/load-view.js`, `load.css`: the Load meter and its window
- `src/prints.js`: plays tracks nobody is working on from background recordings when a project is too heavy
- `src/midifile.js`: reads .mid files: notes, instruments, volume, pan, pitch bend, sustain pedal and modulation wheel
- `src/project-track.js`: the project track above the channels, with the time signature changes and the window that edits them
- `src/timeline.js`: the rows, ruler, playhead, and selecting, moving and trimming blocks
- `src/tools.js`, `tools.css`: the tools for blocks, the marquee, and the commands on blocks; `src/blocks.js`: what those edits do to a project, and fades, gain and mute
- `src/piano-roll.js`: shows and edits the notes of one block
- `src/placement.js`: measures where each channel sits, by frequency, pan and loudness; `src/visualizer.js` and `visualizer.css` draw it and edit it
- `src/mixer.js` and `mixer.css`: the Mixer, a console that takes the place of the bottom panel
- `src/drums.js`, `src/drum-view.js`, `drums.css`: the drum machine and its step grid
- `src/freeze.js`: records a channel's notes and plays the recording in their place
- `src/export.js`: renders the mix or each bus and writes WAV and MP3; the Export window
- `src/mastering.js`: bounces the mix to one file or a few stems and plays it through a mastering chain on an engine of its own; `src/mastering-view.js` and `mastering.css` are the page (see Mastering)
- `src/master-meters.js`: the meters beside the chain; `src/master-export.js`: writes the master as WAV or MP3; `src/ear.js`: loudness of what is heard now
- `src/limiter.js`: the look-ahead limiter, for live sound and for files; `src/maximizer.js`, `src/maximizer-view.js`: the effect around it (see Maximizer)
- `src/marks.js`: a small fingerprint of the mix, to tell what changed since a bounce; `src/reference.js`: the reference song; `src/master-writer.js`: Claude's suggestions for a master (see Mastering)
- `src/width.js`, `src/width-view.js`: the Width effect and its picture
- `src/chain-presets.js`, `src/chain-presets-view.js`: presets for the whole mastering chain
- `src/loudness.js`: measures loudness (LUFS) and true peak, and brings a mix to a mastering level
- `src/colors.js`: the track colors; `src/menu.js`: right-click menus; `src/clipboard.js`: copies of tracks and blocks
- The font is Excon by Indian Type Foundry, loaded from the Fontshare API by a link in `index.html` (`excon@1` is the variable font, every weight in one file). Its license does not allow the font file in a public repository, so don't add it. Offline the app uses Helvetica Neue or Arial. Canvases use `DAW.FONT`
- `src/desktop.js`: what only the installed app can do (icon, window, reading the Mac's instruments), and saving files
- `vendor/lamejs.js`: the MP3 encoder, @breezystack/lamejs 1.2.7 (LGPL, see the license beside it), unchanged
- `src/project-file.js`: writes and reads a project as a folder or a zip; `src/project-view.js`, `project.css`: the project's name and menu in the header, and the windows to name, save and open
- `src/songwriter.js`: asks Claude for music, reads the answer, writes .mid; `src/song-view.js`, `songs.css`: its windows and notice
- `src/mix-writer.js`: measures the mix for Claude and turns the answer into changes; `src/account.js`: the Claude account in use
- `src/cues.js`, `src/cue-lane.js`, `src/cue-play.js`, `src/stage-view.js`, `src/display.js`, `cues.css`: messages to stage lights, signs, set lists and MIDI gear
- `src/controls.js`, `src/app.js`, `styles.css`: the rest of the interface

## Using it from other DAW code

```js
const {project, transport} = DAW;
const channel = project.addChannel('synth', 'Lead');   // 'audio', 'midi', 'waveform', 'synth', 'additive' or 'drums'
channel.source.set('cutoff', 1200);
channel.setStrip({volume: -6, stereo: false, pan: .3}); // decibels; -1 is left, 1 is right
channel.setStrip({stereo: true, left: -1, right: .5}); // a stereo channel places each side
channel.send({type: 'noteon', note: 60, velocity: 100});
channel.send({type: 'noteoff', note: 60});
project.edit(() => project.removeClip(id));            // edit() makes a change undoable
const eq = channel.effects[0];                          // every new channel starts with a flat EQ
eq.setBand(2, {freq: 300, gain: -3, q: 1.2, on: true}); // node 1, see EQ bands
project.loop = {start: 0, end: 8, on: true};            // seconds
transport.start();                                      // as the Play button: count-in, loop start
transport.play();                                       // at once, from where the playhead is
const mix = await DAW.renderMix(project, {rate: 44100, volume: .8}); // {left, right, rate, peak, missing}
const wav = DAW.writeWav(mix, 24), mp3 = await DAW.writeMp3(mix, 320); // bytes
```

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

## Copying, and right-click menus

`project.addCopy(saved, at)` adds a track from its saved form, with sound, effects, blocks and color. The clipboard in src/app.js
holds tracks, blocks or notes, whichever was copied last. `DAW.menu(event, items, label)` opens a menu; call it when
`DAW.forMenu(event)` is true, which includes Ctrl-click on a Mac. For that reason, adding to a selection asks `DAW.adds(event)`.

## Editing blocks in Tracks

- **Fields.** Besides its place, a block (`clip`) may have `mute`, and on audio `gain` (dB), `fadeIn`, `fadeOut` (seconds) and `bendIn`,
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
- Handles are made once a block is pointed at or selected: with hundreds of audio blocks, four more elements on each made scrolling slower.

## Stop

Stop leaves the playhead where it is. Stop again, while nothing plays, goes to the beginning.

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
- **Sends** (`strip.sends`, class `Send`): some of a strip's sound also goes to a bus, while the strip plays on where it plays. At most
  one for each bus: `{to, level, pre}`, with `level` in decibels. It is taken after pan and volume, or with `pre` after pan and before volume.
  A mute silences both. `project.addSend(strip, id)` adds one and `strip.setSends(list)` replaces them; loops are refused by the same `canSend`.
  `strip.goes` lists everywhere a strip's sound goes, `bus.senders` what sends to it, `bus.feeds` what plays into it. Code that asks what
  a bus depends on needs both. Adding, deleting and `pre` are undo steps; the level is not, like volume. Its lane is `send.<bus id>`.
- **Effects buses** (`bus.fx`) are buses made for sends: `project.addEffectsBus(type, strips)`. The first effect starts at Mix 100% and presets
  leave it there. While that effect is off, what is sent stays out (`Bus.works`), or switching a reverb off would only add a louder dry copy.
  In the Mixer a strip's sends are under its effects; the outlined ones go to the selected bus. The Field shows effects buses as sounds of their own.
- Solo: a soloed channel keeps its sends, and a soloed effects bus is heard without the channels themselves.
- One reverb on an effects bus with 24 tracks sending to it renders almost five times as fast as a reverb on each track.
- In src/app.js `strip()` is what is selected, and `channel()` is null when that is a bus.

**Order of effects.** Any effect, the EQ too, can stand anywhere in its chain, on channels, buses and the master. It is dragged by its name, in
the left column of the Effects view or in the slots of a Mixer strip; Option and an arrow, or Move up and Move down in its right-click menu, do the
same. `DAW.reorder(items, grips, scroller, move)` in src/controls.js is the dragging, for any list: it scrolls a long one and Escape puts things
back. Both places call `moveEffect(chain, from, to)` in src/app.js, one undo step. A move while the song plays joins the nodes anew at once, which can tick.

Picking an effect in a strip, or adding one, opens it below in Details. The master's effects have a tab only while they are open from its strip.
`ui.console` is whether the Mixer shows (the switch above the bottom panel, or X). Fader, scale and meter share one scale, `DAW.toPos(DAW.VOLUME, dB)`.

Strips are a fixed width (`mixer.css`). Channels scroll on the left; buses and the master stay at the right end, the newest bus first, after the dashed strips that add a bus or an effects bus. Buses are dark
gray everywhere, so that no track color is used up. A painted panel writes with `--on` (ink), `--off` (on that ink) and `--well`
(the ground of a list); a bus swaps them for light ink. Use those instead of #17161c in anything that sits on `--paint`.

### Split stereo

`strip.setMode('mono' | 'stereo' | 'split')`. Split is stereo with a level for each side: `strip.level(side)` and `setLevel(side, dB)`.
It is stored as `trimL` and `trimR`, decibels below `volume`, so the volume knob on the track header moves both. `DAW.matrix` includes
them, so whatever works out pan from the matrix (the Field, export) follows. The sides are the same `left` and `right` as the pan knob's.

### Left and right files

`pool.pair(leftId, rightId, name)` makes one stereo sound of two files. Storage keeps only which two. `DAW.findSides(names)` finds pairs by
name ("Piano L.wav", "Piano R.wav"); importing offers to join them. `project.join(left, right, await project.joined(left, right))`
does it for two audio channels whose blocks start together.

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

## Freeze

`project.record(channel)` renders the notes before the effects and resolves audio clips; `project.freeze(channel, clips)` plays them in
place of the notes, `unfreeze` goes back, and `accept` turns them into ordinary audio clips (on more than one track if drums go a way of their own). `channel.tape` is all the audio a channel plays.
While `channel.frozen` is set its notes cannot be edited. Changing the tempo unfreezes. Silent bars are left out and a sound that is
the same on both sides is kept as mono, to save memory. Recordings have ids starting `ice-`; at the next start `project.sweep` deletes
stored ones that the project no longer mentions. `project.trim()` lets go of decoded sounds that nothing uses.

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

## The drum machine

A sound source (`drums`) of up to 16 drums. Each drum is plain data (see the top of src/drums.js) with a `kind`: `bank` plays a key or an
instrument of the General MIDI bank, `synth` a full synth patch with an extra fall in pitch, `file` a sound from the project's pool. Behind each is an ordinary
`midi`, `synth` or `audio` source, so whatever those learn, drums learn too. A drum cuts off its own last hit and the others in its `group`.

A pattern is a notes clip: every drum answers to one MIDI `note`. The grid (`DAW.DrumView`) only shows and edits the block that is selected,
so the piano roll, recording, Freeze and export need nothing special. Swing is written into the note times. Edits on the grid do not restart
playback (`drums` in src/app.js), since the transport reads notes as they come up.

A drum plays in the machine, and so through the track's effects, pan and volume, or by itself into a bus (`pad.out`, the bus's id). It can also
send to buses (`pad.sends`, like a strip's: `{to, level, pre}`). After changing either, call `source.reroute()`.

- Each of these ways is a `Route` in src/core.js, a kind of `Send`, kept in `channel.routes`. `bus.drums` lists the routes that come to a bus, and
  `bus.comers` every strip that something comes from. Code that asks what a bus depends on should use that.
- Routes start after the drum's pan and volume and have the machine's Level in them. Sends also follow the track's volume. The track's mute
  and solo hold for all its drums. Nothing holds routes up, so `Engine.route` delays them to line up with a machine whose effects take time.
- A bus that goes away hands its drums on to where it played, or back to the machine.
- A send's lane is `snd.drums.<drum>.send.<bus>`. Its level is not an undo step; `out`, `pre` and which sends there are, are.
- Freeze records every drum with a way of its own by itself (`pad` in the clip says which), so buses go on getting it. A machine
  with such drums is not printed. For renders without the project's buses there is `DAW.DrumWays`.
- `project.splitDrum(channel, pad, recording)` moves a drum to a track of its own: as a machine with one drum and its notes, or as audio when
  given what `project.record(channel, {pad})` made. It sounds the same afterwards: a drum with an output of its own takes its bus and
  sends along, any other gets copies of the track's effects, pan, volume and sends. Only cut-off groups end, except in a recording, which has them in it.

A roll is 2 to 8 ordinary notes that fill a step. Every one after the first carries `roll`, its place in the roll (1, 2, …), and that is how the
grid knows them (`DrumView.strikes`); playback, export and everything else see plain notes. A roll whose first note is gone falls apart into hits.
Rolls come from the `Roll` choice above the grid, which paints them, from a step's right-click menu, or from the keys 1, 2, 3, 4, 6 and 8 on a step.
In what Claude writes for a drum machine, such a number in place of an x does the same.

Built-in kits are in src/drums.js, with a volume and a pan for each drum and settings of their own for the synth sounds. Pans are as seen from the
audience, like those of General MIDI banks. A project keeps its drums, not the name of a kit, so changing a kit changes no project. Saved kits are in
src/kits.js: `DAW.kits` keeps what `DrumSource.SOUNDS` lists of every drum, and copies of the sound files, in this browser.

`Mix` shows a row of volume, pan, output and sends for each drum in place of the steps, with a column for every bus that any drum sends to.

## The two synths

**Subtractive** (type `synth`, called Synth until the additive one came) starts with bright waves and takes away from them with a filter.
**Additive** (type `additive`) starts with nothing and adds up to 32 harmonics. It has two tones, `toneA` and `toneB`, each a text of levels
from 0 to 1, and morphs between them. A tone is always brought to the same loudness. **Waveform** stays the simple one: a single oscillator.

Most additive notes are one oscillator that plays the finished sum. More is made only when something moves: see the top of `src/additive.js`.

Both share envelopes, LFOs, effects and the settings in `src/routing.js`:

- **Cables**, up to 8: `c1From`, `c1To`, `c1Amt` and so on. An amount is squared, so it is fine near the middle. What a full amount comes to is in
  each class's `static REACH`; the same ids are the keys of `reaches` in the note's class, which says what audio parameters a cable moves.
  `static LINKS` lists the connections that have a knob of their own; the patch bay shows them dotted.
- Oscillator B on the cutoff or the resonance swings the filter as fast as a note, and at some speeds the browser's filter then gets louder without
  end. `calm` in `src/voice.js` tries each new note out in numbers and says how much of the swing is safe: all of it for most sounds, which stay as
  they are, and less where it would run away. `Cables.brace` asks before a knob moves anything, and `Cables.recalm` before a slide or a bend.
- **Source modules**, up to 4: `m1Kind` is `steps` or `knob`. A step sequencer has up to 32 levels, a note length for a step, a shape (hold, glide,
  fall, rise), and semitones or free levels. It is a looping buffer that each note starts at the place where the song is (`Engine.songTime`), so
  exports, background recordings and playback agree, also after a loop. While the song stands still, or with `Run: note`, it begins with the note.

A source or module of a new kind needs a place in `Cables.source` and in `modules()` of `src/synth-view.js`. Everything in there belongs to one
note, so nothing reaches from one track to another.

Settings marked `late` came after the first songs were saved. They are left out of a sound until they are used, so older songs keep the same text
and the same sound, and drums don't show them. `hidden` settings have no knob, because a picture sets them.

Checked by rendering: all 24 earlier presets and Waveform's are the same as before within -120 dB; harmonics match the drawn ones within -97 dB.

## Saturation types

Each type is a curve in `SHAPES` (src/saturation.js). `MORE` holds what a curve cannot say: how far it reaches, how much of the Drive
knob it takes, and `lean`, a low shelf before the curve that is undone after it, so that lows bend more (Iron) or less (Pentode, Diode).
Kernel is three curves in parallel, each with a filter of its own. `tube` is shown as Valve. A new type needs a curve and a line in `kind`;
its level is matched by `balance`.

## Phaser, flanger and chorus

All three extend `Modulation` (src/modulation.js), which has the slow wave that moves them (`Sweep`), its speed in Hz or in note
lengths, and Low cut, below which the sound is left alone. The wave's place comes from the song's position: `engine.setClock` tells
effects the tempo and where playback started, through `follow(clock)`. So a bar sounds the same every time, exports match playback, and
bus files add up to the mix. Going round a loop does not move the wave.

A feedback loop of audio nodes cannot be shorter than 128 samples, too long for a phaser or a short flanger. The phaser has no loop: its
response with feedback is factored into resonant filters that all move together (`sections`). The flanger's loop is written as
(1 + x)(1 + x²)(1 + x⁴)(1 + x⁸) / (1 - x¹⁶), so the only real loop is sixteen delays long. Both were checked against sample by sample models.
Chromium runs a loop 128 samples late; `lag` measures that when the app starts.

`response(f, where)` is the exact effect on a frequency, which the picture draws. In a picture, `points` makes the nodes to drag: each says
where it is (`at`), and what settings a place stands for (`to`). `DAW.knobView(picture)` builds an editor around any such picture.

## Delay

Five kinds share one set of settings: echo, ping-pong, a time for each side, slapback, and up to 16 steps with a level and a pan each
(`level1` to `level16`, `pan1` to `pan16`). Times are in note lengths (`note`, `noteR`, `step`: numbers in the lists `Delay.NOTES`) or in seconds
(`time`, `timeR`, `stepTime`); `sync` says which. `slap` is always in seconds.

Each repeat passes the filters and the warmth again. What is heard comes from a delay outside the loop, so that the 128 samples by which
Chromium runs loops late (`DAW.loopLag`) never show. Ping-pong runs the sum and the difference of the sides in two loops of their own, and turns
the difference over at each pass: that swaps the sides without a loop through both. Delays are whole samples long, or every repeat would lose treble.
Another kind or note length builds new nodes (`plan`), and the old ones ring out without new sound. Another time in seconds, or another tempo,
bends the pitch for a moment, as on tape. `echoes(until)` lists every echo; the picture draws from it.

A setting with `hidden: true` in a schema has no knob, because the picture has it, and `called(params)` changes a knob's name.

## Ring Modulator

The sound goes into the input of a gain, and the carrier into its `gain`: that multiplies them. Shift up and Shift down use two rows of allpass
filters (`QUARTER`) a quarter turn apart, times a cosine and a sine, so that only the higher or the lower of the two new tones is left. Choosing
a track under Carrier multiplies with that track (`keyIn`) instead of the oscillator.

A carrier turns far too fast to be moved into place like the phaser's wave. `restart` works out where carrier and sweep stand at a place in the song and
builds new oscillators that begin right there, and the old ones fade out within 6 ms. `on_` is that sum: the browser adds up a changing frequency from sample to
sample, which differs a little from the exact integral and is allowed for. An oscillator is started a hundredth of a sample early, or rounding makes some start a sample late.

## Rotary

A crossover feeds a horn and a drum. Each has a motor (`Rotor`, a `Sweep` whose speed runs up and down towards its goal), and two microphones hear
both through a moving delay (the pitch), a moving level, and for the horn a bright and a dull part that trade places as it turns. A quieter, later
copy stands for the wall behind. Speed-up is the time the horn takes for 95% of the way; the drum takes 4.2 times that. When Speed is automated, `travel` goes through
the song from its start to know how far both have turned.

## Advanced Reverb

The simple Reverb (`reverb`) is unchanged beside it. Both are convolutions, so the cost while playing grows with the length of the decay. `DAW.spaceImpulse` makes the room:

- `wash`: noise in frames, where every frequency falls at its own rate (`decayAt`: Decay, the style, Brightness and the six decay bands `band1` to `band6`)
- `springs`: the Spring style, worked out for all frequencies at once: a wave runs back and forth and its highs arrive later each time
- `walls`: the first echoes, from the mirror images of the sound in a box as large as Size. Distance sets how strong they are and how slowly the rest builds up
- Thickness sets how soon single echoes run into one another; above 60% there is also a little overdrive on the way in (`heat`)
- `shape` cuts the room off after `hold` seconds (Gated) or turns it round (Reverse)

Settings that change the room are in `COARSE` in src/automation.js, since each step makes a new one. Rooms are kept for a while in `kept`, because prints and exports ask for the same.
Everything after the room acts at once: Movement, the equalizer (`eqFreq1` to `eqFreq7`; bands 2 to 6 work on both, the middle or the sides), Width, Duck and Freeze. Each has nodes only while it is used.

Freeze closes the way in and lets what is ringing go round in four loops that lose nothing. It is silent while the song stands still (`played`, called by src/rest.js). A track with
Freeze on or automated is never recorded in the background, since what it holds depends on all that came before.

`uses(id)` says whether a hidden setting belongs to a band that does something. Automation and Ask Claude list only those.

An effect whose wave depends on automated settings names them in a static `pace` and works out where the wave is in `travel(walk)`; see `Lanes.walk`.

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

## Phase Control

Turns, flips and shifts a sound without changing how loud any frequency is, and measures how well two sounds go together. `place` says
what it works on: all, left, right, mid or side.

- Polarity, Time and Width are gains and two delays, one for what is worked on and one for the rest (`ways`). They take no time.
- Rotate, the four turns and Mono below are one recorded answer (`answers`, `DAW.Fir`). It exists only while one of them does something (`needs`), and
  makes the effect 43, 85 or 171 ms late at 48 kHz, by `quality`. The curve of all turns together is `Phase.turned(params, f)`, in degrees.
- Earlier than recorded is only possible by having everything else wait: a negative `delay` makes the effect 30 ms late, and the sound less so.
- `key` is only compared with. It changes no sound, but it is held back like any other key, so both are seen as they are heard.
- `check('mono' | 'side')` is what Hear does. It is not saved, and ends when the editor closes.
- `DAW.Compare` measures: `compare` adds one look at two sounds to sums of their spectra, `bands` gives them by sixths of an octave, and `solve`
  finds the delay and the polarity by cross-correlation and, with `fit`, the turns that fit best. Align time and Match phase in the editor listen a
  dozen times and need `alike` to be at least .3.

## Distortion

Distortion (type `distortion`) is built like a guitar rig: filters, one or two bends, filters, a gate, a cabinet. Saturation stays the gentle one.

- `VOICES` holds the nine voices: their curves, the gain in front of each, how Drive is shared between two, and the fixed filters around them. A new
  voice is one more entry. The curves are drawn once per voice; Drive and Lean are a gain and an offset in front of them, so automation can move both.
- `balance` works out what the bends do to a sound that dies away, and evens it out, so Drive changes the sound more than the loudness.
- `CABS` are seven filters each, all of the same kinds, so that one glides into the next. `loud` evens them out. `mic` moves from the middle of the cone to its edge.
- `clean` sends what is below a frequency past everything, with a crossover of 24 dB an octave that adds up evenly.
- The gate uses a `DAW.Follower` on what comes in. The bends are 384 samples late, so it is open before the sound arrives.
- `before`, `after` and `box` list the filters, for the sound and for the picture alike.
- The levels of the presets were measured, each with a made-up instrument of the kind it is for, so that switching it on changes the loudness little.
- A third entry in a preset, as here, is the group it is listed under.

## Multiband compressor

Multiband (type `multiband`) has up to six bands. Each can be anywhere and as wide as you like; bands may touch, overlap or leave gaps, and what no band covers
is left alone. All of a band's settings end in its number (`threshold3`), so that knobs, automation and presets work as in any other effect. `on3` is `none`, `on` or `off`.

- **The rule** is `Multiband.law`, for the sound and the picture alike. `mode` (compress or expand) and the sign of `range` make four ways: loud parts down, quiet
  parts up, quiet parts down (a gate) and loud parts up. The gain never goes past `range`. `amount` scales the ranges of all bands.
- **Natural phase**: the filters stand still, and only how much of what they let through is added moves (`stages`, `raise`). At rest the sound is unchanged,
  phase and all, and nothing is late. Turning the gain of a browser's shelf filter fast makes thumps, which is why it is not done that way.
  Narrow bands are bells, wide ones two shelves, so the edges are soft: at an edge about half of the gain is reached.
- **Linear phase**: `DAW.Fir` takes each band out, and what differs is added. Edges are as steep as `steep` says and bands that touch add up exactly.
  It comes 46, 93 or 186 ms later, and the other tracks wait.
- **Levels** come from one `DAW.Follower` per band (two for "L and R apart"). Its third argument puts a clip and a drawn table between the level and the compressor
  inside it, which is how upward and expanding bands are made out of a downward one. A band reacts to itself, to other frequencies (`from`, `to`) or to another track.
- `ahead` delays the sound against the levels. `phase` and `ahead` are `fixed`: they change how late it is, so they can't be automated.
- `change` sets several settings as one, so that an edge two bands share moves once. `listen(n)` plays one band alone, `moving(n)` is its gain now, `level(n)` its level.
- **Set thresholds** listens for 5 seconds and puts each threshold where the band does about half of its range on what plays. **Match level** listens for 5 seconds and sets
  Output so that it is as loud as without the effect.
- `heft` tells the load meter how heavy it is, by bands and phase. A band that can't do anything (range and gain at 0, or off) is not built.
- Presets are written with `set` and `each`. Their levels were measured with made-up sounds, so that switching one on changes the loudness by less than 1 dB, but for "Quieter strings and frets", which is about 3.

## Graphic EQ and Gain Stage

The Graphic EQ is the light one, for broad strokes late in a chain: ten bell filters an octave apart, `g31` to `g16000`, each named after its frequency.

- `curve` says how neighbors act together. With `exact`, `solve` works out what each filter has to do for the sound to end up where the sliders are.
- Only filters that do something are connected (`thread`, `has`). One comes in and goes out at 0 dB, where it changes nothing. Each costs about 0.06% of a
  processor core on a server, all ten with Color a little less than the big EQ's 1.1%.
- `color` crosses over to a curve that is driven harder the higher it is. It is not oversampled, since what it adds is low and few.
- `keep` turns the whole so that music with an even spectrum stays as loud (`evened`). It is worked out from the curve and does not listen.
- `answer()` gives the level at any frequency, as the picture shows it.

The Gain Stage has gain, polarity, sides, mono and a low cut. All but the low cut are four gains (`matrix`), so switching fades over in a moment.
It goes to the front of the chain when it is added, because of `static first`. Set gain in its editor listens to 5 seconds of sound, leaves out pauses, and brings
the whole to `AIM`, -18 dB, unless that would take the peaks over `MOST`, -6 dB. The export window says so when the master is in mono.

## Linear phase, and sound that comes later

In the EQ, `linear` is '' or the quality, 'low', 'medium' or 'high': 4096, 8192 or 16384 samples (twice that above 64 kHz). The bands are then
one answer for `DAW.Fir` with the same level at every frequency and no turn, so the sound comes out half that many samples late, whether the EQ is on or not. Left,
right, mid and side go into one convolver with four channels. The low quality is less exact at the bottom: a low cut at 60 Hz with 24 dB per octave is 9 dB short at 20 Hz, medium 3 dB, high 1 dB.
A band that ducks changes all the time and stays an ordinary filter after it.

`DAW.Fir` crosses over from one answer to the next up to about ten times a second, so knobs and automation move in small steps. `DAW.answers` makes the answers from levels and phases.

`Engine.route` lines everything up: strips where they meet, sends, and also what effects listen to. An effect that reacts to a later channel makes its own
strip wait at the entry (`held`), and a key that would come too early is held back (`Effect.listenTo(tap, wait)`). `Effect.settle` calls it when `latency` or `heeds`
change. A delay or a convolver that holds the sound of a track goes through `DAW.stereo`: the browser takes a silent input for a mono one, and would play the rest
of a stereo sound in mono. An oversampled bend with an offset in front of it needs the same, since it starts anew when that happens, which clicks. A strip can be held back by up to one second. `engine.latency` is how late the whole mix is; `transport.heard`, the metronome and stage cues allow for it, and exports cut it off.

## Adding an effect

A channel's sound goes source, effects in order, pan, volume. To add an effect such as a tremolo:

1. Extend `DAW.ParamEffect` (src/effects.js) with a static `type`, `label`, `schema` and `presets`. Connect
   nodes from `this.body` to `this.wet`, and send `this.params` to them in `apply()`. src/saturation.js is a short example.
2. Call `DAW.registerEffect(YourEffect)`. It then appears in the Add an effect list. It is added at the end of a chain, or in front with `static first = true`.
3. Draw its picture in `PICTURES` in src/fx-views.js, or pass one to `DAW.knobView`; the knobs come from the schema. Something as custom as the EQ
   extends `DAW.Effect` and supplies its own `DAW.effectViews[type]`, as src/eq-view.js does.

If it makes the two sides differ from each other, as a stereo chorus does, return true from `widens` while it does, so that a
mono track keeps that width.

An effect that changes nothing is unplugged, and a channel sleeps once it has sounded out, so say how the effect ends and begins:
`tail` is how many seconds it sounds on after its input ends (be generous), `warmth` how long it needs to sound right after a
start (only if more than a few hundredths of a second), and `woke()` runs when it is back at work, for anything that kept its own time.

If an effect holds the sound back, return the time from `latency` and delay its `dry` path to match. The engine
then holds the other channels back too, so everything stays in time.

`DAW.engine.main` is the master: it has the same `effects`, `addEffect` and `setEffects` as a channel.

## EQ bands

Bands 0, 1, 6 and 7 of `eq.bands` always are the low cut, low shelf, high shelf and high cut, shown as icons. Bands 2 to 5 are the nodes
numbered 1 to 4, each a bell or a notch. `eq.split(i, 'left')` splits such a node: band i then works on the left and band i + 6 on the right,
each with its own settings but of one kind (setting `type` on either sets both). The editor keeps one button for the node and shows a row of
knobs for each side; in the graph the two are 2.L and 2.R. With `'mid'` they are mid and side, and `'both'` makes the node whole again with the settings
of band i. Bands 8 to 11 exist only while their node is split (`eq.exists(i)`). `eq.label(i)` is what a band is called.

EQs saved before this had eight bands of any kind. `EQ.update` turns one into the same sound today, and into two EQs in a row if it has more
bands of one kind than there is room for. Any effect may have a static `update(saved)` that returns a list like that.

A band's `place` is `both`, `left`, `right`, `mid` or `side`. The cuts and shelves can work on one part alone. Bands for both sides run first, then left and right, then mid
and side. `eq.totalDb(f, add, part)` gives the curve one part goes through. `eq.setPart(part)` is what the editor's Part
switch sets: the part whose curve and spectrum are shown. It never changes the sound and is not saved.

The row above the picture stays one row down to a window of about 1,000 pixels: it holds what changes the sound or the view (preset, View, Phase, Part, Show track), and the lists in it
narrow first. What only changes the picture, Analyzer and Range, is in the picture's upper corners (`.plot-tools`), under the nodes, so that a node there can still be picked up.

## Compressor flavors

`flavor` is `opto`, `fet`, `vca`, `mu` or `bus`; the list at the top of `src/compressor.js` says how each differs. `vca` is the
compressor from before flavors existed, so older projects sound as they did. Choosing a flavor also moves ratio, attack,
release, knee and "Ignore below" to where that hardware sits. They are modeled on how each kind works, not measured from units.

## Reacting to another channel

Set `effect.key` to a channel's id and call `engine.route()`. That channel's sound, after its effects and before
its volume, arrives at `effect.keyIn`. `DAW.Follower` turns it into a gain signal. The compressor works this way.

In the EQ every node has its own: `eq.setBand(i, {key, duck, threshold, attack, release})`, then `engine.route()`. The two halves
of a split node share all of these but `duck`. A track is joined to the EQ once, however many nodes listen to it
(`listenTo`). `show` is the channel its graph draws, which need not be one that ducks it. Before project version 12
the whole EQ had one `key` and one `ducking`; `EQ.update` gives those to each band that ducked, so old projects sound the same.
A new follower starts closed for a tenth of a second, so `build` lets the chain before it play on for that long.

The EQ runs on the browser's built-in filters, and level detection on its built-in compressor. `stageDb` repeats their formulas to draw the curve.

`source.toJSON()` and `source.fromJSON()` save and restore a module's settings.
Messages take an optional `time` in seconds on `engine.ctx`'s clock, for a sequencer to schedule ahead.

## Screen density

The interface is dense on purpose: 13 px text, 29 px buttons, no help text on hover. Standard commands are icon buttons
(`data-icon` in index.html, shapes in `ICONS` in src/controls.js) and always need an `aria-label`. Row height is `timeline.row`,
set with `timeline.zoomRows`; below 54 px a track header folds into one line (`.slim`).
Track and bus names are `DAW.nameField`: part of the surface that selects the track until a double-click (or Return) starts editing.

### The Sound panel

It is wide and low, so a sound's settings run left to right. `drawEditor` in src/app.js makes one `.group` per
`group` in the schema, as wide as its number of knobs, and the groups wrap into rows. In styles.css `--cell` is a
knob's width and `--dial` its size; both follow the panel's size. All knobs of Subtractive show without scrolling from
1280 by 720 up; below that the panel scrolls down. In a schema, `short` is a shorter label to show (screen readers
still get `label`) and `icons: true` draws wave shapes as small icon buttons.

## Exporting

- Mastering levels are the `LEVELS` in src/export.js. `DAW.master(mix, {lufs})` raises or lowers the finished mix and holds true
  peaks under -1 dB with a look-ahead limiter. It never limits by more than 12 dB, so a very dynamic mix can stop short of the
  loud level (`short`), and the window says so.
- `DAW.renderBuses` gives a file for each bus, and the window adds one for what is on no bus. A bus that plays into another is in both files. The master's own effects
  are left out, so without such nesting the files add up to the mix as it goes into them.
- `effects: false` renders with every effect bypassed. The project itself is not touched.

`DAW.renderMix` builds a second engine on an `OfflineAudioContext`, loads a copy of the project into it and runs the
same transport. A new source or effect is therefore exported without extra work, as long as it makes its nodes
from the `ctx` it is given, keeps no nodes or impulse responses shared between contexts, and takes its times from
that `ctx`'s clock. The whole song keeps its last echoes, up to 12 seconds. A loop range comes out at its exact length.

## Mastering
"Switch to Mastering" in the project menu bounces the mix and opens the Mastering view, "Switch to Mix" goes back.
- The bounce is the mix ahead of the master's effects and volume, 32-bit floating point, stored as a long sound (src/reel.js) under
  `bounce-<id>`, stems under `bounce-<id>-<strip id>`. It stays out of saved projects. When it is missing, the switch makes it again
  and keeps the settings. Bounces of other projects are deleted at the next start.
- `project.mastering` (project JSON 23) keeps `{bounce: {id, rate, length, at, printed, marks, stems}, earlier, volume, loop, effects,
  lanes, goal, stems, version, others, reference}`. `printed` means that the master's effects of the mix are in the bounce. Otherwise the chain starts as a copy of them,
  automation included. The mix keeps its own either way, and Undo in the mix leaves `mastering` alone.
- `DAW.Mastering` has a `desk`: a second audio context, Engine, Project, Transport, Automation, Rest and Load. So effects, their
  editors and undo need no second version. `live()` in src/app.js is the one the header works on. Only one of the two contexts runs,
  and the long sounds of the other leave memory (`DAW.Reel.empty`).
- A chain of effects made for the mix works here as it is. A new effect only needs a picture for its tile: `GLYPHS` in
  src/mastering-view.js. `host.tracks()` is empty here, which hides the lists of tracks to react to.
- Before | After: Before is the bounce past the chain, held back by `engine.latency`, and turned up or down by the difference in
  loudness (LUFS). Before stops short of distorting.
- `clip.whole` keeps the transport from fading in the first 3 ms, so that a song may begin on a hit. With that, bounce plus chain is
  the mix to about -100 dB, as close as two renders of the same mix.

### Stems
Every strip that plays into the master (`mastering.tops`: buses, and tracks on no bus) can be a stem of its own or share one, up to
`Mastering.MOST`. Each stem is a channel of the desk's project with one long clip, so M, S, effects and undo are the usual ones; its
volume is the trim, -6 to 6 dB. A stem is rendered with the whole mix playing, so ducking and sends sound as they do in the mix, and
what a stem sends to an effects bus is in that stem or in the effects bus's own, never in both. All stems at zero add up to the one
file, to about -100 dB. A new bounce keeps the settings of stems that still exist.

### Numbers for the whole song
The meters, the loudness line on the wave, "Set to goal" and Export all start from one render of the chain without its last Maximizer
(`mastering.cache`), made in the background about a second after the last change. `DAW.limit` then runs over it, which takes about
a second for a song, so changes to the Maximizer show at once. That is why the file has the loudness the meters promise. In long
songs `glimpse` matches Before and After from short parts first. Solo is for listening only: numbers and files leave it out. Mute counts.
- `DAW.Survey` (src/loudness.js) collects loudness, true peak, range and how well the sides match in one pass.
- Goals are `DAW.GOALS` (src/export.js), the same levels the mix export uses.
- Export (`DAW.masterExporter`) limits at the rate of the bounce, converts with `DAW.resample`, and turns the file down by the last
  bit if conversion made a true peak cross the ceiling. An MP3 can peak a few tenths higher once decoded.

### When the mix changed
`DAW.Marks.take` makes a fingerprint of each strip (sound, four beats at a time, effects, level, pan, automation, sends, routing) and is saved
with the bounce as `marks`. `mastering.news()` compares it with the mix as it is now and gives a row for each stem: `same`, `changed`, `new`
or `gone`, with the reasons in words. A stem also counts as changed when something it reacts to changed ("Hears Drums"). Names, colors and
freezing don't count. A new setting that changes the sound of a strip must be in what `take` collects, or a change to it goes unnoticed.
- `mastering.update(rows, keep)` renders whole stems, only those asked for. A stem that stays points to its old file (`of`, the id of the
  bounce it came with) and keeps that bounce's `marks` of its own. The chain, trims and effects of stems stay. Files go when neither
  `bounce` nor `earlier` uses them.
- `earlier` is the bounce before the last update or bounce. New | Earlier swaps the sound only (`swap`), never the settings.
- Bounces from before project JSON 23 have no marks, so nothing is said about them until the next bounce.

### Versions
A, B and C are three masters of one bounce: chain, trims, stem effects, goal and automation, each with an Undo of its own (`shelf`). The one in
use is in `project.mastering` itself, the others in `others`. `known` keeps the numbers of versions heard before, so switching shows them at once.

### Reference song
`DAW.Reference` keeps a song under `reference-<id>`, and the last five in the list `references`, for all projects on this computer. It skips the chain and is turned
down (or up, short of distorting) to the loudness of the master. It starts at its loudest ten seconds until a mark is set, plays only
while the transport does, and is never exported or put in a saved project's zip.

### Ask Claude, for the master
`DAW.masterWriter` sends the settings and measurements of the bounce and the chain, plus the request and the goal, never audio. Answers may trim
stems and add, set, move, switch or remove effects; `read` drops the rest and holds values to their ranges. The review lists every change with a
tick box, and applying them is one Undo step. The gain of the Maximizer never comes from Claude: the goal sets it afterward.

### Chain presets
Presets for the whole chain of the master, in `src/chain-presets.js` (`DAW.Chains`) and its windows in `src/chain-presets-view.js`. A chain is
`{name, at, goal, effects}`: the effects as in a project, how loud the bounce was it was made for, and the loudness goal.
- `BUILT` holds the ready-made ones, written as effect, preset and changes to it. They are made for a mix at -18 LUFS (`AT`); on the example their compressors
  take off 1 to 2 dB, and each one reaches its goal. Give a new one a `does` text for every effect.
- `fit` puts a Gain Stage first (or moves the one that is there) when the song is louder or quieter than what the chain was made for, so that compressors and
  saturation work as hard as they should. Then the Maximizer is set to the goal by measuring the whole song. All of it is one undo step.
- `match` finds the name of the chain by comparing settings, so nothing about it is saved with a project. It leaves out the Maximizer's gain and a plain Gain Stage at the start.
- Those somebody saves are in `DAW.files` under `chains`, for every project in this browser. As a file one is JSON with `kind: "homemade-daw-chain"`; `clean` keeps only
  what this version can use.
- Automation and the effects on single stems are not part of a chain.

## Width
How far the sound spreads, for up to four bands beside each other (`bands`, `split1` to `split3`). The header of `src/width.js` has the arithmetic.
- Each band has `width` (0 mono, 1 as it is, 2 sides twice as loud), `spread` (new width made from the middle, so it works on a mono sound too), `pan` (moves only that band)
  and `on`. For all of them: `all`, `under` (Mono below), and `style`, which makes the new width by turning phases (Smooth) or with a short `delay`.
- The middle always goes out as it came in, so the mono sum stays the same whatever the settings.
- The second half of the crossovers, for spread, gets sound only while something spreads. The cost is 2% of a server core without it and 2.7% with it.
- `hear` (Hear in mono) and `listen` (one band) are for listening: never saved, never exported, and off when the editor closes.
- The editor (`src/width-view.js`): on the left the bands by frequency, with a handle each for width, spread and pan, borders on the rail below, and where each frequency sits between
  left and right. "In mono" is how much of a band disappears there. On the right the stereo picture as dots, rays or X/Y, how alike left and right are (+1 to -1) with its last ten seconds, and the balance.
- "Set borders" listens for 5 seconds and puts the borders where the sound has the least. "Make mono-safe" listens for 5 seconds and narrows bands that lose more than they should.
- Project version 23 had three fixed ranges (`low`, `mid`, `high`); `static update` and `static renamed` (for automation) turn them into bands.

## Maximizer
A limiter with the settings a master needs: `gain` (Loudness), `ceiling`, `ahead` (Look-ahead, 0 to 8 ms), `release`, `link` and a
character. It has `static last = true`: `addEffect` puts it at the end, and Mastering keeps it there.
- `DAW.Limiter` is plain arithmetic, used three ways: in an AudioWorklet (from the file, or from a blob when a page may not load the
  file), in a ScriptProcessor when there is no worklet (later, and it can click when the page is busy), and directly by `DAW.limit`.
  `DAW.limiter.way` tells which. All three give the same samples to about -100 dB.
- Two stages: the look-ahead one turns down smoothly before a peak arrives, a quick one of 1.5 ms catches the rest. The delay stays
  the same (about 10 ms) whatever Look-ahead says, so moving it never shifts the song. `effect.latency` reports it.
- Peaks are read between samples too (four times oversampled).
- Settings travel to the worklet as extra audio channels, so automation is as exact as anywhere.
- `goal` is saved with the effect. "Set to goal" uses the whole song in Mastering (`host.reach`) and listens for a few seconds in the
  mix. It stops at 12 dB of limiting and says so. "Same loudness" takes the gain back off for listening; it is never saved or exported.

## Ask Claude

Uses the page's `sample` capability, so each call runs on the account and usage of whoever has the app open. A request is a job in
`DAW.songwriter.jobs`, stored under the key `songs`, one at a time, oldest first. It takes about four calls: a plan as JSON, then drums and bass, harmony, and
melody, each shown what came before. Tracks come in a small text format (patterns, and the order they play in for each section), which
`readTrack` parses leniently. Finished tracks are stored at once, so "Go on" asks only for what is missing. Jobs run only while the app is open; one cut off by closing is
marked stopped and never restarted by itself, since that spends usage.

A project started from a request has a job with `home`, the project's id. The empty timeline shows its progress, and the song is put in by itself
when that project is open and still has no blocks. Otherwise it waits to be imported like any other.

- Notes are kept in quarter notes, and become seconds in `place`, so a song follows the tempo of the project it goes into. An empty or new project takes the song's tempo and time signature.
- A request for tracks that go with the project sends Claude the notes in the loop range or whole song (`describe`), never audio, and remembers the bar they belong at.
- "Import into this project" as soon as it is ready waits for a recording, a drag or a question to end, and leaves the selection and view alone.
- `DAW.desktop.notify` uses the `notifications` permission, only when the window is not in front.

### What plays each track

The plan names a `source` for every track: `midi` for sampled instruments, `drums` for the drum machine, or any other source in `DAW.types` that has settings and
presets. New sources are offered by themselves, described by their `static about`; entries of the schema marked `hidden` or `late` are left out.

- `readSound` keeps only kits, sounds, presets and settings that exist, and falls back to MIDI. `program` is always kept, for .mid files and for "Plain MIDI tracks" in the Import window.
- A drum machine gets its kit, drums the kit lacks, and changed sounds (`setDrums`). Each pattern of the answer becomes a block of its own on the step grid, with swing as the grid makes it.
- Other sources get the preset with Claude's settings on top, and a block for each section.

### Changes to the mix

A request with `make: 'mix'` runs through the same queue (`Songwriter.mix`), and src/mix-writer.js does the rest.

- Claude can't hear. `listen` renders copies of up to four 8-second stretches, chosen so that as many tracks as possible play in one of them, or the loop range. It measures each
  track by itself, the buses and the whole mix: loudness, peaks, width, and nine frequency bands. No audio leaves the computer. `describe` adds every setting.
- The answer is a list of changes in a fixed form: volume, pan, mono or stereo, mute, EQ bands, adding, setting, switching, moving or removing effects, buses, effects buses, sends and routing.
  `read` drops what it doesn't know and holds values to their ranges. A new effect needs nothing here: the instructions are built from `DAW.effects`, its `schema` and presets.
- `T1`, `B1`, `E1` in an answer stand for ids in `job.refs`, so changes still fit after other work in the project. Those that no longer do are left out of the list.
- `apply` makes the ticked changes as one undo step. `project.mark(placed, levels)` lists the strips whose volume, pan, mute and solo go back with it, `'main'` for the master fader. A third argument, `'mute'` or `'solo'`, puts only that back, on every strip (the M and S beside the + above the tracks).
  Ordinary fader moves are still not undo steps.

### Accounts

The page always runs as the account signed in to claude.ai in that browser. src/account.js shows who that is with the `user` capability (scopes `profile` and `email`).
A page has no way to sign in or out, so "Switch account" explains how and links to claude.ai. Never store names or addresses, only show them.
Someone the DAW is shared with uses their own account and limits by themselves.

## Light and dark

One button beside the account flips between light and dark (`src/theme.js`, `theme.css`). A window starts in the computer's mode and follows it until the button
is used; then the choice stays in that browser. Mike wants no third "same as system" setting. The mode is `data-mode` on the root element, and wins over `data-theme`, which claude.ai sets.

- Colors of the casing come from `--case`, `--ink`, `--soft`, `--line`, `--key` and `--lane`, or `light-dark(a, b)`. Track colors, the display on top and the pictures of effects are the same in both modes.
- A canvas reads its colors when it draws. One that draws only after a change needs its `dirty` set in `show` of src/theme.js.

## Words that fit any computer

What a person reads in the app never assumes a Mac: "your computer", "Show in folder", "General MIDI". Write shortcuts with a Mac's signs (`⇧⌘S`)
and pass them through `DAW.keys(text)`, which turns them into `Ctrl+Shift+S` elsewhere; menus do that by themselves. `DAW.system` is 'mac', 'windows' or '',
for the rare instruction that has to differ, such as where the bank of instruments is (`BANKS` in src/app.js).

## The computer's own instruments

The MIDI module plays the bank of General MIDI instruments that comes with the computer: `gs_instruments.dls` on macOS, `gm.dls` on Windows (not tried yet).
Other systems have none, so there the person can choose any DLS bank. On a Mac the installed app reads it after one permission prompt, and keeps a copy
with the app's saved data.

## Where projects live

The open project and its audio are always kept in the app's own storage. Save (⌘S) also writes it to disk, as a folder in
`~/Music/Homemade DAW` or wherever the person chooses. In a browser it is a zip of the same folder, and each place opens what the other saved.
The save window always says where the project goes. `DAW.desktop.access()` tells which of these a window can do, and what would help if it can't. Older
Macs cannot run the current Claude app, so the browser matters most: a page inside Claude's frame cannot ask where a file goes
(browsers forbid it, and `window.open` too), so there the window explains the browser setting that makes it ask.

- `project.json` holds `{app, format, name, saved, files, project}`; `Audio/` holds the original sound files, frozen recordings included, under their own
  names. Saving again writes only new sounds, then replaces `project.json` in one step. Sounds no longer used are left there; nothing in the folder is ever deleted.
- New project offers three starts (`starts` in src/project-view.js): no tracks, starter tracks, or a request to Claude. The starter list begins with
  one track of each kind in `ORDER` (src/app.js) every time, so a new sound source joins it by being added there. The last way chosen is kept as `ui.start`.
- `project.name` names mix exports. It is saved in the project, but naming is not an undo step. `project.volume` is the master fader.
- `project.id` is new for every project started or opened. The file a project belongs to is kept by that id (`files` in src/project-view.js, `ui.file`
  between starts), so that Undo after New or Open also goes back to the right file. Start a project with `project.fresh(name)` inside `edit`, and put
  a saved one in place with `project.swap(json)`. Call `leave()` of the project view first: it asks about unsaved changes.
- "Edited" compares a print of the whole project JSON with the one at the last save. So `toJSON` must give the same text after loading what it gave before.
- Sounds brought in from a folder are marked `disk` in the app's storage, and removed at the next start if the open project does not use them.
- `DAW.desktop.disk()` gives access to the disk. Choosing a folder uses the Mac's own window, through `osascript`.

Exports go to the Downloads folder and never replace a file.
