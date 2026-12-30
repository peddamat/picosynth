# The 20 things people do with picosynth

Written on 25 December 2026 against `c6fffb1`. For each goal: how it is done today, whether one way is enough, what gets
in the way, and what would make it simpler. The changes are planned in [`WORKFLOW_PLAN.md`](WORKFLOW_PLAN.md), where `L1`
to `L10` are its tasks. [`MANUAL.md`](MANUAL.md) teaches the ways of today.

**How this was made.** Every path below was played on the desktop build through the web controller, except where it says
*from the code*. No sound was judged, and nothing was tried on the MK3. The list of goals is a judgement, not a survey.

**Counting.** One action is one press, one hit, one turn or one push. A button that is held counts once.

## 1. The result in short

The parts are there. All 20 goals can be reached, and the pages that show *while* a button is held (`MUTE`, `PERFORM`,
`DUPLICATE`, `ERASE`) are the best of the interface: they explain themselves and cannot get you lost. Five things stand in
the way of the rest:

1. **The first beat is the longest path of all**, because every new step was a kick. L2 has ended that, but one still
   goes from the steps to the pads and back for each drum (L5).
2. **Buttons that should only change the pads also open a page.** `KEYBOARD` has to be pressed twice, every time.
3. **The same control does unlike things.** A push of the 4D encoder takes a sound, writes a step, loads a file or
   replaces the engine, depending on the page. The last one surprised. Since L4 a push opens the sounds there.
4. **The keys above the right screen are wasted in the four views.** `PLAY` and `MUTE` have buttons of their own, `ENGINE`
   changes the sound without asking, and the fourth is empty. Undo, needed most, is on no key. *Solved by L3.*
5. **Starting is empty.** `NEW` gives eight times the same synth, so a beginner has nine actions before the first drum.

## 2. The goals

### Start

| # | Goal | Today | Actions |
|---|---|---|---|
| 1 | Start a new song, or go on with one | **FILE**, `NEW`, **FILE**, then a sound for every track. The last song is open again after switching on | 3, and 4 to 5 per track |
| 2 | Find a sound | On `SOUND`: 4D encoder, push, **BROWSER**. Elsewhere **BROWSER** first. Knob 1 for another engine | 3 to 5 |
| 3 | Make a drum beat | **STEP** and pads for kicks. For each other drum **PAD MODE**, its pad, **STEP**, pads. Or **REC** and play | 15 for 3 kicks, 2 snares, 3 hats (17 before L2) |
| 4 | Play a part in key and record it | **KEYBOARD** twice, **REC**, play, **REC** | 4 and the notes |
| 5 | Chords and a progression | **CHORDS** twice and play. Recorded only with a sound that is a chord itself, such as `Wide Chord` | 2 and the pads |
| 6 | Tempo and swing | **TEMPO**, 4D encoder, **SWING**, 4D encoder, **SWING** | 5 |

1. **New song.** One way is right, but it should lead somewhere: `NEW` with a choice of *bands*, eight tracks with fitting
   sounds, one of them empty (L7). `NEW` also stays on the `FILE` page (L7).
2. **Sound.** Two ways for two questions. "I want a bass" is the common one, but the tabs are engines, so one has to know
   that basses are in three of them (L8). "I want the DX7" is the other: since L4, a page with six tiles, as the owner proposed.
   Hearing sounds before taking them works very well. `SAMPLER` and `SF2` cannot be chosen before a file is loaded, and
   nothing says so.
3. **Beat.** Three ways are right, since people differ: writing steps, playing, and `EUCLID`. Since L2, new
   steps get what you hit last. With L5 a beat is: hit the snare, hold **STEP**, hit 5 and 13. Several drums on one step
   need task 2 of `FEEL_PLAN.md`.
4. **Part in key.** One way, and good. The second press of **KEYBOARD** goes (L5). On `SOUND`, nothing shows what was
   recorded. The page for that is task 6 of `FEEL_PLAN.md`.
5. **Chords.** Good by hand. `REC` keeps only the first note of a chord, silently. Task 4 of `FEEL_PLAN.md` fixes it.
6. **Tempo.** Holding **TEMPO** and turning would leave no page behind (L5).

### Refine

