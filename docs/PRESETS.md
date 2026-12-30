# Sound presets (Milestone 10)

Status: **approved by the owner on 24 December 2026.** The drum fixes (10d) are done. The sound page follows
`UI_PLAN.md` (decision 8, `design/subscreens/sound.png`).

## What can be imported

Very little. The pinned upstream sources were checked on 24 December 2026.

| Engine | What upstream has | Plan |
|---|---|---|
| `DAISY VA`, `DAISY DRUM` | No presets (our own engines on DaisySP parts) | Design our own |
| `PLAITS` | No knob presets. Models `6-OP A/B/C` contain 32 named DX7-format patches each, **already compiled into our binary** and picked by `HARMONICS` | Design our own, and show the 96 patch names |
| `MSFA DX7` | One `epiano` voice in the code. The source tree also has `rom1a.syx`, Yamaha's factory bank | Design our own voices. Do not bundle the ROM: the repository's Apache licence does not clearly cover Yamaha's sounds |
| `SAMPLER`, `SOUNDFONT` | The sound is the file | Since Milestone 12 a factory sound can bring one: `presets/samples/README.md` |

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

## The sound page

One page, opened by `BROWSER` and by a short push of the 4D encoder in `SOUND`, on the sound that the track has. The left hand is on the 4D encoder and
the right hand stays on the pads.

```mermaid
flowchart LR
    A[BROWSER] --> B[Page open<br>nothing changed]
    B -- turn 4D, KIND or ENGINE --> C[Audition<br>the track plays it]
    B -- USE IT or push --> D
    C -- turn 4D --> C
    C -- USE IT or push --> D[Kept]
    D -- turn 4D --> C
    C -- UNDO --> B
    D -- UNDO --> B
    C -- DONE or leave --> E[Closed<br>old sound back]
    D -- DONE --> F[Closed<br>new sound]
```

| Control | Result |
|---|---|
| 4D encoder or knob `SOUND`, turn | The highlighted sound goes onto the track after about 80 ms of rest. Pads and the running pattern play it through filter and effects |
| `USE IT`, or push the 4D encoder | Keeps the highlighted sound, also one that was not heard yet. The page stays open. The key is lit while the track does not have that sound |
| `SHIFT` + `BROWSER` | Plays the highlighted sound again |
| `UNDO` | The sound the track had when the page opened, also after `USE IT` |
| `DONE`, or leaving in any other way | Closes. A sound that was not kept goes back: engine, knobs, DX7 voice and macro rest positions |
| `SHIFT` + `FILE` while auditioning | Saves the old sound and stays on the page, so a project never stores an audition |
| Knob `KIND`, or 4D encoder to the sides | The tabs: `ALL`, sixteen kinds from `KITS` to `FX`, `START` (a plain sound of each engine), `MINE`, `BANKS`, `FILES`. The highlighted sound of the new list goes onto the track after 200 ms of rest, so turning past lists is quiet. On `FILES` it is the preview |
| Knob `ENGINE` | `ALL`, or only the sounds of one engine. Kinds that it does not have are dim, and `KIND` skips them. The highlighted sound stays if it fits, or else the new one is heard as with `KIND` |
| Knob `HEAR IT` | `AUTO` plays one note on the track when the highlight rests and the sequencer is stopped |
| Knob `KNOBS` | `FROM THE SOUND` loads the whole sound. `KEEP MINE` changes the engine, model or voice and keeps the knobs that still mean the same |
| `SAVE MINE` | Keeps the sound of the track, which is what one hears (also what was only tried out), and asks for its name. It is then on `MINE` |
| `SHIFT` + `FAVOURITE` | Puts a factory sound on `MINE` too, or takes it off |
| `SHIFT` + `DELETE`, twice | On `MINE`, deletes a saved sound. Tracks that have it keep their knobs |

- **The lists.** A kind lists the factory sounds of all engines and the saved ones that were made from such a sound, with
  the engine on the right. `BANKS` lists the voices of the `.syx` banks, with the name of the bank in the title.
- **Sounds with a file.** Those of `SF2` and `SAMPLER` load theirs while they are tried out, and `UNDO` brings the old file
  back too. `presets/samples/README.md` says where the files are looked for. A loop has 16 slices, one for each pad, and is
  heard as a whole on the page.
- **Files.** The `FILES` tab lists WAV and SF2 files and behaves as `BROWSER` does today: the preview does not touch
  the track, and `USE IT` loads. There the right-hand knobs are `LOAD AS` (stereo or mono) and the preview `LEVEL`.
- **The right screen** says what the highlighted entry is, in words, and what its four knobs are or do.
- **Lights.** `USE IT` blinks on the beat while a sound is not kept, as the rule for "waits for a second press" says.
  None of this has been tried on a real MK3.

## Mockups

Drawn with the app's own renderer and `Theme.h` at 480 x 272 per screen. Sound names, texts, values and counts are
placeholders. The keys above the right screen are task 11b of `UI_PLAN.md`.

**1. Opened on a Plaits track.** The green dot marks the sound the track has.

![Page opened](design/presets/1-open.png)

**2. Scrolled.** The track already plays `Glass Bell`.

![Audition](design/presets/2-audition.png)

**3. Further down the same tab,** the plain Plaits models.

![Plaits models](design/presets/3-plaits-models.png)

**4. Another engine.** The pattern's step locks now move other knobs, and the page says so.

![Another engine](design/presets/4-analog-locks.png)

**5. Kept, then a knob turned.** The title of the `SOUND` view carries the name. `*` means edited.

![Kept and edited](design/presets/5-kept.png)

**6. Plaits `6-OP` models.** `HARMONICS` shows the patch name.

![6-OP names](design/presets/6-6op-names.png)

## Storage

