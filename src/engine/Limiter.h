// Master limiter: both channels together, never above the ceiling, 1 ms look-ahead.
//
// Works on whole control blocks. The output is three blocks late, so the gain can slide down in a
// straight line before a peak arrives. Below the ceiling the signal passes through unchanged.
#pragma once
#include <cstddef>

#include "core/Config.h"

namespace monad {

constexpr float kLimiterCeiling = 0.96605088f;  // -0.3 dBFS

class Limiter {
public:
    static constexpr int kDelayBlocks = 3;
    static constexpr size_t kLatency = size_t(kDelayBlocks) * kControlFrames;  // samples

    Limiter();
    void Process(float left[kControlFrames], float right[kControlFrames]);  // in place
    float Gain() const { return gain_; }  // 1 = not limiting

private:
    float delay_[kDelayBlocks][2][kControlFrames] = {};
    // What the newest blocks allow, and what is left of it after the slow release. Oldest is overwritten.
    float allowed_[kDelayBlocks + 1];
    float held_[kDelayBlocks];
    float released_ = 1.0f;
    float gain_ = 1.0f;
    int delayAt_ = 0, allowedAt_ = 0, heldAt_ = 0;
};

}  // namespace monad
