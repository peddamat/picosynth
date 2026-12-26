// Sound presets ("sounds"): an engine with its knobs, and the text format they are kept in. See
// docs/PROJECT_FORMAT.md. The reader is in Project.cpp, because it shares the names of the project format.
#pragma once
#include <string>
#include <vector>

#include "engine/Dx7Bank.h"
#include "engine/Params.h"

namespace monad {

constexpr int kMaxSoundName = 24;  // bytes of UTF-8 with the closing zero

struct Sound {
    EngineId engine = EngineId::DaisyVa;
    std::string category, name;
    std::string about;               // a line that says what it is
    std::string file;                // of SAMPLER and SF2, a name as in a project. The others have none
    bool mono = false;               // the file is mixed down
    float params[kNumParams] = {};   // FX SEND belongs to the mix: it stays 0 and loading must not use it
    float trim = 0.0f;               // dB, see TrimGain
    bool hasPatch = false;           // a DX7 voice of its own, otherwise the built-in one
    Dx7Patch patch;
};

struct SoundList {
    std::vector<Sound> sounds;
    bool fromNewer = false;  // the file held something this program does not know
};

// All or nothing: on failure list is unchanged. A sound of an engine that is not known here is left out.
LoadError ReadSounds(const std::string& text, SoundList& list);

// What ReadSounds reads back.
std::string WriteSounds(const SoundList& list);

// presets/factory.sounds, built into the program.
const char* FactorySoundsText();

}  // namespace monad