Factory sounds are a text file in the repository, `presets/factory.sounds`, built into the binary. It uses the names of
the project format, with choices stored by name:

The first line is `monad-sounds 1` and the last `end`. `PROJECT_FORMAT.md` has the rules.

```
sound engine=plaits category=bass name="Rubber Bass" model=modal harmonics=0.4 timbre=0.55 morph=0.3 cutoff=0.8 reso=0.2 decay=0.5 trim=-3 about="Short and round."
```

`category` is shown beside the name in the list, and `about` is the line on the right screen. A DX7 sound adds `dx7=` with the 128 bytes, as the `patch` record does. Saved sounds are the same lines in
`SOUNDS/mine.sounds` (`/mnt/sd/SOUNDS` on the device, `sounds` in the simulator, or `--sounds`), and the favourites are
in `SOUNDS/favourites.txt`, one `engine number, tab, name` per line.

A project adds `sound="Rubber Bass"` and `trim=-3` to its `track` record. The name is only for the title and the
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

1. **10a. Done** (24 December 2026). File format with `trim` and `about`, the trim in the track and in projects, a
   built-in factory list with an `Init` sound per synth engine, and the render test (`audio_test`), which wants the
   loudest 400 ms within -21.5 dB ± 3 and peaks below -1 dB. It measures plain RMS, so a low bass counts as louder
   than it is heard: 10h has to judge the trims by ear too.
2. **10b. Done** (25 December 2026). The sound page with the synth tabs: audition, `USE IT`, `UNDO`, `DONE`, name on
   the `SOUND` view and in projects. The logic is in `src/app/SoundPage.cpp`. **Not tried on the MK3.**
3. **10c. Done** (25 December 2026). The `SAMPLER` tab and the `.syx` voices. The page replaces the old `BROWSER`.
4. **10d. Done** ([PR #47](https://github.com/peddamat/picosynth/pull/47), merged 24 December 2026). The `DAISY DRUM`
   kick was a click because DaisySP's port scales two of its values wrongly. It is now Plaits' 808 kick. The closed
   and open hi-hat had the same kind of fault and are now Plaits' too. The snare is unchanged: its filter values look
   doubtful in the same way, but this has not been looked into.
5. **10e. Done** (25 December 2026). Names of the `6-OP` patches, on the `HARMONICS` knob.
6. **10f. Done** (25 December 2026). Plaits `CHIPTUNE` notes ended neither by themselves nor when let go: the wrapper
   left the speed of the model's own envelope at 0. It now follows `DECAY`, with a short release. Existing songs that
   use `CHIPTUNE` sound different. **Not yet heard.**
7. **10g. Done** (25 December 2026). `DAISY VA` has `ENV AMT`, `ENV DECAY`, `GLIDE` and `VEL` (below). Projects
   leave them out while they are off. **Not yet heard**, and the CPU cost on the board is not measured.
8. **10h.** About 64 factory sounds, 16 per synth engine (`DAISY DRUM` sounds are kits), with a command that renders
   them to WAV files, and the texts for the 24 Plaits models. Claude writes and measures the sounds, but cannot hear
   them. **The owner listens and rejects.** Comes after 10e to 10g, which change what the sounds can do. Kits tried
   before 10d have to be redone.
9. **10i. Done** (25 December 2026). `SAVE MINE`, the `MINE` tab, `FAVOURITE` and `DELETE`. **Not tried on the MK3.**

10d changed how existing projects and demo songs sound, and 10f will too. 10g must not.

## `DAISY VA` upgrade (10g)

Today it has no filter envelope or glide, and velocity changes only loudness. It gets four more knobs, on a second page
of the `SOUND` view:

| Knob | Does |
|---|---|
| `ENV AMT` | How far an envelope opens the track's filter at each note |
| `ENV DECAY` | How fast that envelope falls |
| `GLIDE` | Slide time between notes |
| `VEL` | How much velocity adds to `ENV AMT` |

- **`ENV AMT`, `GLIDE` and `VEL` are off when absent or at zero**, and existing projects and demo songs then sound as
  before. `ENV DECAY` is a time and only matters when `ENV AMT` or `VEL` is up.
- The key `MORE KNOBS` of the `SOUND` view flips the page. The arrows choose pages of steps. Only the left screen's knobs change.
- The filter is in `TrackStrip`, so the envelope goes there. Other engines could use it later.
- The knobs can be locked to steps and moved by macros like the others, and are part of a sound and of a project. This
  is the larger part of the task: eight knobs per track is built into locks, macros, the project format and the views.
- A Moog-style ladder filter (DaisySP's MIT `LadderFilter`) is **not** included. Its CPU cost has to be measured on the
  board first.

**Page 1**, with the envelope in use. The grey curve shows where it opens the filter to, and the white line how fast it
falls.

![ANALOG knobs 1](design/presets/7-analog-knobs-1.png)

**Page 2.**

![ANALOG knobs 2](design/presets/8-analog-knobs-2.png)

**Page 2 with everything off**, as on an existing project.

![ANALOG knobs 2, off](design/presets/9-analog-knobs-2-off.png)

## Decided by the owner

On 24 December 2026.

1. On the `PLAITS` tab our sounds stand above the 24 models (mockups 1 to 3).
2. There is no list across engines and no category filter. The category is shown beside each name.
3. `KNOBS` = `KEEP MINE` changes the engine, model or voice and keeps the knobs that still mean the same.
4. The `SAMPLER` and `DX7` tabs take over everything `BROWSER` does today, in 10c.
5. A sound leaves `FX SEND` alone.
6. When a sound changes the engine, the step locks are kept and the page warns.
7. The 96 `6-OP` patches show their names on the knob only. They are not entries in the sound list.
8. The new `DAISY VA` knobs go on a second page of the `SOUND` view.
