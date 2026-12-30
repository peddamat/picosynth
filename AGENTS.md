# picosynth (MONAD-PICO): instructions for coding agents

A standalone groovebox: one static C++17 binary on a **Luckfox Pico Mini B** (Rockchip RV1103, one
Cortex-A7 at 1.2 GHz, 64 MB RAM), with a **Native Instruments Maschine MK3** over USB as controller,
two screens and sound card. Eight tracks, any engine on any track, views `SOUND`, `SEQ`, `SAMPLER`
and `MIX / FX`. There is also a desktop simulator (SDL2 + PortAudio) for Windows and Linux.

Owner: Sam (`@peddamat`). Licence: GPL-3.0-only as a whole, MIT for every file outside `src/engine/gpl` (rule 6).

## Read first

| File | When |
|---|---|
| `docs/ROADMAP.md` | Always, but only down to the end of "What is next". Where things stand, and which tasks need hardware |
| `docs/CODE_MAP.md` | Before searching the code. Where to change what |
| `docs/ARCHITECTURE.md` | Before changing code. How it works, with links to a document for each part |
| `docs/DECISIONS.md` | Before changing the design. Why things are the way they are. Long: `rg -n '^## '` it, then read one section |
| `docs/HARDWARE.md` | Before any USB, ALSA, kernel or board work. MK3 protocol and Luckfox facts |
| `docs/design/mk3_pico_groovebox.html` | Before any UI work. The owner's mockup of all four views (open it in a browser). For what a view contains; the look is in `src/ui/Theme.h` and "Visual design" in `docs/DECISIONS.md` |
| `docs/UI_PLAN.md` | Before any UI work. Rules for pages, buttons and lights, and the tasks of Milestone 11 |
| `docs/WORKFLOWS.md` | Before changing what a button or page does. The 20 things users do, step by step, and what is in their way. The plan for it, `docs/WORKFLOW_PLAN.md`, is approved |
| `boardtest/README.md` | Before changing the board test. The owner runs it himself |
| `docs/UI_TESTING.md` | Before reviewing or testing the UI. How to see and drive it on the board |
| `docs/USE_LOG.md` | When the owner says something about a page, or made a mark. What was on the screens at that moment |
| `docs/PARALLEL_AGENTS.md` | Before starting agents, or when you are one of several |

## Save tokens

- This file is loaded at the start of a session. Do not read it again.
- A Claude Code hook (`tools/agent_hook.py`) refuses `cmake --build`, `ctest`, `sleep` loops and reading a long source
  file whole. Where one of these is really needed, end the command with `# raw`, or read a line range.
- Read parts, not files: `tools/code.py show NAME` and `tools/code.py outline FILE`, `rg -n` to search, then a line
  range. `App.cpp` and `app_test.cpp` have thousands of lines.
- Build and test with `tools/check.sh`, which prints a few lines. In the Copilot cloud, use its build folders (below).
- Do not wait with `sleep` loops. Run a long command in the background and you are told when it ends.
- Do not write a helper script for something in `tools/`. If one is missing that others will need, add it there.
- After a merge or a diff, `git diff --stat` first, then only the files that matter.
- Before starting a task, check that nobody has done it: `gh pr list`, `git log --oneline -15`.
- On the owner's PC (WSL, 6 cores, 3 GB RAM) there are `rg`, `ctags`, `jq`, `gh`, `ffmpeg`, `ccache`, and Python with
  PIL and numpy. There is no ImageMagick, scipy or Playwright, and `sudo` needs the owner's password.

## Build and test

On the owner's PC, and any Linux with the tools of `tools/cutover.sh`, use only this:

```bash
tools/check.sh quick                    # desktop build and tests
tools/check.sh quick ui_test app_test   # only these tests
tools/check.sh one app_test undo        # one part of one test
tools/check.sh screens FOLDER           # both screens of the views, as PNG
tools/check.sh full                     # all of it, before a pull request. Over 10 minutes: run in the background
tools/check.sh ci 80                    # wait for the CI of PR 80, and show what failed
```

**Copilot cloud only:** the setup steps (`.github/workflows/copilot-setup-steps.yml`) leave three configured build
folders, with all dependencies already downloaded. **Reuse them.** A new folder downloads SDL2,
PortAudio, DaisySP, Mutable Instruments, MSFA, TinySoundFont and TinyALSA again from GitHub.

