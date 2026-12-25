// The Name page, and RENAME and DELETE on the FILE page. The files are the loader's job.
#include <cstdio>
#include <cstring>

#include "app/App.h"

namespace monad {

namespace {
using Clock = std::chrono::steady_clock;
constexpr auto kSameLetter = std::chrono::milliseconds(1000);  // a second hit within it gives the next letter
constexpr float kNameStep = 0.025f;                            // knob movement per letter or place

// A name of the list without ".monad" or "/".
std::string PlainName(const char* listed) {
    const std::string name = listed;
    if (IsBundleName(name)) return name.substr(0, name.size() - 1);
    return name.substr(0, name.rfind('.'));
}
}  // namespace

// RENAME: of the chosen project of the list.
void App::ShowNamePage() {
    if (projectBusy_ || selectedProjectName_[0] == 0) return;
    std::memcpy(renameFrom_, selectedProjectName_, sizeof renameFrom_);
    const std::string name = PlainName(renameFrom_);
    const bool open = std::strcmp(renameFrom_, projectName_) == 0;
    StartName(sampler_.naming, name.c_str(), open ? "this project" : name.c_str());
    namePad_ = -1;
    nameTurn_[0] = nameTurn_[1] = 0.0f;
    model_.overlay.store(uint8_t(Overlay::Name), std::memory_order_relaxed);
    PublishSampler();
}

void App::NamePad(int pad) {
    NameState& naming = sampler_.naming;
    if (naming.busy) return;
    const auto now = Clock::now();
    TapName(naming, pad, pad == namePad_ && now - nameTapped_ < kSameLetter);
    namePad_ = pad;
    nameTapped_ = now;
    naming.message[0] = 0;
    PublishSampler();
}

void App::NameKnob(int slot, float change) {
    NameState& naming = sampler_.naming;
    if (naming.busy || slot > 2 || change == 0.0f) return;
    if (slot == 2) {
        SetLower(naming, change > 0.0f);
    } else {
        nameTurn_[slot] += change;
        const int steps = int(nameTurn_[slot] / kNameStep);
        if (steps == 0) return;
        nameTurn_[slot] -= float(steps) * kNameStep;
        if (slot == 0)
            TurnLetter(naming, steps);
        else
            MovePlace(naming, steps);
    }
    namePad_ = -1;
    naming.message[0] = 0;
    PublishSampler();
}

// The 4D encoder pushed to a side.
void App::NameArrow(int direction) {
    NameState& naming = sampler_.naming;
    if (naming.busy) return;
    MovePlace(naming, direction);
    namePad_ = -1;
    naming.message[0] = 0;
    PublishSampler();
}

void App::NameAction(Action action) {
    NameState& naming = sampler_.naming;
    if (naming.saving) {
        SaveNamed(action);
        return;
    }
    const auto close = [this] { model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed); };
    if (action == Action::NameCancel) {
        close();
        return;
    }
    if (naming.busy) return;
    namePad_ = -1;
    naming.message[0] = 0;
    if (action == Action::NameSpace) {
        AddSpace(naming);
    } else if (action == Action::NameDelete) {
        EraseChosen(naming);
    } else if (naming.text[0] == 0 || projectBusy_) {
        return;
    } else if (PlainName(renameFrom_) == naming.text) {
        close();
    } else if (loader_.RequestRename(renameFrom_, naming.text)) {
        projectBusy_ = naming.busy = true;
        sampler_.project.status = ProjectState::Status::Renaming;
    }
    PublishSampler();
}

// Of the chosen project of the list, and only after a second press for the same one.
void App::DeleteProject() {
    if (projectBusy_ || selectedProjectName_[0] == 0) return;
    if (std::strcmp(deleteAsked_, selectedProjectName_) != 0)
        model_.asked.store(uint8_t(Action::None), std::memory_order_relaxed);
    std::memcpy(deleteAsked_, selectedProjectName_, sizeof deleteAsked_);
    if (!Confirmed(Action::DeleteProject)) return;
    projectBusy_ = loader_.RequestDelete(selectedProjectName_);
    if (projectBusy_) sampler_.project.status = ProjectState::Status::Deleting;
    PublishSampler();
}

// The open project keeps being the one it was. After DELETE it has no file, so it counts as not saved.
void App::HandleNameResult(const ProjectResult& result) {
    ProjectState& state = sampler_.project;
    const bool renamed = result.change == ProjectResult::Change::Renamed;
    const bool open = std::strcmp(projectName_, result.from) == 0;
    sampler_.naming.busy = false;
    if (result.done && renamed) {
        if (open) std::memcpy(projectName_, result.name, sizeof projectName_);
        std::memcpy(selectedProjectName_, result.name, sizeof selectedProjectName_);
        if (Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Name)
            model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed);
    } else if (result.done && open) {
        projectName_[0] = 0;
        savedProject_.clear();
        projectFromNewer_ = false;
    }
    seenProjects_ = 0;  // find the selection in the list again
    state.status = renamed ? ProjectState::Status::Renamed : ProjectState::Status::Deleted;
    if (result.why) {
        state.status = ProjectState::Status::Error;
        std::snprintf(state.message, sizeof state.message, "%s", result.why);
        if (renamed) std::snprintf(sampler_.naming.message, sizeof sampler_.naming.message, "%s", result.why);
    }
}

}  // namespace monad
