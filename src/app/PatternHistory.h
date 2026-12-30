// The last changes to the pattern or the sound of one track, for UNDO and REDO. Input thread only.
#pragma once
#include <chrono>
#include <cstdint>
#include <vector>

#include "engine/Sequencer.h"

namespace monad {

template <typename State>
class History {
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr size_t kDepth = 16;
    // Changes with the same gesture count as one: the turn of a knob, or everything recorded in one go.
    static constexpr uint32_t kNoGesture = 0, kRecording = 1;  // others are knobs, see App::KeepHistory
    static constexpr uint32_t kTouch = 1u << 30;  // with a number: one touch of the strip, however long it rests

    uint8_t slot = 0;  // the pattern slot that this belongs to

    void Clear() {
        ++position_;
        undo_.clear();
        redo_.clear();
        gesture_ = kNoGesture;
    }
    void EndRecording() {
        if (gesture_ == kRecording) gesture_ = kNoGesture;
    }

    void Add(const State& before, uint32_t gesture, Time now) {
        // A knob that rests for a while starts something new.
        const bool same = gesture != kNoGesture && gesture == gesture_ &&
                          (gesture == kRecording || (gesture & kTouch) != 0 || now - last_ < std::chrono::seconds(1));
        gesture_ = gesture;
        last_ = now;
        if (same) return;
        redo_.clear();
        if (undo_.size() == kDepth) undo_.erase(undo_.begin());
        undo_.push_back(before);
        ++position_;
    }

    bool Undo(State& now) {
        const bool moved = Move(undo_, redo_, now);
        position_ -= moved;
        return moved;
    }
    bool Redo(State& now) {
        const bool moved = Move(redo_, undo_, now);
        position_ += moved;
        return moved;
    }
    // Says whether the last change is still the one it was, also when the oldest ones are gone.
    uint32_t Position() const { return position_; }
    int UndoCount() const { return int(undo_.size()); }
    int RedoCount() const { return int(redo_.size()); }

private:
    bool Move(std::vector<State>& from, std::vector<State>& to, State& now) {
        if (from.empty()) return false;
        to.push_back(now);
        now = from.back();
        from.pop_back();
        gesture_ = kNoGesture;
        return true;
    }

    std::vector<State> undo_, redo_;
    uint32_t gesture_ = kNoGesture, position_ = 0;
    Time last_{};
};

using PatternHistory = History<SeqTrackPattern>;

}  // namespace monad