| Folder | What | Commands |
|---|---|---|
| `build` | Desktop simulator and tests (Linux) | `cmake --build build && ctest --test-dir build --output-on-failure` |
| `build-arm` | Cortex-A7 tests and the board test | `cmake --build build-arm && for t in ring_test audio_test sample_test ui_test app_test demo_test; do QEMU_CPU=cortex-a7 qemu-arm build-arm/$t; done` |
| `build-tsan` | Tests under ThreadSanitizer | `cmake --build build-tsan && setarch -R ctest --test-dir build-tsan --output-on-failure` |

To create one from scratch, copy the matching `cmake -S . -B ...` line from the setup steps.

Before you finish, all three must pass, and `cmake --build build-arm` must also build
`boardtest/boardtest`. CI (`.github/workflows/build.yml`) also builds Windows with Visual Studio.
You cannot run that, so keep code portable (see the rules below) and check the CI result on your PR.

The simulator needs a display, so you cannot run it interactively. `tests/ui_test.cpp` can write
both screens as PPM pictures (`build/ui_test <folder>`) if you need to look at a view.

On the owner's PC the clone is on the Linux disk, in WSL (`~/source/picosynth`). Do not use the folders above there.
`tools/check.sh` uses the presets in `CMakePresets.json`, which build in
`~/picosynth-build/<checkout folder>/{desktop,arm,tsan}` with Ninja and ccache. `sudo bash tools/cutover.sh --install`
installs the tools first. `tools/cutover.cmd` is for starting a build from a Windows checkout.

The ARM build includes `boardtest/boardtest`, and `full` checks it for rule 7.

Timing under `qemu-arm` means nothing. Only the owner's board runs give real CPU numbers.

## Layout

