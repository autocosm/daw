# Distortion

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 99 · Code: [`distortion.js`](../../src/distortion.js) and [`distortion-view.js`](../../src/distortion-view.js)

The crunch of guitar amplifiers and pedals, for guitars and for anything else. Built like a guitar rig, with nine kinds of drive, six loudspeakers and tone controls on both sides of the drive.

![The Distortion panel](../images/distortion.png)

The sound goes through Tight and Focus, the drive, the tone controls, the gate and the cabinet. Then the clean lows and the clean sound join it again.

## The nine voices

| Voice | What it is like |
| --- | --- |
| Overdrive | Soft and open. The first pedal to try |
| Crunch | Two stages, uneven. A driven tube amp |
| Lead | Smooth and long, for melodies |
| Modern | Tight and hard, with little bass going in |
| Razor | Cut off flat. Sharp, and duller as you push it |
| Fuzz | Nearly square, thick and woolly |
| Octave | Folds the wave over, so the octave above is the loudest |
| Torn | Only the loud parts get through, as with a broken speaker |
| Crush | Stairs instead of curves, as in old samplers |

## The cabinets

These are filters shaped like the usual cabinets, not recordings of real ones. Choose None when the track already went through one.

| Cabinet | What it is like |
| --- | --- |
| Radio | Small and nasal |
| 1×12 | A small combo. Warm |
| 2×12 | Bigger, with sparkle |
| 4×12 | A stack. Deep, dark on top |
| 8×10 | For bass |
| Full range | Nearly everything, for keys and drums |

## The points in the picture

| Point | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Tight | 20 Hz to 1 kHz | 80 Hz | Removes what is below, before the drive. |
| Focus | 150 Hz to 8 kHz, −18 to +18 dB | 900 Hz, 0 dB | Pushes a range into the drive, or keeps it out. |
| Low | 50 to 500 Hz, −18 to +18 dB | 140 Hz, 0 dB | The low end after the drive. |
| Mid | 150 Hz to 6 kHz, −18 to +18 dB | 700 Hz, 0 dB | The middle after the drive. |
| Mid Q | 0.3 to 8 | 0.9 | How narrow Mid is. |
| High | 1 to 12 kHz, −18 to +18 dB | 3.2 kHz, 0 dB | The high end after the drive. |
| Top | 1.5 kHz to Open | Open | Removes what is above. |

## Settings

<!-- settings:distortion -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Voice | Overdrive, Crunch, Lead, Modern, Razor, Fuzz, Octave, Torn, Crush | Crunch | The kind of crunch. |
| Cabinet | None, Radio, 1×12, 2×12, 4×12, 8×10, Full range | None | The loudspeaker it plays through. |
| Drive | 0 dB to 60 dB | 22 dB | How hard the sound is pushed. The loudness is evened out, so more drive is mostly more crunch. |
| Lean | −100% to 100% | 0% | Moves the wave off center, so that one half bends first. That adds even overtones, which sound warmer. |
| Clean below | Off to 600 Hz | Off | Everything below this goes past the distortion and stays clean. For bass, kick and full drums. |
| Gate | Off to −15 dB | Off | Closes when the sound that comes in falls below this, so that hum and hiss are not driven up in the pauses. |
| Mic | Center to Edge | 30% | Where the microphone stands in front of the cabinet: bright at the center, darker and fuller at the edge. Shows when a cabinet is chosen. |
| Level | −24 dB to +12 dB | 0 dB | Volume of the distorted sound. |
| Mix | 0% to 100% | 100% | Below 100%, the clean sound plays alongside, lined up in time. |

<!-- /settings -->

## Presets

<!-- presets:distortion -->

| Preset | What it sets |
| --- | --- |
| Plain crunch | the settings a new one starts with |

**Rhythm guitar**

| Preset | What it sets |
| --- | --- |
| Edge of breakup | overdrive, 1×12 cabinet, drive 14 dB, tight 70 Hz, mid +2 dB at 700 Hz, high +1.5 dB at 3.2 kHz, mic 35% |
| Classic crunch | crunch, 4×12 cabinet, drive 24 dB, tight 95 Hz, focus +3 dB at 800 Hz, low +1.5 dB at 140 Hz, mid +2 dB at 650 Hz, high +2 dB at 3.2 kHz |
| Tight and heavy | modern, 4×12 cabinet, drive 28 dB, tight 150 Hz, focus +5 dB at 1.1 kHz, low +3 dB at 110 Hz, mid −5 dB at 480 Hz, high +3 dB at 3.2 kHz, gate −46 dB |
| Wall of chords | crunch, 4×12 cabinet, drive 36 dB, tight 110 Hz, focus +2 dB at 900 Hz, low +2 dB at 140 Hz, mid −2 dB at 550 Hz, high +1 dB at 3.2 kHz, mic 45% |
| Garage buzz | razor, 2×12 cabinet, drive 24 dB, tight 120 Hz, focus +4 dB at 1.4 kHz, mid +2 dB at 900 Hz, top 9.0 kHz |

