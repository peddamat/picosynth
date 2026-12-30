# LEAN: fewer steps, no way to get lost

Status: **approved by the owner on 25 December 2026, with all ten recommendations of section 4.** Written against
`c6fffb1`. The reasons are in [`WORKFLOWS.md`](WORKFLOWS.md): the 20 things people do, played on the program. **L1 to L4 are
done.** What they do in detail is at the end of [`DECISIONS.md`](DECISIONS.md).

**Proposal:** one rule for all buttons (*tap goes there, hold borrows*), one meaning for the 4D encoder (*turn moves,
push takes*), an engine popup instead of a key that switches engines blindly, keys that fit the view, and a start that
already sounds. No new view, and hardly a new page. The pictures were drawn with the app's own renderer. Their content
is invented.

## 1. The rules

These add to section 1 of `UI_PLAN.md`.

1. **Tap: go there and stay. Hold: borrow it, and let go to be back where you were.** `MUTE`, `PERFORM`, `DUPLICATE` and
   `ERASE` work like this today, and they are the best part of the interface. The page opens when the button goes down,
   so nothing gets slower. Letting go decides: after a short press it stays, after 0.25 s or after use it closes.
2. **The bright button closes what it opened.** No page without a bright button that belongs to it.
3. **The 4D encoder: turning moves, pushing takes what is marked.** Neither ever changes a sound or mutes a track by
   itself.
4. **What changes the music can be undone**, sounds and engines too. A question only where that is impossible.
5. **The home button never changes anything.** `CHANNEL` closes and goes home, however often it is pressed.
6. **Be opinionated about the way, generous about the hand.** One recommended way for each goal, which the manual
   teaches. A second way only if it serves another habit (writing or playing a beat) or another moment (one track or
   many).

## 2. What changes

### The engine popup (the owner's idea)

![Engine popup](design/workflows/engine.png)

- **Hold the 4D encoder** for 0.35 s, in any view. That is long enough not to happen by accident. Whole seconds would
  feel broken. Turn to an engine and hear it on the pads. Let go to take it. Any other button leaves the track as it
  was.
- The key `ENGINE` and `PLUG-IN` open the same popup. It then stays, and a push takes. This way it can also be *found*:
  a held encoder has no light and no printed word.
- All engines are there, with what they are good for. `SAMPLER` and `SF2` without a file lead to their sounds.
- `DRUM` starts with the settings of a drum. Coming back to an engine brings its own knobs back, as now. `UNDO` covers
  it.
- A **short push** on `SOUND` opens the sounds. So one hand on one control does it all: push, turn, push.

### Sounds by what they are

![Sounds](design/workflows/sounds.png)

People look for a bass, not for an oscillator. The tabs become `DRUMS` `BASS` `KEYS` `LEAD` `PAD` `PLUCK` `MORE` `MINE`
`FILES`. The factory sounds have these kinds already. The engine is a filter on knob 3. A push takes the sound *and
closes the page*. Hearing before taking stays as it is.

### Keys that fit the view

| View | Key 1 | Key 2 | Key 3 | Key 4 |
|---|---|---|---|---|
| `SOUND` | `SOUNDS` | `ENGINE` | `MORE KNOBS`, where there are some | `UNDO` |
| `SEQ` | `DOUBLE` | `CLEAR` | `REDO` | `UNDO` |
| `SAMPLER` | `RECORD` | | | `UNDO` |
| `MIX / FX` | `CLOUDS`, again for its other knobs | `DELAY` | `MASTER` | `PUMP` |

![SOUND](design/workflows/keys-sound.png)
![SEQ](design/workflows/keys-seq.png)
![MIX / FX](design/workflows/keys-mix.png)
![SAMPLER](design/workflows/keys-sampler.png)

`PLAY` and `MUTE` keep their own buttons, which are larger and closer to the hand. `UNDO` is always the last key, so it
can be hit without looking. `SHIFT` + pad 1 stays. `CLEAR` does not ask, since `UNDO` is right beside it.

