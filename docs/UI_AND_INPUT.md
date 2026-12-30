# UI and input

From a button or knob to a change of state, and from the state to pixels and lights. The code is in `src/ui`,
`src/hal` and the input part of `src/app/App.cpp`. For the threads see [ARCHITECTURE.md](ARCHITECTURE.md).

The UI is designed for the real Maschine MK3, with its lights and button positions. The web controller and
the simulator imitate it. Related documents:

- [DECISIONS.md](DECISIONS.md#visual-design-24-december-2026): why the screens look as they do
- [UI_PLAN.md](UI_PLAN.md): rules for pages, keys and lights, and the pages planned for Milestone 11
- [HARDWARE.md](HARDWARE.md): the MK3's USB protocol
- [UI_TESTING.md](UI_TESTING.md): how to see and drive the UI on the board

## Input

Every backend turns its controls into the same `InputEvent` (`src/core/Events.h`) with a type, an index and a value.

| Type | Index | Value |
|---|---|---|
| `EncoderTurn` | Knob 0-7 | Change, where 1 is the whole range |
| `EncoderTouch` | Knob 0-7 | 1 touched, 0 released |
| `Button` | A `Button` | 1 pressed, 0 released |
| `PadHit` | Pad 0-15, from the bottom left | Velocity 0 to 1, 0 = released |
| `NoteOn`, `NoteOff` | MIDI note | Velocity |
| `StepToggle` | Step 0-15 of the shown page | |
| `NavTurn` | | Change |
| `StripTouch` | | Position 0 to 1, -1 = released |

Only `Shift`, `Erase`, `Duplicate`, `StripPerform`, `Mute`, `Solo`, `NavPush` and all pads use their release. A backend must send it for them.

`App::HandleLearn` (`Learn.cpp`) sees everything first. It takes `SHIFT` + `SELECT`, what happens on the page of the lessons, and
in a lesson `SELECT` and the keys of the lesson. All else goes on to `App::Handle`, and `SHOW ME` calls that too.

`App::Handle` is the only place that decides what a control means. `App::HandleEngines` (`EnginePopup.cpp`) looks first:
over a view and the pad page, a push of the 4D encoder works when it is let go, and after 0.35 s it opens the page of the
engines instead. On `FILE`, `App::ServiceListening` (`ProjectAudition.cpp`) does the same for playing a project. While `MUTE` or `SOLO` is held, `App::HandleHold`
comes first: pads 1 to 8 are the tracks, and knobs do nothing. While `DUPLICATE` is held, the group buttons copy and
knobs do nothing, and while `ERASE` is held, only the knobs that clear a recording work (`CopyHold.cpp`). Otherwise a knob turn goes to the first of these that
applies:

1. While the pad effects are shown, knobs 5 to 8 do nothing, because their screen shows the pads.
2. The open overlay takes all knobs.
3. While a macro waits for a target, the knob becomes that target and does not move.
4. In `MIX / FX`, knobs 5 to 8 are the effects of the shown page.
5. In `SAMPLER`, they do nothing until the track plays a file.
6. In `SEQ`, the knobs edit the selected step and the pattern.
7. Otherwise the knob belongs to the selected track: `TurnTrackKnob`.

Before that, a turn or touch while a step pad is held opens the Step page or starts locking (`OpenHeldStep`). The input
loop does the same after 250 ms (`ServiceStepHold`).

`TurnTrackKnob` is also where a turn becomes a lock of the selected step (`EVENTS` or a held step), is recorded into the steps
(`AUTO`), or clears the locks of that knob (`ERASE` held). A change that comes from
somewhere else, such as a macro, uses `SetKnob`. It updates `Model` and sends the value to the audio thread.

## State for the screens

`UiState` (`src/ui/UiState.h`) holds everything the screens depend on. **The same `UiState` must always give the same
pixels.** Views never read a clock, `App` or any static state. This is what makes the UI testable.

For each frame, `UiLoop` fills a new `UiState` from the `Model` atomics and the snapshots (`App::ReadUi`), calls
`Ui::Render`, and then makes a `PanelState` for the lights from it (`App::PanelFor`).

What is shown is decided in `PageFor` in `Ui.cpp`, in this order:

1. `perform`: the pad effects on the right screen.
2. `overlay`: PAD, TRANSPORT, PATTERN, BROWSER (the sound page), FILE, MACRO, STEP, SONG or the Name page.
3. `view`: `SOUND`, `SEQ`, `SAMPLER` or `MIX / FX`.

## Drawing

The MK3's screens are slow, so only pixels that changed are sent.

```mermaid
flowchart LR
    s["UiState"] --> k{"Widget key<br/>changed?"}
    k -- no --> skip["Skip"]
    k -- yes --> d["Clip to its area<br/>and draw"]
    d --> c["ChangedArea:<br/>compare with sent pixels"]
    c --> r["DirtyRects:<br/>join areas"]
    r --> b["Mk3Backend::Blit"]
    b -- ok --> m["Copy to the<br/>sent picture"]
    b -- failed --> all["Send everything<br/>next time"]
```

- A **page** is a list of up to 20 widgets (`kMaxWidgets`) for one screen. A **widget** is a fixed area, a draw
  function, a key function and an index, which lets four knobs share one function.
- The **key** is a hash of every value that changes the widget's pixels. If a value is missing, the controller keeps
  an old picture. If there are too many, the widget is only drawn too often.
- `Ui` keeps two pictures of each screen: what it has drawn and what the controller has received. Only the
  smallest area with differences is sent.
- `DirtyRects` joins areas that overlap or that cost about the same as one. There are at most 16 per screen.
- Areas are aligned to 4 pixels in x and 2 in y, as the MK3 needs it.
- With another view, overlay or effects page everything is drawn, but still only the differences are sent.

`Framebuffer` holds RGB565 pixels and draws rectangles, lines, circles and text, always inside the clip area. The
fonts are bitmaps in `FontData.cpp`, made by `tools/bake_font.py`.

Two traps with keys:

- `Key::Add` hashes the bytes of its argument. Add single values, not a struct, because the gaps between
  its members can hold anything.
- A key that uses a pointer or an index must also contain what it leads to. The same position of `PRESET` is another
  sound in another font. Knobs are safe, because their key contains the text that is shown.

The card of a lesson (`learn::DrawCard`) is no widget. It lies over any page, so `Ui::Render` draws it after the widgets, and
again when something under it was drawn. The dirty areas are compared after that.

### How a page is built

`MakePage` gives every page the same parts, from top to bottom:

| Part | From |
|---|---|
| Names of the four buttons above the screen | `theme::DrawKeys`. On the right screen from `ActionKeyOf` |
| Title bar, with the track, modes, tempo and beat | `TitleOf` of the view, drawn by `theme::DrawTitle` |
| Picture | The view's own widgets, inside `theme::kPicture` |
| Four knobs | `KnobOf` of the view, drawn by `theme::DrawKnob` |

`TitleOf` and `KnobOf` only return *what* to show. The drawing and the key are both made from that result, so they
cannot disagree. `Ui::KnobOf` returns the same knobs to `PanelFor`, for the values and names that the simulator and web
page show.

`src/ui/Theme.h` has the colours, the grid of four columns of 120 pixels, and parts such as panels, lists and
segments. Use these instead of new ones.

## Lights

`PanelState` (`src/hal/Mk3Backend.h`) is the same idea for the lights: everything the controller shows besides the
screens. The simulator and the web page also draw their knobs from it. `ShowPanel` is called for each frame, and the
backend sends only what changed.

`LightsFor` (`src/hal/Lights.cpp`) turns a `PanelState` into the colour and level (off, dim or bright) of each button,
pad and strip light. **All light rules are there.** The three backends only translate its result, so they always agree.
What a light means is in the table in [UI_PLAN.md](UI_PLAN.md).

`TestLights` in `app_test` presses every button and pad on many pages and compares what happens with the lights.
A lit button that does nothing fails, and so does a button that works but is off.

In a lesson, `LightLearn` comes last and lets the control that is next blink in white. `UiState::learnBlink` is the lit half, so the
screens blink with it. What a step waits for is a `LearnTarget` (`LearnState.h`): one button, pads, a knob or the 4D encoder.

## Controller backends

`Mk3Backend` has three functions. `ReadInput` is called on the input thread, and `Blit` and `ShowPanel` on the UI
thread. A backend with its own thread needs its own locks for this.

| Backend | For | How |
|---|---|---|
| `SdlMk3` | Simulator on Windows and Linux | A window. SDL runs on the main thread (`Pump`) |
| `WebMk3` | Board or PC without an MK3 | HTTP and WebSocket server on its own thread, up to 4 browsers |
| `Mk3Usb` | The real MK3 | `hidraw` for controls and lights, `usbdevfs` for the screens |

### Never cut a transfer short

`Blit` returns only when the transfer is finished or has failed. **An MK3 that gets half a transfer keeps both screens
locked until a power cycle.** So `Mk3Usb` closes the device only between transfers. Do not add a way to cancel one, and
do not touch interface 6, which is for firmware updates.

### Mk3Usb and Mk3Protocol

`Mk3Protocol` has no system calls. It turns HID reports into events and builds screen packets and light reports, so
`mk3_test` can check it without hardware. `Mk3Usb` does the I/O. Runs of equal pixels are compressed, and a packet is
sent in chunks of 16 KB.

> **Not tested on hardware yet.** The options `--no-rle`, `--bgr565`, `--no-btn-leds` and `--dump-hid` are there for the
> first test with a real MK3, and `boardtest mk3` checks every control and light (part 3 of
> [boardtest/README.md](../boardtest/README.md)).

### Web protocol

The page is in `WebUiHtml.h`, and `WebMk3` serves it on `/` and the WebSocket on `/ws`. There is no login, so use it only
in a network you trust. A web site that is open in the same browser is kept out: `Host` must be a name of ours or an IP
address (`OwnHost`), and `Origin` must be the page itself (`OwnOrigin`). Otherwise the answer is 403. If the board gets
another name, add it to `OwnHost`.

From the server:

| Message | Contents |
|---|---|
| Binary | `1`, screen, then x, y, w, h as 16-bit little endian, then the RGB565 pixels, little endian |
| Text | `PanelState` and the lights as JSON, with audio load and status. A light is two digits: colour and level |

`/files` and everything below it is answered by `WebFiles`, on a thread of its own: `GET /files/list`,
`GET /files/card/SAMPLES/...` and `PUT` of the same (`?replace=1` over an existing file).
The list also removes what a power cut left of an upload (`.name.wav.tmp`).

To the server, as text:

| Message | Event |
|---|---|
| `b:BUTTON:VALUE` | `Button`, with the number from `Events.h` |
| `ph:PAD:VELOCITY` | `PadHit` |
| `et:KNOB:CHANGE`, `ec:KNOB:0` or `1` | `EncoderTurn`, `EncoderTouch` |
| `on:NOTE:VELOCITY`, `off:NOTE` | `NoteOn`, `NoteOff` |
| `st:STEP`, `nt:CHANGE`, `sr:POSITION` | `StepToggle`, `NavTurn`, `StripTouch` |
| `sync` | None. The server sends both screens in full |

A browser that is too slow does not hold up the others. When 1.5 MB wait for it, the server drops them and
sends the full screens again.

## How to

### Add a widget or page

1. Write the draw function in a view file, with the parts in `Theme.h`. It may draw only inside its area and use only
   `UiState`. A new page also needs `TitleOf` and `KnobOf`.
2. Write the key function in `Ui.cpp` with every value the drawing uses.
3. Add both to a page in `PageFor`, with `MakePage`. A new view or overlay also needs a value in `View` or `Overlay`, a
   line at the end of `PageFor` and one in `KnobsOf`. Something else that selects a page has to be part of
   `newView` in `Ui::Render`, as `fxPage` and `perform` are.
4. If it needs new state, add it to `UiState`, and to `Model` or a snapshot, and copy it in `App::ReadUi`.
5. Set all new state at random in `TestRandom` in `ui_test`. It compares partial updates with a full redraw, pixel by
   pixel, and so finds a value that is missing in a key. It can only find it if the test changes that value.
6. Look at the result: `ui_test FOLDER` writes pictures, and `tools/ui.py` takes screenshots from a running program.

### Add an action to a key above the right screen

1. Add it to `Action` in `UiState.h`, and to the page's row in `Actions.cpp`, with its name.
2. Say in `ActionKeyOf` when it can do nothing and when it is on. The name on the screen and the light follow from that.
3. Do it in `App::RunAction`. If it destroys something that cannot be undone, go on only if `Confirmed` returns true.
4. Test it in `app_test`. `TestLights` presses the keys of every page.

### Add a function to `SHIFT` + pad

1. Add it to `PadEdit` in `ShiftPads.h` and to the pad in `ShiftPadOf`. The word stays the one printed on the MK3.
2. If it only needs the pattern, do it in `EditPattern`, which returns false if nothing changed. The light follows from
   that. Otherwise do it in `App::ShiftPadHit`, and say in `WorkingShiftPads` when it can do something.
3. Add a line to `TestShiftPads` in `app_test`. Undo and redo need nothing: `App::KeepHistory` finds every change.

### Add a function to `SHIFT` + button

1. Add a row to the table in `ShiftButtons.cpp`: the button, its name on the MK3, the name of the function and when it
   works. The light and the Shift page follow from that. Count it in `kNumShiftButtons`. The page has room for ten lines.
2. Do it in `App::Handle`.

### Add a button

1. Add it at the end of `Button` and move `Last`. The numbers are part of the web protocol, so never change them.
2. Handle it in `App::Handle`.
3. Add it to all three controllers: `Mk3Protocol.cpp` (`DecodeControls`), `WebUiHtml.h` (`data-btn`) and `SdlMk3.cpp`.
4. Add its name to `BUTTONS` in `tools/ui.py`.
5. If it has a light, add it to `LightButtons` in `Lights.cpp`, also to `LightHeld` if it works together with a held
   button, and to `kButtonLights` in `Mk3Protocol.cpp`. State that the light needs goes into `PanelState` and is filled
   in `App::PanelFor`.
6. If what it changes is new state, add that to `AppProbe::State` in `app_test`. `TestLights` then checks the light.
7. Test what it does in `app_test`, which plays a whole `App` through a scripted controller, and in `mk3_test`.
