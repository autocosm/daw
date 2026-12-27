# MIDI

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 38 · Code: [`midi.js`](../../src/midi.js) and [`gm.js`](../../src/gm.js) and [`dls.js`](../../src/dls.js)

Plays General MIDI instruments by name: pianos, strings, guitars, winds and drums. One track can hold up to 16 of them, each with settings of its own.

![The MIDI panel](../images/midi.png)

## Where the instruments come from

Until you give it a bank of recorded instruments, the module plays simple stand-ins made by the synth. Click **Choose the file** once and pick a sound bank in the DLS format:

| System | File |
| --- | --- |
| macOS | `/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.dls` |
| Windows | `C:\Windows\System32\drivers\gm.dls` (not tried yet) |
| Linux | None comes with the system. Any DLS bank works |

In the desktop app, choose the computer's instruments in the Sound view.

## Settings

<!-- settings:midi -->

**Pitch**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Octave | −3 to +3 | 0 | Moves the instrument up or down by octaves. Drum kits ignore it. |
| Tune | −100 ct to +100 ct | 0 ct | Fine tuning, in hundredths of a semitone. |
| Extra vibrato | 0 ct to 50 ct | 0 ct | Vibrato on top of what the instrument already has. |

**Tone**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Slower attack | 0 ms to 2.00 s | 0 ms | Adds time to the start of each note, for softer entries. |
| Release | ×0.1 to ×6 | ×1 | Makes the instrument’s own release shorter or longer. |
| Brightness | 200 Hz to 18.0 kHz | 18.0 kHz | A low-pass filter after the instrument. All the way up, it is out of the way. |

**Output**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Level | 0% to 150% | 80% | Volume of this one instrument. |

<!-- /settings -->

## Presets

<!-- presets:midi -->

| Group | Presets |
| --- | --- |
| Piano | Acoustic grand piano, Bright acoustic piano, Electric grand piano, Honky-tonk piano, Electric piano 1, Electric piano 2, Harpsichord, Clavinet |
| Chromatic percussion | Celesta, Glockenspiel, Music box, Vibraphone, Marimba, Xylophone, Tubular bells, Dulcimer |
| Organ | Drawbar organ, Percussive organ, Rock organ, Church organ, Reed organ, Accordion, Harmonica, Tango accordion |
| Guitar | Nylon acoustic guitar, Steel acoustic guitar, Jazz electric guitar, Clean electric guitar, Muted electric guitar, Overdriven guitar, Distortion guitar, Guitar harmonics |
| Bass | Acoustic bass, Fingered electric bass, Picked electric bass, Fretless bass, Slap bass 1, Slap bass 2, Synth bass 1, Synth bass 2 |
| Strings | Violin, Viola, Cello, Contrabass, Tremolo strings, Pizzicato strings, Orchestral harp, Timpani |
| Ensemble | String ensemble 1, String ensemble 2, Synth strings 1, Synth strings 2, Choir aahs, Voice oohs, Synth voice, Orchestra hit |
| Brass | Trumpet, Trombone, Tuba, Muted trumpet, French horn, Brass section, Synth brass 1, Synth brass 2 |
| Reed | Soprano sax, Alto sax, Tenor sax, Baritone sax, Oboe, English horn, Bassoon, Clarinet |
| Pipe | Piccolo, Flute, Recorder, Pan flute, Blown bottle, Shakuhachi, Whistle, Ocarina |
| Synth lead | Square lead, Sawtooth lead, Calliope lead, Chiff lead, Charang lead, Voice lead, Fifths lead, Bass and lead |
| Synth pad | New age pad, Warm pad, Polysynth pad, Choir pad, Bowed pad, Metallic pad, Halo pad, Sweep pad |
| Synth effects | Rain, Soundtrack, Crystal, Atmosphere, Brightness, Goblins, Echoes, Sci-fi |
| World | Sitar, Banjo, Shamisen, Koto, Kalimba, Bagpipe, Fiddle, Shanai |
| Percussive | Tinkle bell, Agogo, Steel drums, Woodblock, Taiko drum, Melodic tom, Synth drum, Reverse cymbal |
| Sound effects | Guitar fret noise, Breath noise, Seashore, Bird tweet, Telephone ring, Helicopter, Applause, Gunshot |
| Drums | Drum kit |

<!-- /presets -->

## Good to know

**Add MIDI files** reads `.mid` files onto the track, with their notes, instruments, volume, pan, pitch bend, sustain pedal and mod wheel.
