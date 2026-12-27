# Audio

[Sound modules](README.md) · [User guide](../daw-user-guide.pdf), page 36 · Code: [`audio.js`](../../src/audio.js)

Plays a sound file. Blocks on the timeline play it as it is, with a gain and fades of their own. The settings here turn the same file into an instrument for the keys.

![The Audio panel](../images/audio.png)

Files of 30 seconds or more play from storage a few seconds ahead, so they don't fill the memory.

## Settings

<!-- settings:audio -->

**Playing**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| When a key is played | Play to the end, Play while held, Loop while held | Play to the end | Play to the end ignores when you let go. The other two stop on release, and Loop repeats the part between Start and End. |
| Keys change | Nothing, Pitch and speed | Nothing | Nothing plays the file as it is on every key. Pitch and speed plays it higher and faster, or lower and slower. |
| Original pitch at | C1 to C7 | C4 | The key that plays the file at its original pitch. Shows when keys change the pitch. |

**Sample**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Start | 0% to 100% | 0% | Where in the file playing begins. |
| End | 0% to 100% | 100% | Where it stops. The part left out turns dark in the picture. |
| Transpose | −24 st to +24 st | 0 st | Shifts pitch and speed together, for every key. |
| Fade in | 1 ms to 5.00 s | 3 ms | Softens the start of the sample. |
| Fade out | 5 ms to 5.00 s | 30 ms | Softens the end, and the release when a key is let go. |

**Output**

| Setting | Range | Starts at | What it does |
| --- | --- | --- | --- |
| Level | 0% to 150% | 100% | Volume of the module. This one also applies to the blocks on the timeline. |

<!-- /settings -->

## Presets

<!-- presets:audio -->

| Group | Presets |
| --- | --- |
| Ways to play | Whole file, One-shot sample, Play while held, Looped instrument, Slow pad from a file |

<!-- /presets -->
