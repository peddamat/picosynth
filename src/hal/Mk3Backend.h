// The Maschine MK3 as the rest of the program sees it. Implementations:
//   desktop: SDL2 window (hal/desktop/SdlMk3)
//   Linux:   the real MK3, with hidraw for controls and lights and usbdevfs for the screens (hal/linux/Mk3Usb),
//            or a web page (hal/linux/WebMk3)
#pragma once
#include <cstdint>

#include "core/Config.h"
#include "core/Events.h"
#include "engine/Harmony.h"
#include "engine/Params.h"
#include "engine/Sequencer.h"
#include "ui/Actions.h"
#include "ui/Rect.h"
#include "ui/UiState.h"

namespace monad {

// What the lights on the controller depend on, see hal/Lights.h. The simulators also use it to turn their knobs.
struct PanelState {
    int view = 0;
    int track = 0;
    EngineId engine = EngineId::DaisyVa;
    int touchedEncoder = -1;
    uint8_t mutedTracks = 0;
    uint8_t soloTracks = 0;
    Overlay holding = Overlay::None;  // the page of MUTE, SOLO, DUPLICATE or ERASE while it is held
    uint8_t copyTargets = 0;          // DUPLICATE: tracks whose group button would change something
    int8_t copyAsks = -1;             // and the one that waits for a second press
    uint8_t missingTracks = 0;        // tracks whose file waits to be chosen or skipped
    uint8_t waitingTracks = 0;        // whose MUTE or SOLO changes at the next bar
    bool waitingMute = false, waitingSolo = false;
    PadMode padMode = PadMode::Pad;
    Overlay overlay = Overlay::None;
    bool fixedVel = false;
    uint8_t octave = 2;
    BrainState brain{};
    bool playing = false;
    bool rec = false;
    SamplingState::Take take = SamplingState::Take::None;  // of the Sampling page
    bool canRecord = false;                                // there, REC does something
    bool follow = true;
    bool shiftHeld = false;
    uint16_t shiftButtons = 0;  // while SHIFT is held: bit per row of ui/ShiftButtons.h that does something now
    bool eraseHeld = false;
    bool noteRepeat = false;
    RepeatRate repeatRate = RepeatRate::Sixteenth;
    float repeatGate = 0.65f;
    float repeatVel = 0.88f;
    StripMode stripMode = StripMode::Pitch;
    bool stripFromLeft = false;  // an effect of StripMode::Perform, which has no middle
    float stripPos = -1.0f;
    bool perform = false;      // the pads play effects, see engine/Throws.h
    bool performHeld = false;  // the button is down, SHIFT + PERFORM works without
    uint32_t throwHeld = 0;    // bit per ThrowId
    uint8_t throwPage = 0;
    uint32_t throwLane = 0;    // the ones that were recorded
    float throwAmount = 0.0f;
    float masterVolume = 1.0f;
    uint8_t transportFocus = 0;
    bool lockActive = false;
    bool eventsMode = false;
    bool automation = false;
    bool macroAssign = false;
    bool dupHeld = false;
    uint16_t padsHeld = 0;    // that play a note or hold a step
    int8_t namePad = -1;      // on the Name page, the pad with the chosen letter
    bool tapped = false;      // for a moment after each TAP
    bool beat = true;         // the first half of a beat, for lights that blink
    uint16_t shiftPads = 0;   // with SHIFT, these do something. See ui/ShiftPads.h
    uint16_t shiftOffered = 0;  // and these would, if there were something to do
    // The 4D encoder pushed to a side moves in a list. Sideways only on some pages, elsewhere that is the track.
    bool listOpen = false, listSideways = false;
    bool listUp = false, listDown = false, listLeft = false, listRight = false;  // there is something to go to
    bool canPreview = false;  // the browser has a file to play
    // A lesson of LEARN: what it waits for, whether that is lit right now, and whether SELECT shows its keys.
    bool learning = false, learnKeys = false, learnBlink = false;
    LearnTarget learnTarget;
    uint8_t activePat = 0;
    int8_t queuedPat = -1;
    uint8_t filledPats = 0;  // bit per slot
    uint8_t activeScene = 0;
    int8_t queuedScene = -1;
    uint8_t filledScenes = 0;  // bit per scene
    bool songChain = false;
    uint8_t seqPage = 0, seqPages = 1;  // the pads show the steps of one page
    uint16_t seqActiveMask = 0;         // of that page
    uint16_t seqLockMask = 0;           // its steps that lock knobs
    uint16_t autoMask = 0;              // Automation page: its steps that lock the shown knob
    float autoStrip = -1.0f;            // there, with a step held: the value of that step, -1 without one
    uint8_t seqLength = 16;
    uint8_t seqSelectedStep = 0;
    uint8_t seqStepNote = 48;
    uint8_t stepNotes[4] = {};  // that the selected step has
    uint8_t stepNoteCount = 0;
    bool padsChoose = false;  // the pads add and remove the notes of the selected step
    bool stepHeld = false;    // a step pad is held. The selected step stays
    uint32_t seqStep = 0;
    int seqShift = 0;  // from there to the step that the track plays, see StepTrick
    float encoders[kNumEncoders] = {};
    ActionKey keys[kActionKeys] = {};       // above the right screen
    bool shiftKeys = false;                 // SHIFT is held and the page has other actions for it
    char knobNames[kNumEncoders][16] = {};  // as on the screens, empty without a function. For the simulators
};

class Mk3Backend {
public:
    virtual ~Mk3Backend() = default;

    // Input thread. Waits up to timeoutMs. Returns false if nothing happened.
    virtual bool ReadInput(InputEvent& event, int timeoutMs) = 0;

    // UI thread. Sends one area of a 480x272 screen. pixels points at the top-left pixel of the
    // area, RGB565 in native byte order, stride in pixels. x and w are multiples of 4, y and h are even.
    // Must not return before the transfer is finished or has failed: an MK3 whose transfer is cut
    // short keeps its screens locked until it is power-cycled.
    virtual bool Blit(int screen, const Rect& area, const uint16_t* pixels, int stride) = 0;

    // UI thread.
    virtual void ShowPanel(const PanelState& state) = 0;

    // Any thread. 0 while no controller is connected, otherwise a number that is new after each connection: the screens
    // and lights have to be sent again then.
    virtual int Connection() const { return 1; }
};

}  // namespace monad
