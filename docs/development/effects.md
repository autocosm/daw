# How the effects work

Developer notes. The map of the code is in [`src/`](../../src/README.md), and what each effect does for a musician is in [Effects](../effects/README.md).

## Adding an effect

A channel's sound goes source, effects in order, pan, volume. To add an effect such as a tremolo:

1. Extend `DAW.ParamEffect` (src/effects.js) with a static `type`, `label`, `schema` and `presets`. Connect
   nodes from `this.body` to `this.wet`, and send `this.params` to them in `apply()`. src/saturation.js is a short example.
2. Call `DAW.registerEffect(YourEffect)`. It then appears under +, under Other until `KINDS` in src/app.js says what it is for. It is added at the end of a chain, or in front with `static first = true`.
3. Draw its picture in `PICTURES` in src/fx-views.js, or pass one to `DAW.knobView`; the knobs come from the schema. Something as custom as the EQ
   extends `DAW.Effect` and supplies its own `DAW.effectViews[type]`, as src/eq-view.js does.

Its presets come from `DAW.presetChoice(effect, host, done)`, which an editor puts among its tools. In Mastering that is a dropdown. In the bottom panel `host` has `presets`,
so the dropdown is hidden and `drawSide` in src/app.js lists the presets on the left, under the effect's name.

If it makes the two sides differ from each other, as a stereo chorus does, return true from `widens` while it does, so that a
mono track keeps that width.

An effect that changes nothing is unplugged, and a channel sleeps once it has sounded out, so say how the effect ends and begins:
`tail` is how many seconds it sounds on after its input ends (be generous), `warmth` how long it needs to sound right after a
start (only if more than a few hundredths of a second), and `woke()` runs when it is back at work, for anything that kept its own time.

If an effect holds the sound back, return the time from `latency` and delay its `dry` path to match. The engine
then holds the other channels back too, so everything stays in time.

`DAW.engine.main` is the master: it has the same `effects`, `addEffect` and `setEffects` as a channel.

## Reacting to another channel

Set `effect.key` to a channel's id and call `engine.route()`. That channel's sound, after its effects and before
its volume, arrives at `effect.keyIn`. `DAW.Follower` turns it into a gain signal. The compressor works this way.

In the EQ every node has its own: `eq.setBand(i, {key, duck, threshold, attack, release})`, then `engine.route()`. The two halves
of a split node share all of these but `duck`. A track is joined to the EQ once, however many nodes listen to it
(`listenTo`). `show` is the channel its graph draws, which need not be one that ducks it. Before project version 12
the whole EQ had one `key` and one `ducking`; `EQ.update` gives those to each band that ducked, so old projects sound the same.
A new follower starts closed for a tenth of a second, so `build` lets the chain before it play on for that long.

The EQ runs on the browser's built-in filters, and level detection on its built-in compressor. `stageDb` repeats their formulas to draw the curve.

`source.toJSON()` and `source.fromJSON()` save and restore a module's settings.
Messages take an optional `time` in seconds on `engine.ctx`'s clock, for a sequencer to schedule ahead.

## Linear phase, and sound that comes later

In the EQ, `linear` is '' or the quality, 'low', 'medium' or 'high': 4096, 8192 or 16384 samples (twice that above 64 kHz). The bands are then
one answer for `DAW.Fir` with the same level at every frequency and no turn, so the sound comes out half that many samples late, whether the EQ is on or not. Left,
right, mid and side go into one convolver with four channels. The low quality is less exact at the bottom: a low cut at 60 Hz with 24 dB per octave is 9 dB short at 20 Hz, medium 3 dB, high 1 dB.
A band that ducks changes all the time and stays an ordinary filter after it.

`DAW.Fir` crosses over from one answer to the next up to about ten times a second, so knobs and automation move in small steps. `DAW.answers` makes the answers from levels and phases.

`Engine.route` lines everything up: strips where they meet, sends, and also what effects listen to. An effect that reacts to a later channel makes its own
strip wait at the entry (`held`), and a key that would come too early is held back (`Effect.listenTo(tap, wait)`). `Effect.settle` calls it when `latency` or `heeds`
change. A delay or a convolver that holds the sound of a track goes through `DAW.stereo`: the browser takes a silent input for a mono one, and would play the rest
of a stereo sound in mono. An oversampled bend with an offset in front of it needs the same, since it starts anew when that happens, which clicks. A strip can be held back by up to one second. `engine.latency` is how late the whole mix is; `transport.heard`, the metronome and stage cues allow for it, and exports cut it off.

