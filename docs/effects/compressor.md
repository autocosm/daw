# Compressor

[Effects](README.md) · [User guide](../daw-user-guide.pdf), page 78 · Code: [`compressor.js`](../../src/compressor.js) and [`fx-views.js`](../../src/fx-views.js)

Turns the sound down when it gets loud, or when another track does. It evens out a voice, adds punch to drums and holds a mix together.

![The Compressor panel](../images/compressor.png)

## The five flavors

Choosing a flavor also moves the knobs to where that kind of hardware sits. They are modeled on how each kind works, not measured from particular units.

| Flavor | Character | Ratio | Attack | Release | Knee | Ignore below |
| --- | --- | --- | --- | --- | --- | --- |
| Opto | Half of it lets go quickly, the rest slowly. Smooth and warm | 3:1 | 10 ms | 70 ms | 12 dB | 20 Hz |
| FET | Catches peaks almost at once and lets go fast. Grainy | 4:1 | 0.2 ms | 60 ms | 1 dB | 20 Hz |
| Clean VCA | Does what the knobs say and adds nothing | 3:1 | 10 ms | 150 ms | 6 dB | 20 Hz |
| Vari-Mu | Leans in harder the louder it gets. Thick and slow | 6:1 | 20 ms | 200 ms | 20 dB | 20 Hz |
| Smooth Bus | Follows the overall loudness, not the peaks | 2:1 | 30 ms | 120 ms | 10 dB | 80 Hz |

**React to** lets another track turn this one down, such as a kick that ducks the bass.

## Settings

<!-- settings:compressor -->

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Flavor | Opto, FET, Clean VCA, Vari-Mu, Smooth Bus | Clean VCA | The kind of compressor. Choosing one also moves Ratio, Attack, Release, Knee and Ignore below to where that hardware sits. |
| Threshold | −60 dB to 0 dB | −20 dB | The level where it starts to turn the sound down. |
| Ratio | 1:1 to 20:1 | 3:1 | How much. At 4:1, 4 dB more going in is 1 dB more coming out. |
| Attack | 0.1 ms to 200 ms | 10 ms | How fast it reacts. Slower lets the hit through. |
| Release | 10 ms to 1.00 s | 150 ms | How fast it lets go again. |
| Knee | 0 dB to 30 dB | 6 dB | How gradually it starts around the threshold. |
| Ignore below | 20 Hz to 500 Hz | 20 Hz | It does not listen to anything below this, so the bass stops pumping the rest. |
| Color | 0% to 100% | 50% | The overtones that the flavor adds. Clean VCA adds none, so there the knob is hidden. |
| Make-up | −12 dB to +24 dB | 0 dB | Raises the result to make up for what was turned down. |
| Mix | 0% to 100% | 100% | Below 100%, the untouched sound plays alongside: parallel compression. |

<!-- /settings -->

## Presets

<!-- presets:compressor -->

| Preset | What it sets |
| --- | --- |
| Gentle | the settings a new one starts with |
| Vocal | threshold −24 dB, ratio 4:1, attack 5 ms, release 120 ms, ignore below 90 Hz, make-up +4 dB |
| Drum punch | threshold −18 dB, ratio 4:1, attack 30 ms, release 80 ms, knee 3 dB, make-up +3 dB |
| Parallel crush | threshold −40 dB, ratio 12:1, attack 2 ms, release 100 ms, make-up +14 dB, mix 35% |
| Bass level | threshold −22 dB, ratio 5:1, attack 20 ms, release 200 ms, make-up +4 dB |
| Pump | threshold −36 dB, ratio 8:1, attack 2 ms, release 250 ms |
| Glue for the master | threshold −14 dB, ratio 2:1, attack 30 ms, release 300 ms, knee 12 dB, ignore below 80 Hz, make-up +1.5 dB |
| Peak catcher | threshold −6 dB, ratio 20:1, attack 1 ms, release 60 ms, knee 0 dB |
| Opto vocal | opto, threshold −24 dB, release 70 ms, knee 12 dB, make-up +4 dB |
| FET drums | fET, ratio 8:1, attack 0.2 ms, release 60 ms, knee 1 dB, color 70%, make-up +5 dB |
| Vari-Mu master | vari-Mu, threshold −26 dB, ratio 6:1, attack 20 ms, release 200 ms, knee 20 dB, make-up +2 dB |
| Smooth bus glue | smooth Bus, threshold −18 dB, ratio 2:1, attack 30 ms, release 120 ms, knee 10 dB, ignore below 80 Hz, make-up +2 dB |

<!-- /presets -->

## Good to know

To compress each part of the sound by itself, use [Multiband](multiband.md).
