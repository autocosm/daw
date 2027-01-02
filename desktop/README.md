# The desktop version

The Homemade DAW as an app of its own for Mac, Windows and Linux, in C++. It is being ported from the Chrome version, which stays at the top of this repository and goes on working while this one grows. Both open and save the same projects.

| Phase | What it brings | |
|---|---|---|
| 0 | The [list of every feature](docs/feature-checklist.md), and a recording of what the Chrome version sounds like | done |
| 1 | A test app: sound card, recording, delay, MIDI keyboard, folders, a big timeline | done, but no MIDI keyboard has been tried yet |
| 2 | The engine: projects with blocks of sound, played and rendered | done |
| 3 | All instruments and effects: they play from a project, the screens to change them come later | done |
| 4 | The first version to work in | done: the window, the Tracks view, playing, opening and saving; editing blocks; the piano roll; the Mixer and knobs for everything; export |
| 5 | The rest of the screens: effect pictures to drag, the Field, automation, Mastering, patch bay, Drums in Play, freeze, Ask Claude | in progress. Done: a tab for each effect, interface size, demo songs, bus colors, Noise Gate, gain lines on blocks, Envelope Filter and De-Bleed, pictures to drag for all effects, the instruments' panels with the patch bay, the Play view with the steps of the drums, the Mix view with the Field, freezing tracks, what each track costs, automation lanes and writing automation, String Model and Sampler. To come: Mastering, Stunts, Room and Clash, Ask Claude |
| 6 | Recording from inputs, MIDI keyboards and controllers | |
| 7 | Installers | |

The Chrome version has all the screens of phase 5 already, see the [comparison](../README.md). What each [sound module](../docs/sounds/README.md) and [effect](../docs/effects/README.md) does is the same in both.

## Build and run

