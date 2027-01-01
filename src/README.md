# The Chrome version

The complete DAW, in plain JavaScript with no build step. `../index.html` opens in Chrome as it is, and the same files are the app that installs from Claude. To install and start it, see the [main README](../README.md#install).

How each part works is explained in the [developer notes](../docs/README.md#for-developers). What it does for a musician is in the [user guide](../docs/daw-user-guide.pdf), [Sound modules](../docs/sounds/README.md) and [Effects](../docs/effects/README.md).

## Where things are

Paths are from the top of the repository.

- `src/core.js`: the source contract, channels, buses and the engine
- `src/audio.js`, `src/midi.js`, `src/waveform.js`, `src/synth.js`, `src/additive.js`: the sound sources. `synth` is called Subtractive on screen
- `src/string-core.js`, `src/strings.js`: the String Model (type `strings`): the string itself, and its settings, presets, bodies and notes; `src/strings-view.js`: its pictures
- `src/sampler.js`: the Sampler (type `sampler`): fetches recordings, its settings, presets and notes; `src/sampler-library.js`: what recordings there are, made by `docs/tools/samples.py`; `src/sampler-view.js`: its pictures
- `src/voice.js`: what every sounding note has (`DAW.Note`), and the oscillator note shared by Waveform, Subtractive and the MIDI stand-in sounds
- `src/routing.js`: cables and source modules (step sequencer, macro knob) inside the synths; `src/synth-view.js`: their graphs, patch bay and modules
- `src/dls.js`: reads and plays the Mac's General MIDI sound bank
- `src/gm.js`: General MIDI names and stand-in sounds
- `src/effects.js`: the effect contract, level detection and the EQ's sound; `src/eq-view.js`: the EQ's editor
- `src/compressor.js`, `src/reverb.js`, `src/saturation.js`: the other effects; `src/fx-views.js`: their editors
- `src/multiband.js`, `src/multiband-view.js`: the multiband compressor and its picture
- `src/gate.js`, `src/gate-view.js`: the Noise Gate and its picture
- `src/envelope.js`, `src/envelope-view.js`: the Envelope Filter (auto-wah, wah pedal, vowels) and its picture
- `src/debleed.js`, `src/debleed-view.js`: De-Bleed, which takes another microphone out of a track, and its picture; `src/debleed-learn.js`: how it learns the way between the two; `src/debleed-core.js`: its second step, as sound code beside the page's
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
- `src/rest.js`: puts to sleep what nobody hears, see [Heavy projects](../docs/development/performance.md#heavy-projects)
- `src/load.js`: measures what effects and instruments cost on this computer, and notices dropouts; `src/load-view.js`, `load.css`: the Load meter and its window
- `src/prints.js`: plays tracks nobody is working on from background recordings when a project is too heavy
- `src/midifile.js`: reads .mid files: notes, instruments, volume, pan, pitch bend, sustain pedal and modulation wheel
- `src/project-track.js`: the project track above the channels, with the time signature changes and the window that edits them
- `src/theme.js`, `theme.css`: light and dark; `src/zoom.js`, `zoom.css`: the size of the interface, see [Interface size](../docs/development/interface.md#interface-size)
- `src/timeline.js`: the rows, ruler, playhead, and selecting, moving and trimming blocks
- `src/tools.js`, `tools.css`: the tools for blocks, the marquee, and the commands on blocks; `src/blocks.js`: what those edits do to a project, and fades, gain and mute
- `src/piano-roll.js`: shows and edits the notes of one block
- `src/placement.js`: measures where each channel sits, by frequency, pan and loudness; `src/visualizer.js` and `visualizer.css` draw it and edit it
- `src/mix-view.js`, `mix.css`: the Mix view and what a module of it is; `src/clash.js`, `src/clash-view.js`: Clash; `src/room.js`, `src/room-view.js`: the Room effect and its floor plan (see [The Mix view](../docs/development/the-field.md))
- `src/mixer.js` and `mixer.css`: the Mixer, a console that takes the place of the bottom panel
- `src/drums.js`, `src/drum-view.js`, `src/play-drums.js`, `drums.css`: groups of drums, their steps, and the Drums module of the Play view
- `src/freeze.js`: records a channel's notes and plays the recording in their place
- `src/export.js`: renders the mix or each bus and writes WAV and MP3; the Export window
- `src/mastering.js`: bounces the mix to one file or a few stems and plays it through a mastering chain on an engine of its own; `src/mastering-view.js` and `mastering.css` are the page (see [Mastering](../docs/development/export-and-mastering.md#mastering))
- `src/master-meters.js`: the meters beside the chain; `src/master-export.js`: writes the master as WAV or MP3; `src/ear.js`: loudness of what is heard now
- `src/limiter.js`: the look-ahead limiter, for live sound and for files; `src/maximizer.js`, `src/maximizer-view.js`: the effect around it (see [Maximizer](../docs/development/effects.md#maximizer))
- `src/marks.js`: a small fingerprint of the mix, to tell what changed since a bounce; `src/reference.js`: the reference song; `src/master-writer.js`: Claude's suggestions for a master (see [Mastering](../docs/development/export-and-mastering.md#mastering))
- `src/width.js`, `src/width-view.js`: the Width effect and its picture
- `src/chain-presets.js`, `src/chain-presets-view.js`: presets for the whole mastering chain
- `src/loudness.js`: measures loudness (LUFS) and true peak, and brings a mix to a mastering level
- `src/goal.js`: the loudness goal, its ranges, its slider and its button; styles in `goal.css`
- `src/colors.js`: the track colors; `src/menu.js`: right-click menus; `src/clipboard.js`: copies of tracks and blocks
- The font is Excon by Indian Type Foundry, loaded from the Fontshare API by a link in `index.html` (`excon@1` is the variable font, every weight in one file). Its license does not allow the font file in a public repository, so don't add it. Offline the app uses Helvetica Neue or Arial. Canvases use `DAW.FONT`
- `src/desktop.js`: what only the installed app can do (icon, window, reading the Mac's instruments), and saving files
- `vendor/lamejs.js`: the MP3 encoder, @breezystack/lamejs 1.2.7 (LGPL, see the license beside it), unchanged
- `src/project-file.js`: writes and reads a project as a folder or a zip; `src/project-view.js`, `project.css`: the project's name and menu in the header, and the windows to name, save and open
- `src/songwriter.js`: asks Claude for music, reads the answer, writes .mid; `src/song-view.js`, `songs.css`: its windows and notice
- `src/mix-writer.js`: measures the mix for Claude and turns the answer into changes; `src/account.js`: the Claude account in use
- `src/play-view.js`, `play.css`: the Play view and what a module of it is
- `src/stunts.js`, `src/stunt-play.js`, `src/stunts-view.js`, `src/stunt-lane.js`, `stunts.css`: tricks played over the song, see [Stunts](../docs/development/stunts.md)
- `src/cues.js`, `src/cue-lane.js`, `src/cue-play.js`, `src/stage-view.js`, `src/display.js`, `cues.css`: messages to stage lights, signs, set lists and MIDI gear
- `src/demos.js`, `src/demo-songs.js`: the demo songs in the Open window, and the shorthand they are written in, see [Projects on disk](../docs/development/projects.md#demo-songs)
- `src/controls.js`, `src/app.js`, `styles.css`: the rest of the interface

## Using it from other DAW code

```js
const {project, transport} = DAW;
const channel = project.addChannel('synth', 'Lead');   // 'audio', 'midi', 'waveform', 'synth', 'additive', 'strings', 'sampler' or 'drums'
channel.source.set('cutoff', 1200);
channel.setStrip({volume: -6, stereo: false, pan: .3}); // decibels; -1 is left, 1 is right
channel.setStrip({stereo: true, left: -1, right: .5}); // a stereo channel places each side
channel.send({type: 'noteon', note: 60, velocity: 100});
channel.send({type: 'noteoff', note: 60});
project.edit(() => project.removeClip(id));            // edit() makes a change undoable
const eq = channel.effects[0];                          // every new channel starts with a flat EQ
eq.setBand(2, {freq: 300, gain: -3, q: 1.2, on: true}); // node 1, see EQ bands in docs/development/effects.md
project.loop = {start: 0, end: 8, on: true};            // seconds
transport.start();                                      // as the Play button: count-in, loop start
transport.play();                                       // at once, from where the playhead is
const mix = await DAW.renderMix(project, {rate: 44100, volume: .8}); // {left, right, rate, peak, missing}
const wav = DAW.writeWav(mix, 24), mp3 = await DAW.writeMp3(mix, 320); // bytes
```

