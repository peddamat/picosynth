// Which step a pad that was hit belongs to, and how far from it. Only arithmetic, so that tests can set the time.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

#include "core/Config.h"
#include "engine/Sequencer.h"

namespace monad {

// Where the sequencer is, written by the audio thread once per period.
struct SeqTime {
    using Clock = std::chrono::steady_clock;
    Clock::time_point at{};       // when the period was computed
    double position = 0.0;        // steps since PLAY at its end, without swing
    double samplesPerStep = 6000.0;
    bool playing = false;
    uint32_t restart = 0;  // PatternState::restartCounter, so that a position from before a new start is not taken for it
};

struct HitTime {
    uint32_t step = 0;  // since PLAY
    int offset = 0;     // in 1/kOffsetUnits of a step, counted from where swing puts the step
};

// Swing delays every other step.
inline double StepStart(int64_t step, float swing) {
    return double(step) + ((step & 1) != 0 ? double(std::max(0.0f, std::min(kSeqMaxSwing, swing))) * 0.5 : 0.0);
}

// The position that one heard at `when`. What was computed last is heard `delay` samples later.
inline double HeardPosition(const SeqTime& time, SeqTime::Clock::time_point when, double delay) {
    const double passed = std::chrono::duration<double>(when - time.at).count() * double(kSampleRate);
    return time.position + (passed - delay) / time.samplesPerStep;
}

// The nearest step. One before the first belongs to the first, as far as an offset goes.
inline HitTime NearestStep(double position, float swing) {
    const int64_t near = int64_t(std::floor(position));
    int64_t best = std::max<int64_t>(0, near - 1);
    for (int64_t step = best + 1; step <= near + 1; ++step)
        if (std::abs(position - StepStart(step, swing)) < std::abs(position - StepStart(best, swing))) best = step;
    const double away = std::max(-1.0, std::min(1.0, position - StepStart(best, swing)));
    const int offset = int(std::lround(away * double(kOffsetUnits)));
    return {uint32_t(best), std::max(-kMaxOffset, std::min(kMaxOffset, offset))};
}

}  // namespace monad
