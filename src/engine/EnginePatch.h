// What a sound holds beside its knobs: a voice of the DX7 or of POLY, a kit, or what follows the oscillators of DAISY VA and PLAITS (Tone.h). 128 bytes for each of them, so that tracks, sounds,
// projects and copies handle one thing.
#pragma once
#include <cstdint>

#include "engine/Params.h"

namespace monad {

constexpr int kPatchBytes = 128;

struct EnginePatch {
    uint8_t bytes[kPatchBytes] = {};
    EngineId engine = EngineId::MsfaDx7;  // whose it is. A track keeps it while it plays another engine
};
bool operator==(const EnginePatch& a, const EnginePatch& b);
inline bool operator!=(const EnginePatch& a, const EnginePatch& b) { return !(a == b); }

// Without a patch such an engine plays the one that is built into it. DAISY VA and PLAITS then play plainly.
constexpr bool TakesPatch(EngineId engine) {
    return engine != EngineId::DaisyDrum && engine != EngineId::Sampler && engine != EngineId::SoundFont &&
           engine != EngineId::Count;
}

// Never call this from the audio thread. Forces every value into the range that its engine expects.
void LimitPatch(EnginePatch& patch);

// Knob position at which slot 0..3 leaves the patch as it is.
float PatchParam(const EnginePatch& patch, int slot);

}  // namespace monad