## EQ bands

Bands 0, 1, 6 and 7 of `eq.bands` always are the low cut, low shelf, high shelf and high cut, shown as icons. Bands 2 to 5 are the nodes
numbered 1 to 4, each a bell or a notch. `eq.split(i, 'left')` splits such a node: band i then works on the left and band i + 6 on the right,
each with its own settings but of one kind (setting `type` on either sets both). The editor keeps one button for the node and shows a row of
knobs for each side; in the graph the two are 2.L and 2.R. With `'mid'` they are mid and side, and `'both'` makes the node whole again with the settings
of band i. Bands 8 to 11 exist only while their node is split (`eq.exists(i)`). `eq.label(i)` is what a band is called.

EQs saved before this had eight bands of any kind. `EQ.update` turns one into the same sound today, and into two EQs in a row if it has more
bands of one kind than there is room for. Any effect may have a static `update(saved)` that returns a list like that.

A band's `place` is `both`, `left`, `right`, `mid` or `side`. The cuts and shelves can work on one part alone. Bands for both sides run first, then left and right, then mid
and side. `eq.totalDb(f, add, part)` gives the curve one part goes through. `eq.setPart(part)` is what the editor's Part
switch sets: the part whose curve and spectrum are shown. It never changes the sound and is not saved.

The row above the picture stays one row down to a window of about 1,000 pixels: it holds what changes the sound or the view (preset, View, Phase, Part, Show track), and the lists in it
narrow first. What only changes the picture, Analyzer and Range, is in the picture's upper corners (`.plot-tools`), under the nodes, so that a node there can still be picked up.

## Compressor flavors

`flavor` is `opto`, `fet`, `vca`, `mu` or `bus`; the list at the top of `src/compressor.js` says how each differs. `vca` is the
compressor from before flavors existed, so older projects sound as they did. Choosing a flavor also moves ratio, attack,
release, knee and "Ignore below" to where that hardware sits. They are modeled on how each kind works, not measured from units.

## Graphic EQ and Gain Stage

The Graphic EQ is the light one, for broad strokes late in a chain: ten bell filters an octave apart, `g31` to `g16000`, each named after its frequency.

- `curve` says how neighbors act together. With `exact`, `solve` works out what each filter has to do for the sound to end up where the sliders are.
- Only filters that do something are connected (`thread`, `has`). One comes in and goes out at 0 dB, where it changes nothing. Each costs about 0.06% of a
  processor core on a server, all ten with Color a little less than the big EQ's 1.1%.
- `color` crosses over to a curve that is driven harder the higher it is. It is not oversampled, since what it adds is low and few.
- `keep` turns the whole so that music with an even spectrum stays as loud (`evened`). It is worked out from the curve and does not listen.
- `answer()` gives the level at any frequency, as the picture shows it.

The Gain Stage has gain, polarity, sides, mono and a low cut. All but the low cut are four gains (`matrix`), so switching fades over in a moment.
It goes to the front of the chain when it is added, because of `static first`. Set gain in its editor listens to 5 seconds of sound, leaves out pauses, and brings
the whole to `AIM`, -18 dB, unless that would take the peaks over `MOST`, -6 dB. The export window says so when the master is in mono.

## Width
How far the sound spreads, for up to four bands beside each other (`bands`, `split1` to `split3`). The header of `src/width.js` has the arithmetic.
- Each band has `width` (0 mono, 1 as it is, 2 sides twice as loud), `spread` (new width made from the middle, so it works on a mono sound too), `pan` (moves only that band)
  and `on`. For all of them: `all`, `under` (Mono below), and `style`, which makes the new width by turning phases (Smooth) or with a short `delay`.
- The middle always goes out as it came in, so the mono sum stays the same whatever the settings.
- The second half of the crossovers, for spread, gets sound only while something spreads. The cost is 2% of a server core without it and 2.7% with it.
- `hear` (Hear in mono) and `listen` (one band) are for listening: never saved, never exported, and off when the editor closes.
- The editor (`src/width-view.js`): on the left the bands by frequency, with a handle each for width, spread and pan, borders on the rail below, and where each frequency sits between
  left and right. "In mono" is how much of a band disappears there. On the right the stereo picture as dots, rays or X/Y, how alike left and right are (+1 to -1) with its last ten seconds, and the balance.