| Path | Contents |
|---|---|
| `src/core` | `SpscRing` (lock-free queue), `Snapshot` (triple buffer), `Config.h` constants, event types |
| `src/engine` | `VoiceEngine` interface and the engines: `DaisyVoice`, `PlaitsVoice`, `PolyVoice`, `KitVoice` (its drums are in `gpl/KitCircuits`), `Dx7Voice`, `SampleVoice`, `SoundFont`, and `DaisyDrumVoice` for old songs. `EnginePatch` (128 bytes of a sound that no knob shows), `Tone` (the patch of `DAISY VA` and `PLAITS`), `Colour` (body, drive and effect of a patched sound). `Sample`, `WavReader` and `Dx7Bank` (files in RAM, never allocated on the audio thread), `TrackStrip` (filter, envelope, mute), `AudioCore` (8 tracks, mix, scope, meters), `Sequencer` (patterns, step locks, clock), `Harmony` (scales and chords), `Limiter`, `CloudsFx` and `StereoDelay` (the two send effects), `Throws` (the pad effects while `PERFORM` is held), `Params` (names, ranges, display text), `Macros` (what the `MACRO` knobs move) |
| `src/ui` | RGB565 `Framebuffer`, `DirtyRects`, `Theme` (colours, grid, title bar, knobs, lists: use these for every page), `Ui` (widget pages), `Actions` (what the keys above the right screen do on each page), `ShiftPads` (what `SHIFT` + pad does), `ShiftButtons` (what `SHIFT` + button does), `ShiftView`, `SoundView`, `SeqView`, `StepView`, `SamplerView`, `MixView`, `PadView`, `TransportView`, `PatternView`, `SongView`, `BrowserView`, `FileView`, `VersionsView`, `SnapshotView`, `MacroView`, `PerformView`, `MuteView`, `MissingView`, `CopyView`, `EraseView`, `EngineView`, `NameView` and the editor `NameEdit`, `AutomationView`, `LearnView` (the lessons and the card over other pages), `PanelMap` (a small picture of the controller), baked font |
| `src/hal` | `AudioBackend` and `Mk3Backend` interfaces, `AudioFallback` (silence while the sound card is unplugged), `Lights` (what every light on the controller shows). `desktop/` has the SDL2 and PortAudio versions, `linux/` has ALSA, the MK3 over USB (`Mk3Usb`, `Mk3Protocol`) and the web controller (`WebMk3`) |
| `src/app` | `App`: starts the input and UI threads and connects everything. `PatternHistory`: undo and redo. `AutomationPage`: what the controls do on that page. `ButtonHold` and `MixHold.cpp`: `MUTE` and `SOLO` while held. `PageHold.cpp`: the buttons that are tapped or held. `EnginePopup.cpp`: the page of the engines and the push of the 4D encoder. `ProjectAudition.cpp`: listening to projects on `FILE`. `UseLog`: the log of what is done, and the marks. `Lessons`: what the lessons of `LEARN` say and wait for, and `Learn.cpp`, which plays them. `ShiftPage.cpp`: when the Shift page shows. `SampleLoader`: the thread that does all file access. `Project`: the project file format (`docs/PROJECT_FORMAT.md`), `ProjectV1`: reads the older one. `AppMissing.cpp` and `SimilarNames`: the page for missing files and what it offers. `Versions`: compares older saves. `Sounds`: the factory sounds, text in `presets/factory.sounds` |
| `boardtest` | Linux-only program that measures the Luckfox (Milestone 2a) |
| `tests` | `ring_test`, `audio_test`, `sample_test`, `ui_test`, `app_test`, `demo_test`, and on Linux `mk3_test` and `web_test` (no framework, see `tests/check.h`) |
| `cmake` | Pinned dependencies (`deps.cmake`) and the Cortex-A7 toolchain file |
| `tools/ui.py` | Drives the web controller in a headless browser: screenshots and input, for UI testing |
| `tools/make_manual.py` | Writes `docs/MANUAL.md` and its pictures from `tools/manual_lessons.py`, by playing every step on the real program (`tools/panel.py` drives it and draws the controller). Do not edit the manual by hand. After a change to a button or page, run it with `--check`: it names the step that no longer works |
| `tools/make_reference.py` | Writes `docs/REFERENCE.md` and its pictures from `tools/reference_pages.py`, by opening every screen. Do not edit the reference by hand. After a change to a page, run it with `--check` |
| `demos` | Demo songs, each a bundle (`docs/DEMOS.md`). Made by `tools/make_demos.py`, do not edit them by hand |
| `tools/check.sh`, `tools/code.py` | Build and test with short output, and print one function or the outline of a file |
| `tools/use_log.py` | Reads the log and the marks from the board, as text and PNG |
| `tools/mk3_on_pc.sh` | On the owner's PC, in WSL: runs the groovebox on the real MK3, with the sound coming out of the PC (`docs/BUILD_AND_TEST.md`). `play_on_windows.py` and `windows_player.cs` play the sound |
| `tools/worktree.sh` | Makes and removes the worktree of a task |
| `tools/agent_hook.py` | The hook of `.claude/settings.json`. `--test` checks its rules |
| `tools/make_sounds.py` | Writes `presets/factory.sounds` from the sounds in `tools/factory_sounds`, a module per engine (`docs/PRESETS.md`) |
| `tools/make_samples.py`, `make_loops.py` | Write `presets/samples`: the instruments of `SF2` from free recordings, and the loops of `SAMPLER` (`presets/samples/README.md`) |
| `tools/make_listening_page.py` | One HTML file with every factory sound in a phrase, to listen and to mark what to keep |
| `tools/make_demos.py` | Writes the demo songs and computes their samples, with one module per song in `tools/demo_songs`. `demo_test FOLDER` renders them all as WAV files |
| `tools/bake_font.py` | Regenerates `src/ui/FontData.cpp` from Barlow Semi Condensed |

## Rules

These are not style preferences. Each one prevents a failure that is hard to find later.

1. **Audio thread: no allocation, locks, I/O, logging or USB.** This covers `AudioCore::Process`
   and everything it calls, including `VoiceEngine::NoteOn`, `NoteOff`, `SetParam` and `Process`,
   and `TrackStrip`. Engines get their memory once at start-up. Samples are
   allocated and freed by other threads (see `Sample.h`), and the audio thread only reads them. `audio_test`'s `TestNoHeap` catches
   allocation, so send any new event type or engine through it.
2. **Threads talk only through the existing channels.** Input to audio: `SpscRing<AudioEvent>`
   and `Snapshot`s of the patterns. Audio to UI: `Snapshot<AudioSnapshot>`. Input to UI: the atomics in
   `App::Model` and `Snapshot`s. `docs/ARCHITECTURE.md` lists them all. Never share a mutex with the audio thread.
3. **Parameters.** `SetParam` slots 0-3 belong to the engine and 4-7 are cutoff, resonance, decay
   and FX send on every track. Ranges and display text live in `src/engine/Params.cpp`, and both DSP
   and UI must use them, so the screen always shows what the sound does.
