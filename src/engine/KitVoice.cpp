#include "engine/KitVoice.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/Config.h"

namespace monad {

namespace {
float Clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
}  // namespace

void KitVoice::Init(float) {
    for (Pad& pad : pads_) std::memset(static_cast<void*>(&pad.hit), 0, sizeof pad.hit);
}

void KitVoice::NoteOn(uint8_t note, float velocity) {
    const int index = KitPadOf(note);
    const KitPad p = PadOf(kit_, index);
    if (p.model == kDrumOff || p.level == 0) return;

    // No two hits are quite the same, as on the machines: a little of tune, tone and level is chance.
    const auto chance = [this] {
        seed_ = seed_ * 1664525u + 1013904223u;
        return float(int32_t(seed_)) * (1.0f / 2147483648.0f);
    };
    DrumShape shape;
    shape.semitones = (float(p.tune) - 128.0f) * 0.25f + DrumTuneSemitones(knobs_[0]) + 0.05f * chance();
    shape.decay = Clamp01(float(p.decay) / 256.0f + knobs_[1] - 0.5f);
    shape.tone = Clamp01(float(p.tone) / 256.0f + knobs_[2] - 0.5f + 0.015f * chance());
    shape.punch = Clamp01(float(p.punch) / 256.0f + knobs_[3] - 0.5f + 0.02f * chance());
    shape.drive = float(p.mode >> 4) / 15.0f;

    const int choke = p.mode & 3;
    int sounding = 0, oldest = -1;
    for (int i = 0; i < kKitPads; ++i) {
        if (i == index || !pads_[i].hit.Sounding()) continue;
        if (choke != 0 && (PadOf(kit_, i).mode & 3) == choke) pads_[i].hit.Fade(0.010f);
        ++sounding;
        if (oldest < 0 || pads_[i].started < pads_[oldest].started) oldest = i;
    }
    if (sounding >= kMostAtOnce) pads_[oldest].hit.Fade(0.005f);

    Pad& pad = pads_[index];
    pad.started = ++hits_;
    pad.hit.Start(p.model, shape, velocity, seed_ ^ uint32_t(index) * 2654435769u);
    const float gain = std::pow(10.0f, (float(p.level) - 192.0f) / 80.0f) * KitGroupGain(groups_[int(KitGroupOf(index))]) * (1.0f + 0.03f * chance());
    PanGains(float(p.pan) / 256.0f, pad.left, pad.right);
    pad.left *= gain;
    pad.right *= gain;
}

void KitVoice::SetParam(int slot, float value01) {
    if (slot >= 0 && slot < 4) knobs_[slot] = value01;
    else if (slot >= kEnvAmt && slot < kNumParams) groups_[slot - kEnvAmt] = value01;
}

bool KitVoice::IsActive() const {
    for (const Pad& pad : pads_)
        if (pad.hit.Sounding()) return true;
    return false;
}

void KitVoice::Panic() {
    for (Pad& pad : pads_) pad.hit.Fade(0.020f);
}

void KitVoice::ProcessStereo(float* left, float* right, size_t frames) {
    std::memset(left, 0, frames * sizeof(float));
    std::memset(right, 0, frames * sizeof(float));
    for (Pad& pad : pads_) {
        if (!pad.hit.Sounding()) continue;
        float block[kControlFrames] = {};
        pad.hit.Add(block, frames);
        for (size_t i = 0; i < frames; ++i) {
            left[i] += block[i] * pad.left;
            right[i] += block[i] * pad.right;
        }
    }
}

void KitVoice::Process(float* out, size_t frames) {
    float right[kControlFrames];
    ProcessStereo(out, right, frames);
    for (size_t i = 0; i < frames; ++i) out[i] = 0.5f * (out[i] + right[i]);
}

}  // namespace monad
