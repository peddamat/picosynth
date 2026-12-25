// Pattern files and export. The files are the loader's job.
#include <cstdio>
#include <cstring>
#include <algorithm>

#include "app/App.h"
#include "app/Export.h"

namespace monad {

// What an export is called: like the project file.
std::string App::ExportName() const {
    std::string name = projectName_;
    if (IsBundleName(name)) name.pop_back();
    else name = name.substr(0, name.rfind('.'));
    return name.empty() ? "UNTITLED" : name;
}

void App::ExportMidi() {
    ProjectState& state = sampler_.project;
    const std::string name = ExportName();
    if (loader_.RequestExport((name + "/" + name + ".mid").c_str(), WriteMidi(CollectProject())))
        state.status = ProjectState::Status::Exporting;
    model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed);  // shows how it went
    PublishSampler();
}

void App::ExportStems() {
    ProjectState& state = sampler_.project;
    model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed);  // shows how it goes
    if (stems_) return;  // one at a time
    if (loader_.NoCard()) {  // the render writes its files itself, and they would be in the flash
        state.status = ProjectState::Status::Error;
        std::snprintf(state.message, sizeof state.message, "%s", LoadErrorText(LoadError::NoCard));
        PublishSampler();
        return;
    }
    for (const TrackLoad& load : loads_)
        if (load.wanted) {
            state.status = ProjectState::Status::Error;
            std::snprintf(state.message, sizeof state.message, "WAIT FOR THE FILES");
            PublishSampler();
            return;
        }
    stems_ = std::make_unique<StemJob>();
    stems_->project = CollectProject();
    std::copy(trackFile_, trackFile_ + kNumTracks, stems_->files);
    stems_->folder = loader_.ExportFolder() + "/" + ExportName();
    stemDone_ = 0;
    stemPercent_ = 0;
    stemCancel_ = false;
    state.status = ProjectState::Status::Exporting;
    stemThread_ = std::thread([this, setup = loader_.ThreadSetup(), flush = loader_.Flush()] {
        if (setup) setup();  // the priority of the loader, below the sound
        const bool good = RenderStems(*stems_, stemPercent_, stemCancel_);
        if (flush) flush();  // out of the system's cache, as after a save
        stemDone_ = good ? 1 : -1;
    });
    PublishSampler();
}

void App::StopStems() {
    stemCancel_ = true;
    if (stemThread_.joinable()) stemThread_.join();
    stems_.reset();  // here, so that samples are given back by a thread that may
}

// A pattern file is a small project: the pattern is pattern 1 of track 1, with the engine that its locks were for.
void App::SavePatternFile() {
    const int track = model_.track.load(std::memory_order_relaxed);
    auto file = std::make_unique<ProjectData>();
    file->tracks[0].engine = EngineId(model_.engine[track].load(std::memory_order_relaxed));
    for (int p = 0; p < kNumParams; ++p) file->tracks[0].params[p] = model_.params[track][p].load(std::memory_order_relaxed);
    file->tracks[0].patterns[0] = pattern_.tracks[track];
    if (!loader_.RequestSavePattern(WriteProject(*file))) return;
    std::snprintf(sampler_.patternNote, sizeof sampler_.patternNote, "saving");
    PublishSampler();
}

// Each press brings the next file into the pattern that is open. UNDO brings the old notes back.
void App::LoadPatternFile() {
    if (!loader_.RequestNextPattern(patternFile_)) return;
    std::snprintf(sampler_.patternNote, sizeof sampler_.patternNote, "loading");
    PublishSampler();
}

void App::ServiceFiles() {
    int exported = loader_.TakeExport();
    if (stems_ && stemDone_ != 0) {
        exported = stemDone_;
        StopStems();
    }
    if (exported != 0) {
        ProjectState& state = sampler_.project;
        state.status = exported > 0 ? ProjectState::Status::Exported : ProjectState::Status::Error;
        if (exported < 0) std::snprintf(state.message, sizeof state.message, "THE EXPORT WAS NOT WRITTEN");
        PublishSampler();
    }
    PatternResult result{};
    while (loader_.PopPattern(result)) {
        const std::unique_ptr<std::string> text(result.text);
        char* const note = sampler_.patternNote;
        constexpr size_t size = sizeof sampler_.patternNote;
        std::snprintf(patternFile_, sizeof patternFile_, "%s", result.name);
        if (result.saved) {
            std::snprintf(note, size, "%s%.30s", result.ok ? "saved " : "NOT saved ", result.name);
        } else if (!result.name[0]) {
            std::snprintf(note, size, "no pattern files yet");
        } else {
            auto file = std::make_unique<ProjectData>();
            if (result.ok && ReadProject(*text, *file) == LoadError::None) {
                const int track = model_.track.load(std::memory_order_relaxed);
                pattern_.tracks[track] = file->tracks[0].patterns[0];
                PublishPattern();
                const InputEvent pressed{InputEvent::Type::Button, 0, 1.0f};  // so that it is a change of its own
                KeepHistory(&pressed);
                std::snprintf(note, size, "loaded %.30s", result.name);
            } else {
                std::snprintf(note, size, "cannot read %.26s", result.name);
            }
        }
        PublishSampler();
    }
}

}  // namespace monad
