// The key CLEAR on SEQ. A tap empties the pattern of the track. Held, or if that has no notes, the keys ask whether to empty
// all four patterns, of this track or of all.
#include "app/App.h"

#include "ui/Actions.h"

namespace monad {

namespace {
constexpr auto kHoldToAsk = std::chrono::milliseconds(500);

// The length stays, and so does everything that belongs to the sound.
void Empty(SeqTrackPattern& pattern) {
    ClearNotes(pattern);
    ClearAllLocks(pattern);
}

bool IsEmpty(const SeqTrackPattern& pattern) {
    SeqTrackPattern tried = pattern;
    const bool notes = ClearNotes(tried), locks = ClearAllLocks(tried);
    return !notes && !locks;
}
}  // namespace

// After everything that has a use of its own for the keys. True if the event is done with.
bool App::HandleClearKey(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    if (e.type != InputEvent::Type::Button || e.index < uint8_t(Button::Action1) || e.index > uint8_t(Button::Action4)) return false;
    const int key = e.index - int(Button::Action1);
    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    const View view = View(model_.view.load(relaxed));
    const bool clears = ActionOf(overlay, view, key, shiftHeld_) == Action::ClearNotes;
    if (e.value < 0.5f) {
        if (clearKey_ != key) return false;
        clearKey_ = -1;
        if (!clears) return true;  // another page has come
        SeqTrackPattern tried = pattern_.tracks[model_.track.load(relaxed)];
        RunAction(ClearNotes(tried) ? Action::ClearNotes : Action::AskClear);
        return true;
    }
    if (Action(model_.asked.load(relaxed)) == Action::AskClear) {
        RunAction(ClearKey(key));
        return true;
    }
    if (!clears) return false;
    clearKey_ = key;
    clearSince_ = std::chrono::steady_clock::now();
    return true;
}

void App::ServiceClearKey() {
    if (clearKey_ < 0 || std::chrono::steady_clock::now() - clearSince_ < kHoldToAsk) return;
    const auto relaxed = std::memory_order_relaxed;
    const Action action = ActionOf(Overlay(model_.overlay.load(relaxed)), View(model_.view.load(relaxed)), clearKey_, shiftHeld_);
    clearKey_ = -1;
    if (action == Action::ClearNotes) RunAction(Action::AskClear);
}

void App::AskClear() {
    for (int t = 0; t < kNumTracks; ++t)
        if (bank_.filledMask[t] != 0) model_.asked.store(uint8_t(Action::AskClear), std::memory_order_relaxed);
}

// All patterns of these tracks. Sounds, mixer and scenes stay. An empty song would only go round, so with all tracks it
// is switched off.
void App::ClearPatterns(uint8_t tracks) {
    auto done = std::make_unique<Cleared>();
    const auto now = PatternHistory::Time::clock::now();
    done->tracks = tracks;
    for (int t = 0; t < kNumTracks; ++t) {
        if ((tracks >> t & 1) == 0) continue;
        SyncActiveTrackToBank(t);
        const uint8_t slot = bank_.activePat[t] & 3u;
        for (int i = 0; i < kPatternSlots; ++i) {
            done->patterns[t][i] = patternBank_[t][i];
            Empty(patternBank_[t][i]);
        }
        bank_.filledMask[t] = 0;
        pattern_.tracks[t] = patternBank_[t][slot];
        done->added[t] = !SamePattern(done->patterns[t][slot], pattern_.tracks[t]);
        if (done->added[t]) {
            if (history_[t].slot != slot) history_[t].Clear();
            history_[t].slot = slot;
            history_[t].Add(done->patterns[t][slot], PatternHistory::kNoGesture, now);
        }
        notes_[t].Clear();
        seen_[t] = pattern_.tracks[t];
        done->slot[t] = slot;
        done->position[t] = history_[t].Position();
    }
    if (tracks == 0xFF && bank_.songChain) {
        done->song = true;
        ToggleSong();
        ShowNotice(Notice::SongOff, std::chrono::seconds(4));
    }
    cleared_ = std::move(done);
    model_.stepFull.store(false, std::memory_order_relaxed);
    PublishPattern();
}

// Whether UNDO or REDO on this track is about that CLEAR.
bool App::ClearIsLast(int track, bool redo) const {
    if (!cleared_ || cleared_->undone != redo || (cleared_->tracks >> track & 1) == 0) return false;
    if (redo) return pattern_.revision == cleared_->revision;
    const uint8_t slot = bank_.activePat[track] & 3u;
    if (slot == cleared_->slot[track] && (history_[track].slot == slot || !cleared_->added[track]))
        return history_[track].Position() == cleared_->position[track];
    // Another pattern that it has emptied. What was done there since then comes first.
    return (history_[track].slot != slot || history_[track].UndoCount() == 0) && IsEmpty(pattern_.tracks[track]);
}

// Brings back every pattern that is still empty. One with new notes stays as it is.
bool App::UndoClear(int track, bool redo) {
    if (!ClearIsLast(track, redo)) return false;
    if (redo) {
        ClearPatterns(cleared_->tracks);
        return true;
    }
    for (int t = 0; t < kNumTracks; ++t) {
        if ((cleared_->tracks >> t & 1) == 0) continue;
        SyncActiveTrackToBank(t);
        const uint8_t slot = bank_.activePat[t] & 3u;
        for (int i = 0; i < kPatternSlots; ++i) {
            SeqTrackPattern& pattern = patternBank_[t][i];
            if (!IsEmpty(pattern)) continue;
            const bool last = i == cleared_->slot[t] && cleared_->added[t] && history_[t].slot == i &&
                              history_[t].Position() == cleared_->position[t];
            if (last)
                history_[t].Undo(pattern);
            else
                pattern = cleared_->patterns[t][i];
            if (TrackPatternHasSteps(pattern)) bank_.filledMask[t] |= uint8_t(1u << i);
            if (i == slot && last) seen_[t] = pattern;
        }
        notes_[t].Clear();
        pattern_.tracks[t] = patternBank_[t][slot];
    }
    if (cleared_->song && !bank_.songChain) ToggleSong();
    cleared_->undone = true;
    cleared_->revision = pattern_.revision + 1;  // what PublishPattern makes of it
    PublishPattern();
    return true;
}

}  // namespace monad
