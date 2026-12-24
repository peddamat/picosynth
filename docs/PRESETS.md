# Sound presets (Milestone 10)

Status: **plan, waiting for the owner's approval.** No code yet.

## What can be imported

Very little. The pinned upstream sources were checked on 24 December 2026.

| Engine | What upstream has | Plan |
|---|---|---|
| `DAISY VA`, `DAISY DRUM` | No presets (our own engines on DaisySP parts) | Design our own |
| `PLAITS` | No knob presets. Models `6-OP A/B/C` contain 32 named DX7-format patches each, **already compiled into our binary** and picked by `HARMONICS` | Design our own, and show the 96 patch names |
| `MSFA DX7` | One `epiano` voice in the code. The source tree also has `rom1a.syx`, Yamaha's factory bank | Design our own voices. Do not bundle the ROM: the repository's Apache licence does not clearly cover Yamaha's sounds |
| `SAMPLER`, `SOUNDFONT` | The sound is the file | Not in this milestone. A sound library needs its own licence check |

The 96 Plaits patches were put together from DX7 cartridges and user banks (`plaits/resources/fm_patches.py`). Showing
their names adds no new data to the binary.

## What a sound is

The engine, its four knobs, `CUTOFF`, `RESO`, `DECAY`, a level trim, and for DX7 the 128-byte voice.

The **trim** evens out loudness between sounds, so that auditioning does not favour the louder one and no filter has
to be closed just to make a sound quieter. It is -12 to +12 dB, 0 dB if absent, and separate from the mixer's level.
It is applied to the track ahead of that level, and has no knob. Loading a sound sets it and `ENGINE` puts it back to
0 dB.

It does **not** contain `FX SEND`, the mixer's level, pan, send B, pump, mute or patterns. Those belong to the mix and the song, so
trying sounds does not upset them.

## Workflow

`BROWSER` gets a fourth `TYPE`, `SOUND`. It opens with it from `SOUND`, `SEQ` and `MIX / FX`. From `SAMPLER` it opens
with the last file type, as now. The left hand is on the 4D encoder and the right hand stays on the pads.

```mermaid
flowchart LR
    A[BROWSER] --> B[List open<br>nothing changed]
    B -- turn 4D --> C[Audition<br>the track plays it]
    C -- turn 4D --> C
    C -- push 4D --> D[Kept]
    D -- turn 4D --> C
    C -- leave any other way --> E[Old sound back]
    D -- BROWSER --> F[Closed, new sound]
```

| Action | Result |
|---|---|
| Open | Nothing changes until the list moves |
| Turn the 4D encoder or knob 2 | The highlighted sound goes onto the selected track, after about 80 ms of rest. Pads and the running pattern play it through filter and effects |
| Push the 4D encoder | Keeps it. The browser stays open, as after loading a file |
| Leave without a push: `BROWSER`, a view button, another overlay, a track change, `ENGINE` | The old engine, knobs, DX7 voice and macro rest positions come back |
| `SHIFT` + `FILE` while auditioning | The old sound comes back first, so a project never stores an audition |
| Knob 3, `SCOPE` | `ENGINE` (default each time): sounds of this track's engine. `ALL`: every engine, and loading may change it |
| Knob 4, `CATEGORY` | `ALL`, `BASS`, `KEYS`, `LEAD`, `PAD`, `PLUCK`, `DRUM`, `FX` |
| Knob 5, `TRACK` | As now. The track that was left gets its old sound back |

On a `SAMPLER` or `SOUNDFONT` track, `ENGINE` scope says that there are no sounds. `ALL` works, and the file stays in
RAM so that leaving puts it back.

MK3 lights: `BROWSER` blinks during an audition and is lit steadily otherwise. None of this has been tried on a real
MK3.

## Mockups

Drawn with the app's own renderer, fonts and widgets at 480 x 272 per screen. Sound names, values and counts are
placeholders.

**1. Opened on a Plaits track.** The green dot marks the sound the track has.

![Browser opened](design/presets/1-open.png)

**2. Scrolled.** The track already plays `Glass Bell`, and the amber badge says it is not kept yet.

![Audition](design/presets/2-audition.png)

**3. `SCOPE` = `ALL`, `CATEGORY` = `BASS`.** The engine changes with the sound.

![All engines](design/presets/3-all-engines.png)

**4. Kept, browser closed.** The name is in the header of the right screen. The left header has no room for it next to
the `AUTO` badge.

![Kept](design/presets/4-kept.png)

**5. A knob turned afterwards.** `*` means that the track no longer matches the preset.

![Edited](design/presets/5-edited.png)

**6. Plaits `6-OP` models.** The patch name replaces the label `HARMONICS`. Ten characters do not fit inside the arc.

![6-OP names](design/presets/6-6op-names.png)

## Storage

Factory sounds are a text file in the repository, `presets/factory.sounds`, built into the binary. It uses the names of
the project format, with choices stored by name:

```
sound engine=plaits category=bass name="Rubber Bass" model=modal harmonics=0.4 timbre=0.55 morph=0.3 cutoff=0.8 reso=0.2 decay=0.5 trim=-3
```

A DX7 sound adds `dx7=` with the 128 bytes, as the `patch` record does. User sounds (later) are the same lines in files
under `SOUNDS/`.

A project adds `sound="Rubber Bass"` and `trim=-3` to its `track` record. The name is only for the header and the
list's dot. The knobs stay in `param` and the trim in `track`, so a changed or removed factory sound never changes a song. An older program loads such a project, says that it
does not know everything in it, and saves a new file.

## Engine details

- Sounds of the same engine are sent as parameter changes. Another engine or another DX7 voice is an engine swap, which
  already fades the old one out, and a newer request replaces one that is still waiting. Nothing new runs on the audio
  thread.
- Loading moves knobs the same way `ENGINE` does, so macros keep their current rules.
- Sounds differ in loudness, which misleads when auditioning. A test renders every factory sound and requires it to be
  audible, not to clip, and to lie within a loudness window.

## Tasks (one PR each)

1. **10a.** File format with `trim`, the trim in the track and in projects, a built-in factory list with an `Init` sound
   per engine, and the render test.
2. **10b.** `SOUND` in `BROWSER`: audition, keep, restore, name on the `SOUND` view and in projects.
3. **10c.** Names of the `6-OP` patches.
4. **10d. Done** ([PR #47](https://github.com/peddamat/picosynth/pull/47), merged 24 December 2026). The `DAISY DRUM`
   kick was a click because DaisySP's port scales two of its values wrongly. It is now Plaits' 808 kick. The closed
   and open hi-hat had the same kind of fault and are now Plaits' too. The snare is unchanged: its filter values look
   doubtful in the same way, but this has not been looked into.
5. **10e.** End Plaits `CHIPTUNE` notes. In a trial rendering all 24 settings tried still sounded 3 s after release.
   From reading the code, the wrapper leaves the envelope amount at 0. Reproduce it first.
6. **10f.** Upgrade `DAISY VA` (below).
7. **10g.** About 64 factory sounds, 16 per synth engine (`DAISY DRUM` sounds are kits), with a command that renders
   them to WAV files. Claude writes and measures them, but cannot hear them. **The owner listens and rejects.** Comes
   after 10d to 10f, which change what the sounds can do. Kits
   tried before 10d have to be redone.
8. **10h. Later:** `SHIFT` + push saves the track's sound to `SOUNDS/` with an automatic name.

10d changed how existing projects and demo songs sound, and 10e will too. 10f must not.

## `DAISY VA` upgrade (10f)

Today it has no filter envelope or glide, and velocity changes only loudness. It gets four more knobs, on a second page
of `SOUND`:

| Knob | Does |
|---|---|
| `ENV AMT` | How far an envelope opens the track's filter at each note |
| `ENV DECAY` | How fast that envelope falls |
| `GLIDE` | Slide time between notes |
| `VEL` | How much velocity adds to `ENV AMT` |

- **`ENV AMT`, `GLIDE` and `VEL` are off when absent or at zero**, and existing projects and demo songs then sound as
  before. `ENV DECAY` is a time and only matters when `ENV AMT` or `VEL` is up.
- Pressing `CHANNEL` / `PLUG-IN` again on `SOUND` flips the page. The arrows stay free for Milestone 9's plan. Only the
  left screen's knobs change. The right screen keeps `CUTOFF`, `RESO`, `DECAY` and `FX SEND`.
- The filter is in `TrackStrip`, so the envelope goes there. Other engines could use it later.
- The knobs can be locked to steps and moved by macros like the others, and are part of a sound and of a project. This
  is the larger part of the task: eight knobs per track is built into locks, macros, the project format and the views.
- A Moog-style ladder filter (DaisySP's MIT `LadderFilter`) is **not** included. Its CPU cost has to be measured on the
  board first.

**Page 1** is today's page with `1/2` in the header. With the envelope in use, the right screen shows where it opens the
filter to and how fast it falls.

![DAISY VA page 1](design/presets/7-va-page1.png)

**Page 2**, with `ENV AMT` touched.

![DAISY VA page 2](design/presets/8-va-page2.png)

**Page 2 with everything off**, as on an existing project.

![DAISY VA page 2, off](design/presets/9-va-page2-off.png)

## Open for the owner

| # | Question | Recommendation |
|---|---|---|
| 1 | Does a sound leave `FX SEND` alone? | Yes |
| 2 | Step locks on a track whose engine changes: they then move other knobs | Keep them and warn (mockup 3), as `ENGINE` keeps them today |
| 3 | The 96 `6-OP` patches: names on the knob only, or also entries in the sound list? | Knob only. Listed, they would outnumber our own sounds |
| 4 | Where the new `DAISY VA` knobs go | A second page of `SOUND`, as in mockups 7 to 9 |
