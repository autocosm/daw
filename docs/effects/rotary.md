# Rotary

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 110 · Code: [`rotary.js`](../../src/rotary.js) and [`rotary-view.js`](../../src/rotary-view.js)

A speaker cabinet with a turning horn for the highs and a turning drum for the lows, in the manner of a Leslie. Made for organ, and good on guitars and voices.

![The Rotary panel](../images/rotary.png)

Switch **Speed** while the music goes on: Slow for verses and held chords, Fast for the climax. You hear the change itself, since the light horn gets there in about a second and the heavy drum takes about four. With Write automation on, the changes of speed are kept with the song.

## Settings

<!-- settings:rotary -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Speed | Slow, Fast, Stop | Slow | Which speed it heads for. It takes time to get there, as a motor does. |
| Slow | 0.2 Hz to 3 Hz | 0.8 Hz | Turns per second at Slow, often called chorale. |
| Fast | 3 Hz to 12 Hz | 6.6 Hz | Turns per second at Fast, often called tremolo. |
| Speed-up | 100 ms to 6.00 s | 1.00 s | How long the horn takes to change speed. The heavy drum takes about four times as long, and slowing down takes a little longer. |
| Drum speed | 40% to 120% | 85% | How fast the drum turns, compared with the horn. |
| Crossover | 200 Hz to 3.0 kHz | 800 Hz | Notes above this go to the horn, below it to the drum. |
| Balance | −100% to 100% | 0% | To the right more horn, to the left more drum. |
| Pitch | 0% to 150% | 80% | How much the pitch rises and falls as the horn comes and goes. |
| Distance | 0% to 100% | 35% | How far away the microphones stand. Close gives strong pulsing, far is smoother. |
| Mic angle | 0° to 180° | 120° | How far apart the microphones stand. At 0° both hear the same, so it is mono. |
| Drive | 0% to 100% | 20% | The tube amplifier in the cabinet, from clean to a growl. |
| High cut | 1.5 kHz to 18.0 kHz | 7.5 kHz | How dark the horn is. |
| Mix | 0% to 100% | 100% | At 100% you hear only the cabinet, as on an organ. Lower keeps some of the direct sound. |

<!-- /settings -->

## Presets

<!-- presets:rotary -->

| Preset | What it sets |
| --- | --- |
| Slow organ | the settings a new one starts with |
| Fast organ | fast |
| Gospel shout | fast, fast 7.1 Hz, balance 10%, distance 20%, drive 65% |
| Church, far away | slow 0.7 Hz, distance 85%, mic angle 160°, drive 0%, high cut 5.5 kHz |
| Growling rock | fast, balance −10%, distance 10%, drive 90%, high cut 6.0 kHz |
| Slow guitar | slow 0.95 Hz, crossover 600 Hz, pitch 70%, drive 15%, mix 75% |
| Vocal through the horn | slow 1.1 Hz, crossover 500 Hz, balance 70%, distance 30%, drive 35%, mix 70% |
| Electric piano | fast, fast 5.4 Hz, pitch 55%, distance 55%, drive 5%, mix 70% |
| Drum only | slow 1.2 Hz, crossover 1.2 kHz, balance −100%, distance 10%, drive 30% |
| Slow to start | fast, fast 6.2 Hz, speed-up 4.00 s, drum speed 75% |
| Parked | stop, distance 15%, drive 40% |
| A little movement | slow 0.6 Hz, pitch 40%, distance 80%, drive 0%, high cut 12.0 kHz, mix 35% |

<!-- /presets -->

## Good to know

For guitars and voices, a Mix of 70% to 75% keeps the direct sound in front.
