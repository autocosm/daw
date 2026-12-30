# Room

[Effects](README.md) · Code: [`room.js`](../../src/room.js) and [`room-view.js`](../../src/room-view.js)

Sounds and microphones on a floor plan. Where they stand becomes the reverb: a sound near a wall, far from the microphones or turned away from them gets the echoes of that place. It is at its best on an effects bus, where each track that is sent there has a place of its own.

![The Room in the Mix view](../images/room.png)

## Start

1. Select a track, open **Mix**, then **Room**, and click **Add a Room**. That makes an effects bus with a Room on it, and a send from your track.
2. Click a track under **Bring in**, or drag it to its place.
3. Play the song and drag the sounds around.

Room can also go on a single track or a bus like any other effect. Then it holds one sound, and **Mix** sets how much of the room is added.

## In the plan

| Do this | To |
| --- | --- |
| Drag a sound | Move it. A dotted circle marks where it was |
| Drag the white dot beside it | Turn it. The colored wedge is the way it faces |
| Double-click a sound | Turn it to the microphones |
| Drag **Mics** | Move the microphones |
| Drag the white handle on a wall | Make the room wider or deeper |
| Click a wall | Choose what it is made of |
| Arrow keys | Move the picked sound by 10 cm, or by 2 cm with Shift. With Alt they turn it |

Hold Shift while dragging for small steps. The dashed circle shows how close a sound has to be to reach the microphones more directly than by way of the room. The dashed lines are the first echoes, one for each wall. At the right, everything that reaches the microphones is listed by time.

A sound can be a **Voice**, which sends its highs mostly forward, an **Amp**, in between, or **All round**, the same in every direction.

## Settings

<!-- settings:room -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Width | 2.0 m to 40 m | 12.0 m | From the left wall to the right one. Drag a side wall for the same. |
| Depth | 2.0 m to 60 m | 6.8 m | From the front wall to the back one. Drag either for the same. |
| Height | 2.0 m to 25 m | 3.4 m | From the floor to the ceiling. |
| Decay | 25% to 400% | 100% | How long the room rings, compared with what its size and surfaces would give. |
| Scatter | 0% to 100% | 35% | Low sends every sound back like a mirror. High breaks the echoes up, as shelves and people do. |
| Air | −18 dB to +6 dB | −2 dB | The highs of what comes back, above 5 kHz. |
| Left | Curtain, Absorber, Carpet, Wood panels, Plaster, Brick, Glass, Concrete | Brick | What the left wall is made of. |
| Right | Curtain, Absorber, Carpet, Wood panels, Plaster, Brick, Glass, Concrete | Glass | The right wall. |
| Front | Curtain, Absorber, Carpet, Wood panels, Plaster, Brick, Glass, Concrete | Curtain | The front wall. |
| Back | Curtain, Absorber, Carpet, Wood panels, Plaster, Brick, Glass, Concrete | Wood panels | The back wall. |
| Floor | Curtain, Absorber, Carpet, Wood panels, Plaster, Brick, Glass, Concrete | Wood panels | The floor. |
| Ceiling | Curtain, Absorber, Carpet, Wood panels, Plaster, Brick, Glass, Concrete | Plaster | The ceiling. |
| Mics | Spaced, XY, ORTF, Blumlein, Tree | Spaced | Five ways to set up two or three microphones. Each brings its own Pattern, Spread and Angle. |
| Pattern | Omni, Cardioid, Figure 8 | Cardioid | Omni hears all around, Cardioid mostly the front, Figure 8 the front and the back. |
| Mics across | 0% to 100% | 47% | Where the microphones stand, from left to right. Drag them. |
| Mics deep | 0% to 100% | 72% | Where they stand, from front to back. Drag them. |
| Spread | 0 cm to 6.0 m | 96 cm | How far they are from each other. More gives a wider, looser room. |
| Height | 20 cm to 20 m | 1.9 m | How high they hang. |
| Angle | 0° to 180° | 56° | How far they are turned away from each other. |
| Turn | −180° to +180° | 0° | Turns the pair. At 0 they face the front wall. |
| Direct sound | Off, On | Off | Off leaves out the straight way from the sound to the microphones, as the track itself is already in the mix. On is for a track that should be heard through the microphones only. |
| Early | −∞ dB to +12 dB | 0 dB | The first 80 ms or so: single echoes from the walls. |
| Tail | −∞ dB to +12 dB | 0 dB | The long rest, when the echoes run together. |
| Return | −∞ dB to +12 dB | 0 dB | How loud all of it comes back. |
| Mix | 0% to 100% | 30% | Up to 50% the dry sound stays full and the room is added. Above that it fades out. On an effects bus it is 100%. |

<!-- /settings -->

Hard surfaces such as glass and concrete ring long and bright. Curtains and carpet take the highs, and absorbers take almost everything but the lowest lows.

## Presets

<!-- presets:room -->

| Preset | What it sets |
| --- | --- |
| Live room | the settings a new one starts with |
| Vocal booth | width 2.4 m, depth 2.2 m, height 2.4 m, scatter 20%, XY, spread 0 cm, height 1.6 m, angle 90°, curtain (left, right), absorber (front, back, ceiling), carpet (floor) |
| Drum room | width 7.5 m, depth 6.0 m, height 4.2 m, air 0 dB, mics deep 80%, spread 1.6 m, height 2.4 m, angle 40°, wood panels (left, right, front, floor, ceiling), brick (back) |
| Stairwell | width 3.0 m, depth 5.0 m, height 14.0 m, decay 70%, air −4 dB, Omni, spread 60 cm, height 4.0 m, concrete (left, front, back, floor), plaster (right, ceiling) |
| Garage | width 6.0 m, depth 6.5 m, height 2.6 m, decay 60%, scatter 50%, ORTF, spread 17 cm, height 1.5 m, angle 110°, brick (left, right, back), concrete (front, floor), plaster (ceiling) |
| Church | width 17.0 m, depth 36 m, height 14.0 m, decay 55%, scatter 60%, air −3 dB, ORTF, mics deep 50%, spread 17 cm, height 4.0 m, angle 110°, plaster (left, right, front), wood panels (back, ceiling), concrete (floor) |
| Concert hall | width 24 m, depth 40 m, height 16.0 m, decay 60%, scatter 70%, Tree, Omni, mics deep 42%, spread 2.0 m, height 3.5 m, angle 60°, plaster (left, right, ceiling), wood panels (front, floor), curtain (back) |
| Glass box | width 5.0 m, depth 5.0 m, height 3.0 m, decay 50%, scatter 10%, air +1 dB, Blumlein, Figure 8, spread 0 cm, angle 90°, glass (left, right, front, back, ceiling), concrete (floor) |

<!-- /presets -->

A preset changes the room and the microphones. The sounds stay where they stand, in proportion to the new size.

## Good to know

- Direct sound is off at first, because the track itself is already in the mix. The distance is still in the echoes: they arrive later and lower.
- The settings of the room and the microphones can be automated. The places of the sounds can't yet.
- To give each track its own place, Room has to be the first effect on the bus. Further effects can follow it.
- The desktop app doesn't have this effect yet. It keeps it in the song and plays the song without it.
