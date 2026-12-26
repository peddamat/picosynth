#include "engine/TrackStrip.h"

#include <cmath>
#include <initializer_list>

#include "engine/Params.h"

namespace monad {

namespace {
constexpr float kSilence = 0.0001f;  // -80 dB
constexpr float kReleaseSeconds = 0.080f;

// Per-sample multiplier that falls by 60 dB in the given time.
float CoefFor(float seconds, float sampleRate) { return std::exp(-6.9078f / (seconds * sampleRate)); }
}  // namespace

void TrackStrip::Init(float sampleRate) {
    sampleRate_ = sampleRate;
    for (daisysp::Svf* f : {&filter_, &filterRight_}) {
        f->Init(sampleRate);
        f->SetDrive(0.3f);
    }
    cutoff_.Reset(0.7f);
    reso_.Reset(0.2f);
    muteGain_.Reset(1.0f);
    modOffset_ = 0.0f;
    releaseCoef_ = CoefFor(kReleaseSeconds, sampleRate);
    SetParam(kDecay, 0.5f);
}

void TrackStrip::Reset() {
    for (daisysp::Svf* f : {&filter_, &filterRight_}) {
        f->Init(sampleRate_);
        f->SetDrive(0.3f);
    }
    envelope_ = 0.0f;
    filterEnv_ = 0.0f;
    peak_ = 0.0f;
    attackStep_ = 0.0f;
    released_ = false;
    stage_ = Stage::Idle;
    modOffset_ = 0.0f;
    JumpToTargets();
}

void TrackStrip::NoteOn(float velocity) {
    if (filterEnvelope_) {
        velocity_ = velocity;
        filterEnv_ = 1.0f;
    }
    if (bypassEnvelope_) return;
    // Rises from the current level, so a retrigger does not click.
    peak_ = 0.15f + 0.85f * velocity;
    attackStep_ = std::fabs(peak_ - envelope_) / (kAttackSeconds * sampleRate_) + 1e-6f;
    released_ = false;
    stage_ = Stage::Attack;
}

void TrackStrip::NoteOff() {
    if (bypassEnvelope_) return;
    released_ = true;
}

void TrackStrip::SetParam(int slot, float v) {
    switch (slot) {
        case kCutoff: cutoff_.Set(v); break;
        case kReso: reso_.Set(v); break;
        case kDecay: decayCoef_ = DecayHolds(v) ? 1.0f : CoefFor(DecaySeconds(v), sampleRate_); break;
        case kFxSend: fxSend_ = v; break;
        case kEnvAmt: envAmt_ = v; break;
        case kEnvDecay: filterEnvSeconds_ = DecaySeconds(v); break;
        case kVel: velAmt_ = v; break;
        default: break;
    }
    if (!bypassEnvelope_ && !Active()) JumpToTargets();
}

void TrackStrip::SetMuted(bool muted) {
    muteGain_.Set(muted ? 0.0f : 1.0f);
    if (!bypassEnvelope_ && !Active()) JumpToTargets();
}

void TrackStrip::SetModOffset(float offset01) {
    modOffset_ = offset01 < -1.0f ? -1.0f : (offset01 > 1.0f ? 1.0f : offset01);
}

// While silent, changes apply at once. Otherwise a track that was muted while silent
// would leak the start of its next note.
void TrackStrip::JumpToTargets() {
    cutoff_.Snap();
    reso_.Snap();
    muteGain_.Snap();
    gain_ = muteGain_.Step();
}

void TrackStrip::Process(float* left, float* right, size_t frames) {
    if (bypassFilter_) {  // such engines have their own envelope as well
        const float to = muteGain_.Step(), step = (to - gain_) / float(frames);
        cutoff_.Snap();
        reso_.Snap();
        for (size_t i = 0; i < frames; ++i) {
            gain_ += step;
            left[i] *= gain_;
            if (right) right[i] *= gain_;
        }
        return;
    }
    // The order matters: the SVF derives its damping limit from both values.
    const float reso = reso_.Step();
    filter_.SetRes(Resonance(reso));
    const float rawCutoff = cutoff_.Step() + modOffset_;
    float opened = rawCutoff;
    const float amount = envAmt_ + velAmt_ * velocity_;
    if (amount > 0.0f && filterEnv_ > 0.0f) {  // untouched while off, so that older songs sound as before
        opened += (amount > 1.0f ? 1.0f : amount) * filterEnv_;
        filterEnv_ *= std::exp(-6.9078f * float(frames) / (filterEnvSeconds_ * sampleRate_));
        if (filterEnv_ < kSilence) filterEnv_ = 0.0f;
    }
    const float effCutoff = opened < 0.0f ? 0.0f : (opened > 1.0f ? 1.0f : opened);
    const float hz = CutoffHz(effCutoff);
    filter_.SetFreq(hz);
    if (right) {
        filterRight_.SetRes(Resonance(reso));
        filterRight_.SetFreq(hz);
    }
    const float inputGain = 1.0f - 0.45f * reso;  // leaves room for the resonant peak

    const float targetGain = muteGain_.Step();
    const float gainStep = (targetGain - gain_) / float(frames);
    const float fall = released_ ? std::fmin(decayCoef_, releaseCoef_) : decayCoef_;

    for (size_t i = 0; i < frames; ++i) {
        float env = 1.0f;
        if (!bypassEnvelope_) {
            if (stage_ == Stage::Attack) {
                envelope_ += envelope_ < peak_ ? attackStep_ : -attackStep_;
                if (std::fabs(peak_ - envelope_) <= attackStep_) {
                    envelope_ = peak_;
                    stage_ = Stage::Decay;
                }
            } else if (stage_ == Stage::Decay) {
                envelope_ *= fall;
                if (envelope_ < kSilence) {
                    envelope_ = 0.0f;
                    stage_ = Stage::Idle;
                }
            }
            env = envelope_;
        }
        gain_ += gainStep;
        filter_.Process(left[i] * inputGain);
        left[i] = filter_.Low() * env * gain_;
        if (right) {
            filterRight_.Process(right[i] * inputGain);
            right[i] = filterRight_.Low() * env * gain_;
        }
    }
}

}  // namespace monad
