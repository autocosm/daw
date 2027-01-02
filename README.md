# Homemade DAW

A digital audio workstation built from scratch, with Claude, to finish mixing and mastering an album. Everything you hear is homegrown: the synths, the drum machine, the EQ, the compressors, the reverbs and the limiter.

![The Arrange view with a demo song](docs/images/window.png)

There are two versions, and they open and save the same projects.

| | [Chrome version](src/README.md) | [Desktop app](desktop/README.md) |
| --- | --- | --- |
| **What it is** | The complete DAW, in the browser | The same DAW in C++, for macOS, Windows and Linux |
| **Arranging, piano roll, Mixer, export** | Yes | Yes |
| **[8 sound modules](docs/sounds/README.md), [21 effects](docs/effects/README.md)** | Yes, with pictures to drag | They all play but the String Model, the Sampler, the Envelope Filter and De-Bleed. With pictures to drag |
| **Patch bay with cables and step sequencers** | Yes | Yes |
| **[Mix view](docs/mix/README.md) with the Field** | Yes | Yes |
| **[Drums](docs/sounds/drums.md) in the Play view: patterns, steps, and every drum a track of its own** | Yes | Yes |
| **[Room](docs/mix/room.md) and Clash in the Mix view, [Stunts](docs/play/stunts.md) in the Play view** | Yes | Not yet |
| **Automation lanes, and writing automation while the song plays** | Yes | Yes |
| **Freeze tracks, see what each track costs** | Yes | Yes |
| **[Mastering view](docs/mastering.md), Ask Claude** | Yes | Not yet |
| **Recording from a microphone or line input** | No | Planned |

Use the Chrome version if you want everything. What the desktop app can't play or edit yet, it keeps in the project.

![The Field, a picture of the mix by frequency, pan and loudness, in the Chrome version](docs/images/field.png)

## Install

### Chrome version

There is nothing to build.

1. Click **Code > Download ZIP** at the top of this page and unpack it, or run `git clone https://github.com/autocosm/daw.git`.
2. Open `index.html` in Chrome.
3. Click **Open a demo song…**, choose one of the four, and press the space bar. They are always in the Open window too.

To install it as an app with a window of its own, serve the folder and open it from there:

```sh
cd daw
python3 -m http.server 8000
```

Open <http://localhost:8000> in Chrome, then choose **Cast, save and share > Install page as app** from Chrome's menu. The server has to be running when you open the app.

- Your work is kept in the browser, separately for each address. A project from the opened file does not show up at `localhost`, so save it to a zip and open that.
- **Ask Claude** only works when the DAW runs inside Claude, as an artifact.
- Other browsers than Chrome have not been tested.

### Desktop app

There is no release or installer yet. GitHub builds the app after each change to it:

1. Sign in to GitHub and open the [latest builds](https://github.com/autocosm/daw/actions/workflows/desktop.yml?query=branch%3Amain+is%3Asuccess).
2. Click the newest one. Under **Artifacts** at the bottom, download **Homemade DAW** for your system and unpack it.
3. The app is not signed yet, so the first start needs one more step:

| System | First start |
| --- | --- |
| macOS 12 or newer, Apple or Intel | Unpack the second zip inside. Up to macOS 14, right-click the app and choose **Open**. From macOS 15 on, try to open it, then click **Open Anyway** in **System Settings > Privacy & Security** |
| Windows, 64-bit | **More info**, then **Run anyway** |
| Linux, 64-bit | `chmod +x "Homemade DAW"`. M4A files also need `ffmpeg` |

To build it yourself, see [Build and run](desktop/README.md#build-and-run).

## Documentation

- **[User guide](docs/daw-user-guide.pdf)** (PDF, 119 pages, [download](https://github.com/autocosm/daw/raw/main/docs/daw-user-guide.pdf)): the whole Chrome version, from the first song to the finished master
- **[Sound modules](docs/sounds/README.md)**: Audio, MIDI, Waveform, Subtractive, Additive, String Model, Sampler and Drums, with their settings and presets
- **[Effects](docs/effects/README.md)**: all 21, with their settings and presets
- **[Mastering](docs/mastering.md)**: the Mastering view and its eleven ready-made chains
- **For developers**: [the Chrome version](src/README.md), [the desktop app](desktop/README.md) and [notes by topic](docs/README.md#for-developers)

## Status

As of January 1, 2027. The Chrome version is fully built out. The desktop app is being ported from it in phases:

| Phase | What it brings | Status |
| --- | --- | --- |
| 0 | List of every feature, and recordings of the Chrome version to compare with | Done |
| 1 | Test app for sound cards, recording and folders | Done. A MIDI keyboard has not been tried yet |
| 2 | Engine: projects play and render as in Chrome | Done |
| 3 | All instruments and effects | Done |
| 4 | First version to work in: Tracks, block editing, piano roll, Mixer, export | Done |
| 5 | The rest of the screens | In progress. Done: draggable effect pictures, instrument panels with the patch bay, the Mix view with the Field, Drums in Play, freeze, automation, interface size. To come: Mastering, Stunts, Room and Clash, Ask Claude, and the two sound modules and two effects that don't play yet |
| 6 | Recording from inputs, and MIDI keyboards | Planned |
| 7 | Signed installers, and a user guide for the desktop app | Planned |

The [feature checklist](desktop/docs/feature-checklist.md) has every single feature and its phase.

## What is in this repository

| | |
| --- | --- |
| `index.html`, `*.css`, [`src/`](src/README.md) | The Chrome version, in plain JavaScript with no build step |
| [`desktop/`](desktop/README.md) | The desktop app and its engine, in C++20 with JUCE |
| [`shared/`](shared/README.md) | What both use: the list of settings and presets, test projects, test sounds |
| [`docs/`](docs/README.md) | The user guide, the reference pages and the developer notes |
| `vendor/` | The MP3 encoder of the Chrome version |

## Licenses of what it uses

The MP3 encoders, [lamejs](vendor/lamejs-LICENSE.txt) and LAME, are under the LGPL. The desktop app also uses JUCE, JSON for Modern C++ and building blocks after Chromium, see [its licenses](desktop/README.md#licenses). The typeface is [Excon](https://www.fontshare.com/fonts/excon) by Indian Type Foundry. Its license does not allow the font files in a public repository, so both versions load it from Fontshare.