- "Set borders" listens for 5 seconds and puts the borders where the sound has the least. "Make mono-safe" listens for 5 seconds and narrows bands that lose more than they should.
- Project version 23 had three fixed ranges (`low`, `mid`, `high`); `static update` and `static renamed` (for automation) turn them into bands.

## Phase Control

Turns, flips and shifts a sound without changing how loud any frequency is, and measures how well two sounds go together. `place` says
what it works on: all, left, right, mid or side.

- Polarity, Time and Width are gains and two delays, one for what is worked on and one for the rest (`ways`). They take no time.
- Rotate, the four turns and Mono below are one recorded answer (`answers`, `DAW.Fir`). It exists only while one of them does something (`needs`), and
  makes the effect 43, 85 or 171 ms late at 48 kHz, by `quality`. The curve of all turns together is `Phase.turned(params, f)`, in degrees.
- Earlier than recorded is only possible by having everything else wait: a negative `delay` makes the effect 30 ms late, and the sound less so.
- `key` is only compared with. It changes no sound, but it is held back like any other key, so both are seen as they are heard.
- `check('mono' | 'side')` is what Hear does. It is not saved, and ends when the editor closes.
- `DAW.Compare` measures: `compare` adds one look at two sounds to sums of their spectra, `bands` gives them by sixths of an octave, and `solve`
  finds the delay and the polarity by cross-correlation and, with `fit`, the turns that fit best. Align time and Match phase in the editor listen a
  dozen times and need `alike` to be at least .3.

## Multiband compressor

Multiband (type `multiband`) has up to six bands. Each can be anywhere and as wide as you like; bands may touch, overlap or leave gaps, and what no band covers
is left alone. All of a band's settings end in its number (`threshold3`), so that knobs, automation and presets work as in any other effect. `on3` is `none`, `on` or `off`.

- **The rule** is `Multiband.law`, for the sound and the picture alike. `mode` (compress or expand) and the sign of `range` make four ways: loud parts down, quiet
  parts up, quiet parts down (a gate) and loud parts up. The gain never goes past `range`. `amount` scales the ranges of all bands.
- **Natural phase**: the filters stand still, and only how much of what they let through is added moves (`stages`, `raise`). At rest the sound is unchanged,
  phase and all, and nothing is late. Turning the gain of a browser's shelf filter fast makes thumps, which is why it is not done that way.
  Narrow bands are bells, wide ones two shelves, so the edges are soft: at an edge about half of the gain is reached.
- **Linear phase**: `DAW.Fir` takes each band out, and what differs is added. Edges are as steep as `steep` says and bands that touch add up exactly.
  It comes 46, 93 or 186 ms later, and the other tracks wait.
- **Levels** come from one `DAW.Follower` per band (two for "L and R apart"). Its third argument puts a clip and a drawn table between the level and the compressor
  inside it, which is how upward and expanding bands are made out of a downward one. A band reacts to itself, to other frequencies (`from`, `to`) or to another track.
- `ahead` delays the sound against the levels. `phase` and `ahead` are `fixed`: they change how late it is, so they can't be automated.
- `change` sets several settings as one, so that an edge two bands share moves once. `listen(n)` plays one band alone as it comes out, `listen(n, true)` what it reacts to, `moving(n)` is its gain now, `level(n)` its level.
- **Set thresholds** listens for 5 seconds and puts each threshold where the band does about half of its range on what plays. **Match level** listens for 5 seconds and sets
  Output so that it is as loud as without the effect.
- `heft` tells the load meter how heavy it is, by bands and phase. A band that can't do anything (range and gain at 0, or off) is not built.
- Presets are written with `set` and `each`. Their levels were measured with made-up sounds, so that switching one on changes the loudness by less than 1 dB, but for "Quieter strings and frets", which is about 3.

## Noise Gate

Noise Gate (type `gate`) has three modes: `gate` is a switch, `expand` turns down the more the further a sound is below the threshold, and `duck` is the switch the other way round.

- **The switch** has no code that runs for every sample. A `WaveShaper` marks every sample over the threshold, a convolver whose answer is all ones (`ones`, as long as Hold)
  counts the marks of the last moments, and any at all mean open. What comes out goes back 128 samples late and turns the level up, which is how it closes lower than it opens (`close`, Hysteresis).
