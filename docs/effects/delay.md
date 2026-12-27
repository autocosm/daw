# Delay

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 116 · Code: [`delay.js`](../../src/delay.js) and [`delay-view.js`](../../src/delay-view.js)

Echoes, in time with the song or free. Five arrangements, from one slap to a pattern of sixteen steps.

![The Delay panel](../images/delay.png)

## The five kinds

| Kind | What it does |
| --- | --- |
| Echo | Every repeat in the same place |
| Ping-pong | Repeats change sides |
| Left/right | Each side has a time of its own |
| Slapback | One short repeat |
| Steps | A pattern of 2 to 16 steps that you draw, with a level and a pan for each |

## Settings

<!-- settings:delay -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Kind | Echo, Ping-pong, Left/right, Slapback, Steps | Echo | The arrangement of the echoes. |
| Time | Tempo, Free | Tempo | Tempo sets times in note lengths, Free in seconds. |
| Time | 1/32 to 1/1 | 1/8 dot | Time between echoes, in Tempo. Called Left when each side has its own. |
| Time | 20 ms to 2.00 s | 350 ms | The same in Free. Turning it bends the pitch for a moment, as on tape. |
| Right | 1/32 to 1/1 | 1/4 | The right side’s time, in Left/right. |
| Right | 20 ms to 2.00 s | 500 ms | The same in Free. |
| Time | 30 ms to 220 ms | 110 ms | The one short echo of Slapback. Always in seconds. |
| Each step | 1/32 to 1/4 | 1/16 | How long one step is, in Steps. |
| Each step | 20 ms to 500 ms | 125 ms | The same in Free. |
| Steps | 2 to 16 | 16 | How many steps the pattern has. |
| Feedback | 0% to 95% | 35% | How much of each echo, or of the whole pattern, comes back again. |
| Width | −100% to 100% | 100% | How far apart the sides are, in Ping-pong and Left/right. Below zero they change places. |
| Low cut | 20 Hz to 2.0 kHz | 150 Hz | Thins every repeat a little more. |
| High cut | 500 Hz to 20.0 kHz | 6.0 kHz | Darkens every repeat a little more. |
| Warmth | 0% to 100% | 0% | Bends each repeat softly, as tape does. |
| Wobble | 0% to 100% | 0% | An unsteady tape motor. |
| Duck | 0% to 100% | 0% | Echoes step back while the sound itself plays, and come up in the gaps. |
| Mix | 0% to 100% | 25% | Up to 50% the dry sound stays full. Above that it fades out. |

<!-- /settings -->

## Presets

<!-- presets:delay -->

| Preset | What it sets |
| --- | --- |
| Dotted eighths | the settings a new one starts with |
| Quarter notes | time 1/4, feedback 40% |
| Vocal slapback | slapback, high cut 5.0 kHz, mix 20% |
| Rockabilly slapback | slapback, time 135 ms, high cut 3.8 kHz, warmth 45%, wobble 20%, mix 38% |
| Doubled take | slapback, time 35 ms, low cut 200 Hz, high cut 9.0 kHz, mix 30% |
| Ping-pong eighths | ping-pong, time 1/8, feedback 50% |
| Slow ping-pong | ping-pong, time 1/4 dot, feedback 55%, low cut 250 Hz, high cut 4.5 kHz, mix 30% |
| Two clocks | left/right, left 1/4, right 1/8 dot, feedback 40% |
| Tape echo | time 380 ms, feedback 50%, low cut 180 Hz, high cut 3.5 kHz, warmth 50%, wobble 35%, mix 30% |
| Worn-out tape | time 520 ms, feedback 62%, low cut 350 Hz, high cut 2.2 kHz, warmth 80%, wobble 100%, mix 35% |
| Dub | time 1/4 dot, feedback 78%, low cut 350 Hz, high cut 2.4 kHz, warmth 65%, wobble 15%, mix 35% |
| Out of the vocal’s way | time 1/4, feedback 45%, low cut 250 Hz, high cut 5.0 kHz, duck 85%, mix 40% |
| Far away | ping-pong, time 1/2, feedback 70%, width 70%, low cut 300 Hz, high cut 2.8 kHz, wobble 20%, mix 35% |
| Three, three, two | steps |
| Gallop | steps, steps 8, feedback 45% |
| Across the room | steps, steps 8, feedback 20% |
| Rising steps | steps, steps 11, feedback 0%, mix 35% |
| Stutter | steps, each step 1/32, steps 8, feedback 30%, high cut 9.0 kHz |

<!-- /presets -->

## Good to know

Changing the kind or a note length lets the old echoes ring out. Turning a time in seconds bends the pitch for a moment, as on tape.
