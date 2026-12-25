// The page for files that a project misses (missing.png). The loader reads and lists the files.
//
// A track misses its file if the project named one and it is not loaded, or what is loaded is another file. That is
// looked at once everything of a project has been read, and from then on all the time, so that loading a file in the
// browser settles it too.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

#include "app/App.h"
#include "app/SimilarNames.h"

namespace monad {

namespace {
constexpr float kMissingStep = 0.025f;  // knob movement per file or choice
constexpr auto kHearDelay = std::chrono::milliseconds(100);
}  // namespace

// The tracks that have no file, or the wrong one.
uint8_t App::BrokenTracks() const {
    uint8_t tracks = 0;
    for (int t = 0; t < kNumTracks; ++t)
        if (sources_[t].file[0] && (!trackFile_[t] || sources_[t].changed)) tracks |= uint8_t(1u << t);
    return tracks;
}

// A new project has arrived. Whatever was open about the old one is dropped.
void App::ForgetMissing() {
    skipped_ = 0;
    missingState_ = MissingCheck::Applied;
    missingTrack_ = -1;
    sampler_.missing = {};
    sampler_.project.missing = 0;
    model_.missing.store(0, std::memory_order_relaxed);
    if (Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Missing)
        model_.overlay.store(uint8_t(Overlay::None), std::memory_order_relaxed);
}

// From the FILE page: all of them again, also those that were skipped.
void App::ShowMissing() {
    if (missingState_ != MissingCheck::Known || BrokenTracks() == 0) return;
    skipped_ = 0;
    missingTrack_ = -1;
    OpenMissing();
}

void App::OpenMissing() {
    DropPreview();
    preview_.wanted = false;
    loader_.RequestList();  // files may have changed
    model_.overlay.store(uint8_t(Overlay::Missing), std::memory_order_relaxed);
}

// Input thread, from ServiceLoader. True if the screens have something new to show.
bool App::ServiceMissing() {
    const auto relaxed = std::memory_order_relaxed;
    const int view = model_.view.load(relaxed);
    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    // The page opens by itself only over what was there when the project arrived.
    if (missingState_ == MissingCheck::Applied) {
        missingState_ = MissingCheck::Reading;
        missingView_ = view;
        missingOver_ = overlay;
    }
    bool open = false;
    if (missingState_ == MissingCheck::Reading) {
        for (int t = 0; t < kNumTracks; ++t)
            if (loads_[t].wanted || loadingTrack_ == t) return false;
        missingState_ = MissingCheck::Known;
        open = BrokenTracks() != 0 && view == missingView_ && overlay == missingOver_ && !hold_.Any();
    }
    if (missingState_ != MissingCheck::Known) return false;

    const uint8_t broken = BrokenTracks();
    skipped_ &= broken;
    const uint8_t waiting = broken & uint8_t(~skipped_);
    model_.missing.store(waiting, relaxed);
    bool changed = sampler_.project.missing != broken;
    sampler_.project.missing = broken;
    if (open) OpenMissing();
    if (Overlay(model_.overlay.load(relaxed)) != Overlay::Missing) return changed;
    if (waiting == 0) {  // all chosen or skipped
        DropPreview();
        preview_.wanted = false;
        model_.overlay.store(uint8_t(Overlay::None), relaxed);
        return true;
    }
    return FillMissing(waiting) || changed || open;
}

// The list of the files, one for all tracks that want the same one, and the choices for the selected one.
bool App::FillMissing(uint8_t waiting) {
    MissingState m;
    int first[kMissingFiles] = {};
    for (int t = 0; t < kNumTracks; ++t) {
        if (!(waiting >> t & 1)) continue;
        int i = 0;
        while (i < m.count && (std::strcmp(sources_[first[i]].file, sources_[t].file) != 0 ||
                               sources_[first[i]].check != sources_[t].check))
            ++i;
        if (i == m.count) {
            MissingState::File& file = m.files[m.count++];
            first[i] = t;
            std::snprintf(file.name, sizeof file.name, "%.63s", sources_[t].file);
            file.bytes = sources_[t].check.known ? uint32_t(std::min<uint64_t>(sources_[t].check.bytes, 0xFFFFFFFFu)) : 0;
            file.changed = trackFile_[t] && sources_[t].changed;
        }
        m.files[i].tracks |= uint8_t(1u << t);
    }
    // Stay on the file of the selected track, or go on to the next.
    const auto holds = [this, &m](int i) { return missingTrack_ >= 0 && (m.files[i].tracks >> missingTrack_ & 1) != 0; };
    while (m.selected + 1 < m.count && !holds(m.selected) && first[m.selected] < missingTrack_) ++m.selected;
    for (int i = 0; i < m.count; ++i)
        if (holds(i)) m.selected = i;
    // It does not move when an earlier track gets the same file, because a copy starts from the selected track.
    const int track = holds(m.selected) ? missingTrack_ : first[m.selected];
    if (track != missingTrack_) {
        missingTrack_ = track;
        model_.track.store(track, std::memory_order_relaxed);
        SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(track), 0, 0.0f});
    }
    for (int t = 0; t < kNumTracks; ++t)
        if (m.files[m.selected].tracks >> t & 1)
            m.loading = m.loading || (loads_[t].chosen && (loads_[t].wanted || loadingTrack_ == t));

    RefreshFileList();
    const FileList& list = loader_.Files();
    m.listRead = list.revision != 0;
    if (std::strcmp(missingName_, sources_[track].file) != 0 || missingSeen_ != list.revision) {
        const bool sameName = std::strcmp(missingName_, sources_[track].file) == 0;
        const bool onBrowser = sameName && missingChoice_ == missingCount_ && missingSeen_ != 0;
        char chosen[kMaxFileName] = {};
        if (sameName && missingChoice_ < missingCount_) std::memcpy(chosen, missingChoices_[missingChoice_], sizeof chosen);
        std::memcpy(missingName_, sources_[track].file, sizeof missingName_);
        missingSeen_ = list.revision;
        // A file of exactly the old size is most likely that one under another name, so it comes first. Then the more
        // similar name, and among equal ones the nearer size.
        struct Found {
            int score;
            uint64_t off;
            int index;
        };
        Found best[kSimilarFiles];
        missingCount_ = 0;
        const FileCheck& check = sources_[track].check;
        for (int i = 0; i < list.count; ++i) {
            const char* name = list.files[i].name;
            if (IsSoundFontName(name) != IsSoundFontName(missingName_)) continue;
            const int score = NameSimilarity(missingName_, name);
            if (score == 0) continue;
            const uint64_t bytes = list.files[i].bytes;
            const Found found{score, !check.known ? 0 : bytes > check.bytes ? bytes - check.bytes : check.bytes - bytes, i};
            int at = missingCount_;
            const auto better = [&check](const Found& a, const Found& b) {
                const bool exactA = check.known && a.off == 0, exactB = check.known && b.off == 0;
                if (exactA != exactB) return exactA;
                return a.score != b.score ? a.score > b.score : a.off < b.off;
            };
            while (at > 0 && better(found, best[at - 1]))
                --at;
            if (at == kSimilarFiles) continue;
            missingCount_ = std::min(missingCount_ + 1, kSimilarFiles);
            for (int n = missingCount_ - 1; n > at; --n) best[n] = best[n - 1];
            best[at] = found;
        }
        missingChoice_ = onBrowser ? missingCount_ : 0;
        for (int i = 0; i < missingCount_; ++i) {
            const SampleFile& file = list.files[best[i].index];
            std::memcpy(missingChoices_[i], file.name, sizeof missingChoices_[i]);
            missingBytes_[i] = file.bytes;
            if (std::strcmp(file.name, chosen) == 0) missingChoice_ = i;
        }
        if (!sameName) missingError_[0] = 0;
    }
    m.choiceCount = missingCount_;
    m.choice = missingChoice_;
    for (int i = 0; i < missingCount_; ++i) {
        std::snprintf(m.choices[i].name, sizeof m.choices[i].name, "%.63s", missingChoices_[i]);
        m.choices[i].bytes = missingBytes_[i];
    }
    std::memcpy(m.message, missingError_, sizeof m.message);
    for (int t = 0; t < kNumTracks; ++t)
        if (m.files[m.selected].tracks >> t & 1) m.files[m.selected].failed = loadFailed_ >> t & 1;
    for (int i = 0; i < m.count; ++i)
        m.files[i].failed = !m.files[i].changed && (loadFailed_ >> first[i] & 1) != 0;

    MissingState& shown = sampler_.missing;
    bool same = m.count == shown.count && m.selected == shown.selected && m.choiceCount == shown.choiceCount &&
                m.choice == shown.choice && m.listRead == shown.listRead && m.loading == shown.loading &&
                std::strcmp(m.message, shown.message) == 0;
    for (int i = 0; i < m.count && same; ++i)
        same = m.files[i].tracks == shown.files[i].tracks && std::strcmp(m.files[i].name, shown.files[i].name) == 0 &&
               m.files[i].changed == shown.files[i].changed && m.files[i].failed == shown.files[i].failed;
    for (int i = 0; i < m.choiceCount && same; ++i)
        same = std::strcmp(m.choices[i].name, shown.choices[i].name) == 0 && m.choices[i].bytes == shown.choices[i].bytes;
    shown = m;
    return !same;
}

