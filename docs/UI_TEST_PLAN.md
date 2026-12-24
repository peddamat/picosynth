# UI test plan

What to test, what to measure and what counts as a pass. How to see and drive the UI is in
`docs/UI_TESTING.md`.

"The best, friendliest, most capable groovebox" cannot be tested as one thing, so it is split into
questions that can:

| Quality | Question |
|---|---|
| Effective | Can a musician reach the goal at all? |
| Efficient | With how few actions, and how little looking around? |
| Safe | Can work be lost or changed without the musician meaning to? |
| Clear | Do the screens and lights say what the next action will do? |
| Learnable | Does a new user get there without help, and remember it a week later? |
| Ergonomic | Can the hands do it, on the real controller, while the music runs? |
| Responsive | Does it react fast enough to play, without audio dropouts? |
| Capable | Is anything missing that an experienced user expects? |

All targets below are proposals for the owner to change.

## Stages

| Stage | Tester | Needs | Finds | Cannot find |
|---|---|---|---|---|
| 1 | Agents with `tools/ui.py` | Nothing | Wrong or missing information, traps, action counts | Feel, sound, real legibility |
| 2 | People on the web page or simulator | Sound card | Comprehension, mode errors, whether it sounds as expected | Reach, pad feel, screen size. The simulator has only some controls |
| 3 | People on the MK3 | MK3 (roadmap 2b) | Everything physical | |

Do not tune button positions on the evidence of stages 1 and 2.

## Workflows

Start each from a fresh `monad-pico` with an empty projects folder. Pad 1 is bottom left. An
*action* is one button press, pad hit, knob gesture or encoder gesture; holding a button with
another counts as one more. The **limit** is the shortest path plus two.

"Run" means the shortest path was run in the web page on 24 December 2026 and reached the goal.
That shows the path exists, not that anyone can find it. No blind tester has run these yet.

| ID | Goal, as the tester gets it | Shortest path | Actions | Pass check | Run |
|---|---|---|---|---|---|
| W1 | Make track 1 darker | Knob 5 | 1 | CUTOFF lower, nothing else changed | No |
| W2 | Make track 2 a drum | Group B, `ENGINE` twice | 3 | Track 2 is `DAISY DRUM` | Yes |
| W3 | Put a kick on every beat of track 5 and hear it | Group E, `STEP`, pads 1, 5, 9, 13, `PLAY` | 7 | Exactly those steps on, playing | Yes |
| W4 | Play a bass line into track 6 while it records | Group F, `REC`, `PLAY`, four pads, `STOP` | 8 | Notes near where they were played | Yes |
| W5 | Change the note of step 5 | `ARRANGER`, 4D four clicks, pad | 3 | Only step 5 changed | Yes |
| W6 | Open the filter on step 5 only | With step 5 selected: `CHANNEL`, `EVENTS`, knob 5, `EVENTS` | 4 | Lock on step 5, track knob unchanged | Yes |
| W7 | Record a filter sweep | `AUTO`, `PLAY`, knob 5, `AUTO` | 4 | Locks on the steps that passed | Yes |
| W8 | Try a variation, then take it back | `VARIATION`, `SHIFT` + `VARIATION` | 3 | Pattern identical to the start | Yes |
| W9 | Copy the pattern, change the copy, go back | `DUPLICATE` + pad 2, edit, `PATTERN`, pad 1 | 4 + edit | Slot 1 unchanged, slot 2 edited | No |
| W10 | Drop track 2 out, then bring it back | Group B, `MUTE`, `MUTE` | 3 | Track 2 audible again, others never changed | Mute only |
| W11 | Go to the next section, in time | `SCENE`, pad 2 | 2 | Scene 2 starts on the bar | Stopped only |
| W12 | Load a sample on track 3 and play it (one WAV in the folder) | Group C, `BROWSER`, 4D push, `BROWSER`, pad | 5 | Track 3 plays the file | Yes, without the pad |
| W13 | Save, change something, get the saved version back | `SHIFT` + `FILE`, `CHANNEL`, change, `FILE`, 4D push twice | 7 | State equals the saved file | Warning only |
| W14 | Set 100 BPM and add some swing | `TEMPO`, 4D, `SWING`, 4D | 4 | 100.0 BPM, swing above 0 | Yes |
| W15 | Make a breakdown with the pad effects | Hold `PERFORM`, pad, let go | 2 | Effect stops on release | No |
| W16 | Put reverb-like space on track 1 | Knob 8 (`FX SEND`) | 1 | Send above 0 | No |
| W17 | Play chords in D dorian | `CHORDS`, knob 1, knob 2 | 3 | Key and scale as asked | Yes, C# dorian |

