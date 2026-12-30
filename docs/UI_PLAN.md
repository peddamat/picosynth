# Milestone 11: the subscreens, made for the MK3

Status: approved by the owner on 24 December 2026, with all eight decisions in section 2. All tasks, 11a to 11m, are
done. Next comes trying it on the real MK3 (section 5).

The screens designed so far cover 6 of 30 common workflows completely. The rest need 11 new pages, three pages that show
while a button is held, and two messages. This file turns them into tasks, one PR each. The drawings in
`docs/design/subscreens/` were made with the app's own renderer. Their content is invented.

## 1. Rules for every page

**The MK3 comes first.** The web page stays close to it, but may differ in small ways, such as hints under the mouse.

**Text.** Use the fonts and parts in `src/ui/Theme.h`. No capital is lower than 10 px (2 mm on the MK3). Text moves
towards its knob (`theme::AnchorX`).

**Keys.** The four keys above the left screen always lead to the views. The four above the right screen are the actions
of the open page. `SHIFT` gives four more, for rare actions only: they are 28 to 32 cm away from `SHIFT`. An action
that destroys work blinks and wants a second press.

**Printed words.** The MK3 has a second word on most buttons and on every pad, for use with `SHIFT`. A button does what
is printed on it, or its light stays off.

**Lights.** The same everywhere, so that one can play without reading:

| Light | Meaning |
|---|---|
| Off | Does nothing here. Two exceptions: an empty step, and the group of a track that cannot be heard |
| Dim | Can be pressed here |
| Bright | On, chosen, or holds something. While `SHIFT` is held: does something now |
| Blinking on the beat | Waits: for the next bar, for sound, for a knob, or for a second press |
| Colour | A track. White is what plays now (step, pattern, scene), or what is held. Red is recording or erasing |
| While a button is held | Only what works together with it stays lit, and bright |

Unlit pads are pale grey plastic, so off and dim look alike in daylight. Nothing important may depend on that difference.

**Hands.** What is needed while playing works with one hand, or with one hand on each side. Distances from centre to
centre: `MUTE` to pad 1 is 4 cm, `SHIFT` to `REC` 6, `SHIFT` to pad 1 8, `SHIFT` to `LOCK` 12, `SHIFT` to `AUTO` 20.

## 2. Decisions

All made by the owner on 24 December 2026.

| # | Decision | Done in |
|---|---|---|
| 1 | Larger text and shifted columns on every screen | The redesign PR |
| 2 | `SHIFT` + pad does what is printed on the pad | 11d |
| 3 | Holding a step pad opens the Step page. An existing step is then removed on release, and only if no knob was turned | 11c |
| 4 | The keys above the right screen become the actions of the page | 11b |
| 5 | `LOCK` no longer restores by itself. `SHIFT` + `LOCK` restores at once | 11l |
| 6 | `SAMPLING` records. The `SAMPLER` view keeps its own key | Milestone 4, **done** |
| 7 | `SCENE` and `PATTERN` get separate pages | 11e |
| 8 | One page for sounds, opened by `BROWSER` and by `PLUG-IN`. Since L4 of `WORKFLOW_PLAN.md`, `PLUG-IN` chooses the engine | Milestone 10 |

## 3. Tasks

One PR each. 11a and 11b come first, because the others use them. After that the order is by use, and most tasks do not
depend on each other. They all change `App::Handle`, so merge `main` before the last test run.

Every task adds its pages to the random test in `ui_test`, its buttons to `app_test`, and updates `README.md` and this
table.

| Task | Result | Needs | Size | Status |
|---|---|---|---|---|
| 11a | One function decides all lights | | L | Done |
| 11b | Action keys | | M | Done |
| 11c | Step page | 11b | L | Done |
| 11d | The printed `SHIFT` words | 11b, 11c | L | Done |
| 11e | Song page | 11b | L | Done |
| 11f | Continue the last song, `NEW`, `VERSIONS` | 11b | M | Done |
| 11g | Name page, `RENAME`, `DELETE` | 11b | M | Done |
| 11h | Missing files | 11b | M | Done |
| 11i | Mute and solo, held | 11a | M | Done |
| 11j | Copy and erase, held | 11a | M | Done |
| 11k | Automation page | 11b | M | Done |
| 11l | Snapshot page | 11b | S | Done |
| 11m | Shift page | 11d | S | Done |

