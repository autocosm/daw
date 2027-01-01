# The interface

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Screen density

The interface is dense on purpose: 13 px text, 29 px buttons, no help text on hover. Standard commands are icon buttons
(`data-icon` in index.html, shapes in `ICONS` in src/controls.js) and always need an `aria-label`. Row height is `timeline.row`,
set with `timeline.zoomRows`; below 54 px a track header folds into one line (`.slim`).
Track and bus names are `DAW.nameField`: part of the surface that selects the track until a double-click (or Return) starts editing.

### The Sound panel

It is wide and low, so a sound's settings run left to right. `drawEditor` in src/app.js makes one `.group` per
`group` in the schema, as wide as its number of knobs, and the groups wrap into rows. In styles.css `--cell` is a
knob's width and `--dial` its size; both follow the panel's size. All knobs of Subtractive show without scrolling from
1280 by 720 up; below that the panel scrolls down. In a schema, `short` is a shorter label to show (screen readers
still get `label`) and `icons: true` draws wave shapes as small icon buttons.

### The tabs

They read like the way of the sound: Sound, Piano roll, then a tab for each effect in order, and + for one more (`drawTabs` in src/app.js). `ui.view` is still
'effects' (or 'master') for all of them, `chosen` has the effect, and `adding` is true while + is open, which also shows when a chain is empty.
When room runs out, all tabs first shrink from 144 px to their names. After that the effects scroll sideways between the other tabs, which stay put: the row fades where
there is more, the wheel scrolls it, the open tab is brought into view, and an "All 12" button lists the chain (`edges`, `reveal`).

## Light and dark

One button beside the account flips between light and dark (`src/theme.js`, `theme.css`). A window starts in the computer's mode and follows it until the button
is used; then the choice stays in that browser. There is no third "same as system" setting, on purpose. The mode is `data-mode` on the root element, and wins over `data-theme`, which claude.ai sets.

- Colors of the casing come from `--case`, `--ink`, `--soft`, `--line`, `--key` and `--lane`, or `light-dark(a, b)`. Track colors, the display on top and the pictures of effects are the same in both modes.
- A canvas reads its colors when it draws. One that draws only after a change needs its `dirty` set in `show` of src/theme.js.

## Words that fit any computer

What a person reads in the app never assumes a Mac: "your computer", "Show in folder", "General MIDI". Write shortcuts with a Mac's signs (`⇧⌘S`)
and pass them through `DAW.keys(text)`, which turns them into `Ctrl+Shift+S` elsewhere; menus do that by themselves. `DAW.system` is 'mac', 'windows' or '',
for the rare instruction that has to differ, such as where the bank of instruments is (`BANKS` in src/app.js).
