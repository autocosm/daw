# Feature checklist

Everything the Chrome version can do, as of January 1, 2027 (project version 24, commit f000dde), taken from the user guide and the
README, without the Stage, which is no longer planned. The port is done when every line is ticked. The number is the phase in which the line is due:

| | |
| --- | --- |
| 1 | test app |
| 2 | engine |
| 3 | instruments and effects |
| 4 | first version to work in |
| 5 | the rest of the screens, the pictures to edit effects in first |
| 6 | recording and gear |
| 7 | installers and release |

A line is ticked when it works in the desktop version and, where it changes the sound, matches the Chrome version. "Plays" means that the
engine plays it from a project. The screens to edit it come later, on lines of their own.

Songs that use something this version can't play yet open all the same: a notice says what is missing, and nothing of it is lost.

New ideas do not go into the port. They are collected under [After the port](#after-the-port).

## The engine

- [x] 2 · Open projects of versions 1 to 24, as folders and as zips, also with letters with accents in file names
- [x] 2 · Save a project with everything in it, also what this version does not know yet
- [x] 2 · Blocks: place, start in the file, length, gain, mute, fades in three shapes, crossfades, no click at a cut, no seam where a cut take goes on
- [x] 2 · Sounds made of other sounds: left and right files as one, and backward
- [x] 2 · WAV, MP3, FLAC, OGG and Opus files at any sample rate, beginning at the same sample as in Chrome
- [x] 2 · M4A files on a Mac, with its own decoder
- [x] 4 · M4A files on Windows and Linux: by Windows itself, and by ffmpeg on Linux
- [x] 2 · Strips: volume, pan, two-sided pan, mono, split with a level for each side
- [x] 2 · Mute and solo, also on buses and on buses inside buses
- [x] 2 · Buses into buses, sends before and after the fader, effects buses that are silent while their effects are off
- [x] 2 · Automation of volume, pan, both sides, split levels, sends, the audio level and the master, with slopes and jumps
- [x] 2 · Late tracks line up with the rest, over buses, sends and the master
- [x] 2 · Frozen tracks play their recording
- [x] 2 · Long files play from the disk, and only a few seconds of them are in memory
- [x] 2 · Several cores work at once, and give exactly the result of one
- [x] 2 · Live playback: play, stop, jump, loop without a gap, changes while it plays without a click
- [x] 2 · Render the song, a part of it, or a file for each bus, to 16, 24 or 32 bits

## Sound modules

For each: the sound itself, all its presets, and automation of every setting. Counts are from `shared/catalog.json`.

- [x] 3 · Audio from the keys: start, end, transpose, fades, three ways a key plays, original key (9 settings)
- [x] 3 · MIDI: the 129 instruments as stand-ins, and from a DLS sound bank; up to 16 instruments on one track
- [x] 3 · Waveform: eight shapes, unison, envelope (11 presets)
- [x] 3 · Subtractive: two oscillators, three kinds of filter, two envelopes, inner effects (34 presets)
- [x] 3 · Additive: two tones, morph, color, inner effects (20 presets)
- [x] 3 · Cables and modules in both synths: envelopes, LFOs, step sequencers, macro knobs, wheels as sources
- [x] 3 · Drum machine: five kits, patterns, rolls, swing, own samples, a drum's own bus
- [x] 3 · Pitch bend with its range, mod wheel, sustain pedal
- [x] 4 · Save an own preset of a sound
- [x] 5 · String Model: strings modeled by physics (33 presets)
- [x] 5 · Sampler: grand piano, lo-fi piano and Wurlitzer, from recordings that stay out of the repository and that the app downloads when asked to (17)

## Effects

For each: the sound, all its presets, and automation. The order is that of the plan.

- [x] 3 · EQ: bands on both sides, left, right, middle or sides, linear phase, ducking when another track plays (12 presets)
- [x] 3 · Compressor: five flavors, reacts to another track (12)
- [x] 3 · Gain Stage: gain, polarity, mono (11)
- [x] 3 · Reverb (8)
- [x] 3 · Advanced Reverb: movement, equalizer, width, duck, freeze (15)
- [x] 3 · Delay: echo, ping-pong, left and right, slapback, steps, in time with the song (18)
- [x] 3 · Saturation (15)
- [x] 3 · Graphic EQ (14)
- [x] 3 · Multiband: up and down, linear phase (25)
- [x] 3 · Distortion: nine voices, cabinets (28)
- [x] 3 · Phaser (11)
- [x] 3 · Flanger (11)
- [x] 3 · Chorus (11)
- [x] 3 · Rotary (12)
- [x] 3 · Ring Modulator (13)
- [x] 3 · Phase Control (14)
- [x] 3 · Width: four bands (22)
- [x] 3 · Maximizer (11)
- [x] 5 · Noise Gate: gate, expander and ducker
- [x] 5 · Envelope Filter: auto-wah, wah pedal, vowels (26)
- [x] 5 · De-Bleed: takes one microphone out of another, and learns how by itself
- [x] 3 · Any effect in any order on tracks, buses and the master; off keeps its delay, so nothing moves

## The window

- [x] 4 · Project name, clock with bar, beat and time, Load, master fader on its meter
- [x] 4 · Tracks above, Rack or Mixer below, with a handle between them
- [x] 5 · A small button that hides and shows the whole lower area
- [x] 5 · A tab for each effect, in the order of the sound: lamp, dragging, names that give way, all of them in a menu; "+" with the effects by kind; presets as a list
- [x] 5 · Interface size from 75 to 150%
- [x] 5 · Play, Arrange and Mix. Play has Drums so far, and Mix the Field
- [x] 4 · Light and dark
- [x] 4 · Knobs: drag, Shift for fine steps, double-click to put back, type a value
- [x] 4 · Right-click menus on tracks, blocks, notes, drums, effects and sends
- [x] 4 · Undo and Redo
- [x] 4 · All keyboard shortcuts of the guide, shown with the keys of the computer in use
- [x] 5 · The four demo songs in the Open window

## Projects and files

- [x] 4 · New project: empty, or starter tracks; name, tempo, signature
- [ ] 5 · New project written by Claude
- [x] 4 · Open, Save, Save as, Project options, Show in folder; ask before unsaved work is lost
- [x] 4 · Autosave, and recovery after a crash
- [x] 4 · Import WAV, MP3 and the rest by dropping or with Import; "Piano L" and "Piano R" as one track
- [x] 4 · Import MIDI files: notes, instruments, volume, pan, pedal, wheels, tempo and signature; each part a track, or all on one

## Tracks

- [x] 4 · Add, name, color (72), reorder, duplicate, copy between projects, delete with a question
- [x] 5 · Colors for buses too
- [x] 4 · Mute, solo, all mutes and solos off
- [x] 4 · Pan and volume on the track, level meter
- [x] 4 · Zoom in both directions, fit the song
- [x] 4 · Several tracks at once: consolidate, join as left and right, new bus, sends
- [x] 4 · Time signatures at any bar; tempo from 20 to 300
- [x] 4 · Metronome, snap, loop range with guides and an exact readout, count-in

## Blocks

- [x] 4 · Move, copy, trim, nudge, off the grid with Ctrl
- [x] 4 · Nine tools: pointer, pencil, eraser, scissors, glue, mute, fade, slip, marquee; a second tool on Ctrl
- [x] 4 · Split, join, duplicate, delete with or without closing the gap, trim to the playhead, select from here on
- [x] 4 · Gain, fades and their shapes, crossfades, Normalize, Reverse, loop this block
- [x] 5 · Gain lines: points and slopes on a block
- [x] 4 · Waveforms and notes drawn in the blocks

## Playing and recording notes

- [x] 4 · Computer keys and the mouse as a piano, with octave, velocity, sustain, bend and wheel
- [ ] 6 · MIDI keyboards, also when they are plugged in later; controllers 7 and 10 move volume and pan
- [x] 4 · Record notes with pedal and wheels into a new block, with or without count-in and metronome
- [x] 4 · Drag on the ruler to listen; Escape silences everything

## Piano roll

- [x] 4 · Add, move, stretch, copy, repeat and delete notes, with the mouse and the keys
- [x] 4 · Velocity, the keys at the side, zoom, several instruments on a track

## Automation

- [x] 5 · Lanes under tracks, buses and the master, and of the gain of audio blocks: draw, move, copy and delete points
- [x] 5 · Write automation: record any knob or point while the song plays, and the pedal and the wheels

## Mixer

- [x] 4 · A strip for each track, bus and the master: effects, sends, output, pan, fader, meter, highest level, mute, solo, mono, stereo, split
- [x] 4 · Buses and effects buses: make, use, remove; sends before or after the fader
- [x] 4 · Effects dragged from slot to slot and strip to strip
- [x] 5 · Strips dragged to another place, among tracks, buses or effects buses
- [x] 4 · Plain knobs for every setting of every effect and sound

## Pictures to edit in

- [x] 5 · EQ curve with bands to drag, spectrum, and the curve of another track
- [x] 5 · The Field view inside the EQ
- [x] 5 · Pictures with points for the multiband, Noise Gate, maximizer, graphic EQ and gain; pictures of the compressor, the simple reverb and saturation
- [x] 5 · Set gain, Set threshold, Set thresholds and Match level: listen for a few seconds, then set it
- [x] 5 · Pictures with points for the Advanced Reverb, delay, distortion, phaser, flanger, chorus, rotary, ring modulator, phase and width
- [x] 5 · The sound modules' panels: sample, shapes, envelopes, harmonics, scope
- [x] 5 · Patch bay with cables and modules
- [x] 5 · Drums in Play: the Play view, patterns by letter, steps and rolls, a foldable group with a row and a strip for every drum
- [x] 5 · Effects on single drums, and effects that listen to one; their automation plays, and is edited with part 4
- [ ] 5 · Stunts: eight tricks to hold in the Play view, kept as blocks
- [x] 5 · The Mix view with the Field: the mix by frequency, pan and loudness, with handles for pan and EQ
- [ ] 5 · Room and Clash in the Mix view
- [x] 5 · S beside a picked band, to hear it alone

## Freeze and load

- [x] 5 · Freeze, unfreeze, accept the freeze, with one snowflake that turns while it records
- [x] 5 · Load window: how much each track costs, dropouts and why they happened, and the way to the buffer size
- [ ] 5 · Background recordings of heavy tracks, with the half frosted snowflake: put off (2027-01-02). The engine has plenty of room on a computer from 2012, and tracks can be frozen by hand. To be looked at again if a real project comes near the limit

## Export

- [x] 4 · WAV at 16, 24 and 32 bits, and MP3 at 128 to 320 kbps; 44.1 or 48 kHz; the song or the loop
- [x] 4 · One mix, or a file for each bus and one for the rest; effects on or bypassed
- [x] 4 · Mastering levels: Open, Streaming, Loud, As mixed; loudness and true peak of the file

## Mastering

- [ ] 5 · Bounce as one file or up to six stems; what changed since, and bouncing only those stems
- [ ] 5 · A chain for the song and one for each stem, trims, mute and solo
- [ ] 5 · Versions A, B and C, each with its own Undo
- [ ] 5 · Before and After equally loud, a reference song
- [ ] 5 · Meters: loudness, true peak, range, spread, mono match, limiter, what a service will do
- [ ] 5 · Loudness goal on a slider from -18 to -8, set to goal, and Maximizer always last
- [ ] 5 · Chain presets: the eleven ready-made ones, own ones, as files
- [ ] 5 · Export the master

## Ask Claude

These need the way to reach Claude that is still to be decided.

- [ ] 5 · Songs and tracks as notes, saved as MIDI too
- [ ] 5 · Changes to the mix, each with its reason and a tick
- [ ] 5 · A mastering chain
- [ ] 5 · Stop, go on, and which account is used

## New in the desktop version

- [x] 1 · Test app: tone, recording to a file, delay, MIDI, folders, drawing speed (tried on a real Mac, except for the MIDI keyboard)
- [ ] 6 · Record from a microphone or line input: input for each track, arm, level, monitoring, several inputs at once
- [ ] 6 · Recordings move by the measured delay, so that they line up
- [ ] 7 · Installers for Mac, Windows and Linux, signed; projects open with a double-click; a notice about new versions
- [ ] 7 · The user guide for the desktop version

## After the port

Ideas that come up on the way. Nothing here holds up the port.

- Panels in windows of their own, for a second screen
- Tempo changes within a song
- Swing for notes
- Loops that follow the tempo
- Capture a few bars, and chop them into hits for the drum machine
- The sound of video files
- Host other companies' plug-ins (VST3 and Audio Units)