- **The fade** is a `DAW.Follower` that gets the switch as its level: its attack opens and its release closes, in a straight line in decibels. `closing` turns seconds into the release to ask for,
  as measured. The gain of an open gate is far too small for one table, so two share the way (`map`, `near`, with the fixed curves `FAR` and `NEAR`). `depth` scales it to Range, as a gain that glides. Attacks under 2 ms are too short for the detector, and come from the switch itself (`quick`).
- **The expander** follows `Gate.law`, for the sound and the picture alike, and uses the detector as Multiband does.
- **The sound** goes through no filter. What is to be taken away is subtracted (`raise`), so that an open gate changes no sample, and `range` 80 is silence.
- It reacts to itself or to another track (`key`), between `low` and `high`, for both sides together or for each (`link`). `ahead` delays the sound against the levels and can't be automated.
- `listen('key')` plays what it reacts to, `listen('taken')` what it takes away. `reduction` is how far it is turned down now.
- A new Hold is built beside the old one, which goes on until the new one has heard as much. A new mode does the same for a tenth of a second. So does a jump of the expander's rule (`leaps`), which would click.
- Range makes silence at 80 dB only; presets that need another track are in the group `Gate.OTHER`.

## Envelope Filter

Envelope Filter (type `envelope`) moves a filter with the playing. Where the filter stands is one number, the place, from 0 (Rest) to 1 (Peak). `mode` says what sets it: `follow` the level, `hits` each new hit,
`trigger` anything over Start, `pedal` a knob that automation can play like a wah.

- **The place.** The level goes through a table (`turn`), which turns it into one from which the detector (`DAW.Follower`) always gives the same range. So Attack and Release take equally long wherever Start, Full
  and Bend are, and a new table does not click. The table `decode` turns the detector's gain into the place, and that moves `detune` of the filters by the cents between Rest and Peak. `Envelope.reach` is the same rule for the picture.
- **Hits and Trigger** put a switch before the detector: a sample over the threshold counts for as long as Hold, with a convolver of ones as in the Noise Gate. For hits the level is first evened out by a slow detector, so a hit counts when it is twice as loud as what came just before.
- **The filter** is one of `TYPES`: one or two filters of the browser in a row, or three side by side for Talk, whose `VOWELS` are pairs of resonances. `response` works out the curve for the picture. Low cut leaves what is below it alone.
- **Two sides** are built only when L and R are apart or Spread is above 0. A new type, slope or place of the drive is built beside the old one and faded in.
- Drive runs at four times the sample rate and takes 192 samples. Everything else waits for it, dry sound included, so the filter begins to move before the hit arrives.
- The browser's detector can't release slower than about a second, so that is the longest Release.
- Release and Attack are calibrated in `times`, by measuring. Presets for the pedal are in the group `Envelope.PEDAL`, those that need another track in `Envelope.OTHER`.

## De-Bleed

De-Bleed (type `debleed`) takes the sound of another microphone (`key`) out of the track it is on, in two steps. Both need what `learn` found out, which is saved with the effect as `learned`.

- **Learning.** `Debleed.learn` renders both tracks without a sound (`DAW.renderProbe` in src/export.js: what comes into the effect, and what it hears of the other track) and hands them to `DAW.Debleed.learn`. That looks for the filter which
  turns the other sound into the bleed: 8192 samples, from 20 ms before to about 165 ms after, one for each side. It is a least-squares fit over the moments with only the bleed. Moments with a sound of their own count for less, by what is left in
  them, and `keep` holds the filter back from passing on what the other microphone picked up of the wanted sound. Solved with correlations and conjugate gradients, in pieces, so the page goes on.