Add three longer sessions for stage 2 and 3, scored by what goes wrong and not by actions:

1. **Blank to beat** (10 minutes): drums, bass and chords from an empty project, then save.
2. **Perform** (5 minutes): mutes, scenes, filter and pad effects on a loaded project, no stops.
3. **Return** (a week later): change one thing in the saved project from session 1.

## Measures

| Measure | How | Target | Stage |
|---|---|---|---|
| Task success | Pass check, without help | 90% of testers per workflow | 1-3 |
| Extra actions | Actions minus shortest path | Median 2 or fewer | 1-3 |
| Time on task | From reading the goal to the check | Third try under 2x an expert's | 2-3 |
| Mode errors | Action did something else because of a mode or view | 0 in W1-W17 | 1-3 |
| Unnoticed damage | Compare the project file before and after with what the task asked | 0 | 1-3 |
| Recovery | For each destructive action: undo or confirm, and can the tester find it | 100% | 1-3 |
| Prediction | Tester says what a control will do before using it | 80% right | 1-3 |
| Glance | After 2 seconds: track, view, pad mode, playing, recording? | All right | 2-3 |
| Looking at hands | Times the tester searches the controller for a button | Falls to 0 by third try | 3 |
| Legibility | Read every label from a normal playing position, dim room and bright | All readable | 3 |
| Text contrast | Text pixels against their background, WCAG ratio | 4.5:1 for anything to be read | 1 |
| Knob resolution | Turns needed for full range; can a value be hit twice | Owner's judgment | 3 |
| Pad and control latency | Record pad click and output on one microphone | Under 10 ms pad to sound | 3 |
| Screen latency | Film control and screen at 120 fps or more | Under 100 ms | 3 |
| Dropouts | Audio underruns during W1-W17 and fast screen changes | 0 | 3 |
| Stability | 30 minutes of session 2 | No crash, stuck note or frozen screen | 2-3 |
| Satisfaction | System Usability Scale after session 1, plus "what annoyed you" | Track the trend | 2-3 |

Testers for stages 2 and 3: the owner, plus three to five musicians, at least one who knows the
Maschine software and one who knows no groovebox. The owner knows the design, so his results say
little about learnability.

## Button assignments

For each control ask: does the printed name lead to the function, is it where the hands are, is its
state visible, and what does a wrong press cost?

| Assignment | Concern | Test |
|---|---|---|
| Eight buttons above the screens: 4 views, `PLAY`, `ENGINE`, `MUTE`, unused | No screen labels them, and on the MK3 they are blank. All seven duplicate printed buttons | Stage 3: can a tester say what each does? Would per-view functions be worth more? |
| `ARRANGER` opens `SEQ`, `SAMPLING` opens `SAMPLER` | Printed names suggest a song timeline and recording | Ask testers to open the step editor and the sample view |
| `PLUG-IN` changes engine | The MK3 decoder maps it to `ENGINE`, the web page to `SOUND` | Fix the mismatch before testing W2 |
| `ENGINE` cycles one way only | Passing an engine resets its knobs | W2, then "go back to what you had" |
| `SCENE` and `PATTERN` share one screen | Nothing shows which of the two the pads pick | W9, W11; prediction on pads 1-8 |
| `SELECT` toggles the song chain inside that screen | Name does not say so | "Make the scenes play in order" |
| `PAD MODE`, `KEYBOARD`, `CHORDS` | Second press toggles the settings screen; easy to miss | "Change the key" |
| `STEP` stays on in every view | Pads edit the pattern while another screen shows | After W3, "play track 5 by hand" |
| `MUTE`, `SOLO` act on the selected track | Two actions for any other track | Session 2; try hold `MUTE` + group |
| `SHIFT` + `ERASE` clears the pattern | No undo, one mistake from plain `ERASE` | Count accidental clears |
| `SHIFT` + `FILE` saves over the project | No confirmation | "Look at the project list" |
| `VARIATION` undo is `SHIFT` + `VARIATION` | Covers mutation only, so testers may expect more | After a clear, "undo that" |
| `LOCK` | Second press restores the knobs of all 8 tracks | "Hold this sound, try something, go back" |
| `STOP` twice is panic | Hidden | "A note is stuck" |
| `SHIFT` + `MACRO`, then a knob, assigns it; only the header says so | Nothing on the `SOUND` page shows which knobs a macro moves | "Make one knob darken two tracks" |
| `SETTINGS` unused; `<` `>` select tracks, octave with `SHIFT` | Lights off says unused, check testers read it so | Prediction |

