#include "engine/CloudsFx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "clouds/dsp/granular_processor.h"
#include "engine/Resampler.h"

namespace monad {

namespace {
constexpr float kHeadroom = 0.5f;     // Clouds works with 16 bits, and 8 tracks add up
constexpr float kSilentIn = 1e-5f, kSilentOut = 3e-4f;
constexpr int kIdleAfter = 2200;      // ms. Longer than the 1 s memory, so that nothing old is left in it
constexpr int kFlush = 1800;          // ms. The memory first, then what its last grains left in the reverb
constexpr int kFill = 1000;           // ms of sound before FREEZE holds. A memory with nothing in it would stay silent
constexpr float kGateStep = 1.0f / 8.0f;
constexpr float kBelowOne = 0.9999f;  // at 1.0 Clouds would read past the end of its tables

short ToShort(float x) {
    return short(std::max(-32767.0f, std::min(32767.0f, x * kHeadroom * 32768.0f)));
}
}  // namespace

struct CloudsFx::Inside {
    clouds::GranularProcessor processor;
    // The sizes of the original: 1 s of stereo sound, and room for its reverb.
    alignas(16) uint8_t large[118784];
    alignas(16) uint8_t small[65536 - 128];
    Resampler<2, 3, kIn, kInside> down[2];
    Resampler<3, 2, kInside, kIn> up[2];
};

CloudsFx::CloudsFx() : inside_(new Inside) {
    clouds::GranularProcessor& p = inside_->processor;
    std::memset(static_cast<void*>(&p), 0, sizeof p);  // on the original chip it is a zeroed global
    p.Init(inside_->large, sizeof inside_->large, inside_->small, sizeof inside_->small);
    p.set_num_channels(2);
    p.set_low_fidelity(false);
    p.set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
    std::memset(static_cast<void*>(p.mutable_parameters()), 0, sizeof(clouds::Parameters));
    p.Prepare();
}

CloudsFx::~CloudsFx() = default;

void CloudsFx::Clear() {
    if (idle_) return;
    flush_ = kFlush;
    recorded_ = 0;
    std::memset(in_, 0, sizeof in_);
    std::memset(out_, 0, sizeof out_);
}

bool CloudsFx::Process(const float in[2][kControlFrames], float out[2][kControlFrames]) {
    const int at = filled_ * int(kControlFrames);
    for (int c = 0; c < 2; ++c) {
        std::copy(out_[c] + at, out_[c] + at + kControlFrames, out[c]);
        std::copy(in[c], in[c] + kControlFrames, in_[c] + at);
    }
    if (++filled_ == 3) {
        filled_ = 0;
        Run();
    }
    return !idle_;
}

void CloudsFx::Run() {
    float loudest = 0.0f;
    for (const auto& channel : in_)
        for (float x : channel) loudest = std::max(loudest, std::fabs(x));
    if (idle_) {
        for (Smoother& k : knobs_) k.Snap();
        if (loudest < kSilentIn) {
            std::memset(out_, 0, sizeof out_);
            return;
        }
        idle_ = false;
        quiet_ = 0;
        running_ = mode_;
        gate_ = 1.0f;
    }
    if (flush_ > 0) {
        std::memset(in_, 0, sizeof in_);
        gate_ = 0.0f;
    }

    // A new mode starts while the output is closed.
    if (running_ != mode_ && gate_ == 0.0f) running_ = mode_;
    const bool open = running_ == mode_ && flush_ == 0;
    const float gate = std::max(0.0f, std::min(1.0f, gate_ + (open ? kGateStep : -kGateStep)));

    clouds::GranularProcessor& clouds = inside_->processor;
    static constexpr clouds::PlaybackMode modes[] = {
        clouds::PLAYBACK_MODE_GRANULAR, clouds::PLAYBACK_MODE_STRETCH, clouds::PLAYBACK_MODE_LOOPING_DELAY};
    clouds.set_playback_mode(modes[int(running_)]);
    clouds::Parameters& p = *clouds.mutable_parameters();
    const auto knob = [&](Knob k) { return kBelowOne * std::max(0.0f, std::min(1.0f, knobs_[k].Step(0.05f))); };
    p.position = knob(kPosition);
    p.size = knob(kSize);
    p.density = knob(kDensity);
    p.texture = knob(kTexture);
    p.feedback = knob(kFeedback);
    p.reverb = knob(kReverb);
    p.pitch = pitch_;
    p.stereo_spread = 0.6f;
    p.dry_wet = kBelowOne;
    // A project can load with FREEZE on, so it starts to hold once there is something to hold.
    if (flush_ == 0 && recorded_ < kFill && (recorded_ > 0 || loudest >= kSilentIn)) ++recorded_;
    p.freeze = freeze_ && recorded_ >= kFill;
    if (flush_ > 0) p.feedback = p.reverb = 0.0f, p.density = 0.5f;  // and no new grains

    float inside[2][kInside];
    clouds::ShortFrame dry[kInside], wet[kInside];
    for (int c = 0; c < 2; ++c) inside_->down[c].Process(in_[c], inside[c]);
    for (int n = 0; n < kInside; ++n) dry[n].l = ToShort(inside[0][n]), dry[n].r = ToShort(inside[1][n]);
    clouds.Prepare();
    clouds.Process(dry, wet, size_t(kInside));

    float loudestOut = 0.0f;
    const float step = (gate - gate_) / float(kInside);
    for (int n = 0; n < kInside; ++n) {
        const float gain = (gate_ + step * float(n + 1)) / (kHeadroom * 32768.0f);
        inside[0][n] = float(wet[n].l) * gain;
        inside[1][n] = float(wet[n].r) * gain;
        loudestOut = std::max(loudestOut, std::max(std::fabs(inside[0][n]), std::fabs(inside[1][n])));
    }
    gate_ = gate;
    for (int c = 0; c < 2; ++c) inside_->up[c].Process(inside[c], out_[c]);

    if (flush_ > 0) --flush_;
    quiet_ = loudest < kSilentIn && loudestOut < kSilentOut && !p.freeze ? quiet_ + 1 : 0;
    idle_ = quiet_ >= kIdleAfter;
    if (idle_) {
        std::memset(out_, 0, sizeof out_);
        recorded_ = 0;  // by now it holds only silence
    }
}

}  // namespace monad
