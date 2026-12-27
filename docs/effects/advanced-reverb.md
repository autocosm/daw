# Advanced Reverb

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 92 · Code: [`space.js`](../../src/space.js) and [`space-view.js`](../../src/space-view.js)

A room with a decay time for every frequency and an equalizer of its own. It can also gate, reverse, duck, freeze, and answer in time with the song.

![The Advanced Reverb panel](../images/advanced-reverb.png)

## Styles and tails

| Style | What it is like |
| --- | --- |
| Natural | Walls you can hear, then a smooth tail |
| Vintage | Fewer, coarser echoes. Darker |
| Plate | No walls. Dense at once |
| Spring | Bounces back and forth. Highs come last |

| Tail | What it does |
| --- | --- |
| Open | Dies away by itself |
| Gated | Stops dead at Length |
| Reverse | Swells up to Length |

## The points in the picture

| Point | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Decay 1 to 6 | 25% to 400% | 100% | How long that part of the sound rings, compared with Decay. |
| EQ 2 to 6, gain | −18 dB to +18 dB | 0 dB | Lifts or lowers part of the reverb, not of the sound itself. |
| EQ 2 to 6, on | Both, Mid, Side | Both | The whole reverb, only its middle, or only its sides. |
| EQ 1 and 7 | 20 Hz to 20 kHz | Off | Low cut and high cut, 12 or 24 dB per octave. |
| Q | 0.2 to 12 | 1 | How narrow a bell is. |

## Settings

<!-- settings:space -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Style | Natural, Vintage, Plate, Spring | Natural | The kind of room. |
| Tail | Open, Gated, Reverse | Open | Open dies away. Gated stops at Length. Reverse swells up to Length. |
| Timing | Free, Tempo | Free | Free sets Pre-delay and Length in seconds, Tempo in note lengths. |
| Hold | Off, Freeze | Off | Freeze keeps what is ringing and lets nothing new in. Silent while the song is stopped. |
| Size | 0% to 100% | 55% | How big the room is: how far apart the first echoes are and how slowly it builds up. |
| Decay | 200 ms to 12.00 s | 2.40 s | How long it takes to fall by 60 dB. The decay points change it for part of the sound. |
| Pre-delay | 0 ms to 500 ms | 20 ms | Silence before the room answers. Shows with Free. |
| Pre-delay | 0 to 1/4 | 1/64 | The same in note lengths. Shows with Tempo. |
| Length | 60 ms to 2.00 s | 350 ms | How long a gated or reversed room lasts. Shows with Free. |
| Length | 1/128 to 1/2 | 1/8 | The same in note lengths. Shows with Tempo. |
| Distance | 0% to 100% | 40% | Close, you hear the walls clearly. Far, the room swells in around the sound. |
| Thickness | 0% to 100% | 60% | Low lets you hear single echoes. Above 60% it also adds a little overdrive. |
| Brightness | −100% to 100% | 0% | Darker or brighter, both at the start and as it dies away. |
| Movement | 0% to 100% | 15% | Voices that drift slightly, so that a long tail never stands still. |
| Width | 0% to 150% | 100% | From mono, through normal at 100%, to wider than wide. |
| Duck | 0% to 100% | 0% | The reverb steps back while the sound itself plays, and comes up in the gaps. |
| Mix | 0% to 100% | 25% | Up to 50% the dry sound stays full and the room is added. Above that it fades out. |

<!-- /settings -->

## Presets

<!-- presets:space -->

| Preset | What it sets |
| --- | --- |
| Concert hall | the settings a new one starts with |
| Vocal chamber | size 30%, decay 1.50 s, pre-delay 35 ms, distance 30%, thickness 70%, mix 20%, decay below 200 Hz 60%, low cut 180 Hz, EQ +2 dB at 4.5 kHz |
| Vocal plate | plate, size 40%, decay 1.90 s, pre-delay 30 ms, thickness 80%, brightness 25%, duck 25%, mix 20%, decay below 250 Hz 55%, low cut 200 Hz |
| Drum room | size 25%, decay 700 ms, pre-delay 0 ms, distance 15%, thickness 75%, mix 22%, decay below 120 Hz 70%, low cut 90 Hz |
| Gated snare | plate, Gated, decay 4.00 s, pre-delay 4 ms, length 280 ms, thickness 100%, brightness 35%, movement 0%, mix 35%, low cut 150 Hz |
| Eighties hall | vintage, size 70%, decay 3.60 s, thickness 40%, movement 55%, mix 30%, decay above 5.0 kHz 60% |
| Guitar spring | spring, size 40%, decay 2.20 s, pre-delay 0 ms, thickness 25%, movement 0%, mix 30%, low cut 120 Hz |
| Dark cathedral | size 100%, decay 7.50 s, pre-delay 50 ms, distance 75%, brightness −45%, mix 35%, decay below 120 Hz 75%, EQ −2.5 dB at 900 Hz, low cut 80 Hz |
| Shimmering tail | size 80%, decay 5.00 s, distance 60%, brightness 50%, movement 50%, mix 30%, decay above 6.0 kHz 220%, decay below 300 Hz 40%, low cut 300 Hz |
| Low bloom | size 75%, decay 2.60 s, distance 60%, mix 30%, decay below 160 Hz 240%, decay at 4.0 kHz 50%, high cut 9.0 kHz |
| In time, out of the way | in tempo, size 60%, decay 2.80 s, pre-delay 1/32, duck 80%, mix 40%, low cut 220 Hz |
| Backwards | reverse, in tempo, size 70%, decay 3.00 s, pre-delay 0, length 1/4, thickness 90%, mix 45%, low cut 180 Hz |
| Wide sides, clear middle | size 65%, width 135%, mix 28%, EQ −6 dB at 1.1 kHz in the middle, EQ +3 dB above 8.0 kHz on the sides |
| Glue for the mix | size 35%, decay 900 ms, pre-delay 8 ms, distance 50%, thickness 90%, movement 0%, mix 8%, low cut 250 Hz, high cut 11.0 kHz |
| Endless pad | size 100%, decay 9.00 s, pre-delay 80 ms, distance 100%, thickness 90%, brightness −20%, movement 70%, mix 55%, low cut 160 Hz |

<!-- /presets -->