**Lead guitar**

| Preset | What it sets |
| --- | --- |
| Blues solo | overdrive, 2×12 cabinet, drive 26 dB, tight 110 Hz, focus +3 dB at 750 Hz, mid +3 dB at 800 Hz, top 8.0 kHz, lean 15% |
| Singing lead | lead, 4×12 cabinet, drive 30 dB, tight 170 Hz, focus +5 dB at 950 Hz, mid +4 dB at 850 Hz, high −1 dB at 3.2 kHz, mic 40% |
| Screaming lead | lead, 4×12 cabinet, drive 42 dB, tight 220 Hz, focus +7 dB at 1.6 kHz, mid +3 dB at 1.3 kHz, high +3 dB at 3.2 kHz, gate −52 dB, mic 20% |
| Velvet fuzz | fuzz, 2×12 cabinet, drive 26 dB, focus +3 dB at 600 Hz, low +2 dB at 140 Hz, mid −3 dB at 900 Hz, top 5.5 kHz, mic 50% |
| Octave solo | octave, 1×12 cabinet, drive 26 dB, tight 200 Hz, focus +4 dB at 1.1 kHz, mid +2 dB at 1.5 kHz, top 7.0 kHz |

**Bass**

| Preset | What it sets |
| --- | --- |
| Bass grit | crunch, 8×10 cabinet, drive 22 dB, focus +3 dB at 900 Hz, mid +3 dB at 1.0 kHz, clean below 150 Hz |
| Bass with teeth | razor, 8×10 cabinet, drive 28 dB, focus +5 dB at 1.9 kHz, high +4 dB at 2.6 kHz, clean below 220 Hz, mic 10% |
| Growling synth bass | fuzz, drive 18 dB, mid −3 dB at 500 Hz, top 6.0 kHz, clean below 110 Hz |
| Lows stay, top roars | modern, full range cabinet, drive 30 dB, focus +3 dB at 1.2 kHz, mid +2 dB at 1.6 kHz, clean below 260 Hz, mix 85% |

**Keys**

| Preset | What it sets |
| --- | --- |
| Electric piano bark | crunch, 2×12 cabinet, drive 16 dB, tight 50 Hz, high +2 dB at 3.2 kHz, lean 30%, mix 85% |
| Organ growl | overdrive, 1×12 cabinet, drive 24 dB, tight 60 Hz, mid +3 dB at 900 Hz, lean 40%, mic 50% |
| Wall of synths | lead, full range cabinet, drive 22 dB, mid −3 dB at 500 Hz, high +2 dB at 3.2 kHz, clean below 120 Hz, mix 70% |
| Broken synth | crush, full range cabinet, drive 16 dB, top 10.0 kHz, clean below 90 Hz |

**Drums**

| Preset | What it sets |
| --- | --- |
| Drum crunch | crunch, drive 18 dB, tight 30 Hz, high −2 dB at 3.2 kHz, clean below 80 Hz, mix 50% |
| Smashed room | razor, drive 28 dB, focus +3 dB at 2.5 kHz, high −3 dB at 3.2 kHz, top 11.0 kHz, clean below 70 Hz, mix 35% |
| Snare bite | modern, drive 14 dB, tight 130 Hz, focus +6 dB at 2.2 kHz, low +2 dB at 200 Hz, top 12.0 kHz, mix 45% |
| Torn loop | torn, drive 14 dB, high −2 dB at 3.2 kHz, clean below 90 Hz, mix 60% |
| Pocket radio | crush, radio cabinet, drive 12 dB, tight 200 Hz |

**Voice and more**

| Preset | What it sets |
| --- | --- |
| Gritty voice | overdrive, drive 24 dB, tight 180 Hz, focus +4 dB at 2.0 kHz, top 9.0 kHz, mix 40% |
| Megaphone | razor, radio cabinet, drive 22 dB, tight 300 Hz, focus +3 dB at 1.5 kHz, gate −50 dB |
| Dirt underneath | lead, full range cabinet, drive 26 dB, mid −2 dB at 700 Hz, clean below 200 Hz, mix 25% |
| Scorched earth | fuzz, 4×12 cabinet, drive 46 dB, tight 60 Hz, focus +8 dB at 1.2 kHz, low +4 dB at 140 Hz, mid −6 dB at 600 Hz, high +4 dB at 3.2 kHz, mic 10% |

<!-- /presets -->

## Good to know

Each preset also sets Level, so that switching it on changes the loudness little. How it sounds depends on how loud your track comes in, so turn Drive first. The effect takes about 9 ms, and the other tracks wait for it.