- **Cancel** is that filter in a `DAW.Fir`, taken away from the sound. Length and the range cut it in `filter`. When the fit takes out less than 1 dB, there is no filter (`high` is 0): the bleed comes from everywhere at once.
- **Duck** is an `AudioWorklet` (src/debleed-core.js, with the same three ways in as the Maximizer's). It works on pieces of 2048 samples, or 512 with Detail on Fast, and turns down each frequency that doesn't stand out over the expected bleed: the
  other sound's level times what was learned (`first` before and `left` after Cancel), Sensitivity and the points. Its settings come as steady signals beside the sound. Pieces that nothing is taken from are put together as they were.
- **Time.** The sound comes out 2048 samples and 20 ms late, whatever is set. The other track is needed that much sooner than the sound comes out: `Effect.sooner`, which `Engine.route` takes into account.
- `compare` lets the sound past the effect without switching it off, for A/B. Solo in the editor sets the solos of the two tracks themselves.
- Project files keep version 24. `learned` takes about 22 kB for one side of each microphone.

## Solo beside a band

`DAW.soloMark` (src/modulation-view.js) puts an S beside the picked node of a picture. A click keeps the solo on until the next click, holding it down plays it that long, and moving it sideways
meanwhile moves the band. It goes to whichever side has room. EQ, Multiband, Width, the Noise Gate, the Envelope Filter and De-Bleed use it, together with their own Listen button. In Multiband S plays the band as it comes
out (`listen(n)`); when the band reacts to something else, Listen plays that (`listen(n, true)`).

## Maximizer
A limiter with the settings a master needs: `gain` (Loudness), `ceiling`, `ahead` (Look-ahead, 0 to 8 ms), `release`, `link` and a
character. It has `static last = true`: `addEffect` puts it at the end, and Mastering keeps it there.
- `DAW.Limiter` is plain arithmetic, used three ways: in an AudioWorklet (from the file, or from a blob when a page may not load the
  file), in a ScriptProcessor when there is no worklet (later, and it can click when the page is busy), and directly by `DAW.limit`.
  `DAW.limiter.way` tells which. All three give the same samples to about -100 dB.
- Two stages: the look-ahead one turns down smoothly before a peak arrives, a quick one of 1.5 ms catches the rest. The delay stays
  the same (about 10 ms) whatever Look-ahead says, so moving it never shifts the song. `effect.latency` reports it.
- Peaks are read between samples too (four times oversampled).
- Settings travel to the worklet as extra audio channels, so automation is as exact as anywhere.
- `goal` is saved with the effect. "Set to goal" uses the whole song in Mastering (`host.reach`) and listens for a few seconds in the
  mix. It stops at 12 dB of limiting and says so. "Same loudness" takes the gain back off for listening; it is never saved or exported.

## Advanced Reverb

The simple Reverb (`reverb`) is unchanged beside it. Both are convolutions, so the cost while playing grows with the length of the decay. `DAW.spaceImpulse` makes the room:

- `wash`: noise in frames, where every frequency falls at its own rate (`decayAt`: Decay, the style, Brightness and the six decay bands `band1` to `band6`)
- `springs`: the Spring style, worked out for all frequencies at once: a wave runs back and forth and its highs arrive later each time
- `walls`: the first echoes, from the mirror images of the sound in a box as large as Size. Distance sets how strong they are and how slowly the rest builds up
- Thickness sets how soon single echoes run into one another; above 60% there is also a little overdrive on the way in (`heat`)
- `shape` cuts the room off after `hold` seconds (Gated) or turns it round (Reverse)

Settings that change the room are in `COARSE` in src/automation.js, since each step makes a new one. Rooms are kept for a while in `kept`, because prints and exports ask for the same.
Everything after the room acts at once: Movement, the equalizer (`eqFreq1` to `eqFreq7`; bands 2 to 6 work on both, the middle or the sides), Width, Duck and Freeze. Each has nodes only while it is used.

Freeze closes the way in and lets what is ringing go round in four loops that lose nothing. It is silent while the song stands still (`played`, called by src/rest.js). A track with
Freeze on or automated is never recorded in the background, since what it holds depends on all that came before.

`uses(id)` says whether a hidden setting belongs to a band that does something. Automation and Ask Claude list only those.

An effect whose wave depends on automated settings names them in a static `pace` and works out where the wave is in `travel(walk)`; see `Lanes.walk`.

## Saturation types

Each type is a curve in `SHAPES` (src/saturation.js). `MORE` holds what a curve cannot say: how far it reaches, how much of the Drive
knob it takes, and `lean`, a low shelf before the curve that is undone after it, so that lows bend more (Iron) or less (Pentode, Diode).
Kernel is three curves in parallel, each with a filter of its own. `tube` is shown as Valve. A new type needs a curve and a line in `kind`;
its level is matched by `balance`.

## Distortion

Distortion (type `distortion`) is built like a guitar rig: filters, one or two bends, filters, a gate, a cabinet. Saturation stays the gentle one.

- `VOICES` holds the nine voices: their curves, the gain in front of each, how Drive is shared between two, and the fixed filters around them. A new
  voice is one more entry. The curves are drawn once per voice; Drive and Lean are a gain and an offset in front of them, so automation can move both.
- `balance` works out what the bends do to a sound that dies away, and evens it out, so Drive changes the sound more than the loudness.
- `CABS` are seven filters each, all of the same kinds, so that one glides into the next. `loud` evens them out. `mic` moves from the middle of the cone to its edge.
- `clean` sends what is below a frequency past everything, with a crossover of 24 dB an octave that adds up evenly.
- The gate uses a `DAW.Follower` on what comes in. The bends are 384 samples late, so it is open before the sound arrives.
- `before`, `after` and `box` list the filters, for the sound and for the picture alike.
- The levels of the presets were measured, each with a made-up instrument of the kind it is for, so that switching it on changes the loudness little.
- A third entry in a preset, as here, is the group it is listed under.

## Phaser, flanger and chorus

All three extend `Modulation` (src/modulation.js), which has the slow wave that moves them (`Sweep`), its speed in Hz or in note
lengths, and Low cut, below which the sound is left alone. The wave's place comes from the song's position: `engine.setClock` tells
effects the tempo and where playback started, through `follow(clock)`. So a bar sounds the same every time, exports match playback, and
bus files add up to the mix. Going round a loop does not move the wave.

A feedback loop of audio nodes cannot be shorter than 128 samples, too long for a phaser or a short flanger. The phaser has no loop: its
response with feedback is factored into resonant filters that all move together (`sections`). The flanger's loop is written as
(1 + x)(1 + x²)(1 + x⁴)(1 + x⁸) / (1 - x¹⁶), so the only real loop is sixteen delays long. Both were checked against sample by sample models.
Chromium runs a loop 128 samples late; `lag` measures that when the app starts.

`response(f, where)` is the exact effect on a frequency, which the picture draws. In a picture, `points` makes the nodes to drag: each says
where it is (`at`), and what settings a place stands for (`to`). `DAW.knobView(picture)` builds an editor around any such picture.

## Rotary

A crossover feeds a horn and a drum. Each has a motor (`Rotor`, a `Sweep` whose speed runs up and down towards its goal), and two microphones hear
both through a moving delay (the pitch), a moving level, and for the horn a bright and a dull part that trade places as it turns. A quieter, later
copy stands for the wall behind. Speed-up is the time the horn takes for 95% of the way; the drum takes 4.2 times that. When Speed is automated, `travel` goes through
the song from its start to know how far both have turned.

## Ring Modulator

The sound goes into the input of a gain, and the carrier into its `gain`: that multiplies them. Shift up and Shift down use two rows of allpass
filters (`QUARTER`) a quarter turn apart, times a cosine and a sine, so that only the higher or the lower of the two new tones is left. Choosing
a track under Carrier multiplies with that track (`keyIn`) instead of the oscillator.

A carrier turns far too fast to be moved into place like the phaser's wave. `restart` works out where carrier and sweep stand at a place in the song and
builds new oscillators that begin right there, and the old ones fade out within 6 ms. `on_` is that sum: the browser adds up a changing frequency from sample to
sample, which differs a little from the exact integral and is allowed for. An oscillator is started a hundredth of a sample early, or rounding makes some start a sample late.

## Delay

Five kinds share one set of settings: echo, ping-pong, a time for each side, slapback, and up to 16 steps with a level and a pan each
(`level1` to `level16`, `pan1` to `pan16`). Times are in note lengths (`note`, `noteR`, `step`: numbers in the lists `Delay.NOTES`) or in seconds
(`time`, `timeR`, `stepTime`); `sync` says which. `slap` is always in seconds.

Each repeat passes the filters and the warmth again. What is heard comes from a delay outside the loop, so that the 128 samples by which
Chromium runs loops late (`DAW.loopLag`) never show. Ping-pong runs the sum and the difference of the sides in two loops of their own, and turns
the difference over at each pass: that swaps the sides without a loop through both. Delays are whole samples long, or every repeat would lose treble.
Another kind or note length builds new nodes (`plan`), and the old ones ring out without new sound. Another time in seconds, or another tempo,
bends the pitch for a moment, as on tape. `echoes(until)` lists every echo; the picture draws from it.

A setting with `hidden: true` in a schema has no knob, because the picture has it, and `called(params)` changes a knob's name.
