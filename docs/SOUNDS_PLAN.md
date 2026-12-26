# Sound library: 40 sounds per engine, found by kind

Status: **built**, 26 December 2026. Open: the owner's ears, and the load of a whole song on the board. The owner asked for it: *think big, we can pull things back later*. Everything
is on the branch `sound-library`. It replaces task 10h of [`PRESETS.md`](PRESETS.md) and does L8 of `WORKFLOW_PLAN.md`
([PR 107](https://github.com/peddamat/picosynth/pull/107)).

## What is there today

Every factory sound was rendered and compared with every other one of its engine: loudness-matched mel spectrograms,
mean difference in dB. Sounds within 6 dB of each other count as one.

| Engine | Sounds | Really different | Why |
|---|---|---|---|
| `DAISY VA` | 16 | 11 | One pitch for both oscillators, no noise, no slow attack, no LFO, one filter, one note at a time |
| `DAISY DRUM` | 16 | 10. **3 kicks**, 11 snares, 9 hats | One 808 kick, one snare, one hat. Four knobs turn all three at once |
| `MSFA DX7` | 16 | 10 | The engine can do far more. The voices use the same few algorithms and envelopes |
| `PLAITS` | 40 | 29 | 24 good models, but the second output and all modulation are not connected |

Presets alone cannot fix this. LOOM-8, a firmware for the FM-1, had 16 sounds for each of 14 engines, and its author
found that they "all sound somewhat the same". So the engines come first.

## What gets built

| Task | What | State |
|---|---|---|
| **S1. Format** | A sound carries 128 bytes of its own on every engine that needs it, as DX7 voices do | **Done** |
| **S2. `KIT`** | A new drum engine: 16 pads, each with its own model, tuning, length, tone, punch, level, pan, drive and choke group. The same drum is on the same pad in every kit | **Done**, 41 kits |
| **S3. `POLY`** | A new analog and wavetable synth with eight notes: two oscillators with interval, sync, FM and ring, up to eight saws each, noise, full envelopes, LFO, bodies and vowels, an effect | **Done**, 52 sounds |
| **S4. Patches** | `DAISY VA` and `PLAITS` get an envelope, filter types, an LFO, pitch and knob envelopes and an effect. `PLAITS` gets its second output and `GLIDE` | **Done** |
| **S5. Sounds** | 40 for each of `DAISY VA`, `PLAITS` and `DX7`. `DX7` gets eight notes | **Done**, 42, 41 and 41 |
| **S6. Browser** | Kinds first, the engine as a filter | **Done** |
| **S7. Checks** | A test that no two sounds of an engine are alike. A page to listen to all of them and to say keep or drop | **Done** |
| **S8. `SAMPLER` and `SF2`** | Recorded instruments, and loops and hits to cut up. A sound can bring a file, from the card or from the flash | **Done**, 48 instruments and 40 loops and hits |

`DAISY DRUM` stays for songs that use it, but is no longer offered.

### Really different, by the same measure

| Engine | Before | Now |
|---|---|---|
| Drums | 10 of 16 | 38 of 42 |
| `POLY` | - | 45 of 53 |
| `DAISY VA` | 11 of 16 | 36 of 43 |
| `PLAITS` | 29 of 40 | 40 of 42 |
| `DX7` | 10 of 16 | 40 of 42 |

The synths are compared by one held C3 and the kits by a kick, a snare and a hat. The count includes the plain `Init`.

## The kinds

Sixteen, because the controller has sixteen pads.

| | | | |
|---|---|---|---|
| **KITS** | **PERC** | **BASS** | **SUB** (808s and other long lows) |
| **KEYS** (pianos, clavs) | **ORGAN** | **BELLS** (and mallets) | **PLUCK** (guitar, harp, koto) |
| **STRINGS** | **BRASS** (and winds) | **VOICE** | **PAD** |
| **LEAD** | **STAB** (chords and hits) | **CHIP** | **FX** |

## The boss

*Channel Rick Ross.* That is a palette and not one sound: long tuned 808s, slow orchestral strings, French horns and
trombones, a choir, church organ, dark bells, a soul-sample electric piano, a harp, and a crisp kit with fast hats. These
sounds are in the kinds above with everything else, and together they are a ready-made band for `NEW` (task L7).

## Rules for the sounds

- **Each one has a gesture of its own**, which its `about` line names. If the line could belong to two sounds, one goes.
- **Bread and butter first.** Each kind starts with the ones that people look for by habit.
- **No loudness tricks.** Trims come from measurement, as before.
- **Say where things come from.** The owner allowed GPL code. `src/engine/gpl/KitCircuits.h` names the source of every
  drum circuit, and `presets/samples/README.md` the recordings of `SF2`: VSCO 2 CE (CC0) and FluidR3 (MIT). No preset data
  was taken from anywhere. Factory banks of Yamaha, Casio or Sequential are left out, because we have no licence for them.

## Limits

- **The author cannot hear.** Loudness, pitch, length and likeness are measured. If a sound is *good* is for the owner to
  say, on the listening page.
- **Notes of `POLY` are what costs.** Measured on 26 December 2026 (`measurements/2026-12-26-boardtest-sounds.md`): a kit
  with six drums at once takes 4.0 to 6.7 %, one note of `DAISY VA` or `PLAITS` about 4 %, eight of `DX7` 4.6 %, but eight
  of `POLY` 15 to 22 %. So all tracks share a limit ("Sound library" in `DECISIONS.md`). No whole song has been measured on
  the board yet, and `kMostNotesLoad` waits for that.
