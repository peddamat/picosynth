// What the SAMPLER view shows besides the knobs. The input thread fills it for the selected track.
#pragma once
#include <cstdint>

#include "engine/Params.h"
#include "engine/Sample.h"

namespace monad {

constexpr int kFileRows = 6;

struct SamplerState {
    enum class Status : uint8_t { Idle, Loading, Error };
    struct Row {
        char name[64] = {};
        uint32_t bytes = 0;
    };

    // The file on this track: a sample if frames > 0, a SoundFont if it has presets, else none.
    char name[40] = {};
    uint32_t frames = 0;
    uint32_t sampleRate = 0;
    uint8_t channels = 0;
    SampleOverview overview{};
    FontPresets font;

    // The part of the file list on screen.
    char folder[40] = {};
    bool listRead = false;
    bool folderFound = false;
    Row rows[kFileRows];
    int rowCount = 0;
    int selectedRow = 0;
    int selectedFile = 0;
    int fileCount = 0;

    uint32_t poolUsed = 0, poolLimit = 1;
    Status status = Status::Idle;
    uint8_t loadTrack = 0;
    uint8_t percent = 0;
    char message[32] = {};  // when status is Error
};

}  // namespace monad
