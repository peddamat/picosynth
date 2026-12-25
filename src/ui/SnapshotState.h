// Every knob that LOCK keeps: those of the sounds, the mixer, the effects and the macros.
#pragma once
#include "core/Config.h"
#include "engine/Macros.h"
#include "engine/Params.h"
#include "engine/Sequencer.h"

namespace monad {

struct KnobState {
    EngineId engine[kNumTracks] = {};  // the first four knobs of a track mean something else to another one
    float knobs[kNumTracks][kNumLockSlots] = {};
    float pump[kNumTracks] = {};
    float fx[kNumFxParams] = {};
    float macros[kNumMacros] = {};
};

}  // namespace monad
