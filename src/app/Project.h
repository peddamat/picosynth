// Everything a project file holds, and its text format.
#pragma once
#include <string>

#include "engine/Dx7Bank.h"
#include "engine/Harmony.h"
#include "engine/Params.h"
#include "engine/Sequencer.h"

namespace monad {

constexpr int kMaxFileName = 128;  // bytes of UTF-8 with the closing zero

struct ProjectTrack {
    EngineId engine = EngineId::DaisyVa;
    float params[kNumParams] = {};
    float level = kDefaultLevel, pan = kDefaultPan, sendB = 0.0f, pump = 0.0f;
    char file[kMaxFileName] = {};  // in the sample folder, empty if none
    bool downmix = false;
    bool hasPatch = false;
    Dx7Patch patch;
    uint8_t activePattern = 0;
    SeqTrackPattern patterns[kPatternSlots];
};

// Master volume is not in here: loading a project must not suddenly get loud.
struct ProjectData {
    float bpm = 124.0f, swing = 0.0f;
    RepeatRate repeatRate = RepeatRate::Sixteenth;
    float repeatGate = 0.65f, repeatVelocity = 0.88f;
    BrainState brain;
    uint8_t muted = 0;
    uint8_t activeScene = 0;
    QuantizeMode quantize = QuantizeMode::Bar;
    bool songChain = false;
    SceneSlot scenes[kNumScenes];
    float fx[kNumFxParams];  // DefaultFxParam
    ProjectTrack tracks[kNumTracks];

    ProjectData() {
        for (int i = 0; i < kNumFxParams; ++i) fx[i] = DefaultFxParam(i);
    }
};

// One "key values..." per line. The same data always gives the same text.
std::string WriteProject(const ProjectData& project);

// All or nothing: on failure project is unchanged. Unknown keys are skipped, so a later version can add
// some. Every value is checked, because a project may come from anywhere.
LoadError ReadProject(const std::string& text, ProjectData& project);

// A plain file name, with nothing that would lead out of its folder.
bool IsPlainFileName(const std::string& name);

}  // namespace monad