It takes CMake 3.22, a C++20 compiler (Xcode 26, Visual Studio 2022 or GCC 13, or newer) and a connection for the first build, which downloads [JUCE](https://github.com/juce-framework/JUCE) 9.0.7, [JSON for Modern C++](https://github.com/nlohmann/json) and [LAME](https://lame.sourceforge.io/), which writes MP3s. The oldest macOS it runs on is 12.

```sh
cmake -S desktop -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The app's typeface, [Excon](https://www.fontshare.com/fonts/excon), is downloaded as well and built into the app, as its license allows. It must not lie in a repository. Without it, or with `-DDAW_FONT=OFF`, the app uses the computer's own.

On Linux, the packages that JUCE needs are listed in [the workflow](../.github/workflows/desktop.yml). `-DDAW_APP=OFF` leaves out the app, and needs only `libcurl4-openssl-dev` of them, for downloading the Sampler's recordings.

GitHub builds all three systems for every pull request that changes `desktop/` or `shared/`. The apps are at the bottom of the run's page, under Artifacts. They are not signed yet, so the first start needs a step more, see [Install](../README.md#desktop-app).

### The app

![The Mixer in the desktop app](../docs/images/desktop-app.png)

`Homemade DAW` opens the projects of the Chrome version, from their folders or as a zip, and saves them again. What it can't play yet, it lists when a project opens, and keeps it in the project. Its four demo songs are in `shared/demos`. It keeps what has not been saved in its own folder a second after each change, and goes on from there at the next start, also after a crash. That folder, with the settings, is called "Homemade DAW" and lies in `~/Library/Application Support`, `%APPDATA%` or `~/.config`.

![The steps of the drums in the Play view of the desktop app](../docs/images/desktop-drums.png)

![The String Model in the desktop app, with the string, its harmonics and its body to drag](../docs/images/desktop-strings.png)

`--check <folder>` has it go through some work by itself: it makes an example song, opens it, plays it if there is a sound card, uses every tool for blocks and notes, the Mixer, the tabs, every effect, every kind of sound and the steps of the drums, plays the four demo songs, brings files in, exports a mix and the buses, changes the song, undoes that, saves it and opens it again, and leaves pictures and a report in the folder. It touches nothing else. With `--size 1024x660` the window is that large, as on a small screen. `--drums` tries only the drums, and `--effects` stops after the pictures of the effects.

### The test app

`Homemade DAW Test` is what phase 1 was tried out with. It has six steps at the left. Each says at the end what it found out, and Results puts it all into one text to copy.

`--check <folder>` has the app try by itself what needs nobody: it makes an example song, plays it if there is a sound card, saves a copy, draws the timeline, and leaves pictures and a report in the folder. With `--wired` it also records and measures the delay, for a computer whose output is wired to its input.

### Rendering without a window

```sh
daw-render "My song" song.wav                 # a folder, or a zip of one
daw-render project.zip part.wav --from 30 --to 45.5 --rate 48000 --bits 24
daw-render --help
```

MIDI tracks play the instruments that come with macOS or Windows when there is one around them, or those of any DLS file: `--bank instruments.dls`. Without one they have the same made-up sounds as in Chrome. The Sampler plays the recordings in the folder after `--samples`. They are [not in this repository](../docs/development/sounds.md#the-sampler): `daw-render --get-recordings --samples <folder>` downloads them.

## Does it sound the same?

`shared/test-projects.js` makes up small projects, one for each thing that the engine does, among them instruments, effects, wheels and pedals, and projects of older versions. Chrome renders them with the Chrome version, and the tests compare every sample.

```sh
cd desktop/reference && npm install && npx playwright install chromium-headless-shell
node record.js            # everything, about 1 GB in desktop/reference/out
node record.js engine     # only the test projects

build/daw-tests edit      # editing, saving, undo and recovery
build/daw-tests engine    # needs no recordings
build/daw-tests network   # three recordings of the Sampler from where the app gets them
build/daw-tests reference # the test projects
build/daw-tests presets   # every preset of every instrument and effect, 460 or so
build/daw-tests songs     # opens, exports, edits and saves whole songs
node back.js              # then has Chrome open and export what was saved, and compares
```

`record.js` also renders every preset of every instrument and effect in `shared/catalog.json`, and a few made-up songs. The recordings are too big for the repository, but they come out the same each time. Make them again after a change to the sound of the Chrome version. The Sampler plays made-up recordings there. To compare with the real ones, and the four demo songs with them, give their folder to both: `node record.js songs --only=songs/sodium --samples=<folder> --out=<other folder>`, then `DAW_REFERENCE=<other folder> DAW_SAMPLES=<folder> DAW_ONLY=sodium daw-tests songs`. GitHub runs `edit`, `network`, `engine` and `reference` for every pull request, but not `presets` and `songs`: run those yourself after a change to an instrument or an effect. `DAW_ONLY=effects/delay` picks some of them by name.

How close it has to be: a millionth of full scale, which is what is left of rounding. Slopes of automation may be two millionths apart, since Chrome works them out with fewer digits. Where a sound has another sample rate than the song, the two convert it in different ways, and a difference of 0.4 % is allowed. A preset may be off by a thousandth of its own loudness (-60 dB). Most are below -100 dB. What is left is rounding that a bend or a loop of echoes makes larger.

### Where it differs on purpose

- **16-bit and 8-bit files.** Chrome makes the positive half of a wave louder by 1/32768 than the negative half. Here both are the same.
- **Automation at the end of an export.** Chrome leaves out a change that falls on the last moment.
- **The end of a sound.** When nothing goes into an effect any more, Chrome starts it anew: it cuts off what a bend still holds, and plays what is left of a stereo sound in mono in some places. Here everything rings out.
- **Two effects that react to each other's tracks.** One of them has to hear the other a little late. Here it is always the second in the order of the tracks.
- **Moving settings in an export.** Chrome sometimes begins a change up to 12 ms late. Here it is on time.
- **MP3 files.** The last 20 ms of some differ a little, since another decoder reads them. M4A files are read by the Mac or Windows itself, and on Linux by `ffmpeg`, which has to be installed there.
- **Exports.** The new files go to a folder that is chosen once, beside the projects at first, and nothing is written over: a second "Song.wav" is called "Song 2.wav". A file for each bus comes in a folder and not in a zip. MP3s are made by LAME from the sound as it is, without going through 16 bits.
- **Joined blocks.** The very first hit of a sound stays as sharp as it is when it is played. Chrome softens it a little when it writes the new file.
- **Wheels while the song plays.** The pitch bend and the mod wheel move what is played by hand. In Chrome they also move the notes that the track plays from the timeline at that moment.
- **Drums played by hand.** They all go into their track. A drum that has its own way out takes it only when it plays from the timeline.
- **The computer's keyboard as a piano.** The letters are those that are printed on the keys, wherever a keyboard has them. Chrome goes by the place of the keys.
- **The instruments of MIDI tracks.** The app begins with its own, as Chrome does without a file. The computer's can be chosen in the Sound view, for all projects.
- **Left and right.** Two tracks called "Chords, left" and "Chords, right" become "Chords". In Chrome the comma stays.

`daw-render --like-chrome` does the first two as Chrome does, and never takes the instruments of the Mac by itself. The tests use it.

## Where things are

| | |
|---|---|
| `engine/Project` | What is in a project, read from the same JSON as the Chrome version. What the engine does not know yet is kept as it is, and saved again |
| `engine/ProjectFile` | Folders and zips: opening them, saving them |
| `engine/Sounds` | Sound files. Short ones are kept in memory, long ones are read from the disk while they play |
| `engine/Route` | Who plays into whom, in which order, and how long each has to wait for the others |
| `engine/Graph` | One block of sound: blocks with fades, automation, strips, sends, buses, master |
| `engine/audio/` | The building blocks that browsers have for sound, such as filters, delays, compressors and oscillators, working out the same numbers |
| `engine/effects/`, `engine/instruments/` | Every effect and instrument, made of those blocks as in the Chrome version |
| `engine/Catalog` | Settings and presets, from `shared/catalog.json` |
| `engine/Notes` | Notes, pitch bend, mod wheel and pedal |
| `engine/Rack`, `engine/Kit` | The instrument and the effects of one strip; those of single drums |
| `engine/Show` | A song being performed: plans what the racks do, a tenth of a second at a time, ahead of the sound |
| `engine/Upgrade` | Turns effects of older projects into today's |
| `engine/Crew` | The processor cores that share the tracks |
| `engine/Player` | Playing live: play, stop, jump, loop |
| `engine/Hands`, `engine/Still` | Notes that are played by hand, and short stretches of the recordings while the playhead is dragged; the song as it stands at one moment, for both |
| `engine/Render`, `engine/Mp3Writer`, `engine/Loudness` | The same into a file, as fast as it goes; MP3s; how loud a mix is, and making it as loud as wanted |
| `engine/WindowsDecoder` | M4A files on Windows |
| `cli/` | `daw-render` |
| `edit/Song`, `edit/History` | A project as it is edited. A song is a value whose copies share what they have in common, so an undo step is simply a copy |
| `edit/Edits`, `edit/Blocks`, `edit/Meter` | What can be done to a song; what a block can have; bars and beats |
| `edit/Bench`, `edit/Steering` | The commands for chosen blocks and for what is inside of the marquee; pedal and wheels of a block |
| `edit/Roll`, `edit/Touch`, `edit/Take` | Editing the notes of a block; what is played by hand, wherever it comes from; recording it |
| `edit/Import`, `edit/MidiFile` | Sound and MIDI files that become tracks and blocks |
| `edit/Export` | A song as finished files: one mix, or one for each bus |
| `edit/Learn`, with `engine/effects/BleedLearn` | How De-Bleed learns from two tracks in the background |
| `edit/Freeze`, `edit/Load` | Recording what a track's notes sound like, and accepting that as audio; what the song asks of the computer, and why the sound dropped out |
| `edit/Moving`, `edit/Stretches`, `edit/Pen` | What can move through the song, and the points of its lanes; the rows that are drawn, with the pedal, the wheels and the gain of blocks; recording what somebody turns |
| `edit/Desk` | What the app has in hand: the open song, undo, what is chosen, its files and the player. It has no window, so that the tests can use it |
| `edit/Store`, `edit/Pool` | Saving, opening and keeping what is not saved; the sounds and their pictures, read in the background |
| `app/Shell`, `app/Commands` | The window: what lies where, and the keys; what the commands do, their menus, and files that are brought in |
| `app/Tracks`, `app/Ribbons`, `app/Sheets` | The Tracks view, the two ribbons at the top, the windows that ask something |
| `edit/Routes`, `edit/Fields` | Buses, sends and effect chains, and several tracks made into one; every setting of an effect or an instrument as something to turn or to choose |
| `app/Moves` | The automation lanes below the tracks |
| `app/Panel`, `app/PianoRoll`, `app/Keybed` | The panel below the tracks with its tabs; the piano roll in it; the keys, wheels and pedal at the foot |
| `app/Mixer`, `app/Routing` | The Mixer; what can be done to buses, sends and effects from anywhere, and its menus |
| `engine/Ears`, `edit/Placement` | The sound of every strip at once; where each sits by frequency, pan and loudness |
| `edit/Drums`, `edit/Kits` | Single drums, patterns and steps, all of it a view of a block of notes; the kits that somebody saves |
| `app/PlayView`, `app/Beat` | The Play view with the steps of the drums; which pattern is edited and how, and a drum's menu, for every place that shows drums |
| `app/MixView`, `app/Field` | The Mix view and its tabs; the Field, which is also in the EQ |
| `edit/Patching` | The cables, modules and step sequencers of the two synths: what can be plugged where, and what it does then |
| `app/Sound`, `app/Effects`, `app/Settings` | What a track sounds like and its effects, with plain knobs for all of it |
| `app/Picture`, `app/Pictures`, `app/PictureEq`, `app/PictureBands`, `app/PictureEnvelope`, `app/PictureBleed`, `app/PictureMotion`, `app/PictureSpace`, `app/PictureDistortion`, `app/PicturePhase`, `app/PictureWidth` | What the pictures of effects share (points to drag, the live spectrum, S); the pictures themselves |
| `app/Synths`, `app/PictureSound`, `app/PatchBay` | The panels of the two synths: graph, knobs, cables and modules; the pictures of a filter, envelopes, harmonics, steps, a sample and the scope |
| `app/Frozen`, `app/Load` | What a frozen track shows instead of its instruments and notes; the window under Load |
| `app/Exporting` | The window for exports |
| `app/Tools` | The nine tools, the handles of blocks, the marquee, the box for gain and fades |
| `app/Trial` | What `--check` does with every tool, with notes and in the Mixer, with a pretended mouse |
| `app/Controls`, `app/Carry`, `app/Theme` | Buttons, knobs and fields; dragging something to another place in a row; colors, type and icons |
| `app/Audio` | The sound card, inputs and MIDI, which the test app uses as well |
| `testapp/` | The test app |
| `tests/` | `daw-tests` |
| `reference/` | Has Chrome render what the tests compare with |
| `docs/` | The list of features |
| `../shared/` | What both versions use: test projects, small test sounds, the list of presets |

The engine knows nothing of windows, and the audio thread never waits for the disk, for a lock or for memory.

## Licenses

JUCE is used under its Starter license, which is free for anyone who earns less than the limit in [its terms](https://juce.com/get-juce/). JSON for Modern C++ is under the MIT license, and LAME, which is downloaded unchanged and built into the app, under the [LGPL](https://www.gnu.org/licenses/old-licenses/lgpl-2.0.html): whoever wants another version of it can put that into `cmake/lame.cmake` and build the app again. The building blocks in `engine/audio/` follow those of [Chromium](https://www.chromium.org/), whose license is in [`engine/audio/LICENSE.chromium`](engine/audio/LICENSE.chromium).
