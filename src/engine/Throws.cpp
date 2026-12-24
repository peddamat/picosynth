#include "engine/Throws.h"

#include <algorithm>
#include <cmath>

namespace monad {

namespace {
constexpr float kFadeStep = 1.0f / 96.0f;  // 2 ms
constexpr int kEdgeIn = 24, kEdgeOut = 64;  // samples. Hide the jump from the end of a repeat to its start
constexpr float kDamping = 0.8f;            // of the sweeps, a little resonance

float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
}  // namespace

const char* ThrowName(int id) {
    static const char* const names[kNumThrows] = {
        "REPEAT 1/4", "REPEAT 1/8", "REPEAT 1/16", "REPEAT 1/32", "LOW PASS", "HIGH PASS", "OCTAVE -", "OCTAVE +",
        "DRUM BREAK", "BITCRUSH", "FREEZE", "DELAY", "REPEAT 1/8T", "REPEAT 1/16T", "SOLO", "CLOUDS"};
    return names[id >= 0 && id < kNumThrows ? id : 0];
}

float StutterSteps(int id) {
    switch (id) {
        case kStutter4: return 4.0f;
        case kStutter8: return 2.0f;
        case kStutter8T: return 4.0f / 3.0f;
        case kStutter16T: return 2.0f / 3.0f;
        case kStutter32: return 0.5f;
        default: return 1.0f;
    }
}

float ThrowStrength(float amount) { return std::min(1.0f, Clamp01(amount) / kThrowAmount); }
float ThrowLowPassHz(float amount) { return 20000.0f * std::pow(0.004f, Clamp01(amount)); }  // down to 80 Hz
float ThrowHighPassHz(float amount) { return 20.0f * std::pow(400.0f, Clamp01(amount)); }    // up to 8 kHz

float MasterThrows::Fade::Step(bool on) {
    wet = on ? std::min(1.0f, wet + kFadeStep) : std::max(0.0f, wet - kFadeStep);
    return wet;
}

MasterThrows::MasterThrows() {
    for (auto& m : memory_) m.assign(size_t(kSize), 0.0f);
}

void MasterThrows::SetHeld(uint16_t held) {
    for (int id = 0; id < kNumThrows; ++id)
        if (IsStutter(id) && (held & ~held_) >> id & 1) {  // the newest pad wins
            rate_ = id;
            newRate_ = true;
        }
    held_ = held;
    if (rate_ < 0 || (held >> rate_ & 1)) return;
    rate_ = -1;  // let go. Another one that is still held takes over
    newRate_ = true;
    for (int id = 0; id < kNumThrows; ++id)
        if (IsStutter(id) && held >> id & 1) rate_ = id;
}

void MasterThrows::Clear() {
    held_ = 0;
    valid_ = length_ = next_ = wait_ = at_ = 0;
    rate_ = -1;
    newRate_ = false;
    stutter_ = Fade();
    crush_ = Fade();
    lowPass_ = highPass_ = Filter();
}

void MasterThrows::Process(float mix[2][kControlFrames], double samplesPerStep, double position) {
    Stutter(mix, samplesPerStep, position);
    Sweep(mix, lowPass_, held_ >> kLowPassThrow & 1, false);
    Sweep(mix, highPass_, held_ >> kHighPassThrow & 1, true);
    Crush(mix, held_ >> kBitcrush & 1);
}

void MasterThrows::Stutter(float mix[2][kControlFrames], double samplesPerStep, double position) {
    if (newRate_) {
        newRate_ = false;
        next_ = 0;
        if (rate_ >= 0) {
            const double length = std::min(double(kMaxRepeat), samplesPerStep * double(StutterSteps(rate_)));
            next_ = std::max(2 * (kEdgeIn + kEdgeOut), int(length + 0.5));
            // Repeats start on the beat. Until then the part that will be repeated is still playing.
            wait_ = position < 0.0 ? 0 : int(length - std::fmod(position, length));
        }
    }
    const bool on = rate_ >= 0;
    if (!on && stutter_.Idle(false)) length_ = 0;
    if (length_ == 0 && next_ == 0 && write_ + int(kControlFrames) <= kSize) {  // only listening
        for (int c = 0; c < 2; ++c) std::copy(mix[c], mix[c] + kControlFrames, &memory_[c][size_t(write_)]);
        write_ = (write_ + int(kControlFrames)) % kSize;
        valid_ = std::min(kSize, valid_ + int(kControlFrames));
        return;
    }

    const int gate = std::max(2 * kEdgeOut, int(float(length_) * (0.1f + 0.9f * ThrowStrength(amount_))));
    for (size_t n = 0; n < kControlFrames; ++n) {
        if (next_ > 0 && wait_-- <= 0) {
            length_ = next_;
            next_ = at_ = 0;
        }
        const bool running = on && length_ > 0;
        if (length_ > 0) {
            const float wet = stutter_.Step(running);
            // The gate belongs to the running length, which may have changed within this block.
            const int end = std::min(gate, length_);
            float edge = std::min(1.0f, float(at_) / float(kEdgeIn));
            edge = std::min(edge, float(std::max(0, end - at_)) / float(kEdgeOut));
            int from = write_ - length_;
            if (from < 0) from += kSize;
            for (int c = 0; c < 2; ++c) {
                const float dry = mix[c][n], again = length_ <= valid_ ? memory_[c][size_t(from)] : 0.0f;
                memory_[c][size_t(write_)] = running ? again : dry;
                mix[c][n] = dry + (again * edge - dry) * wet;
            }
            if (++at_ >= length_) at_ = 0;
        } else {
            for (int c = 0; c < 2; ++c) memory_[c][size_t(write_)] = mix[c][n];
        }
        if (++write_ == kSize) write_ = 0;
        if (valid_ < kSize) ++valid_;
    }
}

// Two integrators, solved without a delay in the loop, so it stays stable while the frequency sweeps.
void MasterThrows::Sweep(float mix[2][kControlFrames], Filter& f, bool on, bool highPass) {
    if (f.fade.Idle(on)) {
        f = Filter();  // the next sweep starts open
        return;
    }
    f.sweep.Set(amount_);
    const float at = f.sweep.Step(0.04f);
    const float hz = highPass ? ThrowHighPassHz(at) : ThrowLowPassHz(at);
    const float g = std::tan(3.14159265f * std::min(hz, 20000.0f) / float(kSampleRate));
    const float a = 1.0f / (1.0f + g * (g + kDamping));
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = f.fade.Step(on);
        for (int c = 0; c < 2; ++c) {
            const float x = mix[c][n];
            const float high = (x - (g + kDamping) * f.band[c] - f.low[c]) * a;
            const float band = g * high + f.band[c], low = g * band + f.low[c];
            f.band[c] = g * high + band;
            f.low[c] = g * band + low;
            mix[c][n] = x + ((highPass ? high : low) - x) * wet;
        }
    }
}

void MasterThrows::Crush(float mix[2][kControlFrames], bool on) {
    if (crush_.Idle(on)) return;
    const float amount = Clamp01(amount_);
    const float slower = 1.0f / (1.0f + 23.0f * amount * amount);  // 48 kHz down to 2 kHz
    const float levels = std::exp2(13.0f - 10.0f * amount);        // 14 bits down to 4
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = crush_.Step(on);
        holdClock_ += slower;
        if (holdClock_ >= 1.0f) {
            holdClock_ -= 1.0f;
            for (int c = 0; c < 2; ++c) {
                const float x = mix[c][n] * levels;
                hold_[c] = float(int(x + (x < 0.0f ? -0.5f : 0.5f))) / levels;
            }
        }
        for (int c = 0; c < 2; ++c) mix[c][n] += (hold_[c] - mix[c][n]) * wet;
    }
}

}  // namespace monad
