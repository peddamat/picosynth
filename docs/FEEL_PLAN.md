# FEEL: keep what the hands play

Status: **answered by the owner on 30 December 2026** (section 3). Proposed on 25 December, checked again against `7682ea0`
on 30 December. It comes before the rest of `docs/MK3_FEEDBACK_PLAN.md`. Task 1 of section 8 is being built.

**Proposal:** a step holds up to four notes, each with its own timing, loudness and length. `REC` keeps them as played.
How strictly a pattern follows the grid is set afterwards with `TIGHT`, which never changes the recording. The Recording
page (`docs/design/subscreens/recording.png`) is built with it, with click and count-in. After `REC`, the first pad starts
the recording.

## 1. What happens now

- `REC` writes a hit to the step that has already started (`App::HandlePadHit`). A hit just before a step lands one step early.
- While stopped, every hit goes to the selected step, so only the last one is left. On `SOUND` one does not even see the
  step. The owner pressed `REC`, played, and thought that nothing was saved (marks 26 and 27).
- The time inside the step is lost, and so are all notes of a chord but the first (`st.note = notes[0]`).
- A new note on a track ends the one before it, also on engines that play several notes (`Sequencer::AdvanceBlock`).
- There is no click and no count-in. `Quantize` and `Quantize 50%` (`SHIFT` + pads 5 and 6) do nothing.
- **A fault found on the way:** the knobs locked on a step hold only for its first hit. With `REPEATS` at 2 and `LEVEL`
  locked to 0, the second hit plays at full level (tried with a small program). The repeats are sent without the
  locks, and a note without locks puts every knob back (`AudioCore::Process`).

## 2. Decided by the owner (25 December 2026)

| Question | Decision |
|---|---|
| Quantizing | `TIGHT` per pattern, 0 % as played to 100 % on the grid. The recorded timing is never changed. Starts at 0 % |
| Several notes in a step | Up to four. Each keeps its own timing, loudness and length |
| Recording page | All of it is part of this, with click and count-in |
| Knobs of the Step page | They change all notes together and keep the differences, unless one note is picked |

## 3. Answers of the owner (30 December 2026)

| # | Question | Answer |
|---|---|---|
| 1 | Locks and `REPEATS` (the fault above): fix it? It changes the sound of 229 steps in 14 of the 20 demo songs, and of own songs that use both | Yes, first and as its own PR |
| 2 | May a note ring on when a later step plays? By hand it does. Now it is cut | Yes, `OVERLAP` per pattern. On in empty patterns. Off in patterns with notes from files that do not have it, so they sound as before. Engines with one voice always cut |
| 3 | A fifth note in the same step | It is heard but not recorded, and the screen says that the step is full |
| 4 | `REC` while stopped | **The first pad starts the recording, and its note is on step 1.** `REC` and then `PLAY` counts in. Hits no longer go to the selected step: single steps are entered on the `EVENTS` page |
| 5 | Which buttons | What is printed: `SHIFT` + `REC` (Count-In) opens the page, `SHIFT` + `TAP` (Metro) switches the click, `SHIFT` + `ERASE` (Replace) changes between `ADD` and `REPLACE`, `SHIFT` + pads 5 and 6 set `TIGHT` to 100 % and 50 % |
| 6 | Where settings are kept | `TIGHT` and `OVERLAP` in the pattern, so undo covers them. Click, its level, count-in and `ADD` / `REPLACE` with the device |

He also decided that `EVENTS` switches itself off when one leaves for another screen (mark 39, G tasks of the feedback plan).

## 4. Recording

### How it starts

| Stopped, then | What happens |
|---|---|
| `REC`, a pad | The clock starts with the pad. Its note is on step 1, exactly on the grid. All tracks start with it |
| `REC`, `PLAY` | The count-in, then step 1 |
| `REC`, `REC` or `STOP` | Nothing is recorded |
| `PLAY`, `REC` | As now: recording begins at once, without a count |

- **`REC` waits visibly, in every view.** The title says `REC: hit a pad to start` and the button blinks. This is also the
  answer to mark 27. Once it runs, the title says which pattern is recorded.
