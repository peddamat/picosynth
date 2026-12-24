// Ping-pong delay on SEND B. The tracks go in as one mono signal, the first repeat is on the left.
#pragma once
#include <cstddef>
#include <vector>

#include "core/Config.h"
#include "engine/Smoother.h"

namespace monad {

class StereoDelay {
public:
    static constexpr int kMaxDelay = 2 * kSampleRate;  // half a bar at 60 BPM

    StereoDelay();
    void SetFeedback(float value01) { feedback_.Set(0.95f * value01); }
    void SetTone(float value01);
    void SetWidth(float value01) { width_.Set(value01); }
    void Clear();  // cheap: old samples are skipped, not erased

    // One control block. False if there is nothing to hear, then out is zero. delay is in samples.
    bool Process(const float in[2][kControlFrames], float out[2][kControlFrames], int delay);

private:
    static constexpr int kSize = kMaxDelay + int(kControlFrames);
    static constexpr int kFade = 960;  // a new time fades in, so the pitch does not slide

    std::vector<float> memory_[2];
    int write_ = 0;
    int valid_ = 0;  // samples written since the last Clear
    int quiet_ = 0;  // samples since something audible was written
    int delay_ = 0, next_ = 0, fade_ = 0;
    float lowPassK_ = 1.0f, highPassK_ = 0.0f;
    float lowPass_[2] = {}, highPass_[2] = {};
    Smoother feedback_, width_;
};

}  // namespace monad
