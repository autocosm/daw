# String Model

[Sound modules](README.md) · Code: [`string-core.js`](../../src/string-core.js), [`strings.js`](../../src/strings.js) and [`strings-view.js`](../../src/strings-view.js)

Works out how a string moves, sample by sample, instead of playing a recording or filtering a wave. For guitars, basses, bowed strings, pianos, harps, sitars, and strings nobody could build. It is in the Chrome version only so far.

![The String Model panel](../images/string-model.png)

It starts from the Karplus-Strong algorithm of 1983: a burst of noise that goes round in a short loop and gets duller each time. That first version is still here as a preset. Around it are the parts that later research added.

## The panel

Choose the **Instrument** first. It decides which controls stand at the right: palm mute and touch harmonics for Fretted, vibrato and bow strokes for Bowed, key noise and hammer bounces for Keys, bridge buzz and slides for Sitar. Everything else can be combined freely, so a sitar can be bowed and a violin struck with a hammer.

In the **Graph** view, drag the points:

- **String**: the yellow point is where and how hard the string is played. The blue one is the pickup, when Pickup is chosen. While a note sounds, the picture shows the string's real movement, slowed down. It rests while a song plays the track from its background recording.
- **Harmonics**: how long each harmonic rings. The green point is Ring. The red one goes down for more damping and to the right for a stiffer string, and the bars move apart. Faint bars are harmonics that the playing position leaves out.
- **Body**: what the box lifts. Left is a larger box, up is more of it.

The views Routing and Modules are explained in [Cables and modules](cables-and-modules.md).

## Settings

<!-- settings:strings -->

**Instrument**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Instrument | Fretted, Bowed, Keys, Sitar, Raw | Fretted | The family of instrument. Each brings controls of its own, and the ones of the others go away. |
| Palm mute | 0% to 100% | 0% | The side of the hand on the strings at the bridge: shorter and darker. Shows for Fretted. |
| Fret slap | 0% to 100% | 0% | The string swings so far that it hits the frets. Louder notes hit harder. Shows for Fretted. |
| Touch harmonic | Open to 4th fret | Open | A finger that only touches the string, so that just the overtones with a still point there are left. Shows for Fretted. |
| Strum | 0 ms to 80 ms | 0 ms | Time between the strings of a chord. Shows for Fretted. |
| Vibrato | 0 ct to 80 ct | 14 ct | How far the left hand rolls the pitch. Shows for Bowed. |
| Vibrato rate | 1 Hz to 10 Hz | 5.4 Hz | How fast it rolls. Shows for Bowed. |
| Vibrato enters | 0 ms to 2.00 s | 350 ms | How long the note stands still first. Shows for Bowed. |
| Bow strokes a second | 0 Hz to 16 Hz | 0 Hz | Bow strokes back and forth. At 0 it is one long stroke. Shows for Bowed. |
| Key knock | 0% to 100% | 15% | The thump of the key and the wood. Shows for Keys. |
| Key release | 0% to 100% | 10% | The small noise when the key comes back up. Shows for Keys. |
| Hammer bounces | 0 Hz to 20 Hz | 0 Hz | The hammer keeps hitting while the key is held, as on a dulcimer. Shows for Keys. |
| Bridge buzz | 0% to 100% | 60% | The string brushes over a flat, curved bridge, so that overtones wake up as the note rings. Shows for Sitar. |
| Slide in from | −7 st to +7 st | 0 st | The note begins this far away and is pulled to its pitch. Shows for Sitar. |
| Slide time | 20 ms to 1.50 s | 180 ms | How long that takes. Shows for Sitar. |
| String to drum | 0% to 100% | 0% | Flips the string over at random, as in the drum of the first paper on this. At 100% there is no pitch left. Shows for Raw. |

**Playing the string**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Played with | Pluck, Hammer, Bow, Magnet, Noise | Pluck | What sets the string going. Pluck, Hammer and Noise start it once. Bow and Magnet keep it going while the key is held. |
| Position | 2% to 50% | 13% | Where it is played, from the bridge at 2% to the middle at 50%. Near the bridge is thin and bright, in the middle round and hollow. |
| Force | 0% to 100% | 50% | How hard. It also changes the tone: a string that is pulled far bends its own pitch, and a bow needs enough of it. |
| Hardness | 0% to 100% | 60% | From a soft fingertip or felt to a hard pick or bare wood. |
| Velocity to hardness | 0% to 100% | 35% | How much softer playing is also softer in tone. |
| Scrape | 0% to 100% | 10% | The noise of the pick, the nail or the hair of the bow. |

**String**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Ring | 50 ms to 40.00 s | 4.00 s | How long middle C takes to fall by 60 dB. |
| Damping | 0% to 100% | 35% | How much sooner the high harmonics die away. Nylon has much, steel little. |
| Stiffness | 0% to 100% | 10% | Spreads the upper harmonics apart, from a thin string to a piano wire, a cable and a bar. |
| Tension | 0% to 100% | 10% | A hard note starts a little sharp and settles, as on loose strings. |
| Higher keys ring shorter | 0% to 100% | 50% | How much shorter high notes ring, and how much longer low ones. |