- **It starts from the top** of the scene and the patterns that are chosen, as `PLAY` does after `STOP`.
- **The first note is not played twice.** The pad sounds at once, and step 1 stays silent the first time.
- **Pads hit together make a chord.** The others are a few milliseconds late, so they belong to step 1 by the rule of the
  nearest step, with their own timing. Nothing special is needed, and nothing waits for them.
- **What starts it:** a pad that plays a note, also with `NOTE REPEAT`, which then runs from step 1. Pads that are steps,
  `PERFORM` effects, pads with `SHIFT` or another button held, and notes from a computer do not start it.
- **`REC` ends `EVENTS`,** because there the pads choose the note of a step. `EVENTS` ends `REC` in the same way.

### Song mode

Song mode would replace the pattern in the middle of a recording, and the rest of what one plays would land in another one.
So **the song waits while `REC` is on:**

- The scene that plays goes round until `REC` is off. The title says `SONG waits`.
- When `REC` is switched off while playing, the song goes on: the scene counts its bars again from the next bar line.
- Scenes and patterns chosen by hand still change at their bar. The note goes to the pattern that is heard.
- Song mode itself stays on, and is saved as it was.

### What is recorded

- **The nearest step.** The distance to it is kept in 1/256 of a step (0.5 ms at 120 BPM), counted from where swing puts
  the step. That is up to half a step, or 11/16 where full swing moves two steps apart.
- **Early hits** belong to the step they were aimed at. That step stays silent once, because the note was just heard.
- **When a hit happened.** The audio thread publishes its position together with the time, once per period, through a
  `Snapshot`. The input thread takes the time when the report arrives. `SeqPosition` alone is only as fine as a period.
- **Delay.** One hears the music later than it is computed. The buffer (2 to 4 periods, 5 to 11 ms) is subtracted. The
  delay of the pads themselves is not known and has to be measured, see section 8. Pads on the web page also have the
  delay of the network, which changes all the time and cannot be corrected.
- **`ADD`** (default): new notes join the step. The same note in the same step replaces the earlier one.
- **`REPLACE`** empties the steps as they pass, from the first hit on, once around the pattern. Then it adds, or the
  second time around would remove what was just played.
- **`NOTE LENGTH`:** as held, or a fixed length.
- **Count-in:** `REC`, then `PLAY`, counts first. A hit in its last half step belongs to step 1, before the beat. Earlier
  hits are heard but not recorded, and do not start the pattern.
- **As now:** `NOTE REPEAT` records its first hit only, and notes from a computer are not recorded (items 8 and 3 of
  "Proposed next" in `ROADMAP.md`). `AUTO` keeps its own rules.

## 5. Playing

- A note plays at `step + swing + offset x (1 - TIGHT)`. Its length does not change with `TIGHT`.
- **A step is decided when its first note is due**, so at most half a step early: chance, `PLAYS` and `TRICK`. A step
  without early notes is decided at the same moment as now. Steps of a track are always decided in order.
- **Notes that are due before the pattern runs start on the grid.** That is step 1 after `PLAY`, or a pattern that was
  chosen at the last moment. When the pattern loops, or a switch is known in time, step 1 can come early.
- **Shared by all notes of a step:** chance, `PLAYS`, `REPEATS`, `TRICK` and locks. A trick rolls the dice once, so a
  chord keeps its shape. Locks begin with the first note and hold for the others.
- **Engines.** `POLY`, `DX7`, `SAMPLER` and `SF2` play four notes, `KIT` and `DAISY DRUM` one of each drum.
  `DAISY VA` and `PLAITS` play one, so of a chord the note that starts last is heard. All engines that can play notes together have loudness
  per note already. Only `DAISY VA` uses the envelope of the track.
- No new DSP except the click. A chord costs what it costs when played by hand.
- **`BRAIN`, semitone, octave, nudge, copy and undo** treat all notes of a step. `VARIATION` changes their loudness
  together. `MIX BY NOTES` takes the pitches of the other pattern. The MIDI export writes all notes with their timing.
- **Click:** a short tone, higher on the first beat, mixed in after the limiter and after the recorder. So it is never in
  a take, a resampled track or a stem. All outputs carry the same mix, so the line output has it too.

## 6. Data

