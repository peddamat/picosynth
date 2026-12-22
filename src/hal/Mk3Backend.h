// The Maschine MK3 as the rest of the program sees it. Implementations:
//   desktop: SDL2 window (hal/desktop/SdlMk3)
//   device:  hidraw for controls, libusb for the screens (Milestone 2)
#pragma once
#include <cstdint>

#include "core/Config.h"
#include "core/Events.h"
#include "engine/Harmony.h"
#include "engine/Params.h"
#include "ui/Rect.h"

namespace monad {

// What the lights on the controller show. The simulator also uses it to turn its knobs.
struct PanelState {
    int view = 0;
    int track = 0;
    EngineId engine = EngineId::DaisyVa;
    int touchedEncoder = -1;
    uint8_t mutedTracks = 0;
    uint8_t soloTracks = 0;
    PadMode padMode = PadMode::Pad;
    bool padOverlay = false;
    bool fixedVel = false;
    uint8_t octave = 2;
    BrainState brain{};
    bool playing = false;
    uint16_t seqActiveMask = 0;
    uint8_t seqLength = 16;
    uint8_t seqSelectedStep = 0;
    uint8_t seqStepNote = 48;
    uint32_t seqStep = 0;
    float encoders[kNumEncoders] = {};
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
};

}  // namespace monad
