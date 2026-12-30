# Project file format, version 2

Status: approved by the owner on 23 December 2026. **The format itself (8a), samples with a checksum and
save history (8b), and bundles (8c) are done.** Demo songs (8d) exist, but the owner has not listened to them yet (`DEMOS.md`).

## Why a version 2

It keeps the line-based text file and fixes its rules before more features and demo songs depend on it. The syntax is sound. The weak points are positional values, silent loss of newer data, and samples
identified by name alone.

Changing it is cheapest now, while few projects exist. Version 1 files keep loading.

## What a heavy user needs

| Need | Version 1 |
|---|---|
| A song sounds the same after a firmware update | Not guaranteed |
| Opening it on older firmware destroys nothing | No |
| Samples survive being moved, renamed or replaced | No |
| Undo a bad save | No, the save replaces the file |
| Hand a whole song to someone in one step | No, samples are copied by hand |
| Power loss never corrupts a project | Yes |
| Readable, diffable and repairable on a computer | Yes |
| Damaged files are refused, not half-loaded | Yes |
| Title, author and notes | File name only |

## What other instruments do

Samples live outside the project on most of these, so bundling and backup need their own answer.

| Product | What its documentation or users say | Lesson for picosynth |
|---|---|---|
| Dirtywave M8 | Samples are not in the project file. "Bundle" copies project, samples and instruments into one folder ([manual](https://cdn.shopify.com/s/files/1/0455/0485/6229/files/m8_operation_manual_v20260421.pdf)) | A bundle folder is enough |
| Teenage Engineering OP-XY | Each project has a versions folder to go back in time ([guide](https://teenage.engineering/guides/op-xy/project)) | Keep old saves |
| Synthstrom Deluge | XML. Older firmware ignores new attributes, and such songs will not sound as expected ([wiki](https://github.com/SynthstromAudible/DelugeFirmware/wiki/XML-files--%E2%80%90-community-changes-documentation)) | Ignoring unknown data needs a warning |
| Synthstrom Deluge | A user reported that moved or renamed samples vanish from songs, and asked for hashes ([2019 request](https://forums.synthstrom.com/discussion/2516/smart-file-management-doesnt-lose-samples-on-move-rename)) | Identify samples by content too |
| Elektron Digitakt | Users report that SysEx backups hold data but no samples ([2020 thread](https://www.elektronauts.com/t/stupid-question-about-backups/121091)) | Back up songs and samples together |
| DAWproject (Bitwig and others) | A ZIP of XML and media, meant for exchange between DAWs ([spec](https://github.com/bitwig/dawproject)) | A possible export, not our working file |

## Where version 1 falls short

Most serious first. Version 2 solves 1 to 3 and makes room for the rest.

1. **Value lines are frozen.** `fx`, `track` and `pump` are lists by position, and the reader requires the full
   count. Appending a value to one of them makes existing files fail to load, so every new knob needs a new
   line, as `sendb` and `pump` did.
2. **Older firmware silently deletes newer data.** Unknown keys are skipped on load, so the next save drops
   them. An unknown engine name refuses the whole project.
3. **Values are knob positions, 0 to 1.** Changing a range, or adding a Plaits model or Clouds mode, changes how
   old songs sound.
4. **Samples are a bare file name in one folder.** A different file with the same name loads without any
   warning. Two projects cannot each have their own `kick.wav`.
5. **A step is rigid.** It holds one note and up to four parameter locks.
6. **Saving has no history.** The new file replaces the old one.

Some limits belong to the instrument rather than the file, and a composer will likely hit them first: 16 steps
per pattern, 4 patterns per track, 8 scenes, and no note longer than one step. Version 2 should not build these
numbers into its syntax.

## The format

One record per line: a key, numbers that say which one it is (counted from 1), and named values. The last line is
`end`, so a file that was cut off is noticed. The code is in `src/app/Project.cpp`.

```
monad-project 2
meta title="Night Bus" author="Sam"
tempo bpm=124 swing=0.12
repeat rate=1/16 gate=0.65 velocity=0.88
key root=c scale=minor chord=7th follow=1,2,3
song scene=1 quantize=bar chain=off muted=none
scene 1 muted=4,5 bars=4 chain=on patterns=1,1,1,1,1,1,1,1
fx clouds.mode=stretch clouds.position=0.4
fx delay.time=1/8d delay.feedback=0.4
fx pump.source=1 pump.release=0.5
macro 1 value=0.6 cutoff=1:0.5:0.6 level=3:-0.25:0.75
track 1 engine=sampler pattern=1 level=0.75 pan=0.5 sendb=0 pump=0
param 1 start=0 end=1 slices=8 pitch=0 cutoff=0.9 reso=0 decay=1 fxsend=0
file 1 path="breaks/amen.wav" mono=off bytes=1058444 crc32=8c1f02aa
pattern 1 1 length=12 euclid=5 rotate=0
step 1 1 1 note=48 vel=108 gate=1
step 1 1 5 note=48 vel=108 lock.cutoff=0.3 lock.decay=0.6
step 1 1 9 note=48 vel=90 prob=75 cond=1:2 ratchet=2
pattern 1 2 length=16 euclid=0 rotate=0 overlap=on
step 1 2 1 note=48,51,55 vel=108,90,84 gate=2,1.5,1.5 time=0,0.0625,0.125
end
```

`pattern` and `step` name the track, the pattern and the step. A pattern has up to 64 steps. `gate` is the length of the note in steps, up to 64.
A step holds up to four notes. `note`, `vel`, `gate` and `time` then have one value for each, in the same order, and a note
without a value has the default. `time` is how far the note is from its step, -0.6875 to 0.6875 steps, and is left out if all
notes are on it. `tight=50` on a
`pattern` moves its notes half of the way to their steps when it plays, up to 100 for all of it. `overlap=on` lets the notes of a pattern ring on over the next ones. `patch 1 dx7=...` holds the 128
bytes of a DX7 voice, and with `daisy=`, `plaits=`, `kit=` or `poly=` those of a patch of that engine (`AUDIO_ENGINE.md`). `brain=on` on the `key` record lets the tracks of `follow` play in the key, and is left out when it is
off. `order=`, `octaves=`, `hold=`, `strum=` (ms) and `strumorder=` on the `repeat` record are the arpeggio and
the strum, each written only if it is not the default. `trick=` on a `step` is `octave`, `inkey`, `loudness`, `skipnext`,
`tostart` or `turnback`. `lane length=16 solo=1 drums=1,2` and
`throw 5 amount=0.7 on=repeat8,drums.cut` are the recorded pad effects: what is held at step 5 of the lane, and which tracks
some of them are for. Both are left out if nothing is recorded. `trim=-3` on a `track` record is the level trim of the track's sound in dB, -12 to 12. It is
written only when it is not 0. A `macro` line has one field per knob that it moves, `NAME=TRACK:DEPTH:REST`, with the names
that `param`, `track` and `lock.` use. `DEPTH` is -1 to 1. `REST` is where the knob goes with all macros at 0, and
can lie outside 0 to 1. `DAISY VA` also has `envamt`, `envdecay`, `glide` and `vel` in `param`,
written only where they are not at their default, and `lock.` and `macro` use the same names. `param` and `track` hold the knobs where the macros have put them. Without `REST`, it follows
from those. The names of the first four knobs depend on the engine, as on the screen.

### Rules

- **Named values, absent means default.** Adding a field never breaks an old file. Changing a default needs a new
  version number. Knobs are always written. Steps and patterns leave out what has its default, and unused macros are
  left out, so an older program can still save over a project that has none.
- **A pattern without `overlap=` has it off if it has notes, and on if it is empty.** So songs from before it sound as they did,
  and new patterns have it. It is written only where that rule is not enough.
- **A track without `pattern=` starts on the pattern of the current scene.** The program always writes it, because it
  can differ from the scene, for one after choosing a pattern without `STORE NOW`.
- **Choices are stored by what they pick** (`clouds.mode=stretch`, `model=modal`, `pitch=-5`), never as a knob
  position. These names are separate from the ones on the screen and must never change their meaning. `SHAPE` is
  not a choice: the sound changes between the names on the screen.
- **The depth and rest of a macro are knob positions**, also for a choice, because a macro sweeps across the choices.
  The choice itself is stored by name and stays, until the macro is moved.
- **Continuous values stay 0 to 1.** `BANK` and `PRESET` of a SoundFont are stored like that too, because the
  choice depends on the font.
- **Nothing unknown is overwritten.** If a file holds something this version does not know, it loads without it,
  the screen says so, and saving creates a new project. That covers records, fields, names, and numbers that are
  too high, such as step 65, `length=65`, `gate=65` or a fifth note in a step. Versions
  before 30 December 2026 read only the first note of a step, and say so.
- **Damage is refused.** That is a broken line, a missing `end`, or a value that no version could mean, such as
  `note=128` or `pan=2`.
- **Version 1 stays readable** (`src/app/ProjectV1.cpp`). New saves are written as version 2, which older programs
  refuse with `UNSUPPORTED FORMAT`.
- **`tests/projects` holds saved projects of both versions** with every value as the screen shows it.
  `sample_test` compares them, which catches a changed range, default or name. After adding something to the
  format, add a project there: `sample_test describe FILE` prints the values.

- **Samples carry a path, size and checksum.** The path starts at the sample folder and uses `/`. Subfolders are
  allowed, `..` is not. `crc32` is the one of ZIP files, over the whole file. Both numbers are optional, and
  projects without them get them with the next save.
- **A moved sample is found again.** If the file is not at its path, or is another one, all subfolders are searched
  for the same name with the same size and checksum. A renamed file is not found this way. The page for missing files
  offers it.
- **A replaced sample is loaded, and reported.** The `FILE` screen says `NOT THE SAME FILE`. The project keeps the
  checksum of the original until a file is loaded on that track by hand.
- **Saves keep history.** Before a project is replaced, it is copied to `.history` as number 1, and the older ones
  move up to 5. Saving without a change adds none. `VERSIONS` in the `FILE` screen opens one as a new project.

### Sounds

A sound is an engine with its knobs (see `PRESETS.md`). The factory sounds are `presets/factory.sounds`, built into
the program, and `src/app/Sounds.h` reads them:

```
monad-sounds 1
sound engine=plaits category=bass name="Rubber Bass" model=modal harmonics=0.4 timbre=0.55 morph=0.3 cutoff=0.8 reso=0.2 decay=0.5 trim=-3 about="Short and round."
end
```

The knobs have the names and choices of `param`. `engine` and `name` are required, a name has up to 23 bytes, and a
knob that is absent has its default (of track 1). `dx7=`, `daisy=`, `plaits=`, `kit=` and `poly=` hold what `patch` holds. With `dx7=`, `algo` and `feedback`
follow the voice unless they are given. `category` is the tab of the sound page, in small letters.
A sound of `sampler` or `soundfont` needs `file="..."`, a path as in a project, and may have `mono=on`. Paths that start with
`FACTORY/` are files of the factory sounds: the sample folder is asked first, then the program's own folder. `fxsend` is not part of a sound. The rules above hold here too: a sound of an
unknown engine is left out, unknown fields are reported, and damage refuses the file.

### Files on the card

```
PROJECTS/Night Bus.monad
PROJECTS/.history/Night Bus.1.monad
PROJECTS/.last
SAMPLES/breaks/amen.wav
BUNDLES/Night Bus/Night Bus.monad
BUNDLES/Night Bus/samples/breaks/amen.wav
```

`.last` holds the name of the project to open at the next start, or that of a bundle with a `/` after it.

A bundle is a plain folder holding the project and every file it uses. In the `FILE` screen, `SHIFT` + `BUNDLE` makes one
from the current project, which has to be saved first.

- Each file has the same path below `samples` as in the project, and is checked against its checksum while copying. If
  one is missing or different, no bundle is made, and an older one of that name stays.
- It is written to a hidden folder first and then renamed, so a bundle in the list is complete.
- Bundles are in the project list, after the projects. Opening one copies nothing: a file that is not in `SAMPLES` with
  the right checksum is read from the bundle. This works for any project, so one saved from a bundle needs that bundle,
  or its files in `SAMPLES`.
- Saving after opening a bundle makes a new project. The bundle does not change.

## Demo songs

Demos are ordinary bundles, so they need no format of their own.

- 18 songs in different styles are in `demos/`, listed in `DEMOS.md` with what each one shows.
- `demo_test` loads every demo and fails on a missing sample or a bad line, and checks that together they use every
  engine, Plaits model and delay time and the features listed in `DEMOS.md`. It also renders them, and checks that
  every scene of the chain plays and no bar is silent. Without a folder to write to, as in CI, it renders only the three
  first songs, because all of them take too long.
- `tools/make_demos.py` and the modules in `tools/demo_songs` write the songs and compute their samples, so nothing is
  copied from anywhere.
- On the device they are part of the image (Milestone 6b), copied to the card when missing.
- Someone has to listen: a demo is done when the owner likes how it sounds.

## Alternatives considered

| Option | For | Why not |
|---|---|---|
| JSON | Common tools | Needs a parser dependency or our own. Nested data is harder to diff and repair by hand |
| XML | Used by Deluge and DAWproject | Same costs as JSON, and more verbose |
| Binary | Small and fast | Unreadable, and versioning is harder. Projects are small text files already |
| SQLite | Safe partial updates | A large dependency for a file that is rewritten whole |
| ZIP with samples inside | One file to share | Needs a ZIP library, and each save would rewrite the samples |
| DAWproject as native format | Opens in some DAWs | Has no model of our engines, step conditions or scenes without custom extensions |

For use in a DAW there are standard MIDI files and WAV stems (below). That works with far more software than any
project format.

## Pattern files

`SAVE FILE` on the `PATTERN` page writes the open pattern of the selected track to the next free
`PATTERNS/PATTERN_001.pattern`. `LOAD FILE` reads the file after the last one, by name and round and round, into the
open pattern, and `UNDO` brings the old notes back. So files can be renamed and copied on a PC. A pattern file is a
project file of which only pattern 1 of track 1 counts.

## Export

`EXPORT` on the `FILE` page (`SHIFT` + the first key) has `BUNDLE`, `MIDI` and `STEMS`. They go to
`EXPORT/<project name>/`, or `EXPORT/UNTITLED/`. With `SONG` on, the song is the scenes in the chain, once each. Otherwise
it is what plays now, four times through the longest pattern.

- **MIDI:** format 1, 96 ticks per quarter, a track and a channel for each of the 8 tracks. Swing, lengths, ratchets and
  conditions are as played. Steps with a probability are all written. Locks are not.
- **Stems:** `track1.wav` to `track8.wav`, 48 kHz 16-bit stereo, for the tracks with notes. Each is the song rendered
  with only that track heard, so it has that track's effects, the pump and the limiter as they act on it alone, and 4 s
  of tail. The master volume and the pad effects are not in it.

On the device the folders are on the card, `/mnt/sd/PATTERNS` and `/mnt/sd/EXPORT`.

## Decisions

Made by the owner on 23 December 2026:

- Version 2 is a text file with named fields on lines, not JSON.
- Bundles are folders, not ZIP files.
- The last 5 versions of each project are kept.
- Longer patterns and longer notes are a separate task on the roadmap (Milestone 9).

Unmeasured: how long checksumming a full sample set takes on the Luckfox (`boardtest files`).

The tasks are Milestone 8 in `docs/ROADMAP.md`.