**Strings of a note**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Strings | 1 to 4 | 1 | How many strings each note has. |
| Every second string | Unison, Octave up | Unison | What the second and fourth string play: the same note, or an octave higher as on a twelve-string. |
| Detune | 0 ct to 40 ct | 4 ct | How far the strings are out of tune with each other. |
| Stereo | 0% to 100% | 50% | How far the copies spread to left and right. |
| Shared bridge | 0% to 100% | 30% | How much the strings of a note move the same bridge. They share their energy: a strong start, then a long quiet tail. |
| Octave | −3 to +3 | 0 | Pitch in octaves. |
| Semitones | −12 to +12 | 0 | Pitch in semitones. |
| Fine | −50 ct to +50 ct | 0 ct | Pitch in hundredths of a semitone. |

**Body**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Heard at | Bridge, Pickup | Bridge | Bridge is what drives the body of an acoustic instrument. Pickup is what a magnet under the string hears. |
| Pickup position | 2% to 50% | 10% | Where the pickup is, from the bridge at 2% to the middle at 50%. Shows for Pickup. |
| Body | None, Guitar, Large guitar, Violin, Cello, Piano, Banjo, Gourd, Harp, Metal bowl | Guitar | The box the strings are on. It is worked out from its resonances and not a recording. |
| Body amount | 0% to 100% | 60% | From only the string to only the box. |
| Body size | ×0.4 to ×2.5 | ×1 | Makes the box larger, and so lower, or smaller. |
| Body ring | ×0.3 to ×4 | ×1 | How long the box itself rings. |

**Ringing along**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Strings ringing along | 0% to 100% | 0% | Strings that nobody plays, but that answer the ones that sound: the extra strings of a sitar, or a piano with the pedal down. |
| Tuned to | Fifths, Octaves, Major, Minor, Raga, All keys | Fifths | Which notes they are tuned to. |
| Root | C to B | C | The key they are tuned from. |

**Envelope 2**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Attack | 1 ms to 5.00 s | 5 ms | How long the envelope takes to reach the top. |
| Decay | 1 ms to 5.00 s | 400 ms | How long it takes to fall to Sustain. |
| Sustain | 0% to 100% | 30% | Where it stays while the key is held. |
| Release | 1 ms to 5.00 s | 300 ms | How long it takes to end after the key is let go. |

**Volume envelope**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Attack | 1 ms to 5.00 s | 1 ms | How long the sound takes to reach the top. |
| Decay | 1 ms to 5.00 s | 1.00 s | How long it takes to fall to Sustain. |
| Sustain | 0% to 100% | 100% | Where it stays while the key is held. |
| Release | 15 ms to 8.00 s | 250 ms | How long it takes to end after the key is let go. |

**LFO 1 and LFO 2**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Shape | Sine, Triangle, Square, Saw | Sine | The shape of the slow wave. |
| Rate | 0.05 Hz to 20 Hz | 5 Hz | Its speed. |
| To pitch | 0 ct to 100 ct | 0 ct | Vibrato: moves the pitch up and down. |
| To volume | 0% to 100% | 0% | Tremolo: moves the volume. |
| Shape of LFO 2 | Sine, Triangle, Square, Saw, Random steps | Sine | A second slow wave. It has no knobs of its own for where it goes: use a cable. |
| Rate of LFO 2 | 0.02 Hz to 30 Hz | 1 Hz | Its speed. |

**Effects**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Drive | 0% to 100% | 0% | Bends the wave for warmth and grit, before the other effects. |
| Chorus | 0% to 100% | 0% | Two copies, slightly late and drifting, one on each side. |
| Echo | 0% to 100% | 0% | How loud the echoes are. |
| Echo time | 30 ms to 1.20 s | 320 ms | Time between echoes. |
| Echo repeats | 0% to 90% | 35% | How much of each echo comes back as the next one. |
| Reverb | 0% to 100% | 10% | How much room is added. |
| Reverb length | 300 ms to 7.00 s | 1.80 s | How long the room rings. |

**Playing**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Notes | Chords, Single | Chords | Chords plays every key. Single plays one note at a time and slides back to a key that is still held. |
| Glide | 0 ms to 1.00 s | 0 ms | How long the pitch takes to slide from the last note. |
| Level | 0% to 150% | 80% | Volume of the module, before the effects chain. |

<!-- /settings -->

## Presets

<!-- presets:strings -->

| Group | Presets |
| --- | --- |
| Guitar | Nylon guitar, Steel-string guitar, Twelve-string, Clean electric, Muted electric, Touch harmonics, Endless lead, Banjo, Mandolin |
| Bass | Finger bass, Slap bass, Upright bass |
| Bowed | Violin, Cello, String section, Tremolo strings, Glassy bow on the bridge |
| Keys | Upright piano, Harpsichord, Clavinet, Hammered dulcimer |
| World | Sitar, Tanpura, Koto, Harp, Hurdy-gurdy |
| Raw | Karplus-Strong 1983, Karplus-Strong drum, Bridge cable, Glass bar |
| Patched | Wandering pick, Bow that leans in |
| Sequenced | Self-playing kora |

<!-- /presets -->

## Good to know

- Plucked and struck notes fade by themselves. **Bow** and **Magnet** go on for as long as the key is held.
- A bow with much Force and a Position far from the bridge takes a moment to catch, above all on low notes, as on a real string.
- **Ring** is for middle C. Higher keys ring shorter unless **Key** is at 0%.
- Twelve-string, Harp and Steel-string guitar are the heaviest sounds here. Freeze helps when there are many of them.
