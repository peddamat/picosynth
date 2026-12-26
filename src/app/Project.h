// Everything a project file holds, and its text format.
#pragma once
#include <string>

#include "app/Checksum.h"
#include "engine/Dx7Bank.h"
#include "engine/Harmony.h"
#include "engine/Macros.h"
#include "engine/Params.h"
#include "engine/Sequencer.h"

namespace monad {

constexpr int kMaxFileName = 128;  // bytes of UTF-8 with the closing zero
constexpr int kProjectVersions = 5;  // older ones that are kept of each project

struct ProjectTrack {
    EngineId engine = EngineId::DaisyVa;
    float params[kNumParams] = {};
    float level = kDefaultLevel, pan = kDefaultPan, sendB = 0.0f, pump = 0.0f;
    float trim = 0.0f;  // dB, of the sound the track has
    char sound[24] = {};  // the name of that sound, empty if none was chosen
    char file[kMaxFileName] = {};  // path below the sample folder, empty if none
    FileCheck check;               // of that file. Not known in projects from before 8b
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
    ArpSettings arp;  // whether it is on is not saved, as with NOTE REPEAT
    BrainState brain;
    ThrowLane lane;
    uint8_t muted = 0;
    uint8_t activeScene = 0;
    QuantizeMode quantize = QuantizeMode::Bar;
    bool songChain = false;
    SceneSlot scenes[kNumScenes];
    float fx[kNumFxParams];  // DefaultFxParam
    ProjectTrack tracks[kNumTracks];
    Macro macros[kNumMacros];  // the knobs of the tracks are where the macros have put them
    char title[64] = {}, author[64] = {};  // UTF-8. Only kept, there is no way to change them here yet
    // Set by ReadProject if the file held something this program does not know, most likely because a later
    // version wrote it. That is missing from here, so saving over the file would lose it.
    bool fromNewer = false;

    ProjectData() {
        for (int i = 0; i < kNumFxParams; ++i) fx[i] = DefaultFxParam(i);
        for (ProjectTrack& track : tracks) track.params[kEnvDecay] = kDefaultEnvDecay;  // the only one not off at 0
    }
};

// Version 2, described in docs/PROJECT_FORMAT.md: one record per line, every value with its name. The same data
// always gives the same text.
std::string WriteProject(const ProjectData& project);

// Reads versions 1 and 2. All or nothing: on failure project is unchanged. Unknown records, fields and names
// are skipped and set fromNewer. Every value is checked, because a project may come from anywhere.
LoadError ReadProject(const std::string& text, ProjectData& project);

// A plain file name, with nothing that would lead out of its folder.
bool IsPlainFileName(const std::string& name);
// The same with folders in front, separated by "/". The path stays below the folder it starts in.
bool IsPathBelow(const std::string& path);
// The part after the last "/".
const char* FileNameOf(const char* path);

}  // namespace monad
