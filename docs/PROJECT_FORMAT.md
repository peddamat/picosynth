# Project file format, version 2 (proposal)

Status: **proposed, not approved, no code yet.** Written 23 December 2026 against `main` after PR #25 (5c),
with PR #27 (5d) still open.

## Recommendation

Keep the line-based text file, but fix its rules as version 2 before more features and demo songs depend on
it. The syntax is sound. The weak points are positional values, silent loss of newer data, and samples
identified by name alone.

Changing it is cheapest now, while few projects exist. Version 1 files keep loading.

## What a heavy user needs

| Need | Version 1 today |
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

From reading `src/app/Project.cpp`, most serious first. Not reproduced with test files.

1. **Value lines are frozen.** `fx`, `track` and `pump` are lists by position, and the reader requires the full
   count. Appending a value to one of them makes existing files fail to load, so every new knob needs a new
   line, as `sendb` and `pump` did.
2. **Older firmware silently deletes newer data.** Unknown keys are skipped on load, so the next save drops
   them. An unknown engine name refuses the whole project.
3. **Values are knob positions, 0 to 1.** Changing a range, or adding a Plaits model or Clouds mode, changes how
   old songs sound.
4. **Samples are a bare file name in one folder.** A different file with the same name loads without any
   warning. Two projects cannot each have their own `kick.wav`.
5. **A step is rigid.** It holds one note. It holds one parameter lock on `main` and four after PR #27.
6. **Saving has no history.** The new file replaces the old one.

Some limits belong to the instrument rather than the file, and a composer will likely hit them first: 16 steps
per pattern, 4 patterns per track, 8 scenes, and no note longer than one step. Version 2 should not build these
numbers into its syntax.

## Proposed format

One record per line, with every value named. The example is illustrative, and the field names are not final.

```
monad-project 2
meta title="Night Bus" author="Sam"
tempo bpm=124 swing=0.12
fx clouds.mode=stretch clouds.position=0.4
sample 1 file="breaks/amen.wav" bytes=1058444 crc32=8c1f02aa
track 1 engine=sampler sample=1 level=0.8 pan=0.5
param 1 cutoff=0.9 decay=1
pattern 1 1 length=16
step 1 1 1 note=48 vel=108 gate=1
step 1 1 5 note=48 gate=3.5 nudge=-0.08 lock.cutoff=0.3 lock.decay=0.6
step 1 1 9 note=48,51,55 prob=75 cond=1:2
end
```

The `gate=3.5`, `nudge` and chords above need sequencer work. The syntax only leaves room for them.

### Rules

- **Named values, absent means default.** Adding a field never breaks an old file. Changing a default needs a new
  version number.
- **Choices are stored by name** (`mode=stretch`), never as a knob position.
- **Continuous values stay 0 to 1.** A set of saved test projects with their expected displayed values catches any
  range that changes.
- **Nothing unknown is overwritten.** If a file holds fields this firmware does not know, the screen says so and
  saving creates a new project.
- **Version 1 stays readable.** New saves are written as version 2.
- **Samples carry a path, size and checksum.** Subfolders are allowed, `..` is not. A missing file is searched for
  by name and accepted if the checksum matches. A mismatch is shown on screen.
- **Saves keep history.** The last 5 versions of each project stay on the card.

### Files on the card

```
PROJECTS/Night Bus.monad
PROJECTS/.history/Night Bus.1.monad
SAMPLES/breaks/amen.wav
BUNDLES/Night Bus/Night Bus.monad
BUNDLES/Night Bus/samples/breaks/amen.wav
```

A bundle is a plain folder holding the project and every file it uses.

## Demo songs

Demos are ordinary bundles, so they need no format of their own.

- Several short songs in different styles, which together use every engine, slicing, step locks, conditions,
  ratchets, swing, scene chaining, the Clouds modes, the delay and `Pump`.
- A test loads every demo, fails on a missing sample or a bad line, renders it and checks that it is not silent.
- Samples are rendered by us or CC0. Sample RAM is about 28 MB.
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

For use in a DAW, export standard MIDI files and WAV stems later. That works with far more software than any
project format.

## Decisions needed

- Version 2 as named fields on lines, rather than JSON?
- Bundles as folders, not ZIP files?
- Keep 5 old versions per project, or another number?
- Put longer patterns and longer notes on the roadmap as a separate task?

Unmeasured: how long checksumming a full sample set takes on the Luckfox.

The tasks are Milestone 8 in `docs/ROADMAP.md`.
