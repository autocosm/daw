# Ask Claude

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Ask Claude

Uses the page's `sample` capability, so each call runs on the account and usage of whoever has the app open. A request is a job in
`DAW.songwriter.jobs`, stored under the key `songs`, one at a time, oldest first. It takes about four calls: a plan as JSON, then drums and bass, harmony, and
melody, each shown what came before. Tracks come in a small text format (patterns, and the order they play in for each section), which
`readTrack` parses leniently. Finished tracks are stored at once, so "Go on" asks only for what is missing. Jobs run only while the app is open; one cut off by closing is
marked stopped and never restarted by itself, since that spends usage.

A project started from a request has a job with `home`, the project's id. The empty timeline shows its progress, and the song is put in by itself
when that project is open and still has no blocks. Otherwise it waits to be imported like any other.

- Notes are kept in quarter notes, and become seconds in `place`, so a song follows the tempo of the project it goes into. An empty or new project takes the song's tempo and time signature.
- A request for tracks that go with the project sends Claude the notes in the loop range or whole song (`describe`), never audio, and remembers the bar they belong at.
- "Import into this project" as soon as it is ready waits for a recording, a drag or a question to end, and leaves the selection and view alone.
- `DAW.desktop.notify` uses the `notifications` permission, only when the window is not in front.

### What plays each track

The plan names a `source` for every track: `midi` for sampled instruments, `drums` for the drum machine, or any other source in `DAW.types` that has settings and
presets. New sources are offered by themselves, described by their `static about`; entries of the schema marked `hidden` or `late` are left out.

- `readSound` keeps only kits, sounds, presets and settings that exist, and falls back to MIDI. `program` is always kept, for .mid files and for "Plain MIDI tracks" in the Import window.
- A drum machine gets its kit, drums the kit lacks, and changed sounds (`setDrums`). Each pattern of the answer becomes a block of its own on the step grid, with swing as the grid makes it.
- Other sources get the preset with Claude's settings on top, and a block for each section.

### Changes to the mix

A request with `make: 'mix'` runs through the same queue (`Songwriter.mix`), and src/mix-writer.js does the rest.

- Claude can't hear. `listen` renders copies of up to four 8-second stretches, chosen so that as many tracks as possible play in one of them, or the loop range. It measures each
  track by itself, the buses and the whole mix: loudness, peaks, width, and nine frequency bands. No audio leaves the computer. `describe` adds every setting.
- The answer is a list of changes in a fixed form: volume, pan, mono or stereo, mute, EQ bands, adding, setting, switching, moving or removing effects, buses, effects buses, sends and routing.
  `read` drops what it doesn't know and holds values to their ranges. A new effect needs nothing here: the instructions are built from `DAW.effects`, its `schema` and presets.
- `T1`, `B1`, `E1` in an answer stand for ids in `job.refs`, so changes still fit after other work in the project. Those that no longer do are left out of the list.
- `apply` makes the ticked changes as one undo step. `project.mark(placed, levels)` lists the strips whose volume, pan, mute and solo go back with it, `'main'` for the master fader. A third argument, `'mute'` or `'solo'`, puts only that back, on every strip (the M and S beside the + above the tracks).
  Ordinary fader moves are still not undo steps.

### Accounts

The page always runs as the account signed in to claude.ai in that browser. src/account.js shows who that is with the `user` capability (scopes `profile` and `email`).
A page has no way to sign in or out, so "Switch account" explains how and links to claude.ai. Never store names or addresses, only show them.
Someone the DAW is shared with uses their own account and limits by themselves.
