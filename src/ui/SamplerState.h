// What the SAMPLER view and the BROWSER overlay show besides the knobs. The input thread fills it for the selected track.
#pragma once
#include <cstdint>

#include "engine/Params.h"
#include "engine/Sample.h"
#include "ui/NameEdit.h"

namespace monad {

constexpr int kFileRows = 6;
constexpr int kBrowserRows = 7;
constexpr int kVersionRows = 7;  // now, the last save and the five before it
constexpr int kMissingFiles = 8;  // one for each track at most
constexpr int kSimilarFiles = 5;  // that are offered for one of them

struct FileRow {
    char name[64] = {};
    uint32_t bytes = 0;
};

constexpr int kSoundRows = 6;  // on the sound page, below the tabs

// The sound page (BROWSER and PLUG-IN): sounds by engine, files of the sample folder, and saved sounds.
struct BrowserState {
    enum class Preview : uint8_t { Idle, Loading, Error };

    // Everything, then the kinds of sound, then what is not from the factory. See kTabNames in BrowserView.cpp.
    enum Tab : uint8_t {
        All, Kits, Perc, Bass, Sub, Keys, Organ, Bells, Pluck, Strings, Brass, Voice, Pad, Lead, Stab, Chip, Fx, Start,
        Mine, Banks, Files, kTabs
    };
    static constexpr int kFilters = 8;  // ENGINE: all of them, or one

    struct Row : FileRow {
        char note[24] = {};  // the kind or the engine of a sound
        bool mark = false;   // the track has it
    };

    uint8_t tab = All;
    uint8_t filter = 0;     // of kFilters
    uint32_t filled = (1u << kTabs) - 1;  // tabs that have something, a bit for each
    int count = 0;     // entries of the tab
    int selected = 0;  // entry of the tab
    Row rows[kSoundRows];
    char bank[40] = {};  // the DX7 bank of the rows, on BANKS
    int rowCount = 0;
    int selectedRow = 0;
    bool autoPreview = true;  // HEAR IT
    float level = 0.7f;
    bool mono = false;
    Preview preview = Preview::Idle;
    char message[32] = {};  // when preview is Error, or what saving a sound said

    // The highlighted sound, on the tabs with sounds.
    bool loadKnobs = true;
    char name[24] = {};
    char about[96] = {};
    uint8_t engine = 0;  // EngineId
    char knobs[4][12] = {};
    char values[4][16] = {};
    bool pending = false;  // on the track, and not kept
    bool canUndo = false;
    bool canSave = false;    // the track has a synth sound
    bool locksWarn = false;  // another engine, so the locks move other knobs
    bool favourite = false;
    bool canFavourite = false;
    bool mine = false;  // a saved sound, which can be deleted
};

// The FILE overlay: projects.
struct ProjectState {
    // LoadedPart: a later version wrote the file, and some of it means nothing here.
    enum class Status : uint8_t { Idle, Loading, Saving, Loaded, LoadedPart, Saved, Error, Bundling, Bundled, New, OpenedCopy,
                                  Renaming, Renamed, Deleting, Deleted,
                                  Recovered,  // unsaved work from before the last power cut
                                  Exporting, Exported };
    // Changed: there is a file of that name, but not the one the project was made with.
    enum class Load : uint8_t { None, Waiting, Done, Missing, Changed };
    struct Track {
        EngineId engine = EngineId::DaisyVa;
        char file[32] = {};  // or the name of the DX7 voice
        Load load = Load::None;
    };

    Status status = Status::Idle;
    char message[64] = {};  // when status is Error
    char name[40] = {};     // of the project or bundle last loaded or saved, empty if none
    char folder[40] = {};
    bool listRead = false;
    int count = 0;
    int selected = 0;
    FileRow rows[kBrowserRows];
    int rowCount = 0;
    int selectedRow = 0;
    Track tracks[8];
    bool hasVersions = false;  // VERSIONS has a project to show
    bool stays = false;        // the open one plays on, because it is not saved, although another one is highlighted
    uint8_t missing = 0;       // tracks whose file is not there or not the same, once everything has been read
};

// The VERSIONS page: older saves, and what is different in the chosen one.
struct VersionState {
    struct Row {
        uint8_t ago = 0;    // 0 = now, 1 = the last save, n = the save n - 1 before that
        bool good = false;  // the file could be read. Not for now
        float bpm = 0.0f;
    };
    char name[40] = {};
    bool unsaved = false;  // now is not saved
    int count = 0;         // 0 = the files are being read
    int selected = 0;
    Row rows[kVersionRows];
    char tracks[8][80] = {};  // what is different, empty if nothing
    char song[80] = {};       // the same for what belongs to no track
};

// The page for files that a project misses, see AppMissing.cpp.
struct MissingState {
    struct File {
        char name[64] = {};    // as the project has it
        uint32_t bytes = 0;    // 0 if the project does not say
        uint8_t tracks = 0;    // bit per track that waits for this file
        bool changed = false;  // a file of this name is loaded, but not the right one
        bool failed = false;   // it is there, but cannot be loaded
    };
    int count = 0, selected = 0;
    File files[kMissingFiles];
    // For the selected file. The entry after them leads to the browser.
    FileRow choices[kSimilarFiles];
    int choiceCount = 0, choice = 0;
    bool listRead = false;
    bool loading = false;  // the chosen one is on its way
    char message[32] = {};  // why it could not be loaded
};

struct SamplerState {
    enum class Status : uint8_t { Idle, Loading, Error };
    using Row = FileRow;

    // The file on this track: a sample if frames > 0, a SoundFont if it has presets, else none.
    char patternNote[40] = {};  // what the last pattern file did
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
    // The sound that the selected track was given, empty if none. params: as that sound has them, to see changes.
    char soundName[24] = {};
    bool soundKnown = false;
    float soundParams[kNumParams] = {};
    ProjectState project;
    VersionState versions;
    NameState naming;
    MissingState missing;
};

}  // namespace monad
