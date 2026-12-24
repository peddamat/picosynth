#include "engine/StereoDelay.h"

#include <algorithm>
#include <cmath>

#include "engine/Params.h"

namespace monad {

namespace {
constexpr float kInaudible = 1e-5f;

float OnePole(float hz) { return 1.0f - std::exp(-6.2831853f * hz / float(kSampleRate)); }

// Straight up to 1, never reaches 2. Keeps a long feedback from growing without end.
float Bend(float x) {
    if (x > 1.0f) return 2.0f - 1.0f / x;
    if (x < -1.0f) return -2.0f - 1.0f / x;
    return x;
}
}  // namespace

StereoDelay::StereoDelay() {
    for (auto& m : memory_) m.assign(size_t(kSize), 0.0f);
    SetTone(0.5f);
}

void StereoDelay::SetTone(float v) {
    lowPassK_ = v < 0.5f ? OnePole(DelayLowPassHz(v)) : 1.0f;
    highPassK_ = OnePole(DelayHighPassHz(v));
}

void StereoDelay::Clear() {
    valid_ = quiet_ = fade_ = 0;
    delay_ = 0;
    for (int c = 0; c < 2; ++c) lowPass_[c] = highPass_[c] = 0.0f;
}

bool StereoDelay::Process(const float in[2][kControlFrames], float out[2][kControlFrames], int delay) {
    delay = std::max(int(kControlFrames), std::min(kMaxDelay, delay));
    const float feedbackNow = feedback_.Step(), widthNow = width_.Step();
    float mono[kControlFrames], loudest = 0.0f;
    for (size_t n = 0; n < kControlFrames; ++n) {
        mono[n] = 0.5f * (in[0][n] + in[1][n]);
        loudest = std::max(loudest, std::fabs(mono[n]));
    }
    if (valid_ == 0 && loudest < kInaudible) {
        for (int c = 0; c < 2; ++c) std::fill(out[c], out[c] + kControlFrames, 0.0f);
        delay_ = 0;
        return false;
    }

    if (delay_ == 0) delay_ = delay;  // nothing played yet, so nothing to fade
    if (fade_ == 0 && delay != delay_) {
        next_ = delay;
        fade_ = kFade;
    }
    const auto read = [&](int channel, int back, int written) {
        if (back > written) return 0.0f;
        int at = write_ - back;
        if (at < 0) at += kSize;
        return memory_[channel][size_t(at)];
    };
    float written = 0.0f;
    for (size_t n = 0; n < kControlFrames; ++n) {
        float wet[2];
        for (int c = 0; c < 2; ++c) {
            float x = read(c, delay_, valid_);
            if (fade_ > 0) x += (read(c, next_, valid_) - x) * (1.0f - float(fade_) / float(kFade));
            lowPass_[c] += (x - lowPass_[c]) * lowPassK_;
            highPass_[c] += (lowPass_[c] - highPass_[c]) * highPassK_;
            wet[c] = lowPass_[c] - highPass_[c];
        }
        if (fade_ > 0 && --fade_ == 0) delay_ = next_;

        const float left = Bend(mono[n] + wet[1] * feedbackNow), right = Bend(wet[0] * feedbackNow);
        memory_[0][size_t(write_)] = left;
        memory_[1][size_t(write_)] = right;
        written = std::max(written, std::max(std::fabs(left), std::fabs(right)));
        if (++write_ == kSize) write_ = 0;
        if (valid_ < kMaxDelay) ++valid_;

        const float middle = 0.5f * (wet[0] + wet[1]), side = 0.5f * (wet[0] - wet[1]) * widthNow;
        out[0][n] = middle + side;
        out[1][n] = middle - side;
    }
    quiet_ = written < kInaudible ? quiet_ + int(kControlFrames) : 0;
    if (quiet_ > kMaxDelay) Clear();  // the whole memory is silent
    return true;
}

}  // namespace monad
