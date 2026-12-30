// Listening to projects on the FILE page: a push of the 4D encoder that is held plays what it opens, and while something
// plays, turning to another project opens and plays that one. See "Listening to projects" in docs/DECISIONS.md.
#include <cstring>

#include "app/App.h"

namespace monad {

namespace {
using Clock = std::chrono::steady_clock;
constexpr auto kHoldPlay = std::chrono::milliseconds(350);     // as long as the page of the engines takes to open
constexpr auto kProjectRest = std::chrono::milliseconds(400);  // so that turning past projects does not read them all
}  // namespace

// Also while the next project is on its way and it is quiet for a moment.
bool App::MusicOn() const { return pattern_.playing || listen_.plays || listen_.next; }

bool App::HighlightedIsOpen() const { return projectName_[0] && std::strcmp(projectName_, selectedProjectName_) == 0; }

bool App::ReadingProject() const { return projectBusy_ && sampler_.project.status == ProjectState::Status::Loading; }

// Another project is highlighted, or another one is open.
void App::ListenSoon() {
    const bool other = MusicOn() && !HighlightedIsOpen();
    // Changes that are not saved are never dropped by turning, only by a push that was asked about them.
    sampler_.project.stays = other && MayLose();
    listen_.wanted = other && !sampler_.project.stays;
    listen_.due = Clock::now() + kProjectRest;
}

void App::StopListening() {
    listen_ = {};
    sampler_.project.stays = false;
}

// Input thread, after ServiceProjects.
void App::ServiceListening() {
    const auto now = Clock::now();
    if (listen_.down && now - listen_.since >= kHoldPlay) {
        listen_.down = listen_.closes = false;
        if (ReadingProject()) listen_.next = true;
        else listen_.plays = !pattern_.playing;  // it has been read already
    }
    if (listen_.wanted && Overlay(model_.overlay.load(std::memory_order_relaxed)) != Overlay::File) listen_.wanted = false;
    if (listen_.wanted && now >= listen_.due && !projectBusy_) {
        ListenSoon();  // something may have been changed or saved since then
        if (listen_.wanted) LoadSelectedProject();
        listen_.wanted = listen_.closes = false;
        PublishSampler();
    }

    // A short push, or OPEN: the choice is made. What was left out of a project of a newer version stays there to read.
    if (listen_.closes && !listen_.down && !projectBusy_) {
        listen_.closes = false;
        if (sampler_.project.status == ProjectState::Status::Loaded) CloseChoice(Overlay::File);
    }

    // It starts when all its files have been read, or have turned out to be missing.
    if (!listen_.plays || missingState_ != MissingCheck::Known) return;
    for (int t = 0; t < kNumTracks; ++t)
        if (loads_[t].wanted || loadingTrack_ == t || pendingEngine_[t] >= 0 || core_.SwapInFlight(t)) return;
    listen_.plays = false;
    PlayFromTop();
}

void App::PlayFromTop() {
    ++pattern_.restartCounter;
    sceneStartStep_ = 0;
    pattern_.playing = true;
    StepsStartNow();
    PublishPattern();
}

}  // namespace monad
