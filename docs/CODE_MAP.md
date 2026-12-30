# Code map: where to change what

Start here instead of searching. For one function or the outline of a file, do not read the whole file:

```bash
tools/code.py outline src/app/CopyHold.cpp   # classes and functions with line numbers
tools/code.py show App::HandlePadHit         # that function only; a very long one prints its cases
```

## The large files

Never read these from top to bottom.

| File | How to get into it |
|---|---|
| `src/app/App.cpp` | `outline`. `App::Handle` takes every `InputEvent` (`case InputEvent::Type::...`), `InputLoop` runs the `Service...` functions, `RunAction` runs the keys above the right screen, `UiLoop` draws |
| `tests/app_test.cpp` | One `Test...` function per part, listed in its `main`. `tools/check.sh one app_test undo` runs one |
| `tests/ui_test.cpp` | `TestRandom` (partial updates against full redraws), `WritePictures` |
| `src/ui/Ui.cpp` | `outline` |
| `src/app/Project.cpp` | `WriteProject` writes, `Reader::...` reads |
| `src/ui/FontData.cpp` | Generated. Never open it |

## Common changes

| Change | Where |
|---|---|
| A new page | `Overlay` in `src/ui/UiState.h`, keys in `src/ui/Actions.cpp`, a view in `src/ui`, `Ui.cpp`, `LightsFor` in `src/hal/Lights.cpp`, `CMakeLists.txt`. Page logic in its own file in `src/app`, so `App::Handle` grows little. Test: `TestRandom` in `ui_test`, `TestLights` in `app_test` |
| What a button or pad does | `Button` and `InputEvent` in `src/core/Events.h`, `App::Handle`. With `SHIFT`: `src/ui/ShiftButtons.cpp`, `ShiftPads.cpp`. Its light: `src/hal/Lights.cpp` |
| A new control on the controller | Also `src/hal/linux/Mk3Protocol.cpp`, `WebUiHtml.h`, `WebMk3.cpp`, `src/hal/desktop/SdlMk3.cpp` |
| A lesson of `LEARN` | Texts, steps, what each waits for and what it needs first: `src/app/Lessons.cpp`, and `LearnFacts` in `Lessons.h` for a new question about the state. Playing them: `src/app/Learn.cpp`. The page, the card and a picture per lesson: `src/ui/LearnView.cpp`. More than ten: `kNumLessons` in `src/ui/LearnState.h`. Test: `app_test lessons`, `"lessons in a mess"` (add a number for another mess), `"lessons shown"`, and `check.sh screens` draws every step |
| The log and the marks | `src/app/UseLog.cpp`, `docs/USE_LOG.md`. A new `Button` or `Overlay` needs its name there |
| A knob or its range | `src/engine/Params.cpp` (rule 3), then the engine |
| An engine | `src/engine/VoiceEngine.h`, `Params.cpp`, `AudioCore.h` (engine storage), `DSP_SOURCES` in `CMakeLists.txt` |
| A factory sound | `tools/factory_sounds`, then `python3 tools/make_sounds.py`, build, and level it: `audio_test sounds FOLDER ENGINE > FILE` and `make_sounds.py --levels FILE`, twice. Test: `TestFactorySounds` in `audio_test` |
| A factory sound with a file | `tools/factory_sounds/instruments.py` or `loops.py`, then `tools/make_samples.py` or `make_loops.py`, then as above. Where the files are looked for: `SampleLoader::PlaceOf` |
| A kind of sound | `BrowserState::Tab`, `kTabNames` in `src/ui/BrowserView.cpp` |
| Something saved with a project | `ProjectData` in `src/app/Project.h`, `Project.cpp`, `App::CollectProject` and `ApplyProject`, a file in `tests/projects`, `docs/PROJECT_FORMAT.md` |
| Input to audio | `AudioEvent` in `src/core/Events.h`, `AudioCore`. Send it in `TestNoHeap` in `audio_test` |

A new page task is shown complete, with its tests and documents, by `git show --stat ff90a6c` (11f).
