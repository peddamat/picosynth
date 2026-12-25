// Mutable Instruments Clouds on SEND A. It runs at its own 32 kHz: three control blocks at 48 kHz are
// exactly one block of 32 frames there. What comes out is all effect, without the dry sound.
#pragma once
#include <cstddef>
#include <memory>

#include "core/Config.h"
#include "engine/Smoother.h"

namespace monad {

enum class CloudsMode : int { Granular, Stretch, LoopingDelay, Count };

class CloudsFx {
public:
    enum Knob { kPosition, kSize, kDensity, kTexture, kFeedback, kReverb, kNumKnobs };

    CloudsFx();
    ~CloudsFx();

    void SetKnob(Knob knob, float value01) { knobs_[knob].Set(value01); }
    void SetPitch(float semitones) { pitch_ = semitones; }
    void SetMode(CloudsMode mode) { mode_ = mode; }
    // Holds what is in the memory. While there is less than a second of sound in it, that is recorded first.
    void SetFreeze(bool freeze) { freeze_ = freeze; }
    // Silent at once. The memory is then overwritten with silence, which takes about two seconds.
    void Clear();

    // One control block. False if there is nothing to hear, then out is zero.
    bool Process(const float in[2][kControlFrames], float out[2][kControlFrames]);

private:
    static constexpr int kIn = 3 * int(kControlFrames);  // at 48 kHz
    static constexpr int kInside = 32;                   // at 32 kHz
    struct Inside;

    void Run();

    std::unique_ptr<Inside> inside_;  // Clouds and its memory, allocated once
    Smoother knobs_[kNumKnobs];
    float pitch_ = 0.0f;
    CloudsMode mode_ = CloudsMode::Granular, running_ = CloudsMode::Granular;
    bool freeze_ = false;
    bool idle_ = true;
    float gate_ = 1.0f;  // closes for a moment while the mode changes
    int quiet_ = 0;      // blocks without sound
    int flush_ = 0;      // blocks of silence still to be recorded after Clear
    int filled_ = 0;     // control blocks waiting in in_
    int recorded_ = 0;   // ms since the first sound in an empty memory, up to what FREEZE waits for
    float in_[2][kIn] = {}, out_[2][kIn] = {};
};

}  // namespace monad
