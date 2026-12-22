#pragma once
#include <cstdint>

#include "core/Config.h"
#include "engine/AudioCore.h"
#include "engine/Harmony.h"
#include "engine/Params.h"
#include "engine/Sequencer.h"

namespace monad {

enum class View : int { Sound, Seq, Sampler, Mix };

// Everything the screens depend on. The same state always gives the same pixels.
struct UiState {
    View view = View::Sound;
    int track = 0;
    EngineId engine = EngineId::DaisyVa;
    int touchedEncoder = -1;
    float params[kNumParams] = {};  // of the selected track
    bool muted = false;
    uint8_t soloTracks = 0;
    PadMode padMode = PadMode::Pad;
    bool padOverlay = false;
    bool fixedVel = false;
    float fixedVelocity = 110.0f / 127.0f;
    int octave = 2;
    BrainState brain{};
    int selectedStep = 0;
    const PatternState* pattern = nullptr;
    const AudioSnapshot* audio = nullptr;
};

constexpr uint32_t kTrackColors[kNumTracks] = {0x38BDF8, 0xFB7185, 0xA78BFA, 0x34D399,
                                               0xFBBF24, 0xF472B6, 0x60A5FA, 0x2DD4BF};

}  // namespace monad
