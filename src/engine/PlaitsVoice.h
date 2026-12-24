// Mutable Instruments Plaits (all 24 models) wrapped as a VoiceEngine.
// Uses Plaits' own internal decay envelope and low-pass gate (TrackStrip's amp envelope is
// bypassed while keeping TrackStrip's SVF filter, mute, and FX send).
#pragma once
#include <cstddef>
#include <cstdint>

#include "core/Config.h"
#include "engine/VoiceEngine.h"
#include "plaits/dsp/voice.h"

namespace monad {

class PlaitsVoice final : public VoiceEngine {
public:
    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void SetPitchBend(float semitones) override;
    void Process(float* out, size_t frames) override;

    bool HasOwnEnvelope() const override { return true; }
    bool IsActive() const override { return active_; }

private:
    alignas(16) char memory_[16384] = {};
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
