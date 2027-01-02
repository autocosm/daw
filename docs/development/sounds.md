# How the sound modules work

Developer notes. The map of the code is in [`src/`](../../src/README.md), and what each module does for a musician is in [Sound modules](../sounds/README.md).

## The drum machine

A sound source (`drums`) of up to 16 drums. Each drum is plain data (see the top of src/drums.js) with a `kind`: `bank` plays a key or an
instrument of the General MIDI bank, `synth` a full synth patch with an extra fall in pitch, `file` a sound from the project's pool. Behind each is an ordinary
`midi`, `synth` or `audio` source, so whatever those learn, drums learn too. A drum cuts off its own last hit and the others in its `group`.

A pattern is a notes clip: every drum answers to one MIDI `note`. The grid (`DAW.DrumView`) shows a stretch of the song and edits one block at a time,
so the piano roll, recording, Freeze and export need nothing special. Swing is written into the note times, and undone with them. Edits on the grid do not restart
playback (`drums` in src/app.js), since the transport reads notes as they come up.

A drum plays in the machine, and so through the track's effects, pan and volume, or by itself into a bus (`pad.out`, the bus's id). It can also
send to effects buses (`pad.sends`, like a strip's: `{to, level, pre}`). After changing either, call `source.reroute()`.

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
Rolls come from the `A click makes` choice above the grid, which paints them, from a step's right-click menu, or from the keys 1, 2, 3, 4, 6 and 8 on a step.
In what Claude writes for a drum machine, such a number in place of an x does the same.

Built-in kits are in src/drums.js, with a volume and a pan for each drum and settings of their own for the synth sounds. Pans are as seen from the
audience, like those of General MIDI banks. A project keeps its drums, not the name of a kit, so changing a kit changes no project. Saved kits are in
src/kits.js: `DAW.kits` keeps what `DrumSource.SOUNDS` lists of every drum, and copies of the sound files, in this browser.

### Drums as tracks

A group is still one channel with the source `drums`, so files from before are read and written as they were. What is new sits on top:

- Every drum has a `DrumStrip` (src/core.js), a `Chain` like a track's, in `source.strips` and `channel.kit`. Its id is `<channel>/<drum>`; `engine.strip(id)` and
  `project.strip(id)` find it. `engine.drums` lists them all. `engine.strips` and `engine.channels` do not have them, so code that goes over tracks is not surprised.
- Its volume, pan, mute, solo, output and sends are the drum's data as before. Its effects are saved as `pad.effects`, only when there are any, and its color as `pad.color`
  when somebody chose one (`DAW.drumColor` gives the others: the light row, one hue after the other, from the hue of the group on; `pad.hue` keeps it when
  drums are put in another order, see [The order of tracks](tracks-and-blocks.md)).
- A drum without effects is wired as it always was. Drums whose effects take time are waited for by the rest of the group (`node.wait`).
- Soloing a drum solos the group as well. A muted drum that an effect listens to goes on playing silently (`eared`, `shut`).
- Lanes of its effects are called `snd.drums.<drum>.fx.<effect>.<setting>`, and belong to the channel.
- `channel.unfolded`: whether the drums have rows and strips to see. It is saved, and no undo step.
- The desktop app does the same: `desktop/engine/Kit`, `desktop/edit/Drums`.

The steps are `DAW.DrumView`, one for the app (`DAW.drums`). The Drums module of Play (src/play-drums.js) shows them with `heads` for the drums' names, and the
Sound panel shows its `panel`. Blocks with the same notes and length are one pattern: `patterns` gives each a letter, and `edit` writes a change to all of them
unless `alone` is set. The steps show a stretch of the song, not one block: `layout` picks 8, 4, 2 or 1 bars by the width and says for every column which
block and which step of it that is, and `grab` makes the block of a pressed step the one to edit (`view.clip`). `chase` is Follow, `rest` holds it for a while. A group without blocks shows a draft, which `land` puts into the song with the first hit.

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

## The String Model

Type `strings`. `src/string-core.js` is the string, `src/strings.js` everything around it, `src/strings-view.js` the pictures.

- A note is one AudioWorklet node (`daw-string`) with up to four strings, each two delay lines that meet where the string is played: one to the nut, one to the
  bridge. That is what lets a bow, a hammer or a finger act on a string that already moves, which one Karplus-Strong loop can't do.
- In each loop: a one-pole filter that is solved from Ring and Damping, so that the decay times are the asked ones; four all-pass filters for stiffness; a read
  between two samples with a curve through six points; and for the sitar a short lattice that takes nothing away, driven by the string's own swing.
  The delays of all of these are taken off the loop's length, which keeps it in tune.
- The bow is the usual friction curve. Hammers are a mass on a nonlinear felt. The magnet pushes along with the string's own speed and lets up at its goal.
- Bodies and the strings that ring along are the same for all notes, so each is worked out once as an impulse response (`BODIES`, `TUNINGS`) and convolved.
- The code gets into the audio thread as `limiter.js` does it: from its file, or from a blob. Where neither is let in, `DAW.strings.buffer` works out each
  note beforehand, and knobs wait for the next note. A render has to `await DAW.strings.load(ctx)` first; export.js does.
- Whatever is by chance comes from `DAW.chance`, so exports, frozen tracks and background recordings repeat.
- A setting that should move while a note sounds must be in `LIVE` (strings.js) and in `PARAMS` (string-core.js). A setting of one instrument is listed in `own`.

- The desktop app has the string in `desktop/engine/instruments/StringModel`, the rest in `Strings.cpp`, and the pictures in `desktop/app/PictureStrings.cpp`.

Checked by rendering: plucked and struck notes from 28 to 100 are within 0.1 cents of their pitch, and decay times are as asked. Bowed ones are within
about 9 cents, magnets within 13 on the lowest notes and 5 above. The same export twice differs by less than -130 dB. Presets were brought to alike loudness by measuring, not by ear.

## The Sampler

Type `sampler`. `src/sampler.js` is the sound, `src/sampler-library.js` lists the recordings, `src/sampler-view.js` draws the pictures.

- **The recordings are not in this repository.** They come from [Open Samples](https://github.com/pumodi/open-samples) by Jeffrey Brice and others, free to use in
  music and not to be sold as samples or in a sampler. Its license lets the library be passed on "as is", which cut, looped and converted files are not. `docs/tools/samples.py` makes `samples/` and `src/sampler-library.js` from a clone of it, in about 10 seconds.
  Without `samples/` the module says that its sounds could not be loaded, and everything else works.
- The script cuts the silence before a sound, evens out loudness over the keys, corrects the pitch (not the grand's, whose stretched tuning is meant), and brings single keys that the
  microphones heard far to one side most of the way to the middle. A recording that stops while it still rings gets a loop, picked for how alike its ends are and how even its level is.
  The loop has no fading in it. `fall` in the library says how many decibels a second the note has to take away, which `SampleNote.fade` does and Endless holds against.
- MP3 with a variable bit rate: at a constant 160 kbit/s, low notes had an error of -26 dB, enough for a tick in a loop. With `-q:a 2` it is -46 dB in less space. FLAC would be better still, but
  the place the DAW is published in does not serve it.
- An instrument is fetched when a track with notes needs it, or when somebody looks at or plays the track. The middle layer comes first. The files are kept in the browser (`DAW.files`, `sampler-<id>-<rev>/…`), so
  the next visit fetches nothing. Decoded, the grand takes 83 MB of memory, about as much as four minutes of stereo sound. All tracks and exports share it.
- A render has to `await DAW.sampler.load(...)` first; export.js does. It fails, with a sentence that can be shown, when the sounds can't be had: better no file than a silent track.
- `zone(note, layer)` rather takes another layer than a key more than five semitones further away. The Wurlitzer's layers were not recorded on the same keys.
- Tremolo and stereo width are the same for all notes (`Desk`). The tremolo's place follows from the song's, and its rate can't be automated (`fixed`), so that parts recorded at different times join.
- To add an instrument: a function that lists its files as (path, key, layer) and a line in `SETS` in the script, a run of it, and presets in sampler.js.

- The desktop app gets the recordings by itself when somebody presses "Get the recordings" (`desktop/edit/Fetch`): from the original repository, so that nobody passes on changed files. `shared/originals.json` names the files, their sizes and sums, at one commit that never
  changes. `desktop/engine/instruments/Originals` does what `samples.py` does with them, apart from looking for the loops, which are in the library already, and keeps them as FLAC. All 149 come out the same as from the script, to the last of 24 bits. After a change to the
  recordings run `samples.py` and then `desktop/tools/originals.py`, both with the same clone. `daw-render --get-recordings --samples <folder>` gets them without a window.
- It reads them from a folder on the computer (`desktop/engine/instruments/Recordings`, chosen in `desktop/app/PictureSampler.cpp`): `Music/Homemade DAW/Samples` or the folder that was picked, as FLAC or the MP3s of the Chrome version. Rendering and freezing read them
  first, and freezing stops with a sentence if they are not there. `daw-render` takes the folder with `--samples`. The tests make recordings of their own, so they need none of the real ones.

Checked by rendering: Wurlitzer and lo-fi piano are within 1 cent of their pitch, the grand is as it was recorded (-5 cents at the bottom to +12 at C7). Loops keep their level within 3 dB. The same export twice differs by less than -140 dB,
and a frozen track is the same as a live one. Presets were brought to alike loudness by measuring, not by ear.

## The computer's own instruments

The MIDI module plays the bank of General MIDI instruments that comes with the computer: `gs_instruments.dls` on macOS, `gm.dls` on Windows (not tried yet).
Other systems have none, so there the person can choose any DLS bank. On a Mac the installed app reads it after one permission prompt, and keeps a copy
with the app's saved data.
