# The desktop version

The Homemade DAW as an app of its own for Mac, Windows and Linux, in C++. It is being ported from the Chrome version, which stays at the top of this repository and goes on working while this one grows. Both open and save the same projects.

| Phase | What it brings | |
|---|---|---|
| 0 | The [list of every feature](docs/feature-checklist.md), and a recording of what the Chrome version sounds like | done |
| 1 | A test app: sound card, recording, delay, MIDI keyboard, folders, a big timeline | to be tried on a real computer |
| 2 | The engine: projects with blocks of sound, played and rendered | done |
| 3 | Instruments and effects | |
| 4 to 7 | The screens, recording and gear, installers | |

## Build and run

It takes CMake 3.22, a C++20 compiler (Xcode 26, Visual Studio 2022 or GCC 13, or newer) and a connection for the first build, which downloads [JUCE](https://github.com/juce-framework/JUCE) 9.0.7 and [JSON for Modern C++](https://github.com/nlohmann/json). The oldest macOS it runs on is 12.

```sh
cmake -S desktop -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

On Linux, the packages that JUCE needs are listed in [the workflow](../.github/workflows/desktop.yml). `-DDAW_APP=OFF` leaves out the app, and needs none of them.

GitHub builds all three systems for every pull request that changes `desktop/` or `shared/`. The apps are at the bottom of the run's page, under Artifacts. They are not signed yet, so a Mac asks for a right-click and Open the first time, and Windows for "More info" and "Run anyway".

### The test app

`Homemade DAW Test` has six steps at the left. Each says at the end what it found out, and Results puts it all into one text to copy.

`--check <folder>` has the app try by itself what needs nobody: it makes an example song, plays it if there is a sound card, saves a copy, draws the timeline, and leaves pictures and a report in the folder. With `--wired` it also records and measures the delay, for a computer whose output is wired to its input.

### Rendering without a window

```sh
daw-render "My song" song.wav                 # a folder, or a zip of one
daw-render project.zip part.wav --from 30 --to 45.5 --rate 48000 --bits 24
daw-render --help
```

It says which tracks and effects it cannot play yet, and leaves them out.

## Does it sound the same?

`shared/test-projects.js` makes up 19 small projects, one for each thing that the engine does. Chrome renders them with the Chrome version, and the tests compare every sample.

```sh
cd desktop/reference && npm install && npx playwright install chromium-headless-shell
node record.js            # everything, about 1 GB in desktop/reference/out
node record.js engine     # only the test projects, which is all that phase 2 needs

build/daw-tests           # all the tests; `daw-tests engine` needs no recordings
```

`record.js` also renders every preset of every instrument and effect in `shared/catalog.json`, and three made-up songs. Phase 3 is measured against those. The recordings are too big for the repository, but they come out the same each time.

How close it has to be: a millionth of full scale, which is what is left of rounding. Slopes of automation may be two millionths apart, since Chrome works them out with fewer digits. Where a sound has another sample rate than the song, the two convert it in different ways, and a difference of 0.4 % is allowed.

### Where it differs on purpose

- **16-bit and 8-bit files.** Chrome makes the positive half of a wave louder by 1/32768 than the negative half. Here both are the same.
- **Automation at the end of an export.** Chrome leaves out a change that falls on the last moment.
- **The end of a stereo sound on a track that is held back** to line up with a slow effect elsewhere. In Chrome, its last fraction of a second turns mono.
- **MP3 files.** The last 20 ms of some differ a little, since another decoder reads them. M4A files open on a Mac and on Windows, where the system can read them, and not on Linux.

`daw-render --like-chrome` does the first two as Chrome does. The tests use it.

## Where things are

| | |
|---|---|
| `engine/Project` | What is in a project, read from the same JSON as the Chrome version. What the engine does not know yet is kept as it is, and saved again |
| `engine/ProjectFile` | Folders and zips: opening them, saving them |
| `engine/Sounds` | Sound files. Short ones are kept in memory, long ones are read from the disk while they play |
| `engine/Route` | Who plays into whom, in which order, and how long each has to wait for the others |
| `engine/Graph` | One block of sound: blocks with fades, automation, strips, sends, buses, master |
| `engine/Crew` | The processor cores that share the tracks |
| `engine/Player` | Playing live: play, stop, jump, loop |
| `engine/Render` | The same into a file, as fast as it goes |
| `cli/` | `daw-render` |
| `app/` | The test app |
| `tests/` | `daw-tests` |
| `reference/` | Has Chrome render what the tests compare with |
| `docs/` | The list of features |
| `../shared/` | What both versions use: test projects, small test sounds, the list of presets |

The engine knows nothing of windows, and the audio thread never waits for the disk, for a lock or for memory.

## Licenses

JUCE is used under its Starter license, which is free for anyone who earns less than the limit in [its terms](https://juce.com/get-juce/). JSON for Modern C++ is under the MIT license.
