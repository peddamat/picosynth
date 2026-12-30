# What the owner found on the MK3, 29 December 2026

Status of part 1 (F1 to F4): **approved by the owner on 29 December 2026, with the answers in section 3.** Part 2 (G1 to G4): **approved on 30 December 2026, with the answers in section 7.** Written against `6e613f9`, the version he played.

He went through the instrument and the lessons of `LEARN` and marked what bothered him. This plan says what each mark
showed, what is done already, and what should change. It adds to [`WORKFLOW_PLAN.md`](WORKFLOW_PLAN.md) and narrows its
rule 1 ("tap: go there and stay"): not on a page that is there for one choice.

## 1. What the marks showed

| Mark | Where | What happened | State |
|---|---|---|---|
| 4 | `SOUND` | Right went from track 1 (`KIT`) to track 2 (`SAMPLER`). It moves through the tracks, but the row of engines on the screen looks as if it moves through those | F1 |
| 5 | `SOUND` | Turning the 4D encoder is a second knob 1, here `TUNE` | F1 |
| 6 | Make a beat | `PAD MODE` and `STEP` in turns, up to three times for three drums | F3 |
| 7 | Choose a sound | The lesson has loaded a song of its own, and does not say so | F4 |
| 9 | Choose a sound | The push kept `Tremor`, and the page stayed | F2 |
| 10, 11 | Lessons | `ARRANGER` blinked with the key `SEQ`, `CHANNEL` with `SOUND`. Also `MIXER` with `MIX / FX` | Fixed, own PR |
| 12 | Make it move | No fault in `AUTO`. `CUTOFF` was turned up for 12 seconds and stayed at 16 kHz. Each bar writes over the one before, so in the end all steps had the same value. The lesson said "slowly" and only counted steps | Fixed, own PR |
| 13 | Make it move | Four repeats of a closed hi-hat | F4 |
| 14 | A second pattern | The copy sounds the same, as it should. Two kicks more are the only difference | F4 |
| none | Play in key | "A bit light" | Question 6 |

## 2. What should change

### F1. The 4D encoder on `SOUND`

| Control | Today | Then |
|---|---|---|
| Turn | Knob 1 | Opens the sounds, with the next one marked and heard. Push takes it |
| Left, right | Track before, next track | The same, but one sees it: for 2 seconds the right screen shows the picture of `SEQ`, all eight tracks with the chosen one marked |
| Short push, held | Sounds, engines | As now |

- What is marked is only tried. Closing the page without a push brings the old sound back, as today. So rule 3 of the
  workflow plan stays: turning moves, pushing takes.
- The filter comes back sooner when knobs 5 to 8 or the keys above that screen are used, as they are still about the sound.
- The row of engines on the left screen stays.
- **Risk:** a hand that brushes the encoder while playing changes what is heard until the page is closed. If that happens
  in practice, the first click only opens the page and marks what the track has.

### F2. A choice closes its page

Rule: **a page that is there for one choice closes when it is made, and one is back in the view from before. A page with
knobs to set stays.**

| Page | The choice | Today | Then |
|---|---|---|---|
| Sounds | Push, `USE IT` | Stays | Closes. This is part of L8 |
| Sounds, tab `FILES` | Push | Stays | Closes when the file is there. Stays and says why if it cannot be read |
| Files | Push on a project | Stays | Closes when the project is there. **Held** to listen: stays, as now |
| Files | `NEW` | Stays | Closes |
| Versions | Push | Goes back to `FILE` | Closes, together with `FILE` |
| Pattern | Pads 1 to 4 | Stays | Question 3 |
| Engines, `LOCK`, missing files | | Closes | As now |
| Song, `TEMPO & LEVEL`, pad mode, step, macros, automation, arpeggio, sampling, settings | None, they have knobs or several steps | Stays | As now. L5 lets one borrow some of them |

The lesson "Choose a sound" loses its last step, and "Play a song" the step `Press FILE again`.

### F3. A beat without changing modes

Two ways that fit together. Both keep the pads as steps.

1. **Hold `STEP`** (L5, approved): the pads are drums, and steps while it is held. Hit the snare, hold `STEP`, hit 5 and 13.
2. **`DRUM` on the right screen** (his idea): while the pads are steps on a drum track, the right screen shows the 16 drums
   as they lie on the pads, with the chosen one marked. **Knob 5** chooses, and each one is heard once. It takes the place of
   `NOTE LENGTH`, which stays on the page of a held step (`NOTE LENGTH`, knob 3).

| Kick, snare and hat, eight steps | Presses for the mode |
|---|---|
| Today | 5 |
| Hold `STEP` | 3 times held, no mode to leave |
| `DRUM` | 1, and two turns of a knob |