void App::SelectMissing(int direction) {
    const MissingState& m = sampler_.missing;
    if (m.count == 0) return;
    const int next = std::min(m.count - 1, std::max(0, m.selected + direction));
    if (next == m.selected) return;
    DropPreview();
    preview_.wanted = false;
    int track = 0;
    while (track < kNumTracks - 1 && !(m.files[next].tracks >> track & 1)) ++track;
    missingTrack_ = track;
    model_.track.store(track, std::memory_order_relaxed);
    SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(track), 0, 0.0f});
    sampler_.missing.selected = next;
    FillMissing(model_.missing.load(std::memory_order_relaxed));
    PublishSampler();
}

void App::SelectChoice(int direction) {
    if (sampler_.missing.count == 0) return;
    const int next = std::min(missingCount_, std::max(0, missingChoice_ + direction));
    if (next == missingChoice_) return;
    missingChoice_ = sampler_.missing.choice = next;
    missingError_[0] = sampler_.missing.message[0] = 0;
    DropPreview();
    preview_.wanted = false;
    if (sampler_.browser.autoPreview && next < missingCount_) RequestPreview(kHearDelay);
    PublishSampler();
}

void App::MissingKnob(int slot, float change) {
    if (slot != browserTurnSlot_) browserTurn_ = 0.0f;
    browserTurnSlot_ = slot;
    browserTurn_ += change;
    const int steps = int(browserTurn_ / kMissingStep);
    if (steps == 0) return;
    browserTurn_ -= float(steps) * kMissingStep;
    if (slot == 0) {
        SelectMissing(steps);
    } else if (slot == 4) {
        SelectChoice(steps);
    } else if (slot == 5) {
        sampler_.browser.autoPreview = steps > 0;  // the same switch as PREVIEW in the browser
        if (steps < 0) {
            preview_.wanted = false;
            DropPreview();
        }
        PublishSampler();
    }
}

