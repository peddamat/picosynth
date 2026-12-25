// The last changes to the pattern of one track, for UNDO and REDO. Input thread only.
#pragma once
#include <chrono>
#include <cstdint>
#include <vector>

#include "engine/Sequencer.h"

namespace monad {

class PatternHistory {
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr size_t kDepth = 16;
    // Changes with the same gesture count as one: the turn of a knob, or everything recorded in one go.
    static constexpr uint32_t kNoGesture = 0, kRecording = 1;  // others are knobs, see App::KeepHistory
    static constexpr uint32_t kTouch = 1u << 30;  // with a number: one touch of the strip, however long it rests

    uint8_t slot = 0;  // the pattern slot that this belongs to

    void Clear() {
        undo_.clear();
        redo_.clear();
        gesture_ = kNoGesture;
    }
    void EndRecording() {
        if (gesture_ == kRecording) gesture_ = kNoGesture;
    }

    void Add(const SeqTrackPattern& before, uint32_t gesture, Time now) {
        // A knob that rests for a while starts something new.
        const bool same = gesture != kNoGesture && gesture == gesture_ &&
                          (gesture == kRecording || (gesture & kTouch) != 0 || now - last_ < std::chrono::seconds(1));
        gesture_ = gesture;
        last_ = now;
        if (same) return;
        redo_.clear();
        if (undo_.size() == kDepth) undo_.erase(undo_.begin());
        undo_.push_back(before);
    }

    bool Undo(SeqTrackPattern& pattern) { return Move(undo_, redo_, pattern); }
    bool Redo(SeqTrackPattern& pattern) { return Move(redo_, undo_, pattern); }
    int UndoCount() const { return int(undo_.size()); }
    int RedoCount() const { return int(redo_.size()); }

private:
    bool Move(std::vector<SeqTrackPattern>& from, std::vector<SeqTrackPattern>& to, SeqTrackPattern& pattern) {
        if (from.empty()) return false;
        to.push_back(pattern);
        pattern = from.back();
        from.pop_back();
        gesture_ = kNoGesture;
        return true;
    }

    std::vector<SeqTrackPattern> undo_, redo_;
    uint32_t gesture_ = kNoGesture;
    Time last_{};
};

}  // namespace monad
