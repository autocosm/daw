# Feature checklist

Everything the Chrome version can do, as of December 26, 2026 (project version 24, commit 7e99a3e), taken from the user guide and the
README. The port is done when every line is ticked. The number is the phase in which the line is due:

| | |
| --- | --- |
| 1 | test app |
| 2 | engine |
| 3 | instruments and effects |
| 4 | first version to work in |
| 5 | recording and gear |
| 6 | the rest of the screens |
| 7 | installers and release |

A line is ticked when it works in the desktop version and, where it changes the sound, matches the Chrome version. "Plays" means that the
engine plays it from a project. The screens to edit it come later, on lines of their own.

New ideas do not go into the port. They are collected under [After the port](#after-the-port).

## The engine

- [x] 2 · Open projects of versions 1 to 24, as folders and as zips, also with letters with accents in file names
- [x] 2 · Save a project with everything in it, also what this version does not know yet
- [x] 2 · Blocks: place, start in the file, length, gain, mute, fades in three shapes, crossfades, no click at a cut, no seam where a cut take goes on
- [x] 2 · Sounds made of other sounds: left and right files as one, and backward
- [x] 2 · WAV, MP3, FLAC, OGG and Opus files at any sample rate, beginning at the same sample as in Chrome
- [x] 2 · M4A files on a Mac, with its own decoder
- [ ] 4 · M4A files on Windows and Linux, which need a decoder to be added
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

- [ ] 3 · Audio from the keys: start, end, transpose, fades, three ways a key plays, original key (9 settings)
- [ ] 3 · MIDI: the 129 instruments as stand-ins, and from a DLS sound bank; up to 16 instruments on one track
- [ ] 3 · Waveform: eight shapes, unison, envelope (11 presets)
- [ ] 3 · Subtractive: two oscillators, three kinds of filter, two envelopes, inner effects (34 presets)
- [ ] 3 · Additive: two tones, morph, color, inner effects (20 presets)
- [ ] 3 · Cables and modules in both synths: envelopes, LFOs, step sequencers, macro knobs, wheels as sources
- [ ] 3 · Drum machine: five kits, patterns, rolls, swing, own samples, a drum's own bus
- [ ] 3 · Pitch bend with its range, mod wheel, sustain pedal
- [ ] 4 · Save an own preset of a sound

## Effects

For each: the sound, all its presets, and automation. The order is that of the plan.

- [ ] 3 · EQ: bands on both sides, left, right, middle or sides, linear phase, ducking when another track plays (12 presets)
- [ ] 3 · Compressor: five flavors, reacts to another track (12)
- [ ] 3 · Gain Stage: gain, polarity, mono (11)
- [ ] 3 · Reverb (8)
- [ ] 3 · Advanced Reverb: movement, equalizer, width, duck, freeze (15)
- [ ] 3 · Delay: echo, ping-pong, left and right, slapback, steps, in time with the song (18)
- [ ] 3 · Saturation (15)
- [ ] 3 · Graphic EQ (14)
- [ ] 3 · Multiband: up and down, linear phase (25)
- [ ] 3 · Distortion: nine voices, cabinets (28)
- [ ] 3 · Phaser (11)
- [ ] 3 · Flanger (11)
- [ ] 3 · Chorus (11)
- [ ] 3 · Rotary (12)
- [ ] 3 · Ring Modulator (13)
- [ ] 3 · Phase Control (14)
- [ ] 3 · Width: four bands (22)
- [ ] 3 · Maximizer (11)
- [ ] 3 · Any effect in any order on tracks, buses and the master; off keeps its delay, so nothing moves

## The window

- [ ] 4 · Project name, clock with bar, beat and time, Load, master fader on its meter
- [ ] 4 · Tracks above, Details or Mixer below, with a handle between them
- [ ] 4 · Light and dark
- [ ] 4 · Knobs: drag, Shift for fine steps, double-click to put back, type a value
- [ ] 4 · Right-click menus on tracks, blocks, notes, drums, effects and sends
- [ ] 4 · Undo and Redo
- [ ] 4 · All keyboard shortcuts of the guide, shown with the keys of the computer in use
- [ ] 4 · An example song to load

## Projects and files

- [ ] 4 · New project: empty, or starter tracks; name, tempo, signature
- [ ] 6 · New project written by Claude
- [ ] 4 · Open, Save, Save as, Project options, Show in folder; ask before unsaved work is lost
- [ ] 4 · Autosave, and recovery after a crash
- [ ] 4 · Import WAV, MP3 and the rest by dropping or with Import; "Piano L" and "Piano R" as one track
- [ ] 4 · Import MIDI files: notes, instruments, volume, pan, pedal, wheels, tempo and signature; each part a track, or all on one

## Tracks

- [ ] 4 · Add, name, color (72), reorder, duplicate, copy between projects, delete with a question
- [ ] 4 · Mute, solo, all mutes and solos off
- [ ] 4 · Pan and volume on the track, level meter, lamp for effects
- [ ] 4 · Zoom in both directions, fit the song
- [ ] 4 · Several tracks at once: consolidate, join as left and right, new bus, sends
- [ ] 4 · Time signatures at any bar; tempo from 20 to 300
- [ ] 4 · Metronome, snap, loop range with guides and an exact readout, count-in

## Blocks

- [ ] 4 · Move, copy, trim, nudge, off the grid with Ctrl
- [ ] 4 · Nine tools: pointer, pencil, eraser, scissors, glue, mute, fade, slip, marquee; a second tool on Ctrl
- [ ] 4 · Split, join, duplicate, delete with or without closing the gap, trim to the playhead, select from here on
- [ ] 4 · Gain, fades and their shapes, crossfades, Normalize, Reverse, loop this block
- [ ] 4 · Waveforms and notes drawn in the blocks

## Playing and recording notes

- [ ] 4 · Computer keys and the mouse as a piano, with octave, velocity, sustain, bend and wheel
- [ ] 5 · MIDI keyboards, also when they are plugged in later; controllers 7 and 10 move volume and pan
- [ ] 4 · Record notes with pedal and wheels into a new block, with or without count-in and metronome
- [ ] 4 · Drag on the ruler to listen; Escape silences everything

## Piano roll

- [ ] 4 · Add, move, stretch, copy, repeat and delete notes, with the mouse and the keys
- [ ] 4 · Velocity, the keys at the side, zoom, several instruments on a track

## Automation

- [ ] 6 · Lanes under tracks, buses and the master: draw, move, copy and delete points
- [ ] 6 · Write automation: record any knob or point while the song plays

## Mixer

- [ ] 4 · A strip for each track, bus and the master: effects, sends, output, pan, fader, meter, highest level, mute, solo, mono, stereo, split
- [ ] 4 · Buses and effects buses: make, use, remove; sends before or after the fader
- [ ] 4 · Effects dragged from slot to slot and strip to strip
- [ ] 4 · Plain knobs for every setting of every effect and sound

## Pictures to edit in

- [ ] 6 · EQ curve with bands to drag, spectrum, the curve of another track, and the Field view inside it
- [ ] 6 · Pictures with points for the compressor, multiband, reverbs, delay, saturation, distortion, phaser, flanger, chorus, rotary, ring modulator, phase, width, maximizer, graphic EQ and gain
- [ ] 6 · The sound modules' panels: sample, shapes, envelopes, harmonics, scope
- [ ] 6 · Patch bay with cables and modules
- [ ] 6 · Drum grid with patterns and rolls
- [ ] 6 · The Field: the mix by frequency, pan and loudness, with handles for pan and EQ

## Freeze and load

- [ ] 6 · Freeze, unfreeze, accept the freeze
- [ ] 6 · Load window: how much each track costs, dropouts, buffer size
- [ ] 6 · Background recordings of heavy tracks, if the engine still needs them

## Export

- [ ] 4 · WAV at 16, 24 and 32 bits, and MP3 at 128 to 320 kbps; 44.1 or 48 kHz; the song or the loop
- [ ] 4 · One mix, or a file for each bus and one for the rest; effects on or bypassed
- [ ] 4 · Mastering levels: Open, Streaming, Loud, As mixed; loudness and true peak of the file

## Mastering

- [ ] 6 · Bounce as one file or up to six stems; what changed since, and bouncing only those stems
- [ ] 6 · A chain for the song and one for each stem, trims, mute and solo
- [ ] 6 · Versions A, B and C, each with its own Undo
- [ ] 6 · Before and After equally loud, a reference song
- [ ] 6 · Meters: loudness, true peak, range, spread, mono match, limiter, what a service will do
- [ ] 6 · Set to goal, and Maximizer always last
- [ ] 6 · Chain presets: the eleven ready-made ones, own ones, as files
- [ ] 6 · Export the master

## Ask Claude

These need the way to reach Claude that is still to be decided.

- [ ] 6 · Songs and tracks as notes, saved as MIDI too
- [ ] 6 · Changes to the mix, each with its reason and a tick
- [ ] 6 · A mastering chain
- [ ] 6 · Stop, go on, and which account is used

## The Stage

- [ ] 6 · Lanes for lights, sign, pages and MIDI, with their cues and the list of them
- [ ] 6 · The picture of the stage, lights with their DMX channels, the set list
- [ ] 6 · Second screen for the sign and the set list
- [ ] 5 · MIDI out, MIDI Show Control, DMX by USB, and lights over the network
- [ ] 6 · Cues as a MIDI file

## New in the desktop version

- [x] 1 · Test app: tone, recording to a file, delay, MIDI, folders, drawing speed (built and tested automatically; the owner's own computer is still to come)
- [ ] 5 · Record from a microphone or line input: input for each track, arm, level, monitoring, several inputs at once
- [ ] 5 · Recordings move by the measured delay, so that they line up
- [ ] 7 · Installers for Mac, Windows and Linux, signed; projects open with a double-click; a notice about new versions
- [ ] 7 · The user guide for the desktop version

## After the port

Ideas that come up on the way. Nothing here holds up the port.

- Host other companies' plug-ins (VST3 and Audio Units)
