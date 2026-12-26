// Small functions for sound that several engines share. They may only be used in DSP_SOURCES.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/Config.h"

namespace monad {
namespace shapes {

constexpr float kRate = float(kSampleRate);
constexpr float kPi = 3.14159265f;

inline float Clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
inline float FallTo60(float seconds, size_t frames) {
    return std::exp(-6.9078f * float(frames) / (std::max(0.001f, seconds) * kRate));
}

inline float Sine(float turns) {  // any phase
    turns -= std::floor(turns);
    float y = 4.0f * turns;
    y = y > 3.0f ? y - 4.0f : y > 1.0f ? 2.0f - y : y;
    const float z = y * y;
    return y * (1.5707963f - z * (0.6459640f - z * (0.0796926f - z * 0.0046817f)));
}
inline float Clip(float x) {  // close to tanh
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float z = x * x;
    return x * (27.0f + z) / (27.0f + 9.0f * z);
}

// Random numbers from -1 to 1.
class Dice {
public:
    explicit Dice(uint32_t seed = 0x6D2B79F5) : state_(seed) {}
    float Next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return float(int32_t(state_)) * (1.0f / 2147483648.0f);
    }

private:
    uint32_t state_;
};

}  // namespace shapes
}  // namespace monad