### 11a. One function decides all lights (done)

`LightsFor` in `src/hal/Lights.cpp` gives colour and brightness for each function, each pad and the strip. The MK3, the
simulator and the web page only translate the result. The reasons are under "Lights" in `docs/DECISIONS.md`.

`TestLights` in `app_test` presses every button and pad on every page and compares what happens with the light. A new
page or function has to be added to its setups and to `LightsFor`, or the test fails.

### 11b. Action keys (done)

A page names up to four actions in `src/ui/Actions.cpp`, and four more for `SHIFT`. Since L3 of
`WORKFLOW_PLAN.md` the four views have their own too, and only pages without any keep `PLAY`, `ENGINE` and `MUTE`. `FILE` (`file.png`) has `OPEN`, `SAVE`, and with `SHIFT` `BUNDLE` and `SAVE AS NEW`. `NEW` and
`VERSIONS` came with 11f, `RENAME` and `DELETE` in 11g. `PATTERN` has a key for mixing two patterns, so that `DUPLICATE`
is free for 11d. The reasons are under "Action keys" in `docs/DECISIONS.md`.

**Done when:** `app_test` saves, opens and bundles a project with the keys alone, and a key that asks for a second press
does nothing after one.

### 11c. Step page (`step.png`) (done)

Opened by holding a step pad, or with `EVENTS`, which keeps it open. Note, velocity, length, chance, plays, repeats, and
the knobs locked on the step. While a step is held, the other hand turns knobs for this step only. With `EVENTS`, the
pads choose the note, which replaces `SHIFT` + pad in `SEQ`. Note length uses the `gate` from Milestone 9. The reasons
are under "Step page" in `docs/DECISIONS.md`.

**Done when:** `app_test` covers these: a hit on an empty step adds it, a short hit on an existing one removes it, and
holding it while turning a knob keeps it.

### 11d. The printed `SHIFT` words (done)

| Printed | Function |
|---|---|
| Pads 1, 2: Undo, Redo | The last 16 changes to the pattern |
| Pads 7, 8: Nudge | Move the pattern by one step |
| Pads 9, 10: Clear, Clear Auto | The notes. The recorded knobs |
| Pads 11, 12: Copy, Paste | The pattern |
| Pads 13 to 16: Semitone, Octave | Move all notes of the pattern |
| Pads 3, 4: Step Undo, Step Redo | One recorded note at a time |
| Pads 5, 6: Quantize | `TIGHT` 100 % and 50 %. Once more: as played |
| `DUPLICATE`: Double | Doubles the pattern |

On the Step page they are about the step, on the Song page about the scene (copy and clear), and on pages without music they
are off.

`src/ui/ShiftPads.cpp` has the words and functions of the pads. The web page prints the words of the MK3. The reasons
are under "Printed words" and "`SHIFT` + pad on every page" in `docs/DECISIONS.md`.

**Done when:** `app_test` covers every row, and undo followed by redo gives the same pattern for each of them.

### 11e. Song page (`song.png`) (done)

`SCENE` opens it, `PATTERN` keeps its own page. It shows the scenes in the order they play, and the pattern and mute of
each track in the chosen scene. The keys are `STORE NOW`, `COPY`, `CLEAR` and `SONG`. The knob `MOVE TO`, which is not in
the drawing, changes the place in the song. Storing and emptying with `DUPLICATE` or `ERASE` + pad work as before. The
reasons are under "Song page" in `docs/DECISIONS.md`.

**Done when:** `app_test` stores three scenes, plays them as a song and gets the same after saving and loading.

### 11f. Continue the last song, `NEW`, `VERSIONS` (`versions.png`) (done)

At the start, the last project opens by itself. `NEW` gives an empty one. `VERSIONS` lists the saves in `.history`, says
what is different, and opens one as a new project. No file is replaced. The reasons are under "Last song and older
versions" in `docs/DECISIONS.md`.

**Done when:** `app_test` restarts with the last project, also when its file is gone or damaged, and opens an older save.

### 11g. Name page, `RENAME`, `DELETE` (`name.png`) (done)

`SHIFT` + the third and fourth key of the `FILE` page, for the chosen project or bundle. Letters from the pads as on an
old phone, or from a knob. The editor (`src/ui/NameEdit.cpp`) is for saved sounds and recorded samples too, later. The
history of a project moves with its name. `DELETE` wants a second press. The reasons are under "Names, rename and
delete" in `docs/DECISIONS.md`.

