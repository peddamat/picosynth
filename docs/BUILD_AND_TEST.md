# Build and test

What is built, what the tests catch, and what to run before a pull request. The commands for daily use are in
[AGENTS.md](../AGENTS.md#build-and-test), and the options of the programs in the [README](../README.md).

## Targets

| Target | What | Built when |
|---|---|---|
| `monad_core` | Static library with all shared code: `core`, `engine`, `ui`, `app` | Always |
| `monad-pico` | The simulator (SDL2, PortAudio) | `MONAD_DESKTOP=ON` |
| `monad-pico-web` | The Linux program: ALSA, web controller, MK3 | Linux. Without `MONAD_DESKTOP` it is called `monad-pico` |
| `monad_linux_io` | `Mk3Protocol` and `WebMk3`, for the program and its tests | Linux |
| `boardtest` | Measures the Luckfox | `MONAD_BOARDTEST=ON` |
| Tests | See below | `MONAD_TESTS=ON` |

So the `monad-pico` of an ARM build is the device program, and the one of a desktop build is the simulator.

| Option | Default | Effect |
|---|---|---|
| `MONAD_DESKTOP` | On | Simulator. Downloads SDL2 and PortAudio |
| `MONAD_TESTS` | On | Tests |
| `MONAD_LINUX_WEB` | On | The Linux program |
| `MONAD_CCACHE` | On | Uses ccache if it is installed |
| `MONAD_TSAN` | Off | ThreadSanitizer for everything |
| `MONAD_BOARDTEST` | Off | Board test. On in the `arm` preset |

The presets `desktop`, `arm` and `tsan` in `CMakePresets.json` build in `~/picosynth-build/<checkout folder>/`, so each
worktree has its own folder.

### Compiler flags that matter

`DSP_SOURCES` in `CMakeLists.txt` are compiled with `-O3 -ffast-math`. GCC needs it to use NEON for floats. In
these files `isnan` and comparisons with infinity do not work. Check values before they get there. A new DSP file has
to be added to the list, or it is slow on the board.

## Dependencies

All are declared in `cmake/deps.cmake`, pinned, and downloaded on the first configure.

| Library | Used for | Changed at configure time |
|---|---|---|
| DaisySP | Oscillators, filter, snare | No ARMv8 instructions |
| Mutable Instruments (`eurorack`, `stmlib`) | Plaits, Clouds, kick and hats | Block size 16, true 48 kHz, two fixes in Clouds, MSVC |
| MSFA | DX7 | MSVC |
| TinySoundFont | SoundFonts | Samples stay 16-bit |
| TinyALSA | Sound on Linux | Plugins left out |
| SDL2, PortAudio | Simulator | None |

A patch replaces text and then checks that the result is there. If not, configuring stops with `FATAL_ERROR`. Keep it
that way for new patches, because one that silently does nothing is hard to find. Only MIT, BSD, zlib and
Apache 2.0 dependencies may be added. GPL code has a place of its own, see rule 6 in `AGENTS.md`.

## Tests

The tests are plain programs without a framework. `CHECK` in `tests/check.h` prints the file, line and values and ends
the program at the first failure.

| Program | Covers | What only it can catch |
|---|---|---|
| `ring_test` | `SpscRing`, `Snapshot` | Lost, repeated or half-written items between two threads |
| `audio_test` | Engines, sequencer, mixer, effects | Allocation on the audio thread, clicks, wrong pitch, a dependency on the period size |
| `sample_test` | File readers, loader, projects, bundles | Damaged files, projects that no longer load the same |
| `ui_test` | All pages | Pixels that stay on the screen because a widget key misses a value |
| `app_test` | A whole `App` with a scripted controller | Mistakes between threads and modules, such as automation or undo. `app_test undo` runs only that part |
| `demo_test` | The songs in `demos` | A demo that does not load, is silent, or leaves an engine or feature unused. Plays only three of them |
| `mk3_test` (Linux) | `Mk3Protocol` | Wrong reports and screen packets |
| `web_test` (Linux) | `WebMk3` over a real socket | Protocol errors, broken WebSocket frames |
| `usb_port_test` (Linux) | `usb-port` on ordinary folders | A port that ends on the wrong side, or changes after it was decided |
| `usb_script_test` (Linux) | `S50usbdevice` on ordinary folders | A gadget that is not given up or taken off the port. Not what the kernel says to it |
| `start_script_test` (Linux) | `S99picosynth` with a stand-in program, in `sh` and BusyBox | A failing program that is not restarted, a `SHUT DOWN` that does not switch off, a `stop` that does not wait, a lost log |

Things to know:

- **`TestNoHeap` replaces `malloc`** only in a native Linux build with glibc and without TSan. Elsewhere it only counts
  `new`. So run the desktop build before you trust it.
- **`ui_test` changes the state at random**, 6000 times, and compares each partial update with a full redraw. It finds
  a wrong key only for values that the random test changes.
- **`tsan` is the test for rule 2** (threads). It needs `setarch -R`, because ThreadSanitizer does not work with the
  address randomisation of newer kernels.
- **QEMU with `QEMU_CPU=cortex-a7`** stops at instructions that the real CPU does not have. Its timing means nothing.

### Tools in the tests

| Command | Result |
|---|---|
| `ui_test FOLDER` | Pictures of the views as PPM files |
| `sample_test describe FILE` | All values of a project, as the screens show them |
| `sample_test convert FILE` | The project as version 2 |
| `demo_test FOLDER` | Plays every demo song and writes it as a WAV file |
| `tools/ui.py` | Screenshots and input for a running program, see [UI_TESTING.md](UI_TESTING.md) |

### ARMv8 check

QEMU finds a wrong instruction only if a test executes it. So look at the whole program too. This must print 0:

```bash
arm-linux-gnueabihf-objdump -d ~/picosynth-build/picosynth/arm/boardtest/boardtest | grep -cE "vmaxnm|vminnm|vrint|vsel"
```

Replace `picosynth` with the name of your checkout folder.

## Which test for which change

| Change | At least |
|---|---|
| Engine, effect, sequencer | `audio_test`, ARM build and the ARMv8 check. The owner measures the CPU on the board |
| New `AudioEvent` | Send it in `TestNoHeap` |
| Anything with threads | `tsan` |
| Page, widget, `UiState` | `ui_test`, and look at the picture |
| Button or light | `app_test`, `mk3_test`, `web_test` |
| `Mk3Usb`, `boardtest/Mk3Test.cpp` | `boardtest mk3 fake FOLDER` under QEMU: the whole MK3 test with a simulated controller, and pictures of its screens |
| Project format | `sample_test` with a new file in `tests/projects` |
| Dependency or patch | All three builds, and Windows in CI |

All three builds have to pass before a pull request is ready.

## The real MK3 on a Windows PC

The simulator (`monad-pico`) has no driver for the MK3. The Linux program does, and runs in WSL with the MK3 passed
through by [usbipd-win](https://github.com/dorssel/usbipd-win). The sound comes out of the PC, not out of the MK3.

**Once**, in an administrator PowerShell, then unplug the MK3 and plug it in again:

```powershell
usbipd bind --force --hardware-id 17cc:1600
```

`--force` is needed because the driver of Native Instruments holds the MK3 ("Device busy"). Their programs cannot use it
until `usbipd unbind --hardware-id 17cc:1600` and another replug.

**Each time**, after `tools/check.sh quick` has built the program:

```powershell
wsl -u root -e /home/USER/source/picosynth/tools/mk3_on_pc.sh
```

End it with Ctrl+C before the MK3 is detached or unplugged: a screen transfer that is cut short locks both screens
until a power cycle.

- `--pipe-audio COMMAND` of `monad-pico-web` writes raw sound into a command. Here that is `tools/play_on_windows.py`,
  which has 60 ms on their way to the sound card. Judge timing on the board.
- It follows the default output of Windows, and starts its player again if that one ends.
- `pacat`, over the sound server of WSL, crackled on the owner's PC, also with 150 ms.
- The player asks Windows for a stream without sound effects, so it is quieter than other programs where Dolby is on.
- `SAMPLING` has no input this way.

## CI

| Workflow | Runs | Does |
|---|---|---|
| `build.yml` | Push and pull request | Linux and Windows desktop, TSan, Cortex-A7 under QEMU with `boardtest quick` and `boardtest mk3 fake` |
| `copilot-setup-steps.yml` | For the Copilot agent | Prepares three build folders |
| `image.yml` | By hand | Builds the device image |

`build.yml` skips changes that touch only `docs/`, Markdown files or `LICENSE`. Visual Studio is tested only in CI, so
check its result.

No CI job has a sound card, a display or an MK3. Everything about real hardware is tested by the owner.
