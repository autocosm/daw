# Exporting and mastering

Developer notes. The map of the code is in [`src/`](../../src/README.md), and how to use the Mastering view is in [Mastering](../mastering.md).

## Exporting

- "Set the loudness" is off, or on with a goal from -18 to -8 LUFS (`set.loud`, `set.goal`). `DAW.master(mix, {lufs})` raises or lowers the
  finished mix and holds true peaks under -1 dB with a look-ahead limiter. It never limits by more than `DAW.Goal.most(lufs)`, so a very
  dynamic mix can stop short of a loud goal (`short`), and the window says so.
- `DAW.renderBuses` gives a file for each bus, and the window adds one for what is on no bus. A bus that plays into another is in both files. The master's own effects
  are left out, so without such nesting the files add up to the mix as it goes into them.
- `effects: false` renders with every effect bypassed. The project itself is not touched.

`DAW.renderMix` builds a second engine on an `OfflineAudioContext`, loads a copy of the project into it and runs the
same transport. A new source or effect is therefore exported without extra work, as long as it makes its nodes
from the `ctx` it is given, keeps no nodes or impulse responses shared between contexts, and takes its times from
that `ctx`'s clock. The whole song keeps its last echoes, up to 12 seconds. A loop range comes out at its exact length.

## Mastering
"Switch to Mastering" in the project menu bounces the mix and opens the Mastering view, "Switch to Mix" goes back.
- The bounce is the mix ahead of the master's effects and volume, 32-bit floating point, stored as a long sound (src/reel.js) under
  `bounce-<id>`, stems under `bounce-<id>-<strip id>`. It stays out of saved projects. When it is missing, the switch makes it again
  and keeps the settings. Bounces of other projects are deleted at the next start.
- `project.mastering` (project JSON 23) keeps `{bounce: {id, rate, length, at, printed, marks, stems}, earlier, volume, loop, effects,
  lanes, goal, stems, version, others, reference}`. `printed` means that the master's effects of the mix are in the bounce. Otherwise the chain starts as a copy of them,
  automation included. The mix keeps its own either way, and Undo in the mix leaves `mastering` alone.
- `DAW.Mastering` has a `desk`: a second audio context, Engine, Project, Transport, Automation, Rest and Load. So effects, their
  editors and undo need no second version. `live()` in src/app.js is the one the header works on. Only one of the two contexts runs,
  and the long sounds of the other leave memory (`DAW.Reel.empty`).
- A chain of effects made for the mix works here as it is. A new effect only needs a picture for its tile: `GLYPHS` in
  src/mastering-view.js. `host.tracks()` is empty here, which hides the lists of tracks to react to.
- Before | After: Before is the bounce past the chain, held back by `engine.latency`, and turned up or down by the difference in
  loudness (LUFS). Before stops short of distorting.
- `clip.whole` keeps the transport from fading in the first 3 ms, so that a song may begin on a hit. With that, bounce plus chain is
  the mix to about -100 dB, as close as two renders of the same mix.

### Stems
Every strip that plays into the master (`mastering.tops`: buses, and tracks on no bus) can be a stem of its own or share one, up to
`Mastering.MOST`. Each stem is a channel of the desk's project with one long clip, so M, S, effects and undo are the usual ones; its
volume is the trim, -6 to 6 dB. A stem is rendered with the whole mix playing, so ducking and sends sound as they do in the mix, and
what a stem sends to an effects bus is in that stem or in the effects bus's own, never in both. All stems at zero add up to the one
file, to about -100 dB. A new bounce keeps the settings of stems that still exist.

### Numbers for the whole song
The meters, the loudness line on the wave, "Set to goal" and Export all start from one render of the chain without its last Maximizer
(`mastering.cache`), made in the background about a second after the last change. `DAW.limit` then runs over it, which takes about
a second for a song, so changes to the Maximizer show at once. That is why the file has the loudness the meters promise. In long
songs `glimpse` matches Before and After from short parts first. Solo is for listening only: numbers and files leave it out. Mute counts.
- `DAW.Survey` (src/loudness.js) collects loudness, true peak, range and how well the sides match in one pass.
- A goal is a number in LUFS, in tenths (src/goal.js). `DAW.Goal.RANGES` has the names and texts: Natural from -18, Open from -17, Streaming from -15,
  Full from -13, Loud from -11 and Smashed from -9; a border belongs to the louder one. `clean` reads a saved goal and also takes the names from before
  2026-12-29 (`open` -16, `stream` -14, `loud` -10). `most` is how far the limiter may go: 12 dB, and 24 dB for Smashed.