`note`, `velocity` and `gate` of a step become four of `{note, velocity, gate, offset}` and a count.
In bytes, compiled for the ARM build:

| | Now | Proposed |
|---|---|---|
| Step | 20 | 40 |
| Pattern of a track, 64 steps | 1284 | 2566 |
| `PatternState` | 10688 | 20944 |
| Copied per edit | 31648 | 62416 |
| Undo, 8 tracks with 16 changes each | 164 KB | 328 KB |

The RAM is small against the 36 to 39 MB that are free. **How long the copy takes on the board was never measured**, so
task 2 measures it before anything is built on it. If it is too slow, only the track that changed is copied.

Project file: still version 2. A step with one note is written as now.

```
pattern 1 1 length=16 tight=50 overlap=on
step 1 1 5 note=48,51,55 vel=108,90,84 gate=2,1.5,1.5 time=-0.02,0.05,0.11
```

`time` is in steps. It is left out if all notes are on the grid, as are `tight=0` and `overlap=off`. Older programs treat
all of this as newer data: they load the file without it and do not overwrite it (`PROJECT_FORMAT.md`).

## 7. Screens

- **Recording page:** as drawn, but `TIGHT` takes the place of `SNAP`. The picture of played against written notes shows
  what `TIGHT` does. `OVERLAP` goes on knob 7.
- **Step page:** `TIMING` on knob 8, which is free. The note field lists up to four notes. If they differ, a knob shows
  the largest value and says that they are mixed. All of them stop changing when one reaches its limit.
- **Picking one note:** with `EVENTS` on, hold its pad while turning. While a step pad is held, the 4D encoder picks one
  (it does nothing there now).
- **Pads with `EVENTS` on:** all notes of the step are lit. A hit on a dark pad adds its note. A short hit on a lit one
  removes it, a longer one keeps it, as with step pads. So changing a note with the pads takes two hits, or the `NOTE` knob.
- **`SEQ`:** the line of a note starts where it plays. The short name of a chord is its lowest note with a `+`.

## 8. Tasks, one PR each

1. **Locks hold for all hits of a step** (answer 1). Test: the case from section 1, for a lock of the engine, of the
   strip and of the mixer.
2. **Four notes per step.** Data, project file, MIDI export, pattern functions, `OVERLAP`. All notes still on the grid.
   Tests: round trip, a file with chords from this version in `tests/projects`, limits, `TestNoHeap`.
   **On the board:** 8 tracks of 64 steps with four notes, while `AUTO` records: audio load, dropouts, input delay.
3. **Notes off the grid.** Deciding steps ahead, `TIGHT`, `SHIFT` + pads 5 and 6. Tests: onsets at several tempos and
   swings, all buffer sizes, pattern and scene switches, tricks that move the playhead, loop, restart, tempo change.
4. **`REC` as played.** The first pad starts it, the song waits, time of a hit, chords, `ADD` and `REPLACE`, length per note.
   Tests with a clock set by the test: every row of the table in section 4, in all four views. The first note is on step 1 at
   all buffer sizes and is heard once. A chord with 20 ms between its pads is on step 1. With song mode on, a recording over
   the end of a scene stays in one pattern, and the song goes on after `REC`. The manual and the lesson that uses `REC`
   change with it.
5. **Step page and `SEQ`.** Also in the random test of `ui_test`.
6. **Recording page, click, count-in**, buttons and lights. Tests: takes and stems have no click.

**Old songs must sound the same.** From task 2 on, a test compares the notes that the sequencer sends for all 20 demo songs,
block by block, with a list saved after task 1.

For the owner, on the MK3:

- After task 4: press `REC` on `SOUND` and play, as in mark 27. Record with a drum loop playing, and
  compare `TIGHT` at 0, 50 and 100 %.
- The delay of the pads: record a pad hit with a phone next to the speaker. The tap and the sound are both on it, and the
  distance minus the buffer is the delay. One constant in the code then corrects it.
- After task 6: whether the click is loud enough, and whether it disturbs that the line output has it.

## 9. Not part of this

Pad pressure (TOUCH) and the event log (TAPE), which come next as plans of their own. Writing the arpeggio into steps, `REC`
of notes from a computer, chord changes for `BRAIN`, and a click on the headphones only.
