# Sound library: 40 sounds per engine, found by kind

Status: **in progress**, 25 December 2026. The owner asked for it: *think big, we can pull things back later*. Everything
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

| Task | What |
|---|---|
| **S1. Format** | A sound can carry 128 bytes of its own on every engine that needs it, as DX7 voices do. A **shape** for all engines: attack, filter type, drive, crush, width, and an LFO. All off by default, so existing songs do not change |
| **S2. `KIT`** | A new drum engine: 16 pads, each with its own model, tuning, decay, tone, level, pan and choke group. 808 and 909 kicks and snares, claps, rims, cowbells, toms, congas, shakers, cymbals, snaps, FM and modelled percussion. The same drum is on the same pad in every kit |
| **S3. `POLY`** | A new six-note analog synth: two oscillators with interval, sync and cross modulation, up to seven saws, noise, four filters, full envelopes, pitch envelope, LFO and drift. For strings, brass, pads and long 808s that drop |
| **S4. `PLAITS`** | A second page of knobs: the second output, and the note's envelope on `TIMBRE` and `MORPH` |
| **S5. Sounds** | 40 for each of `DAISY VA`, `POLY`, `PLAITS`, `DX7` and `KIT`. `DX7` gets eight voices |
| **S6. Browser** | Kinds first, the engine as a filter |
| **S7. Checks** | A test that no two sounds of an engine are alike. A page to listen to all of them and to say keep or drop |
| **S8. `SAMPLER` and `SF2`** | 40 each. Needs sample files, see the questions |

`DAISY DRUM` stays for songs that use it, but is no longer offered.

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
- **Nothing copied.** Melodee is GPL-3 and LOOM-8 is MPL-2.0. Only their documentation was read, for how they sort and check
  sounds. No code and no preset data comes from either. Factory banks of Yamaha, Casio or Sequential are left out too.

## Limits

- **The author cannot hear.** Loudness, pitch, length and likeness are measured. If a sound is *good* is for the owner to
  say, on the listening page.
- **CPU on the board is estimated** until `boardtest cpu` has run there. The old snare alone takes 11.0 % of a period. The Plaits
  snare, which `KIT` uses, was measured at 2.1 %.
