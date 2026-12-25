# Milestone 7: tracker synth engines

Status: **proposed on 25 December 2026, waiting for the owner.** No code exists. Written overnight, so everything here is
open.

## What it could mean

The roadmap only has the title. This plan reads it as *the kinds of sound that trackers are known for*: small synths with
few knobs, and instruments that move by themselves in fast ticks. It proposes one feature and three engines:

| Task | What | Why | Size |
|---|---|---|---|
| 7a | **Tables**: 16 rows that change a note while it sounds, for any engine | It is what makes a tracker sound like one, and it helps every sound there is | Large |
| 7b | `WAVE`: single-cycle waves with warp and mirror | No engine here has raw digital waves. The Plaits wavetable model is smooth and soft | Medium |
| 7c | `HYPER`: a chord of detuned saws that follows `BRAIN` | One track plays a wide chord. Today that takes a `DX7` or a SoundFont | Medium |
| 7d | `BRAIDS`: the models of Mutable's Braids | About 45 models from a source that is already pinned | Medium |

**Recommendation:** 7a first, alone. Then 7b and 7c. Decide on 7d after listening to it on a computer, because it overlaps
with `PLAITS`.

A chip engine (pulse, triangle, noise) is not proposed: `PLAITS` has `CHIPTUNE`, and `WAVE` with a table does the rest. An
FM engine with 4 operators is not proposed either: `DX7` and three `6-OP` models are there.

## 7a. Tables

A table belongs to the sound of a track, next to its four knobs. While a note sounds, the table runs from row 1.

| Column | Values | Effect |
|---|---|---|
| `PITCH` | -24 to +24 semitones, or empty | Transposes, from the note that was played |
| `LEVEL` | 0 to 100 %, or empty | Volume of the note |
| `KNOB` | A target and a value, or empty | The same targets as a step lock |
| `JUMP` | Row 1 to 16, or empty | Repeats a part. Without it, the table stops at its last row and stays there |

- **Speed:** ticks of 1/96 of a bar (six per step), or a fixed 60 Hz as old consoles had. One value per table, 1 to 16 ticks
  per row.
- **Where it runs:** in `AudioCore`, at the start of a control block, before the engines. A block is 0.33 ms, so a tick is at
  most that late. It uses `SetPitchBend`, a gain next to `duckTo` and `ApplyLocks`, so no engine has to change.
- **Data:** 16 rows of 6 bytes per track, in a `Snapshot` like the patterns. Nothing is allocated.
- **Precedence:** a knob that is locked on the step wins over the table, and the table over the knob.
- **Editing:** a page in `SHIFT` + `PLUG-IN` (not used yet, but the `SHIFT` page has no line left for it). The pads choose the row, the
  knobs set its columns. `ERASE` + pad empties a row.
- **File:** a `table` record per track, written only if there are rows. A sound in `presets` gets the same fields.

Open point: `SetPitchBend` is ignored by `DAISY DRUM`, and moves all notes of a chord on `DX7` and `SAMPLER` together. That
is right for a table, but it cannot arpeggiate single notes of a held chord. The arpeggiator does that.

**Done when:** `audio_test` checks an octave arpeggio to the sample, that the card's buffer size changes nothing, and that
an empty table gives bit for bit the sound of today.

## 7b. WAVE

- **Knobs:** `WAVE` (32 single-cycle waves of 64 points in families), `WARP` (moves the middle of the cycle), `MIRROR` (folds
  the second half back) and `CRUSH` (64 to 4 points per cycle).
- **Original waves**, computed by a script in `tools/` like the font, so there is no licence question.
- **Aliasing** is part of the sound at high `CRUSH`. Otherwise it is held down with two mipmaps per wave and 2x oversampling.
- **Cost, by comparison:** near `DAISY VA` (2.4 % of a period on the board). Memory: 32 x 64 x 2 bytes, once for all tracks.

## 7c. HYPER

- **Knobs:** `CHORD` (single, then the chords of `BRAIN`), `SPREAD` (detune), `SHAPE` (saw to pulse) and `WIDTH` (stereo).
- Six oscillators with PolyBLEP edges, spread over the notes of the chord. With `BRAIN` on, it takes the scale of the song.
- **Cost, by comparison:** six simple oscillators and a stereo strip, so 3 to 5 %. This is the one to measure first. A
  `boardtest cpu` line belongs in the same PR.
- The free phase at each note start is random but seeded, so that a render is repeatable (`demo_test` needs that).

## 7d. BRAIDS

- `braids/` is in the pinned `eurorack` source, and all its `.cc` and `.h` files carry the MIT licence (checked on
  25 December 2026). Files that it uses from `stmlib` still need that check.
- It is fixed-point code for a 72 MHz Cortex-M3, at 96 kHz in blocks of 24 samples. It needs half-band decimation to 48 kHz,
  and blocks of 32, or a small queue as `Dx7Voice` has.
- **Knobs:** `MODEL`, `TIMBRE`, `COLOR`, and one free for a decay inside the model.
- **Risk:** 380 KB of resource source text, of which only part is needed. Measure the size of the binary before and after.
- **Against it:** many of its models live on in `PLAITS`. New would be the vowel, saw swarm, bell, drum, `QPSK` and
  noise models in their rawer form.

## What every new engine needs

1. `EngineId` at the end of the list, names and ranges in `Params.cpp`, and a class with `VoiceEngine`. Its size may raise
   `kEngineStorageSize`, which exists 17 times.
2. The project key in `Project.cpp`. An older program shows an unknown engine as newer and does not overwrite the file.
3. The engine row of the `SOUND` view has six fields for six names. **It has no room for a seventh.** Either two rows, or a
   list like the browser's. This needs a picture for the owner before 7b.
4. A tab on the sound page, an `Init` and 10 to 20 factory sounds, all within the loudness window of `audio_test`.
5. `TestNoHeap`, the test of buffer sizes, a random project, `boardtest cpu`, and no ARMv8 instructions (rule 7).

## Questions for the owner

1. Is this what you meant by tracker synth engines, or did you have a certain device or format in mind?
2. Tables first, as proposed? They are the largest part and not an engine.
3. Should `BRAIDS` be in at all?
4. Playing old tracker files (`.mod`, `.xm`) is not in here. Is that wanted?