4. **Widgets.** A widget draws only inside its area, and its key function must include every value
   that changes its pixels. Otherwise the controller keeps stale pixels. Add every new page to
   `ui_test`'s random test, which compares partial updates with full redraws pixel for pixel.
5. **An MK3 screen transfer must never be cut short.** A half-sent transfer locks both screens
   until a power cycle. `Mk3Backend::Blit` returns only after the transfer finished or failed.
6. **GPL code only in `src/engine/gpl`.** The owner allowed GPL-3 code on 25 December 2026. It stays in that folder, each
   file with an SPDX line and what it is derived from, so that it can be taken out again. Everything else stays MIT. Encdr
   and maschine-fl, which document the MK3 protocol, are GPL-3 too: use the facts in `docs/HARDWARE.md`, not their code.
   Dependencies must be MIT, BSD, zlib or Apache 2.0. No sounds or samples without a licence, such as factory banks. Never use DaisySP's `DaisySP-LGPL` folder (submodules are turned off for that reason).
7. **ARMv7 only.** The Cortex-A7 has no ARMv8 instructions. `cmake/deps.cmake` patches DaisySP for
   this. After adding DSP code, check
   `arm-linux-gnueabihf-objdump -d build-arm/boardtest/boardtest | grep -cE "vmaxnm|vminnm|vrint|vsel"` prints 0.
8. **Dependencies are pinned to a commit.** Patches are applied at configure time and stop with
   `FATAL_ERROR` if they no longer apply. Keep both properties for any new dependency or patch.
9. **Relaxed math only on DSP files.** `-ffast-math` applies to `DSP_SOURCES` in `CMakeLists.txt`
   and the benchmark libraries. Code there must not rely on NaN or infinity checks.
10. **Fixed audio format.** 48 kHz, 128-frame periods, 16-frame control blocks (`src/core/Config.h`).
    The output must not depend on the sound card's buffer size (`audio_test` checks this).
11. **Portable C++17.** `src/` builds with GCC, Clang, MSVC and MinGW. POSIX and Linux APIs belong
    in `boardtest/` or `src/hal/linux/`, never in shared code.
12. **Style.** 4-space indent, lines up to about 120 characters, `PascalCase` functions and types,
    `trailing_` members. Comments say why, not what. Match the surrounding code.

## Working with the owner

- Sam is an experienced electronics and embedded engineer. Be precise and skip basics.
- He approves plans before big work. For anything larger than one roadmap task, open a draft PR
  with the plan in its description and wait for his answer before writing the code.
- The reference guide is updated in the same PR as the change it describes. After any change to a screen, button, knob,
  pad or light: edit `tools/reference_pages.py` (a new page gets a new `Screen`), run `tools/make_reference.py` after
  `tools/check.sh quick`, look at the changed pictures, and commit `docs/REFERENCE.md` with `docs/reference`. The script
  checks only the page shown and the names of the four keys, so read the descriptions of knobs and pads yourself. Run
  `tools/make_manual.py --check` too.
- Every task that changes files: its own worktree, a PR, then remove the worktree. Never push to `main`.
  1. `tools/worktree.sh new BRANCH` prints the folder. Work there, not in the main checkout.
  2. Test, commit, push, `gh pr create`.
  3. `tools/worktree.sh done NAME` removes the folder and its build (about 1 GB). For later changes, make it again
     from the branch: `tools/worktree.sh new BRANCH-2 origin/BRANCH`, and push with `git push origin HEAD:BRANCH`.
- An agent always flashes the board. Never hand him flashing steps: flash from WSL without the BOOT button ("Flashing
  from WSL" in `image/README.md`). Ask him only to move the cables (no 5 V on pin 1 before the PC cable goes in), and
  wait until he says it is done.
- He runs everything else that needs hardware himself. Give him exact commands, say what output to send
  back, and put power or wiring warnings before the steps (see the power section of
  `docs/HARDWARE.md`).
- Hardware on hand: Luckfox Pico Mini B, a 3.3 V USB-to-UART adapter, a powered USB hub and, since 24 December
  2026, the Maschine MK3. The MK3 test (part 3 of `boardtest/README.md`) passed that day. Short USB drops when the MK3 is
  moved are unexplained.
- The board's serial console is on his LAN at `nc 192.168.1.77 6638` (see "Serial console over the network" in
  `docs/HARDWARE.md`). Change nothing on the board unless he asks, and log out when done.
- He uses the simulator on Windows and Linux.
