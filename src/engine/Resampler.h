// Between the 48 kHz of the sound card and the 32 kHz of Clouds.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace monad {

// Changes the rate by Up/Down, a whole block at a time, delayed by half a millisecond. Taps are kept in reverse, so that the inner loop is a plain dot product.
template <int Up, int Down, int In, int Out>
class Resampler {
public:
    Resampler() {
        float sum = 0.0f, taps[kTicks];
        for (int i = 0; i < kTicks; ++i) {
            const float x = float(i) - 0.5f * float(kTicks - 1);
            const float phase = 6.2831853f * float(i) / float(kTicks - 1);
            const float window = 0.42f - 0.5f * std::cos(phase) + 0.08f * std::cos(2.0f * phase);
            const float w = 2.0f * 3.14159265f * kCutoffHz / 96000.0f;
            taps[i] = window * std::sin(w * x) / x;  // x is never 0, because kTicks is even
            sum += taps[i];
        }
        for (int p = 0; p < Up; ++p)
            for (int j = 0; j < kLength; ++j) taps_[p][kLength - 1 - j] = taps[p + j * Up] * float(Up) / sum;
    }

    void Process(const float* in, float* out) {
        std::copy(in, in + In, history_ + kLength - 1);
        for (int m = 0; m < Out; ++m) {
            const int tick = m * Down, phase = tick % Up;
            const float* x = history_ + tick / Up;
            const float* h = taps_[phase];
            float sum = 0.0f;
            for (int j = 0; j < kLength; ++j) sum += x[j] * h[j];
            out[m] = sum;
        }
        std::memmove(history_, history_ + In, sizeof(float) * size_t(kLength - 1));
    }

private:
    static constexpr int kTicks = 96;  // a filter 1 ms long, at 96 kHz, where both rates meet
    static constexpr float kCutoffHz = 14500.0f;
    static constexpr int kLength = kTicks / Up;
    static_assert(kTicks % Up == 0 && In * Up == Out * Down, "whole blocks only");
    float taps_[Up][kLength];
    float history_[kLength - 1 + In] = {};
};

}  // namespace monad
