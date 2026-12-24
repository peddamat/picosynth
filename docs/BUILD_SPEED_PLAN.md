# Plan: faster builds

Written 2026-12-23 from build logs and configuration. Steps 1-3, 5 and 6 are in `main`. Step 4 was tried and dropped. See Results.

## What is slow, and why

| Finding | Evidence |
|---|---|
| The source and all build folders are on `/mnt/c`, which WSL reaches over a slow file protocol | Longest logged times, `/mnt/c` `build` against the Linux-disk copy in `/home/me/picosynth-m4`: `App.cpp` 37 s / 12 s, `AudioCore.cpp` 24 s / 7 s, `WebMk3.cpp` 30 s / 6 s, CMake regeneration 66 s / 25 s |
| WSL is limited to 4 GB and 6 processors (`C:\Users\suman\.wslconfig`). The PC has 16 GB and 16 threads | A running build was using `-j2` |
| `build-tsan` uses Makefiles, so `cmake --build build-tsan` compiles one file at a time | `CMAKE_GENERATOR` in its cache |
| No compiler cache. Every new folder compiles SDL2 and the DSP libraries again | No `ccache` installed |
| Tests compile at `-O3`. `audio_test.cpp` is the slowest file | 46-48 s on `/mnt/c`, 78 s on the Linux disk |
| `WebMk3.cpp` and `Mk3Protocol.cpp` are each compiled twice | App target and test target both list them |
| MSVC CI compiles one file at a time within each target | No `/MP` in `CMakeLists.txt` |

The timing comparison is indicative only: the runs differ in date, parallel load and possibly commit.
Step 0 replaces it with a controlled one.

## Steps

Do them in order. Start only when no other build is running (`pgrep -a 'cmake|ninja|make|cc1'` in WSL).

### 0. Baseline
Time a clean build and a rebuild after `touch src/app/App.h` for `build` and `build-tsan`, using the
current setup. Write the four numbers here. Use a new folder for the clean build, so existing folders stay.

### 1. Build folders on the Linux disk (source stays on `C:`)
- Add `CMakePresets.json` with `desktop`, `arm` and `tsan` presets: Ninja, `binaryDir`
  `$env{HOME}/picosynth-build/<checkout folder>/<preset>`, and the options from `copilot-setup-steps.yml`.
- `image/build_image.sh` needs `--boardtest ~/picosynth-build/arm/boardtest/boardtest`, or a new default.
- Update the build table in `AGENTS.md`. Leave the old `build*` folders until the owner says to delete them.
- If headers read from `/mnt/c` still dominate, the next option is moving the checkout into WSL.
  That changes how the owner opens the project, so ask first.

### 2. Ninja and parallel jobs
- The presets give TSan Ninja. Check `ninja` is on `PATH` outside devbox; install it if not.

### 3. ccache
- Install `ccache`. In `CMakeLists.txt`, use it when found (`CMAKE_C_COMPILER_LAUNCHER`,
  `CMAKE_CXX_COMPILER_LAUNCHER`), with an option to turn it off, before `include(cmake/deps.cmake)`.
- Set `base_dir=/home/me` and `hash_dir=false` so copies and worktrees share hits.

### 4. Tests at `-O1` (dropped)
- No net gain in the normal build. See Results.

### 5. Compile shared sources once
- Make an object library for `WebMk3.cpp` and `Mk3Protocol.cpp`, used by the app and the tests.

### 6. MSVC
- Add `/MP` for MSVC before `include(cmake/deps.cmake)`, so SDL2 gets it too. Only CI can check this.

### 7. WSL limits
- Declined by the owner on 2026-12-23. Leave `.wslconfig` as it is.

## Results (2026-12-23, clone on the Linux disk, 6 processors, 4 GB)

First run of `tools/cutover.sh`, empty compiler cache, tests at `-O1`:

| Preset | Clean build (configure not included) | Tests |
|---|---|---|
| `desktop` | 103 s | 19 s |
| `arm` | 55 s | 204 s under QEMU |
| `tsan` | 48 s | 188 s |

All tests passed and `boardtest` had 0 ARMv8 instructions.

`-O1` against `-O3` for the test targets, `ccache` off, without the SDL simulator:

| Build | `-O1` compile + run | `-O3` compile + run |
|---|---|---|
| Normal | 13 s + 25 s | 19 s + 17 s |
| TSan | 22 s + 242 s | not measured |

The step 0 baseline, `ccache` hit times and `ctest -j4` were not measured. The owner stopped the
benchmarking.

## Left out for now
- **Sharing downloaded dependencies between folders.** It speeds up configure only, and `deps.cmake`
  patches those sources in place, so parallel configures could collide.
- **Unity builds, precompiled headers, another linker, splitting `App.cpp`.** Measure again after
  steps 1-4 before adding any of these.