### Tap and hold

| Button | Tap | Hold |
|---|---|---|
| `PAD MODE`, `KEYBOARD`, `CHORDS` | Only changes the pads. The title says it for a moment | Its page, for key, scale and chord |
| the same, when bright | Opens its page | |
| `STEP` | Steps, and `SEQ`. Again: back to the notes | The pads are steps while it is held |
| `PATTERN`, `SCENE` | The page | The page, and the pads choose. Let go: it is gone |
| `TEMPO`, `SWING`, `VOLUME` | The page | Turn the 4D encoder, let go: it is gone |
| `SETTINGS` | The page | "What is this?", see below |

### New steps take what you hit last

The last pad played is what a new step gets, and the title of `SEQ` says so: `new steps: SNARE`. With `STEP` held, a
beat is: hit the kick, hold `STEP`, hit 1 9 11. Hit the snare, hold `STEP`, hit 5 13. The same works for bass lines.

### A start that sounds

![New song](design/workflows/new.png)

`NEW` asks one thing: what is on the tracks? Six choices and `LEARN`. The open song is saved first, so there is nothing
to confirm and nothing to lose. A push starts: track 1 is chosen, the pads play drums, the page is gone.

### Scenes that keep their own notes

![Own pattern](design/workflows/own-pattern.png)

After `COPY` on the Song page, the first change of a track in the new scene gives this scene a pattern of its own. The
title says it: `now pattern 2`, `Scene 1 keeps 1`. A track has four patterns. If none is free, the change goes into the
shared one, as now, and the title says `also in scene 1`. So sections can be made without knowing what a pattern is.

### "What is this?"

![What is this](design/workflows/explain.png)

Hold **SETTINGS** and touch anything. The screens say what it does, what people use it for and why its light is on or
off, and nothing happens. `SETTINGS` has no second word printed on it, so holding it is free. It turns every dead end
into an answer.

### The first hour on the device

![Lesson](design/workflows/lesson.png)

`LEARN` plays the lessons of `MANUAL.md` on the device. Only the next control blinks, and the lesson goes on when the
*result* is there, however one got to it. `SHOW ME` does the step. Built on 27 December 2026 with ten lessons of its own
instead of those of the manual, see "LEARN" in [`DECISIONS.md`](DECISIONS.md).

## 3. What it saves

Actions as counted in `WORKFLOWS.md`. The right column is a count on paper, not yet tried.

| Goal | Today | Then |
|---|---|---|
| From `NEW` to the first drum hit | 9 | 3 |
| 3 kicks, 2 snares, 3 hats | 17, with a mode to leave and one part played in time | 14, no mode, no timing |
| Another sound of the same kind | 4 | 3, all on one control |
| `ANALOG` to `DX7` | 3, and two wrong engines on the way | 2 |
| Pads to notes in key | 2 | 1 |
| Tempo | 3 | 2 |
| Undo | 2 | 1 |
| A second section, without the notes | 6, and two ideas to understand | 3 |
| Save and go on | 3 | 2 |
| Play the slices after `KEEP` | 4 | 1 |

## 4. Decided by the owner (25 December 2026)

He said yes to all ten.

| # | Question | Answer |
|---|---|---|
| 1 | Engine popup on the held 4D encoder, 0.35 s, and no more stepping through engines? | Yes |
| 2 | `PLUG-IN` opens the popup, `BROWSER` the sounds by kind? This replaces decision 8 of `UI_PLAN.md` (one page for both) | Yes. They answer two different questions |
| 3 | The first press of `PAD MODE`, `KEYBOARD` and `CHORDS` changes only the pads? | Yes |
| 4 | `PLAY`, `ENGINE` and `MUTE` leave the keys of the four views, as in section 2? | Yes |
| 5 | New steps take the last note played, on all tracks and not only on drums? | Yes. Before anything was played: `C3`, as now |
| 6 | `NEW` saves the open song without asking? One without a name becomes `PROJECT_nnn` | Yes. `DELETE` removes it again |
| 7 | A copied scene gets patterns of its own when it is changed? | Yes. Without it, `COPY` has to warn |
| 8 | `ARRANGER` opens the Song page instead of `SEQ`? `SEQ` has its key and `STEP` | Yes. It is what the button says, but it changes a habit you may have |
| 9 | Hold `SETTINGS` for "What is this?" | Yes |
| 10 | `LEARN` on the device? It is the largest task and helps only new users | Yes, but last. The manual does the job until then |

