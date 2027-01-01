# Shared

What the Chrome version and the desktop app both use.

| | |
| --- | --- |
| `catalog.json` | Every sound module and effect with its settings, presets and ranges, the kits, and the mastering chains. The desktop app is built from it. Written by `node desktop/reference/record.js catalog`, so don't edit it by hand |
| `test-projects.js` | Small made-up projects, one for each thing that the engine does. Chrome renders them, and the tests of the desktop app compare every sample |
| `demos/` | The demo songs of the Chrome version as finished projects, which the desktop app opens and its tests read, and `demos.json`, the list of them. Written by `node desktop/reference/record.js demos` after a song was changed |
| `sounds/` | Short test sounds in MP3, FLAC, OGG, Opus and M4A |

To read the settings and presets as text, see [Sound modules](../docs/sounds/README.md) and [Effects](../docs/effects/README.md). For the tests, see [Does it sound the same?](../desktop/README.md#does-it-sound-the-same)
