# Milestone 9: longer patterns and notes

Status: approved by the owner on 24 December 2026, with every recommendation in section 7. Written against `2ba3256`.

**Proposal:** patterns of 1 to 64 steps, shown in pages of 16. A note lasts 1/16 of a step to 64 steps. One note per
step and one sequencer note per track, as now.

## 1. Current limits

- `kSeqSteps = 16` (`src/engine/Sequencer.h:13`) sets array size, length clamps, file limits and UI columns.
- `SeqStep::gate` is `uint8_t` sixteenths of a step, clamped to 16 (`Sequencer.h:81`, `Project.cpp:399`), so a note
  lasts one step at most. No control on the device edits it.
- The pads, `seqActiveMask` (`Mk3Backend.h:53`, `uint16_t`) and `SeqView` assume 16 columns.
- `FOLLOW` only sets a flag and its light (`App.cpp:1868`).

Copies of the data:

- Every edit calls `PublishPattern` (`App.cpp:481`): 8 track patterns into the bank, then one `PatternState` into
  each of two triple buffers (audio, UI). Readers only swap an index, so the audio thread never copies.
- It runs per encoder or pad event, and once per step while `AUTO` records (8.3/s at 124 BPM).
- Held in RAM: 7 `PatternState` (master, two triple buffers), 32 bank patterns, 8 undo patterns.

`sizeof`, compiled with the ARM build's flags (desktop x86-64 gives the same for these structs), in bytes.
16 is today. The other columns change `kSeqSteps` and make `gate` `uint16_t` in a scratch copy.

| Steps | `SeqStep` | `SeqTrackPattern` | `PatternState` | Bank | Undo | Copied per edit | `App` |
|---|---|---|---|---|---|---|---|
| 16 (now) | 16 | 259 | 2112 | 8288 | 2072 | 6296 | 1173312 |
| 32 | 18 | 580 | 4680 | 18560 | 4640 | 14000 | +31 KB |
| 64 | 18 | 1156 | 9288 | 36992 | 9248 | 27824 | +86 KB |
| 128 | 18 | 2308 | 18504 | 73856 | 18464 | 55472 | +197 KB |

`ProjectData` (temporary, on load and save): 11496 now, 21800 at 32, 40232 at 64.

At 64 steps, 200 edits/s is 5.6 MB/s of copying on the input thread. The RAM is small against the 36 to 39 MB free
on the 6a image. Unverified: copy time and cache effect on the Cortex-A7.

## 2. Maximum length: 64

| Max | For | Against |
|---|---|---|
| 32 | Least RAM and UI work | Two bars. A four-bar line still needs pattern switching |
| **64** | Four bars, one default scene. 4 pages. Power of two, so index masks still work | 4.4 x copy per edit |
| 128 | Eight bars | Doubles again, 8 pages to navigate with two buttons |

`length` stays any value from 1 to the maximum, so tracks of different lengths keep working.

## 3. Data and audio thread

- Storage stays fixed arrays inside `PatternState`, passed through the same `Snapshot` (rules 1 and 2). No
  allocation, no new channel.
- `gate` becomes `uint16_t` in sixteenths of a step, 1 to 1024.
- The sequencer counts a note down in steps (`double`, minus `frames / stepSamples` per block) instead of samples
  (`Sequencer.h:208`). A long note then follows tempo changes.
- Length counts from the actual, swung onset. A 1-step note on an even step ends `swing / 2` of a step before the
  next one. From an odd step it runs into the next onset and is cut there.

| Case | Behaviour proposed |
|---|---|
| New note on the track while one is held | The old one is released first, as now. Also for polyphonic engines |
| Step fails its condition or probability, or has only locks | The held note goes on. Locks apply during it |
| Tie or legato | A longer note. No slide without retrigger |
| Ratchet | As now: short hits within one step, length above one step ignored |
| `STOP`, `PLAY` pause, `RESTART`, panic | Released, as now |
| Pattern or scene switch, project load | Release. Needs a `uint8_t source[kNumTracks]` counter in `PatternState` |
| Origin step cleared (pad, `ERASE`, Euclid, variation) | Release: the sequencer keeps the step index and checks it |
| Mute, solo | Note keeps running silently, so unmuting brings it back |
| Note longer than the pattern | Retriggered when its step comes round. If that trigger fails, it rings on |
| Pattern shortened below the playing note's step | Release |
| Same pitch also held by hand | The sequencer's note-off releases both (as now, more likely with long notes) |
| Engine swap during a note | New engine starts silent until the next trigger (as now, read from code) |

What note length does per engine (read from code, not listened to):

| Engine | Effect of note-off |
|---|---|
| `DAISY VA` | Engine ignores it. The track envelope releases, but `DECAY` still fades unless at `HOLD` |
| `PLAITS` | At `HOLD`: sustains until note-off. Otherwise note-off shortens the decay |
| `DAISY DRUM` | None |
| `DX7`, SoundFont | Normal release. The patch or font decides whether it sustains |
| Sampler | Releases an unsliced sample. Sliced samples ignore it |

Existing limitation to confirm with a test: a quantized switch is published after the input thread sees the boundary
step already played (`App.cpp:180`). The new pattern therefore misses that step. With the release rule, a long note
that the old pattern starts there is cut after a few ms. Fixing it means queuing the switch in the audio thread.

Bar position stays global: `step = globalStep % length`. A 64-step pattern switched in at bar 2 starts at step 17.
`BAR` quantize and scene `bars` stay 16 steps.

