# Storage

Samples, SoundFonts, DX7 banks, projects and bundles: how they get from the card into RAM and back. The code is in
`src/app/SampleLoader.*`, `src/app/Project*` and the file readers in `src/engine`. What a project file looks like is
in [PROJECT_FORMAT.md](PROJECT_FORMAT.md). For the threads see [ARCHITECTURE.md](ARCHITECTURE.md).

| Folder | Default on the device | Option |
|---|---|---|
| Samples, SoundFonts and `.syx` banks | `/mnt/sd/SAMPLES` | `--samples` |
| Files of the factory sounds | `/mnt/sd/SAMPLES/FACTORY`, then `/usr/share/picosynth/samples` in the flash | `--factory` for the second one |
| Projects | `/mnt/sd/PROJECTS` | `--projects` |
| Bundles | `/mnt/sd/BUNDLES` | `--bundles` |

## Recorded samples

`Recorder` (`src/engine`) writes into a block of the sample pool, from the audio thread for the output and the tracks, and from
the thread of the input card for the line input. Only one of them writes at a time. `KEEP` hands the block to the loader,
which writes `TAKES/take_NNN.wav` through a temporary file and gives it the next free number.

## Sample RAM

`SamplePool` limits what all samples and SoundFonts together may take, 28 MB by default. The board has no swap, so a
file that does not fit must be refused **before** its memory is allocated. Otherwise Linux may kill the program.

- `Sample` is 16-bit PCM, mono or interleaved stereo. It never changes after loading, so any number of tracks and
  the UI can read it without locks. It includes its own outline for the waveform display.
- `SamplePool::Allocate` makes a sample or returns null. `Reserve` counts other memory, such as a SoundFont.
- Both are held by `shared_ptr`: by `App::trackFile_` and by the engine that plays them. The bytes return to
  the pool when the last reference is gone.