- `DAW.goalSlider(get, set)` is the slider, and `DAW.goalButton` a button that opens it, for the meters, the Maximizer in the mix and the chain
  presets. It ends at -12 until its … button is clicked, unless the goal is louder already.
- Export (`DAW.masterExporter`) limits at the rate of the bounce, converts with `DAW.resample`, and turns the file down by the last
  bit if conversion made a true peak cross the ceiling. An MP3 can peak a few tenths higher once decoded.

### When the mix changed
`DAW.Marks.take` makes a fingerprint of each strip (sound, four beats at a time, effects, level, pan, automation, sends, routing) and is saved
with the bounce as `marks`. `mastering.news()` compares it with the mix as it is now and gives a row for each stem: `same`, `changed`, `new`
or `gone`, with the reasons in words. A stem also counts as changed when something it reacts to changed ("Hears Drums"). Names, colors and
freezing don't count. A new setting that changes the sound of a strip must be in what `take` collects, or a change to it goes unnoticed.
- `mastering.update(rows, keep)` renders whole stems, only those asked for. A stem that stays points to its old file (`of`, the id of the
  bounce it came with) and keeps that bounce's `marks` of its own. The chain, trims and effects of stems stay. Files go when neither
  `bounce` nor `earlier` uses them.
- `earlier` is the bounce before the last update or bounce. New | Earlier swaps the sound only (`swap`), never the settings.
- Bounces from before project JSON 23 have no marks, so nothing is said about them until the next bounce.

### Versions
A, B and C are three masters of one bounce: chain, trims, stem effects, goal and automation, each with an Undo of its own (`shelf`). The one in
use is in `project.mastering` itself, the others in `others`. `known` keeps the numbers of versions heard before, so switching shows them at once.

### Reference song
`DAW.Reference` keeps a song under `reference-<id>`, and the last five in the list `references`, for all projects on this computer. It skips the chain and is turned
down (or up, short of distorting) to the loudness of the master. It starts at its loudest ten seconds until a mark is set, plays only
while the transport does, and is never exported or put in a saved project's zip.

### Ask Claude, for the master
`DAW.masterWriter` sends the settings and measurements of the bounce and the chain, plus the request and the goal, never audio. Answers may trim
stems and add, set, move, switch or remove effects; `read` drops the rest and holds values to their ranges. The review lists every change with a
tick box, and applying them is one Undo step. The gain of the Maximizer never comes from Claude: the goal sets it afterward.

### Chain presets
Presets for the whole chain of the master, in `src/chain-presets.js` (`DAW.Chains`) and its windows in `src/chain-presets-view.js`. A chain is
`{name, at, goal, effects}`: the effects as in a project, how loud the bounce was it was made for, and the loudness goal.
- `BUILT` holds the ready-made ones, written as effect, preset and changes to it. They are made for a mix at -18 LUFS (`AT`); on the example their compressors
  take off 1 to 2 dB, and each one reaches its goal. Give a new one a `does` text for every effect.
- `fit` puts a Gain Stage first (or moves the one that is there) when the song is louder or quieter than what the chain was made for, so that compressors and
  saturation work as hard as they should. Then the Maximizer is set to the goal by measuring the whole song. All of it is one undo step.
- `match` finds the name of the chain by comparing settings, so nothing about it is saved with a project. It leaves out the Maximizer's gain and a plain Gain Stage at the start.
- Those somebody saves are in `DAW.files` under `chains`, for every project in this browser. As a file one is JSON with `kind: "homemade-daw-chain"`; `clean` keeps only
  what this version can use.
- Automation and the effects on single stems are not part of a chain.