A step still has one note, so a hat on step 1 replaces the kick. That is task 2 of `FEEL_PLAN.md`
([PR 106](https://github.com/peddamat/picosynth/pull/106)), and not part of this.

### F4. The lessons

They come last, because F1 to F3 change them.

- **Choose a sound:** the first step says `This lesson has loaded a beat and a bass`. The way it teaches works with an empty
  song too: choose a sound, and hear it on the pads. `PLAY` comes after that, to hear it in the music.
- **Make a beat:** the way of F3.
- **Make it move:** the roll is on a snare on step 15, not on the hat. A louder drum, and one that is not there otherwise.
- **A second pattern:** says at the start what it is for: `a verse and a chorus`. The second pattern gets another snare and
  other hats as well, not only two kicks. The card says `Pattern 1 plays` or `Pattern 2 plays` while they change, and the
  lesson ends with going back and forth.

## 3. Decided by the owner (29 December 2026)

| # | Question | Answer |
|---|---|---|
| 1 | Turning the 4D encoder on `SOUND` opens the sounds with the next one already heard? | Yes |
| 2 | Left and right on `SOUND` go through the engines, and no longer through the tracks? | No. They stay on the tracks, and the right screen shows all tracks as `SEQ` does, so one sees the track change |
| 3 | The Pattern page closes after a pad? Then changing back and forth while playing needs the page held open, as L5 will do | Yes, but together with L5 and not before |
| 4 | Opening a project closes `FILE`? To listen to several, one holds the push | Yes |
| 5 | Both ways of F3, or only one? | Both. `STEP` held is faster, `DRUM` is easier to find |
| 6 | "Play in key" was a bit light. What was missing: the octave buttons, another scale, chords, or a longer line? | The octave buttons and one other scale. Nothing more |

## 4. Tasks, one PR each

| Task | What | Needs |
|---|---|---|
| F1 | 4D encoder on `SOUND`, and all tracks on the right screen | |
| F2 | Pages close, with L8. The Pattern page only with F3a | |
| F3a | L5, tap and hold | |
| F3b | `DRUM` on the right screen | |
| F4 | Lessons | F1 to F3 |

Each one also corrects the reference, the manual and the lessons that it touches.

---

# Part 2: marks 15 to 23

Status: **approved by the owner on 30 December 2026, with the answers in section 7.** From the owner's second round of notes, in a comment on
[PR 122](https://github.com/peddamat/picosynth/pull/122). Checked against the log and the marks of that session (version
`304cc4f7b`). F1 to F4 above are not affected and go on.

## 5. What the marks showed

| Mark | Where | What happened | Goes to |
|---|---|---|---|
| 15 | `FILE` | He pushed on `Glitter Tax`, which was open already. The title said `Loaded`, and the page stayed | F2, done there |
| 16 | Sounds | The push took the sound, and the page stayed. `LOAD KNOBS` was at `YES` all the time | F2, and G4 |
| 17 | `SEQ` | Nine pushes down. The first four moved the octave from 4 to 0, the other five did nothing | G3 |
| 18 | `SEQ` | Rows 1 to 8, buttons **A** to **H** | G2 |
| 19 | **`SEQ`, not `SOUND`** | Five short pushes. They change the step there, and step 14 was after the end of a pattern of 8, where no note is drawn | G3 |
| 20 | `SEQ` | `LENGTH` 8, and the 4D encoder went on to step 16 | G1 |
| 21, 23 | `SEQ` | **The song went on to its next scene**, see below | G1 |
| 22 | `SEQ` | `CLEAR` on all eight tracks, one after the other, twice | G1 |

### Marks 21 and 23: no fault in `NOTE LENGTH`, and no overflow

`SONG` was on: `Glitter Tax` comes that way. `CLEAR` empties one pattern of one track, but a scene brings other patterns.
What changed in the log, without any control being touched, is scene for scene what is in the file:

| Mark | Seconds after `PLAY` | Pattern of the track, muted tracks | Scene in the file |
|---|---|---|---|
| 21 | 0 | A, none | 6 |
| | 21 | C, none | 7 |
| | 36 | A, none | 8 |
| | 43 | D, 2 3 4 7 | 1 |
| 23 | 0 | A, 2 3 4 7 | 1 |
| | 7 | A, 4 7 | 2 |
| | 14 | B, 7 | 3 |
| | 29 | D, none | 4 |

Both times he had just turned `NOTE LENGTH` when the next scene came. The only sign was the small green `SONG` in the title.

## 6. What should change

| Task | What |
|---|---|
| **G1. No surprise from the song** | When the song changes the scene, the title says it for a moment, such as `SONG: scene 7`. `CLEAR` held for 0.5 s asks `THIS TRACK` or `ALL TRACKS`, all four patterns with their automation. One step for `UNDO`. Sounds, mixer and scenes stay. The step stops at `LENGTH`, and a pad after the end does nothing but say `after the end`. The log says whether `SONG` is on, with the scene, and names muted tracks instead of a number |
| **G2. Letters for tracks** | **A** to **H** on every screen and in every message. Patterns and scenes stay numbers. In the log they are the other way round, so that changes too |
| **G3. 4D encoder on `SEQ`** | Up and down choose the track, as the rows are drawn. The octave has **<** and **>** (with `SHIFT` when there are pages). A short push stays the step. **Held, it opens the sounds** and no longer the engines, which have **PLUG-IN** |
| **G4. Things one does not see** | **<** and **>** say `Octave 3` for a moment. `LOAD KNOBS` becomes `KNOBS`, with `FROM THE SOUND` or `KEEP MINE`. `NOTE LENGTH` on a step without a note says `no note on this step` |

`NEW` closes its page with F2, and is in the manual. A choice of what is on the tracks, with "empty" among them, is L7.

## 7. Decided by the owner (30 December 2026)

| # | Question | Answer |
|---|---|---|
| 1 | `CLEAR` held: all patterns of this track, or of all tracks? | Yes, offer both, with automation. Sounds, mixer and scenes stay |
| 2 | On `SEQ`, up and down choose the track instead of the octave? | Yes |
| 3 | Letters for tracks on every screen? | Yes |
| 4 | He wanted the push to bring up the sounds, and was on `SEQ`. There it puts a note on the step. Should it open the sounds there too? | The short push stays the step. A long press opens the sounds: the page of the engines, which it brings up now, is of no use to him there |

Order: G1, G2, G3, G4, after F4.
