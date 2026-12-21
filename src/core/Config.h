#pragma once
#include <cstddef>

namespace monad {

constexpr int kSampleRate = 48000;
constexpr size_t kAudioFrames = 128;   // 2.67 ms per audio period
constexpr size_t kControlFrames = 16;  // parameters update every 16 samples. Plaits accepts up to 24
constexpr int kNumTracks = 8;
constexpr int kNumEncoders = 8;
constexpr int kScreenW = 480;
constexpr int kScreenH = 272;

static_assert(kAudioFrames % kControlFrames == 0, "period must be a whole number of control blocks");

}  // namespace monad
