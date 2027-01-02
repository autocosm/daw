# Sound modules

Every track has one sound module. Pick it from the menu on the track, and set it up in the Sound view. The notes stay when you change it.

| Module | What it is for | Presets |
| --- | --- | --- |
| [Audio](audio.md) | Recordings and samples, on the timeline or played from the keys | 5 |
| [MIDI](midi.md) | General MIDI instruments by name, up to 16 on one track | 128 instruments and a drum kit |
| [Waveform](waveform.md) | One plain oscillator, for chip sounds, sub tones and test tones | 11 |
| [Subtractive](subtractive.md) | The all-round synth: two oscillators and a filter | 34 |
| [Additive](additive.md) | A synth of up to 32 harmonics, for organs, bells and glassy pads | 20 |
| [String Model](string-model.md) | Plucked, struck and bowed strings, modeled by physics: guitars, basses, violins, pianos, sitars | 33 |
| [Sampler](sampler.md) | Recorded instruments: a grand piano, a lo-fi piano and a Wurlitzer electric piano | 17 |
| [Drums](drums.md) | A drum machine with a step grid and up to 16 drums | 5 kits |

[Cables and modules](cables-and-modules.md) explains the patch bay, the step sequencers and the macro knobs inside Subtractive, Additive, String Model and Sampler.

Pitch bend, the sustain pedal and the mod wheel are recorded with the notes. Nearly every setting can be [automated](../development/automation.md).

**In the desktop app** all modules but the String Model and the Sampler, which so far are in the Chrome version only, sound just as they do in Chrome, with the same panels: graphs to drag, knobs, the patch bay, and the steps of the drums in the Play view. The String Model and the Sampler come in [phase 5](../../README.md#status). The pictures on these pages are from the Chrome version.

The settings and presets on these pages are read from the code. See [how to update them](../README.md#keeping-these-pages-up-to-date). For how the modules are built, see the [developer notes](../development/sounds.md).
