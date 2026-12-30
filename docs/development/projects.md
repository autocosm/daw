# Projects on disk

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Where projects live

The open project and its audio are always kept in the app's own storage. Save (⌘S) also writes it to disk, as a folder in
`~/Music/Homemade DAW` or wherever the person chooses. In a browser it is a zip of the same folder, and each place opens what the other saved.
The save window always says where the project goes. `DAW.desktop.access()` tells which of these a window can do, and what would help if it can't. Older
Macs cannot run the current Claude app, so the browser matters most: a page inside Claude's frame cannot ask where a file goes
(browsers forbid it, and `window.open` too), so there the window explains the browser setting that makes it ask.

- `project.json` holds `{app, format, name, saved, files, project}`; `Audio/` holds the original sound files, frozen recordings included, under their own
  names. Saving again writes only new sounds, then replaces `project.json` in one step. Sounds no longer used are left there; nothing in the folder is ever deleted.
- New project offers three starts (`starts` in src/project-view.js): no tracks, starter tracks, or a request to Claude. The starter list begins with
  one track of each kind in `ORDER` (src/app.js) every time, so a new sound source joins it by being added there. The last way chosen is kept as `ui.start`.
- `project.name` names mix exports. It is saved in the project, but naming is not an undo step. `project.volume` is the master fader.
- `project.id` is new for every project started or opened. The file a project belongs to is kept by that id (`files` in src/project-view.js, `ui.file`
  between starts), so that Undo after New or Open also goes back to the right file. Start a project with `project.fresh(name)` inside `edit`, and put
  a saved one in place with `project.swap(json)`. Call `leave()` of the project view first: it asks about unsaved changes.
- "Edited" compares a print of the whole project JSON with the one at the last save. So `toJSON` must give the same text after loading what it gave before.
- Sounds brought in from a folder are marked `disk` in the app's storage, and removed at the next start if the open project does not use them.
- `DAW.desktop.disk()` gives access to the disk. Choosing a folder uses the Mac's own window, through `osascript`.

Exports go to the Downloads folder and never replace a file.

## Demo songs

The Open window lists `DAW.demos` under "Demo songs". They are not files: each is code in src/demo-songs.js that builds the project when it is
opened, so four songs add about 50 KB to the app. `DAW.openDemo(project, demo)` starts a fresh project inside `edit`, so Undo goes back to
the project before. If something fails on the way, the old project stays. A demo has no file on disk: it opens as "not saved" without asking for it,
and once it is changed the app asks before it is left.

- A demo is `{id, name, about, bpm, bars, chords, sounds, write}`. `chords` has one name per bar, or several parted by `|`, and `write(s)` adds
  tracks with the `Score` in src/demos.js: `s.track(type, name, preset, options)`, then `over` (a pattern of chord steps), `line` (a melody written
  as notes), `beat` (drum steps), `lay` and `auto`. `s.room` makes an effects bus, `s.bus` a group, `s.stunt` a trick.
- Presets are named, and a name that is gone throws. So open every demo after renaming or removing a preset, a drum or an effect.
- Tracks lose the reverb, echo and chorus of their preset, since they share rooms on effects buses. That is most of what keeps a song playable. Other
  costly things are unison, long releases, many voices per chord and multiband effects: check the Load meter before the recordings behind it are ready.
- Songs with the Sampler need `samples/`, which is not in this repository. Without it those tracks stay silent and the rest plays.
- Levels were set by measuring each track by itself in every section, not by ear.
