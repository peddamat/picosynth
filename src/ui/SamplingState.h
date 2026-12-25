// What the Sampling page shows, and its settings. The input thread fills it in, see app/Sampling.cpp.
#pragma once
#include <cstdint>

#include "engine/Recorder.h"
#include "engine/Sample.h"

namespace monad {

constexpr int kMaxTakeSeconds = 30;
constexpr int kMaxRecordGain = 24;                          // dB
constexpr int kQuietestStart = -48, kLoudestStart = -6;     // dB, for START AT LEVEL
constexpr int kTakeLengths = 5;                             // until stopped, 1, 2, 4 or 8 bars
constexpr int TakeBars(int length) { return length <= 0 ? 0 : 1 << (length - 1); }

struct SamplingState {
    enum class Take : uint8_t { None, Waiting, Recording, Taken, Saving };

    // The knobs.
    RecordSource source = RecordSource::LineIn;
    RecordStart start = RecordStart::AtLevel;
    int8_t gain = 0, level = -30;  // dB
    uint8_t length = 0;            // 0..kTakeLengths - 1
    uint8_t track = 0;             // that gets it
    uint8_t slices = 1;
    bool mono = false;

    Take take = Take::None;
    bool inputFailed = false;  // there is no line input
    uint32_t frames = 0;       // recorded
    uint32_t room = 0;         // frames that fit, 0 if there is no memory at all
    uint32_t total = 1;        // frames across the picture
    float barFrames = 0.0f;    // of a bar when it was recorded
    uint8_t peak[2] = {};      // 0..100
    int number = 1;            // of the take
    char message[40] = {};     // how saving went
    uint32_t poolUsed = 0, poolLimit = 1;
    int columns = 0;           // of `live` that are filled
    SampleOverview live;       // over `total`, while it records
    SampleOverview taken;      // over `frames`, afterwards
};

}  // namespace monad