void App::MissingAction(Action action) {
    const MissingState& m = sampler_.missing;
    if (m.count == 0) return;
    const uint8_t tracks = m.files[m.selected].tracks;
    if (action == Action::SkipAllFiles) {
        skipped_ = BrokenTracks();
    } else if (m.loading) {
        return;
    } else if (action == Action::SkipFile) {
        skipped_ |= tracks;
    } else if (missingChoice_ >= missingCount_) {
        // Through all files. What is loaded there on this track settles it.
        SetBrowserType(IsSoundFontName(missingName_) ? BrowserState::Sf2 : BrowserState::Wav);
        model_.overlay.store(uint8_t(Overlay::Browser), std::memory_order_relaxed);
        bankName_[0] = 0;
        PublishSampler();
        return;
    } else {
        // One choice is for all tracks that want this file. Each keeps its own knobs and MONO.
        for (int t = 0; t < kNumTracks; ++t) {
            if (!(tracks >> t & 1)) continue;
            TrackLoad& load = loads_[t];
            ++load.serial;
            std::memcpy(load.name, missingChoices_[missingChoice_], sizeof load.name);
            load.downmix = sources_[t].downmix;
            load.check = {};
            load.unloadFirst = false;
            load.keepEngine = load.chosen = load.wanted = true;
        }
        missingError_[0] = sampler_.missing.message[0] = 0;
        sampler_.missing.loading = true;
    }
    DropPreview();
    preview_.wanted = false;
    PublishSampler();
}

}  // namespace monad
