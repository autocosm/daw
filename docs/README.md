# Documentation

## For musicians

- [User guide](daw-user-guide.pdf) (PDF, [download](https://github.com/autocosm/daw/raw/main/docs/daw-user-guide.pdf)): every view, sound and effect of the Chrome version, with pictures and shortcuts
- [Sound modules](sounds/README.md): what each one is for, its settings and presets
- [Effects](effects/README.md): the same for all 21 effects
- [Mix](mix/README.md): three ways to work on all tracks at once: the Field, the Room and Clash
- [Drums](sounds/drums.md): patterns and steps, in the Play view, with every drum a track of its own
- [Stunts](play/stunts.md): eight tricks you hold while the song runs on, in the Play view
- [Mastering](mastering.md): from mix to master, and the ready-made chains

![The Mixer](images/mixer.png)

## For developers

Start with the map of the code, for the [Chrome version](../src/README.md) or the [desktop app](../desktop/README.md). These notes explain how the Chrome version works, by topic. The desktop app follows the same rules.

| Topic | What is in it |
| --- | --- |
| [Tracks and blocks](development/tracks-and-blocks.md) | Instruments on one track, colors, copying, block editing and tools |
| [Buses and the Mixer](development/mixer-and-buses.md) | Routing, sends, effects buses, split stereo |
| [Automation](development/automation.md) | Lanes, writing, pedal and wheels |
| [Sound modules](development/sounds.md) | The drum machine, the synths, the string model, the sampler, the computer's own instruments |
| [Effects](development/effects.md) | Adding an effect, reacting to other tracks, linear phase, each effect inside |
| [The Mix view](development/the-field.md) | The Field, Room and Clash, and how to add a module |
| [Freeze and heavy projects](development/performance.md) | What is put to sleep, and background recordings |
| [Exporting and mastering](development/export-and-mastering.md) | Loudness, stems, versions, chain presets |
| [Ask Claude](development/ask-claude.md) | Songs, tracks and changes to the mix |
| [Play and Stunts](development/stunts.md) | How a stunt reads the song's own past, what is kept as blocks, live against export |
| [The Stage](development/stage.md) | Cues for lights, signs, pages and MIDI |
| [Projects on disk](development/projects.md) | The folder and zip format |
| [The interface](development/interface.md) | Density, light and dark, wording |

## Keeping these pages up to date

The tables of settings and presets are read from the code of the Chrome version. After a change to either:

```sh
cd desktop/reference && npm install && npx playwright install chromium-headless-shell && cd ../..   # once
node docs/tools/reference.js           # writes the tables
node docs/tools/reference.js --check   # only says whether a page is out of date
```

It writes between marks such as `<!-- settings:reverb -->` and `<!-- /settings -->`. Everything else on a page is written by hand, including the tables for single bands and points. What a setting does is in [`tools/words.js`](tools/words.js).

The user guide is made outside of this repository. Its pictures show the Chrome version of December 26, 2026.
