// Mutable Instruments Plaits (all 24 models) wrapped as a VoiceEngine.
// Uses Plaits' own internal decay envelope and low-pass gate (TrackStrip's amp envelope is
// bypassed while keeping TrackStrip's SVF filter, mute, and FX send). With a patch, ToneStage does envelope and filter.
#pragma once
#include <cstddef>
#include <cstdint>

#include "core/Config.h"
#include "engine/Tone.h"
#include "engine/VoiceEngine.h"
#include "plaits/dsp/voice.h"

namespace monad {

class PlaitsVoice final : public VoiceEngine {
public:
    PlaitsVoice() = default;
    explicit PlaitsVoice(const EnginePatch& patch) : tonePatch_(patch), patched_(true) {}

    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void SetPitchBend(float semitones) override;
    void SetModOffset(float offset01) override { tone_.SetModOffset(offset01); }
    void Process(float* out, size_t frames) override;
    bool IsStereo() const override { return patched_; }
    void ProcessStereo(float* left, float* right, size_t frames) override;
    void Panic() override { tone_.Panic(); }
    bool HasOwnFilter() const override { return patched_; }
    bool WantsFilterEnvelope() const override { return !patched_; }

    bool HasOwnEnvelope() const override { return true; }
    bool IsActive() const override { return active_; }

private:
    void Render(size_t frames, bool hold);
    float Glided();

    alignas(16) char memory_[16384] = {};
    EnginePatch tonePatch_;
    bool patched_ = false;
    ToneStage tone_;
    float knobs_[3] = {0.35f, 0.5f, 0.35f};  // HARMONICS TIMBRE MORPH as set
    float glide_ = 0.0f, gliding_ = 45.0f;
    bool played_ = false;
    plaits::Voice voice_;
    plaits::Patch patch_ = {};
    plaits::Modulations mod_ = {};
    plaits::Voice::Frame frames_[kControlFrames] = {};

    float decay_ = 0.55f;
    float velocity_ = 0.8f;
    float pitchBend_ = 0.0f;
    uint8_t lastNote_ = 45;
    bool held_ = false;
    bool released_ = false;
    bool active_ = false;
    bool retriggerDip_ = false;
    bool lastTriggerHigh_ = false;
    int triggerPulse_ = 0;
    int minActiveBlocks_ = 0;
    int silentBlocks_ = 0;
};

}  // namespace monad