**Done when:** `sample_test` renames and deletes a project with its history, and refuses a name that exists or that
Windows does not allow.

### 11h. Missing files (`missing.png`) (done)

Opens after loading if a sample is missing or not the same file. Offers files with a similar name and plays them. Moved
files are already found without it. The groups of these tracks blink until this is settled. The keys are `USE THIS`,
`SKIP` and `SKIP ALL`. A tap on the second knob of the `FILE` page leads back. The reasons are under "Missing files" in
`docs/DECISIONS.md`.

**Done when:** `app_test` loads a project with a renamed sample, chooses the new file and saves.

### 11i. Mute and solo, held (`mute.png`) (done)

While `MUTE` or `SOLO` is held, pads 1 to 8 change any track, at once or at the next bar. A short press still changes the
selected track, but on release. The change at the bar uses the switch in the audio thread from
Milestone 9. The reasons are under "Mute and solo, held" in `docs/DECISIONS.md`.

**Done when:** `audio_test` finds three mutes on the first sample of the bar, and `app_test` tells a short press from a
long one.

### 11j. Copy and erase, held (`copy.png`) (done)

While `DUPLICATE` or `ERASE` is held, the screen shows the source and what each target contains. New: copying a sound.
Pads 1 to 4 copy the pattern as before, the group buttons copy the pattern, the sound or both to another track. The
reasons are under "Copy and erase, held" in `docs/DECISIONS.md`.

**Done when:** `app_test` copies a pattern, a sound and both, and the targets on the screen match the bank.

### 11k. Automation page (`automation.png`) (done)

`SHIFT` + `AUTO`. The recorded movement of each knob, one of them large. Hold a step pad and slide on the strip to change
its value. `ERASE` + touching a knob clears it, here and on the pages with the track's knobs. The reasons are under
"Automation page" in `docs/DECISIONS.md`.

**Done when:** `app_test` changes one step and clears one knob, and the other locks stay as they are.

### 11l. Snapshot page (`snapshot.png`) (done)

`LOCK` stores the knobs, and pressed again shows what has moved since. `RESTORE`, `TRACK ONLY`, `NEW` and `KEEP`.
`SHIFT` + `LOCK` restores at once. The effects and macros, which the drawing does not show, have a card on the left and
rows at the end of the list. The reasons are under "Snapshot page" in `docs/DECISIONS.md`.

**Done when:** `app_test` restores one track and leaves the others alone.

### 11m. Shift page (`shift.png`) (done)

Shows after `SHIFT` was held for half a second. Its text comes from the same table as the functions, so the two cannot
disagree. The left screen has the buttons, the right one the pads, and the knobs stay those of the page below. Using
anything puts the page away until `SHIFT` is pressed again. The reasons are under "Shift page" in `docs/DECISIONS.md`.

**Done when:** a test finds every `SHIFT` function of 11d on the page.

## 4. Pages that come with other milestones

| Page | Milestone |
|---|---|
| Choose a sound (`sound.png`) | 10. One list for `BROWSER` and `PLUG-IN`. The text sizes and the title bar are those of `Theme.h` |
| Sampling (`sampling.png`) | 4. **Done**, with recording from the MK3 input (to be tried) |
| Recording (`recording.png`): click, count-in, add or replace | 3c. Note length as played works already |
| Settings and shut down (`settings.png`, `system.png`) | 6b |
| Arpeggio, on `SHIFT` + `NOTE REPEAT` | 3b. **Done**, without a drawing by the owner |
| Pad pressure, `16 Vel` | 3b |

## 5. To check on the real MK3

Nothing here has been on an MK3. Sizes and distances were measured on a photo, to about 1 or 2 mm. Part of 2b.
`boardtest mk3` asks 1 to 4, the others need the groovebox itself:

1. Is `(colour << 2) | 0` off or dim?
2. Which track colours look alike? Sky blue, blue, turquoise and green are close in the palette of the MK3.
3. Can dim and off be told apart in daylight?
4. Can names (2 mm) and values (3.6 mm) be read at playing distance?
5. Does short text stand above its knob?
6. Can one hand reach `SHIFT` + `LOCK`? 12 cm as the limit for one hand is an assumption.
7. Does holding a step pad for the Step page feel right, or does the page flash while entering steps?