**The audio thread never releases the last reference.** An engine releases its own in its destructor, which runs on
the input thread after the audio thread has retired it. See
[Changing the engine of a track](AUDIO_ENGINE.md#changing-the-engine-of-a-track).

## The loader thread

`SampleLoader` does one request after the other: list a folder, load a sample, load a bank, and load, save or bundle a
project. Results go back through rings as pointers, and whoever takes one out owns it.

At most 512 files are listed for each type, with names of up to 127 bytes including subfolders. Longer names
are left out.

### Loading a file onto a track

```mermaid
sequenceDiagram
    participant I as Input thread
    participant L as Loader thread
    participant A as Audio thread
    I->>I: file picked: loads_[track] gets a new serial, wanted = true
    I->>L: RequestLoad (track, serial, name, checksum if known)
    L->>L: already in RAM? else read, check, fill the pool
    L->>I: LoadResult (serial, file or error)
    I->>I: HandleLoadResult: serial still the newest? then AssignFile
    I->>A: engine swap with the new file
    A->>I: old engine retired, its file is freed
```

- **One file at a time** (`loadingTrack_`). If the user picks another one meanwhile, it only replaces the wish for that
  track. A result with an old `serial` is thrown away.
- **The same file is kept once.** The loader remembers what it has loaded by path, size, time and mono setting, using
  `weak_ptr`, so this does not keep a file in RAM.
- **The old file goes first if only it is in the way.** The track is then silent until the new one is there
  (`unloadFirst`). When a project is opened, all old files go first.
- **Previews** read only the first 4 seconds of a WAV file and can be cancelled. A SoundFont has to be read as a whole.

### Reading files that may be damaged

Files come from anywhere, so every reader treats them as hostile. `WavReader`, `Dx7Bank` and `SoundFont` check sizes
and indexes before they use them. This matters most for SoundFonts, because TinySoundFont trusts the tables in a file.
`ReadSoundFont` therefore checks all of them first. A new reader has to do the same, and `sample_test` should give
it damaged files.

### Finding a file again

A project stores the path, size and CRC-32 of each file. If the file at the path is another one or missing,
`FindMoved` searches the sample folder, and then the bundles, for one with the same name, size and checksum. If there
is none, a different file at the right path is loaded and reported (`LoadResult::changed`). The project then keeps
the original checksum.

## Factory sounds

`presets/factory.sounds` is not on the card: the build puts it into the program (`cmake/embed_text.cmake`), and
`ReadSounds` in `Project.cpp` reads it. So far only the tests use it.

## Projects

```mermaid
flowchart LR
    live["Live state in App<br/>(input thread)"] -- CollectProject --> data["ProjectData"]
    data -- WriteProject --> text["Text, version 2"]
    text -- RequestSaveProject --> file[("Card")]
    file -- "loader: ReadProject" --> data2["ProjectData"]
    data2 -- "ApplyProject<br/>(input thread)" --> live
```

`ProjectData` is plain data with nothing of the running program in it. This allows tests to compare projects as text.

- **`ReadProject` is all or nothing.** A damaged file changes nothing. It reads the tracks' engines first, because
  they decide what the knobs are called.
- **`fromNewer`** is set if the file holds something this version does not know. Saving then makes a new project, so
  nothing is lost.
- **Unsaved changes** are found by comparing the text of now with `savedProject_`. The same data always gives the
  same text, so no code has to remember to set a "changed" flag.
- **`ApplyProject`** stops all sound (`Panic`), replaces the whole state and then loads the files one by one. A track
  with a sample is silent until its file is there. The master volume is not part of a project, because loading one
  must not suddenly get loud.

### Writing without losing data

The power can fail at any time. `WriteWhole` writes to a `.tmp` file, flushes it and renames it, so the old or the new
file is complete. On the device the flush is `sync()`. Before that, `KeepVersion` copies the old project to
`.history`, where the last five are kept. `RequestVersions` reads them all for the `VERSIONS` page, and
`DescribeChanges` in `Versions.cpp` says what is different.

After each load and save, `RememberProject` writes the name to `.last`. `RequestLastProject` opens that one at the start,
before the folders are listed, because that can take long.

`RequestRename` and `RequestDelete` change one entry of the project list. A name from the list is only taken if it is a
plain file or folder name, so nothing outside the two folders is touched. `NameProblem` has the rules for new names.

A bundle is made in a hidden folder and renamed when it is complete. If the power fails between the two renames that
replace an older bundle, the next bundle of that name repairs it.

When the program stops, a save that is still waiting is done. A bundle is not.

### Unsaved work

`Recovery.cpp` keeps a copy of unsaved work in `PROJECTS/.recovery`, so that a power cut costs a few seconds and not the
song. Projects are never written by this.

- **When:** 3 s after the last change, and every 30 s while changes go on. Also when the program stops. The input thread
  compares the state once a second and hands a copy of it to the loader thread, which makes the text and writes it.
- **What:** one line `monad-recovery 1 same  NAME`, then a normal project. `newer ` instead of `same  ` means that the
  project's file holds more than this version can read. `NAME` is where `SAVE` would put it, empty for a new project.
- **At the start** it is opened instead of the last project, as unsaved changes of its project.
- **It goes** when `SAVE` is done, when another project is opened, and when the state is again what was saved.
- **If opening it makes the program fail,** the start script would try for ever. So each opening gives the file the next
  name: `.recovery`, `.recovery.1`, `.recovery.2`. The next copy starts from the front again. After three starts that
  never got that far it is `.recovery.bad`, which is not opened any more. A copy that cannot be read goes there at once.

### Settings of the device

They are not in the project. `DeviceSettings.cpp` reads and writes a small text file (`--settings`), one value per line
between `monad-settings 1` and `end`. A damaged or cut file means the defaults. An unknown name is skipped, so an older
version can read a newer file. It is written like a project, by the loader thread, and also without a card.

### Without a card

With `--require-mount` the program looks at the start whether the folder for projects is on another file system than `/`
(`Card.h`). If not, the page `No card` says so, and the loader writes nothing. Otherwise a save would go into the board's
flash, under the place where the card will be mounted.

## How to

### Add a field to the project

1. Add it to `ProjectData` or `ProjectTrack` with its default. A default can never change without a new version number.
2. Write it in `WriteProject`, by name. Something that is picked from a list is stored by what it picks, not as a
   knob position.
3. Read it in `Reader` in `Project.cpp`. Check the range. A value that may be allowed later sets `fromNewer` (`Room`),
   and one that can never be right refuses the file (`Fixed`).
4. Copy it in `App::CollectProject` **and** `App::ApplyProject`. If one is missing, the value is lost, or the
   project always looks changed.
5. In `ApplyProject`, also send it to the audio thread or publish it.
6. Describe it in [PROJECT_FORMAT.md](PROJECT_FORMAT.md).
7. Add a project that uses it to `tests/projects`, with the values from `sample_test describe FILE`. Never
   change the files that are there. They prove that old projects still load.

### Add a file type

1. Write a reader with an `std::istream`, `SamplePool` and `LoadError`, like `ReadSoundFont`.
2. Add it to `LoadedFile` and `ReadSampleFile`, or as a request of its own if it is not for a track.
3. Decide by the end of the name in `ListFolder`, and add a type to `BrowserState` if the browser should show it.
4. Give `sample_test` good, damaged and cut-off files.
