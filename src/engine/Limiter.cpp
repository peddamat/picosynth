#include "engine/Limiter.h"

#include <algorithm>
#include <cmath>

namespace monad {

namespace {
constexpr float kRelease = 0.0042f;  // per control block, about 80 ms
}

Limiter::Limiter() {
    std::fill(allowed_, allowed_ + kDelayBlocks + 1, 1.0f);
    std::fill(held_, held_ + kDelayBlocks, 1.0f);
}

void Limiter::Process(float left[kControlFrames], float right[kControlFrames]) {
    float peak = 0.0f;
    for (size_t n = 0; n < kControlFrames; ++n) {
        peak = std::max(peak, std::fabs(left[n]));
        peak = std::max(peak, std::fabs(right[n]));
    }
    allowed_[allowedAt_] = peak > kLimiterCeiling ? kLimiterCeiling / peak : 1.0f;
    allowedAt_ = (allowedAt_ + 1) % (kDelayBlocks + 1);

    // Down at once, up slowly. Each held value is safe for its own block and the three before it, so the
    // mean of three is safe for the block that goes out now, at its start as well as at its end.
    const float lowest = *std::min_element(allowed_, allowed_ + kDelayBlocks + 1);
    released_ = std::min(lowest, released_ + (1.0f - released_) * kRelease);
    if (released_ > 0.9999f) released_ = lowest;  // ends the release, so that quiet sound is exact again
    held_[heldAt_] = released_;
    heldAt_ = (heldAt_ + 1) % kDelayBlocks;
    float sum = 0.0f;
    for (float h : held_) sum += h;
    const float target = sum >= float(kDelayBlocks) ? 1.0f : sum / float(kDelayBlocks);

    const float step = (target - gain_) / float(kControlFrames);
    float* const channels[2] = {left, right};
    for (int c = 0; c < 2; ++c) {
        float* const old = delay_[delayAt_][c];
        for (size_t n = 0; n < kControlFrames; ++n) {
            const float out = old[n] * (gain_ + step * float(n + 1));
            old[n] = channels[c][n];
            // Only rounding can get past the ceiling.
            channels[c][n] = std::min(kLimiterCeiling, std::max(-kLimiterCeiling, out));
        }
    }
    gain_ = target;
    delayAt_ = (delayAt_ + 1) % kDelayBlocks;
}

}  // namespace monad
