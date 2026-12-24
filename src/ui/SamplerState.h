// What the SAMPLER view and the BROWSER overlay show besides the knobs. The input thread fills it for the selected track.
#pragma once
#include <cstdint>

#include "engine/Params.h"
#include "engine/Sample.h"

namespace monad {

constexpr int kFileRows = 6;
constexpr int kBrowserRows = 7;

struct FileRow {
    char name[64] = {};
    uint32_t bytes = 0;
};

struct BrowserState {
    enum class Preview : uint8_t { Idle, Loading, Error };

    bool fonts = false;  // the SF2 list instead of the WAV list
    int count[2] = {};   // files in the WAV and the SF2 list
    int selected = 0;    // in the list that is shown
    FileRow rows[kBrowserRows];
    int rowCount = 0;
    int selectedRow = 0;
    bool autoPreview = true;
    float level = 0.7f;
    bool mono = false;
    Preview preview = Preview::Idle;
    char message[32] = {};  // when preview is Error
};

struct SamplerState {
    enum class Status : uint8_t { Idle, Loading, Error };
    using Row = FileRow;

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

    BrowserState browser;
};

}  // namespace monad
