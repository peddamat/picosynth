// What every track has after its engine: SVF low-pass filter with an envelope of its own, decay envelope, mute,
// FX send level.
#pragma once
#include <cstddef>

#include "Filters/svf.h"
#include "engine/Smoother.h"

namespace monad {

class TrackStrip {
public:
    void Init(float sampleRate);
    void Reset();  // silences envelope and clears filter state (used after an engine swap fade-out)
    void SetBypassEnvelope(bool bypass) { bypassEnvelope_ = bypass; }
    void SetBypassFilter(bool bypass) { bypassFilter_ = bypass; }
    void SetFilterEnvelope(bool on) { filterEnvelope_ = on; }
    void SnapTargets() { JumpToTargets(); }
    void NoteOn(float velocity);
    void NoteOff();
    void SetParam(int slot, float value01);  // slots kCutoff and up
    void SetMuted(bool muted);
    bool Muted() const { return muteGain_.Target() == 0.0f; }
    void SetModOffset(float offset01);  // Smart Strip cutoff offset, clamped to [-1, 1]
    void Process(float* buffer, size_t frames) { Process(buffer, nullptr, frames); }  // in place
    void Process(float* left, float* right, size_t frames);  // right is null on mono tracks

    bool Active() const { return !bypassEnvelope_ && stage_ != Stage::Idle; }
    float FxSend() const { return fxSend_; }  // SEND A in the mixer

private:
    void JumpToTargets();

    enum class Stage { Idle, Attack, Decay };
    daisysp::Svf filter_, filterRight_;
    Smoother cutoff_, reso_, muteGain_;
    Stage stage_ = Stage::Idle;
    bool bypassEnvelope_ = false, bypassFilter_ = false, filterEnvelope_ = true;
    float sampleRate_ = 48000.0f;
    float envelope_ = 0.0f, peak_ = 0.0f, attackStep_ = 0.0f;
    float decayCoef_ = 0.0f, releaseCoef_ = 0.0f;
    bool released_ = false;
    float gain_ = 1.0f;
    float modOffset_ = 0.0f;
    float fxSend_ = 0.0f;
    // The filter envelope. It opens the cutoff by envAmt_ and, by velocity, by up to velAmt_ more.
    float envAmt_ = 0.0f, velAmt_ = 0.0f, velocity_ = 0.0f;
    float filterEnv_ = 0.0f, filterEnvSeconds_ = 0.6f;
};

}  // namespace monad
