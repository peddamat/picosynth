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

    enum Type : uint8_t { Wav, Sf2, Dx7, kTypes };

    uint8_t type = Wav;
    int count[kTypes] = {};  // files of each type
    int selected = 0;        // file in the list of this type
    FileRow rows[kBrowserRows];  // files, or the voices of the selected DX7 bank
    char bank[40] = {};          // its file name
    int rowCount = 0;
    int selectedRow = 0;
    bool autoPreview = true;
    float level = 0.7f;
    bool mono = false;
    Preview preview = Preview::Idle;
    char message[32] = {};  // when preview is Error
};

// The FILE overlay: projects.
struct ProjectState {
    // LoadedPart: a later version wrote the file, and some of it means nothing here.
    enum class Status : uint8_t { Idle, Loading, Saving, Loaded, LoadedPart, Saved, Confirm, Error, Bundling, Bundled };
    // Changed: there is a file of that name, but not the one the project was made with.
    enum class Load : uint8_t { None, Waiting, Done, Missing, Changed };
    struct Track {
        EngineId engine = EngineId::DaisyVa;
        char file[32] = {};  // or the name of the DX7 voice
        Load load = Load::None;
    };

    Status status = Status::Idle;
    char message[32] = {};  // when status is Error
    char name[40] = {};     // of the project or bundle last loaded or saved, empty if none
    char folder[40] = {};
    bool listRead = false;
    int count = 0;
    int selected = 0;
    FileRow rows[kBrowserRows];
    int rowCount = 0;
    int selectedRow = 0;
    Track tracks[8];
};

struct SamplerState {
    enum class Status : uint8_t { Idle, Loading, Error };
    using Row = FileRow;

    // The file on this track: a sample if frames > 0, a SoundFont if it has presets, else none.
    char name[40] = {};
    char patch[12] = {};  // the DX7 voice on this track, empty for the built-in one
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
    ProjectState project;
};

}  // namespace monad