## 4. UI

- **Pages.** `kPageSteps = 16`, separate from `kSeqSteps`. Pads, step grid, LEDs, pad `ERASE` and `StepToggle`
  work on `page * 16 + n`. The page is state in `App`, updated by the input thread, so pads and screen agree.
- **Page buttons.** MK3 arrow left and right (report bytes 8 and 7). Today they change track (with `SHIFT`, octave),
  the same as the 4D left and right pushes, so nothing is lost (`Mk3Protocol.cpp:175-182`). New `Button` values,
  also in the web page and simulator. `SHIFT` + arrow keeps octave.
- **`FOLLOW`.** On and playing: the page is the playhead's. Pressing an arrow turns it off. It is on by default.
- **Note length.** `SEQ` knob 5, now `BPM`, becomes `NOTE` for the selected step. `TEMPO` still sets BPM.
  Values: 1/16 steps up to 1, 1/4 steps up to 4, whole steps above.
- **`SEQ` left.** Header shows `PAGE 2/4`. Each active step draws its length as a line across the columns, including
  tails from earlier pages. The widget key therefore includes `gate` of all steps.
- **`SEQ` right.** The matrix shows the selected page for every track (clamped to its length). The Euclid ring
  draws all `length` steps; dots get smaller above 32.
- **Pattern length.** Knob 4 and the `PATTERN` overlay go to 64. Steps beyond the length are kept, as now.
- **Euclid.** `K` and `ROTATE` reach `length`. Fix the hard-coded `15.0f` (`App.cpp:1697`). Both knobs re-read the
  rounded value on every turn, so at 64 small detents may never advance: add an accumulator.
- **`REC`** writes to the playing step on any page. Optionally it sets the length from how long the pad was held.
- **`AUTO`** needs no change: it already works modulo `length`. `ERASE` + knob clears all steps.
- The owner's mockup has no paging that I found by searching it. Unverified: I did not open it in a browser.

## 5. Project format

No new fields and no version change. Version 2 already writes `gate` in steps.

| Field | Old limit | New limit |
|---|---|---|
| `pattern` `length`, `euclid` / `rotate` | 16 / 15 | 64 / 63 |
| `step` third number | 16 | 64 |
| `step` `gate` | 1 | 64 |

- Old files load unchanged. Version 1 keeps `gate` 1 to 16 sixteenths.
- A new file with only up to 16 steps and `gate` up to 1 loads fully in older builds.
- Otherwise an older build reports newer data: steps 17+ are skipped, `length` above 16 stays at the default 16,
  `gate` above 1 becomes 1, and saving creates a new project (read from `Project.cpp`, not run).
- Above the new limits the same rules apply. `sample_test.cpp:961-971` uses `gate=3.5`, `step 1 1 17` and
  `length=32` as examples of newer data and must move to 65.
- Worst-case file (32 full patterns) is about 0.3 MB by estimate, under `kMaxProjectBytes` (1 MiB).

## 6. Tasks, one PR each

1. **9a. Long notes, up to 64 steps.** `uint16_t gate`, countdown in steps, release rules, `source` counter, format
   limit for `gate`, `NOTE` knob and its drawing on one page.
   Tests: `audio_test` release sample for gates of 1/16, 1 and 10 steps, tempo change mid-note, retrigger cut,
   stop, restart, switch, cleared step, `TestNoHeap` with long notes; `sample_test` round trip and a new saved
   project; `ui_test` random test; `app_test` knob.
2. **9b. Pages, still 16 steps.** Split `kPageSteps` from `kSeqSteps`, arrow buttons, page state, `FOLLOW`.
   Tests: `mk3_test` arrows and LEDs, `web_test` step index, `app_test` follow, existing pixel tests.
3. **9c. 64 steps.** Raise `kSeqSteps`, format limits, page header, tails across pages, matrix, ring, Euclid fix.
   Tests: `audio_test` 64-step onsets and conditions, `sample_test` round trip and limits, `app_test` edit and
   erase on page 4, `ui_test` random test over pages and lengths.
4. **9d. Comfort** (if wanted): `REC` note lengths, double a pattern. Tests in `app_test`.

Needs the owner's board (no MK3): after 9a, listen to long notes per engine through the web controller. After 9c,
8 tracks of 64 steps while turning knobs with `AUTO`: audio load, dropouts, input lag, save and load time.
Arrow buttons and pad LEDs wait for the MK3 (2b).

## 7. Decisions

All made by the owner on 24 December 2026.

| # | Question | Decision |
|---|---|---|
| 1 | Maximum length | 64 |
| 2 | Note length range and storage | Up to 64 steps, `uint16_t` (+2 bytes per step, about 2 KB of each copy) |
| 3 | Which control sets note length | `SEQ` knob 5, replacing the duplicate `BPM`. Or `SHIFT` + `STEP` knob |
| 4 | Page buttons | Arrow left/right. Track stays on the 4D pushes and group buttons |
| 5 | Pattern switch: global position or restart at step 1 | Global, as now |
| 6 | Fix the missed step at quantized switches (section 3) | Yes, as its own PR before 9a |
| 7 | New length on a lengthened pattern: empty or copy of page 1 | Empty; copy with the "double" action in 9d |
| 8 | `REC` records note length | Yes, in 9d |
| 9 | Ties, slides, more than one note per step | Not in this milestone |
