// One thing whose CPU cost is measured. Run() does the work for one audio period:
// 128 frames at 48 kHz, 2.67 ms.
#pragma once
#include <memory>

struct Load {
    virtual ~Load() = default;
    virtual void Run() = 0;
    // Loudest sample of the last part of the period. Proves that the engine is really playing.
    virtual float Peak() const = 0;
};
using LoadPtr = std::unique_ptr<Load>;

constexpr int kNumPlaitsEngines = 24;
const char* PlaitsEngineName(int engine);
LoadPtr MakePlaits(int engine);

constexpr int kNumCloudsModes = 4;
const char* CloudsModeName(int mode);
LoadPtr MakeClouds(int mode);

LoadPtr MakeMsfa();       // one DX7 note, 6 operators

constexpr int kNumSoundLoads = 13;  // factory sounds of the engines that can play several notes, or have a patch
const char* SoundLoadName(int which);
LoadPtr MakeSoundLoad(int which);
LoadPtr MakeSong();  // all 8 tracks with factory sounds, chords that change, and both effects: as much as the limit allows

LoadPtr MakeSoundFont(int notes);  // each note is two filtered layers, with the stereo filter
LoadPtr MakeSampler();    // 4 stereo sample voices at an odd pitch, with the stereo filter
LoadPtr MakeDaisyVoice(); // DAISY VA with filter and envelope
LoadPtr MakeDaisyDrum(int which);
const char* DaisyDrumName(int which);

template <typename T>
float PeakOf(const T* samples, int count) {
    float peak = 0.0f;
    for (int i = 0; i < count; ++i) {
        const float v = float(samples[i]);
        if (v > peak) peak = v;
        if (-v > peak) peak = -v;
    }
    return peak;
}

// Deterministic 0..1 values.
class Noise {
public:
    explicit Noise(unsigned seed) : state_(seed * 2654435761u + 1u) {}
    float Next() {
        state_ = state_ * 1664525u + 1013904223u;
        return float(state_ >> 8) / 16777216.0f;
    }

private:
    unsigned state_;
};
