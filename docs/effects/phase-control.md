# Phase Control

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 74 · Code: [`phase.js`](../../src/phase.js) and [`phase-view.js`](../../src/phase-view.js)

Moves, turns and flips the waves of a sound without making any frequency louder or softer. For two microphones on one source, a kick that fights the bass, or a stereo sound that vanishes in mono.

![The Phase Control panel](../images/phase-control.png)

## Bring two tracks together

1. Put Phase Control on the track that should move.
2. Choose the other one under **Compare with** and press Play.
3. Click **Align time**. It listens for a few seconds and sets Time and Polarity.
4. If the tones still differ, click **Match phase** instead, which sets the turns too.
5. Switch the effect off and on. The better one has more bass and a clearer hit.

If the two have too little in common, it says so and changes nothing.

## Turns

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Turns 1 to 4, angle | −180° to +180° | 0° | Turns the phase around one frequency. 1 works on everything below it, 4 on everything above, 2 and 3 on the part around them. |
| Turns 1 to 4, frequency | 20 Hz to 20 kHz | 100 Hz, 300 Hz, 1.5 kHz, 6 kHz | Where. |
| Turns 2 and 3, Q | 0.3 to 12 | 1 | How narrow that part is. |

## Settings

<!-- settings:phase -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Works on | All, L, R, M, S | All | What the settings change: everything, the left, the right, what both sides share (M) or where they differ (S). The rest stays as it is. |
| Polarity | Normal, Flipped | Normal | Turns the wave upside down. |
| Time | −30 ms to +30 ms | 0 ms | Below zero the sound comes earlier, above zero later. Dragging the green point does the same. |
| Rotate | −180° to +180° | 0° | Turns every frequency by the same angle. |
| Mono below | Off to 500 Hz | Off | Everything below this becomes the same on both sides. |
| Width | 0% to 200% | 100% | 0% is mono, 200% doubles what differs between the sides. |
| Quality | Low, Medium, High | Medium | How exact Rotate, the turns and Mono below are, most of all in the bass. Higher takes longer: about 46, 93 or 186 ms. Shows while one of them is in use. |

<!-- /settings -->

## Presets

<!-- presets:phase -->

| Preset | What it sets |
| --- | --- |
| Neutral | the settings a new one starts with |
| Flip polarity | polarity flipped |
| Bottom snare mic | polarity flipped, turn +40° below 150 Hz |
| Repair hollow stereo | right side only, polarity flipped |
| Quarter turn | rotate +90° |
| Even out a voice | rotate +75°, turn +25° below 160 Hz |
| Kick against bass | turn +90° below 90 Hz |
| Overheads, 3 feet closer | time −2.67 ms |
| Room mics, 10 feet closer | time −8.9 ms |
| Box and amp | time −0.9 ms, turn −45° above 3.0 kHz |
| Mono lows | mono below 120 Hz |
| Ready for vinyl | mono below 250 Hz, width 85% |
| Wider, lows in the middle | mono below 150 Hz, width 135% |
| Narrower | width 60% |

<!-- /presets -->

## Good to know

Polarity, Width and a later Time take no time. An earlier Time makes everything else wait 30 ms, and Rotate, the turns and Mono below take 46, 93 or 186 ms, by Quality. The song stays in time, but a keyboard you play is heard later, so set these after recording.
