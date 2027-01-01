# The interface

Developer notes. The map of the code is in [`src/`](../../src/README.md).

## Screen density

The interface is dense on purpose: 12 px text at the normal size (13 px in the stylesheets, see [Interface size](#interface-size)), 27 px buttons, no help text on hover. Standard commands are icon buttons
(`data-icon` in index.html, shapes in `ICONS` in src/controls.js) and always need an `aria-label`. Row height is `timeline.row`,
set with `timeline.zoomRows`; below 54 px a track header folds into one line (`.slim`).
Track and bus names are `DAW.nameField`: part of the surface that selects the track until a double-click (or Return) starts editing.

### The Sound panel

It is wide and low, so a sound's settings run left to right. `drawEditor` in src/app.js makes one `.group` per
`group` in the schema, as wide as its number of knobs, and the groups wrap into rows. In styles.css `--cell` is a
knob's width and `--dial` its size; both follow the panel's size. All knobs of Subtractive show without scrolling from
1280 by 720 up; below that the panel scrolls down. In a schema, `short` is a shorter label to show (screen readers
still get `label`) and `icons: true` draws wave shapes as small icon buttons.

### The lower panel

It shows the **Rack** (the sound, notes and effects of a track) or the **Mixer**. The button at the right end of their row hides all of it, with the piano, and shows it again (`showLower` in src/app.js).
`ui.low` is kept with the window, and `seen()` is then ''. While it is hidden:

- Rack, Mixer, X, and whatever asks to see something down there (a double-click on a block of notes, opening an effect) show it again: they go through `show` or `showMixer`. Adding a bus or changing a sound source leaves it hidden.
- Nothing in it is drawn, and Delete never means notes in the piano roll. Ask `seen()`, not `ui.console` or `ui.view`, for what is on show.
- The line of messages, `#log`, moves from beside the piano into the row that stays.

### The tabs

They read like the way of the sound: Sound, Piano roll, then a tab for each effect in order, and + for one more (`drawTabs` in src/app.js). `ui.view` is still
'effects' (or 'master') for all of them, `chosen` has the effect, and `adding` is true while + is open, which also shows when a chain is empty.
When room runs out, all tabs first shrink from 144 px to their names. After that the effects scroll sideways between the other tabs, which stay put: the row fades where
there is more, the wheel scrolls it, the open tab is brought into view, and an "All 12" button lists the chain (`edges`, `reveal`).

## Interface size

The **AA** button beside light/dark makes everything larger or smaller, from 75 to 150% (`src/zoom.js`, `zoom.css`). 100% is `zoom: 12/13` on the body, so that the 13 px of the
stylesheets come out as 12 px; the old size is about 108%. The choice stays in that browser and is not part of a project.

- Write sizes as if there were no zoom. `zoom.js` turns what the browser reports (pointer positions, `getBoundingClientRect`, `innerWidth`, `innerHeight`, `elementFromPoint`, `devicePixelRatio`) into the page's own pixels, so these fit `style.left` and `offsetWidth`.
- In CSS, use `var(--vw)` and `var(--vh)` in place of `vw`, `vh` and `dvh`: `calc(50*var(--vh))`. Pixels in `@media` rules are adjusted by `zoom.js`, so a large size gives the layout of a small window.
- Draw canvases at `devicePixelRatio`, read at the time of drawing, and they stay sharp. A change of size sends a `resize` event.
- Weights: 430 for plain text, 400 for what matters less, 500 and 600 for names and values, 700 only for titles and the big display.

## Light and dark

One button beside the account flips between light and dark (`src/theme.js`, `theme.css`). A window starts in the computer's mode and follows it until the button
is used; then the choice stays in that browser. There is no third "same as system" setting, on purpose. The mode is `data-mode` on the root element, and wins over `data-theme`, which claude.ai sets.

- Colors of the casing come from `--case`, `--ink`, `--soft`, `--line`, `--key` and `--lane`, or `light-dark(a, b)`. Track colors, the display on top and the pictures of effects are the same in both modes.
- A canvas reads its colors when it draws. One that draws only after a change needs its `dirty` set in `show` of src/theme.js.

## Words that fit any computer

What a person reads in the app never assumes a Mac: "your computer", "Show in folder", "General MIDI". Write shortcuts with a Mac's signs (`⇧⌘S`)
and pass them through `DAW.keys(text)`, which turns them into `Ctrl+Shift+S` elsewhere; menus do that by themselves. `DAW.system` is 'mac', 'windows' or '',
for the rare instruction that has to differ, such as where the bank of instruments is (`BANKS` in src/app.js).