Physical checks, stage 3 only: each `SHIFT` chord with one hand or two; whether `ERASE` and `SHIFT`
are hit by accident; whether pads can be played while holding `PERFORM`; whether the 4D encoder
tilt (track, octave) triggers during a turn or push.

## Screens

For every view and overlay, run the three-pass review in `docs/UI_TESTING.md`, and check:

- Does it show playing, recording, `AUTO`, `EVENTS`, pad mode and mute or solo, or do the lights?
- Is every knob's label and value what the knob changes now?
- Is each large graphic useful? Ask what decision it helps with. In `SOUND` with no note playing,
  the scope is a flat line that takes most of the left screen.
- Is anything shown twice (`TEMPO` shows BPM and swing twice) or words for programmers
  (`FOLLOW BRAIN`, `STOP HALTED`)?
- Do empty, loading, error and full states say what to do next?

## Capability

Test these as tasks too. A failure is a feature decision, not a usability bug.

| Expected of an advanced groovebox | Today |
|---|---|
| Store and edit a scene | On the `SCENE` screen: `DUPLICATE` + pad stores, `ERASE` + pad empties, the knobs change |
| Undo any edit | Only `VARIATION` |
| Settings, sampling from an input, MIDI setup on the device | Not built (see the roadmap) |
| Patterns over 16 steps, song arrangement | 16 steps; scene chain only |

To support "best", run W1-W17 on one or two instruments the owner respects and compare actions,
time and success. Nothing has been compared yet.

## Findings so far

High loses or changes work unasked, medium misleads, low is cosmetic. "App" was reproduced in the
web page on 24 December 2026; "code" was read in the source and not reproduced. The changes are
proposals, and the owner decides.

| # | Sev. | Finding | Seen | Proposed change |
|---|---|---|---|---|
| F1 | High | In `SEQ`, playing a pad rewrites the selected step's note, without `REC` | App | Write only while the step is held or in `REC` |
| F2 | High | A small turn of `EUCLID K` erases a hand-made pattern; the knob read `0/16` over 7 steps | App | Apply from the current step count, and make it undoable |
| F3 | High | `SHIFT` + `ERASE` cannot be undone | App | One undo covering clear, euclid and variation |
| F4 | High | Cycling through the engines resets the engine knobs, even back on the first one | App | Keep knob values per engine and track |
| F5 | Medium | A scene change drops the user's own mutes | App | Keep manual mutes, or show that scenes own them |
| F6 | Medium | Scenes cannot be made or edited | Code | Add "store to scene". **Done** |
| F7 | Medium | After `STEP`, pads in `SOUND` toggle steps and the screen does not change | App | Leave step mode with the view, or show it in every header |
| F8 | Medium | `PATTERN` and `SCENE` screens are identical to the pixel, and both buttons light | App | Highlight the half the pads control, light only that button |
| F9 | Medium | `SOUND` shows no sign of playing or recording; the header says `READY` | App | Transport and record state in every header |
| F10 | Medium | With `EVENTS` on, a turned knob does not move, only a red dot appears | App | Show the step number and the locked value |
| F11 | Medium | `LOCK` off reverts knobs on all 8 tracks | Code | Say so on screen, or limit to what was turned |
| F12 | Medium | `REC` writes to the current step, so an early hit lands a step before the one meant | Code | Round to the nearest step |
| F13 | Medium | Nothing on screen labels the buttons above it | App | A label row, or drop the duplicates |
| F14 | Low | `PLUG-IN` differs between the MK3 decoder and the web page | Code | Make the page match |
| F15 | Low | `SEQ` reads `E(0,16)` over a pattern with steps (`src/ui/SeqView.cpp`) | App, board | Label only euclidean patterns |
| F16 | Low | The `PATTERN` grid says `ACTIVE` for tracks with no steps | App | Show empty slots as empty |
| F17 | Low | `SAMPLER` with no sample shows the synth's knobs under it | App | Hide them until a sample is loaded |
| F18 | Low | Contrast: labels 4.2:1, greyed engines 2.4:1, `EMPTY` slots 1.8:1 | App | Lighten; confirm on the real screens |

What works: loading over unsaved changes asks for a second push; the browser and file screens list
their own controls; `STEP` lights on the pads match the pattern.

## Order of work

1. Decide F1-F4. They would spoil any session with a real user.
2. Stage 1: blind agent runs of W1-W17, three to five times each, with and without a control sheet.
3. Stage 2: the three sessions with people.
4. When the MK3 arrives: stage 3, starting with legibility, latency and the chords.

Report each run as: workflow, stage, tester, passed, actions, time, what the tester expected and
what happened. Compare the same workflows after every UI change.