## 5. Tasks, one PR each

In this order: first what hurts, then what saves most. **Each PR also corrects its lessons and runs
`tools/make_manual.py`.** That plays the whole first hour on the program and fails if a lesson no longer works, so it is
the test of these workflows.

| Task | What | Size |
|---|---|---|
| **L1. Traps** (done) | `DRUM` starts with drum settings. `NOTE REPEAT` off closes its page. `SHIFT` + `FILE` saves without opening the page. `NEW` chooses track 1. **SELECT** again closes the Song page. A push of the 4D encoder does nothing in `MIX / FX`. `SAMPLING` without a line input says `turn FROM to OUTPUT`. `DONE` there goes to the track of the last take. Notes from keys (simulator, web page) change a step only with `REC`, `EVENTS` or a held step. `COPY` of a scene says that the patterns are shared. The cut-off tiles in the sound page | M |
| **L2. Last pad** (done) | New steps take the last note played. Title of `SEQ` | S |
| **L3. Keys and undo** (done) | Keys per view. `UNDO` for sounds and engines, one step per track. `CHANNEL` no longer switches the knobs | M |
| **L4. Engine popup** (done) | Page, held 4D encoder, `ENGINE`, `PLUG-IN`, short push opens the sounds | M |
| **L5. Tap and hold** (done, without `SETTINGS`, which is L9) | The table in section 2. `ButtonHold` for more buttons, which must report that they are let go (`Mk3Protocol.cpp`, `WebUiHtml.h`, `SdlMk3.cpp`) | L |
| **L6. Own patterns** | A scene gets its own pattern at the first change. `ARRANGER` | M |
| **L7. Bands** | The `NEW SONG` page. The bands as text in `presets/`. Needs the owner's ears | M |
| **L8. Sounds by kind** (done) | Tabs, engine filter, `FILES`, a push closes | M |
| **L9. What is this?** | One text for each button, pad and knob. A test that none is missing | M |
| **L10. LEARN** (done, before L5 to L9 because the owner asked for it) | Ten lessons, lesson card, lights, checks | L |

Tests for every page: `ui_test`'s random test and `screens`. For L5 and L6 also `app_test`: each button tapped, held,
held and used, and two held together. A change in a scene must leave all others as they were.

**With `FEEL_PLAN.md`** ([PR 106](https://github.com/peddamat/picosynth/pull/106)): both touch the Step page and `SEQ`.
L1 to L4 do not depend on it. Its task 2 (four notes per step) makes L2 better: a hi-hat joins a kick instead of
replacing it. Recording chords, the click and the count-in are only there, not here.

## 6. Left as it is, on purpose

- ~~`EVENTS` stays on when the view changes.~~ Changed on 30 December 2026, after the owner had locked knobs without noticing:
  it ends with the view, see H1 in `docs/MK3_FEEDBACK_PLAN.md`.
- **A muted track has a dark group button**, although it can be pressed. On grey pads, off and dim look alike in
  daylight.
- **`LOCK`, `VERSIONS`, the Mute, Copy, Erase and Perform pages.** They are what the rest should be like.
- **`LEAD` ends with its page.** Nobody should lead the tracks without knowing it.

## 7. To try on the MK3

L5 was not on an MK3 yet. After L4 and L5: is 0.35 s right for the popup, and 0.25 s for the rest? Can one hold `STEP`
and hit pads 1 to 16 with the other hand? Does a push of the 4D encoder slip into a turn? And the only test that counts:
somebody who never saw it, with the manual, for one hour. Where they stop is the next task.