| # | Goal | Today | Actions |
|---|---|---|---|
| 7 | Take back a mistake | `UNDO`, the last key in `SOUND`, `SEQ` and `SAMPLER`. Notes also: hold **SHIFT**, pad 1. One recorded note: pad 3 | 1 (2 before L3) |
| 8 | Shape a sound without fear | **LOCK**, turn, **LOCK**, `RESTORE` or `KEEP` | 3 and the knobs |
| 9 | Change one step | **STEP**, hold the pad, turn | 3 |
| 10 | Record a knob movement | **AUTO**, turn, **AUTO** | 3 |
| 11 | Longer pattern, second version | **SHIFT** + **DUPLICATE**. Hold **DUPLICATE**, pad 2 | 2 |
| 12 | Rolls and arpeggios | **NOTE REPEAT**, hold a pad, **NOTE REPEAT** | 3 |
| 13 | Record a sample and chop it | **SAMPLING**, **REC**, `KEEP`, `DONE` | 4 and the settings |

7. **Undo.** Covers notes, patterns and copies. Since L3 it covers sounds, engines, files and knobs too, and is a key in
   the views. That makes trying things safe.
8. **LOCK** is excellent and hard to find. No change but a hint in the manual.
9. **One step.** Holding the pad is the best way. **EVENTS** does the same without holding, and keeps locking after you
   leave its page. That is on purpose, and the title says `LOCK STEP 5`. Both ways stay.
10. **Automation.** Good. The white dot is the only sign, and the manual explains it.
11. **Variation.** Good. `DOUBLE` deserves a key in `SEQ` (L3).
12. **Rolls.** Good since L1: switching off also closes the page.
13. **Sampling.** Good since L1: without a line input the title says to turn `FROM` to `OUTPUT`, and `DONE` goes to the
    recording.

### Arrange

| # | Goal | Today | Actions |
|---|---|---|---|
| 14 | Make a second section | Hold **DUPLICATE**, pad 2, change it. **SCENE**, 4D encoder, `STORE NOW`, **SCENE** | 6 and the notes |
| 15 | Sections into a song | **SCENE**, `SONG`, **PLAY** | 3 |

14. **Sections.** Two ways that contradict each other. The one above is safe, but one must understand patterns *and* scenes.
    The obvious one, `COPY` on the Song page, is a trap: both scenes then use the same patterns, so a change in the new one
    also changes the old one. Since L1 the title says so. Be opinionated here: `COPY`, then change what you like, and the
    program gives the scene its own pattern (L6).
15. **Song.** Good, once there. But **ARRANGER**, the button with that name, opens `SEQ` (L6).

### Perform

| # | Goal | Today | Actions |
|---|---|---|---|
| 16 | Mute, solo, drops | Hold **MUTE** or **SOLO**, pads. `NEXT BAR` for drops | 2 |
| 17 | Effects and macros by hand | Hold **PERFORM**, pads. **SHIFT** + **MACRO**, knobs, **MACRO**, knob | 2, and 5 |

16. and 17. **The best parts.** They set the example for the rest: hold, do it, let go, and you are where you were. A
    short press of **MUTE** for the chosen track is a useful second way.

### Mix and finish

| # | Goal | Today | Actions |
|---|---|---|---|
| 18 | Levels and pan | **MIXER**, group, knobs 1 and 2 | 3 |
| 19 | Space and movement | Knobs 3 and 4, the 4D encoder for the effect's page, knobs 5 to 8 | 3 |
| 20 | Save, go back, take it with you | **SHIFT** + **FILE**. **FILE**, `VERSIONS`. **SHIFT** + `EXPORT` | 2 |

18. **Levels.** Good. Since L1 a push of the 4D encoder no longer mutes the track.
19. **Effects.** Five pages behind a turn, while four keys above them are free for exactly this (L3).
20. **Save.** Good since L1: saving no longer opens the `FILE` page. `VERSIONS` is very good.

## 3. From one workflow to the next

What people do after each other, and what is in the way:

| From | To | Today | Verdict |
|---|---|---|---|
| Any page | Home | **CHANNEL** | Works from every page (19 tried). This is the rule to teach first |
| Beat | Bass on another track | Group, **BROWSER** … | Smooth. The music goes on, the pads keep their mode |
| Steps | Playing by hand | **PAD MODE** twice | The second press is easily forgotten, and the page hides `SEQ`. **STEP** again does not go back (L5) |
| Playing | Steps | **STEP** | Good. It also brings `SEQ`, which is right |
| Notes | Knob of one step | Hold the step, turn | Good, also on `SOUND` and `MIX / FX` |
| Notes | Mute, copy, erase | Hold, pad, let go | The best there is |
| `SOUND` | `SOUND` | **CHANNEL** again | Good. Since L3 it changes nothing. The other knobs of `ANALOG` have the key `MORE KNOBS` |
| Loop | Song | **SCENE** | Fine, but the scenes that `COPY` makes share their notes (L6) |
| Mix | Sound of a track | **CHANNEL** | Good. The track stays chosen |
| Any | Tempo, swing, volume | Page opens over what you did | A page for one turn of one knob (L5) |

## 4. Every screen

| Screen | Choices offered | Verdict |
|---|---|---|
| `SOUND` | 8 knobs, `SOUNDS` `ENGINE` `MORE KNOBS` `UNDO` | Good. The tabs look as if one could choose them, and since L4 one can: hold the 4D encoder. Turning it opens the sounds, and left or right shows all tracks for a moment |
| `SEQ` | 8 knobs, all tracks, the circle | Good overview. Since L2 the title says what a new step will be |
| `SAMPLER` | Sample, file list | The list is also in the sound page. Keep both: here one sees the wave. The key `RECORD` is there since L3 |
| `MIX / FX` | Track strip, five effect pages | Good. Since L3 each page has its key |
| Engines (held 4D encoder, `ENGINE`, **PLUG-IN**) | Six tiles, the pads, four knobs, `CANCEL` | New with L4 |
| Sounds (**BROWSER**) | Engine tabs, list, `USE IT` | Hearing first is excellent. Tabs should be what one looks for (L8). The four tiles on the right fit since L1 |
| Pads (**PAD MODE** …) | Key, scale, chord, octave, `LEAD` | Good page, opened too often (L5). `LEAD` is found nowhere else and ends with the page. That is right for a mode this strange |
| Step (**EVENTS**, held pad) | All of one step, four locks | Good. `HIT A PAD` is the kind of hint every page should have |
| Tempo and level | Tempo, swing, repeat, strip | Fine as a page for settings, not for one turn (L5) |
| Pattern | 4 patterns, mix, files | Dense: length, mutate, undo, scenes, copy and mix on one page. Used for one thing nearly always, pads 1 to 4. Holding the button makes the page unnecessary for that (L5) |
| Song (**SCENE**) | 8 scenes, bars, `STORE NOW` | Good picture of the song. `COPY` is the trap (L6) |
| Files | List, `OPEN` `SAVE` `NEW` `VERSIONS` | Good. `NEW` leads nowhere (L7) |
| Versions, Export, Name, Missing files | | Good. Each has a way back on key 4 or 1, and says what it will do |
| Snapshot (**LOCK**) | What moved, `RESTORE` `KEEP` | Excellent |
| Mute, Solo, Copy, Erase, Perform, Shift | While held | Excellent |
| Macros, Automation | | Good, empty places say what to do |
| Sampling | Source, start, length, target | Good |
| Settings | | Good. Opened from its own button, closes with it |

## 5. Where one gets lost today

Ordered by how much harm it does. All seen in the program, except number 7. **L1 of the plan has removed 3, 6 and 7, and
parts of 2, 5 and 8.** They stay in the list, so that nobody builds them again.

1. The key `ENGINE`, and a push of the 4D encoder on `SOUND`, replace the engine at once. The name of the sound is gone.
   Going round once more brings the knobs back, but neither undo nor the screen says so. *Solved by L3 and L4.*
2. A change in a scene made with `COPY` changes the other scene too. *Since L1 the title says so. L6 will end it.*
3. `DRUM` chosen with `ENGINE` keeps the filter of a synth (`CUTOFF` 2.7 kHz instead of 10.2). That is far too low for
   hi-hats.
4. While stopped, **REC** writes every hit to the same step, and on `SOUND` nothing shows it.
5. **NOTE REPEAT** off, **SHIFT** + **FILE** and `NEW` leave a page open that nobody asked for. *Now only `NEW` does,
   until L7.*
6. A push of the 4D encoder in `MIX / FX` mutes the track.
7. *From the code:* in `SEQ`, a key of a MIDI keyboard on the web page, or of the simulator, changes the note of the
   chosen step, also without **REC**.
8. A second press of **SELECT** starts the song (*until L1*), a second press of **CHANNEL** changes the knobs (*until L3*).
