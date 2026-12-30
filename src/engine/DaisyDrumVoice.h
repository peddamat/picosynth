// Three-voice analog drum kit: 808 kick and closed/open hi-hat from Plaits, snare from DaisySP.
// Selected by MIDI pitch class so one track plays a full kit while keeping all four
// sound-shaping knobs (TUNE, DECAY, PUNCH, NOISE). Idle sub-voices are skipped to save CPU.
#pragma once
#include <cstddef>
#include <cstdint>

#include "Drums/analogsnaredrum.h"
#include "Utility/dcblock.h"
#include "engine/VoiceEngine.h"
#include "plaits/dsp/drums/analog_bass_drum.h"
#include "plaits/dsp/drums/hi_hat.h"

namespace monad {

class DaisyDrumVoice final : public VoiceEngine {
public:
    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void Process(float* out, size_t frames) override;
    void Panic() override;
    bool HasOwnEnvelope() const override { return true; }
    bool PlaysChords() const override { return true; }
    bool IsActive() const override { return kick_.active || snare_.active || hat_.active; }

private:
    struct SubState {
        bool active = false;
        bool trig = false;
        float env = 0.0f;
        float envCoef = 1.0f;
        int minBlocks = 0;
        int silentBlocks = 0;
    };

    void ApplyParams();

    // DaisySP's ports of the kick and the hat have values scaled wrongly, see DECISIONS.md.
    plaits::AnalogBassDrum kickVoice_;
    daisysp::AnalogSnareDrum snareVoice_;
    daisysp::DcBlock snareDc_;
    plaits::HiHat<plaits::SquareNoise, plaits::SwingVCA, true, false> hatVoice_;

    SubState kick_{};
    SubState snare_{};
    SubState hat_{};

    float sampleRate_ = 48000.0f;
    float kickF0_ = 0.0f;  // cycles per sample
    float kickAccent_ = 0.0f;
    float hatF0_ = 0.0f;
    float hatAccent_ = 0.0f;
    float tune_ = 0.50f;
    float decay_ = 0.45f;
    float punch_ = 0.60f;
    float noise_ = 0.55f;
    float kickToneOffset_ = 0.0f;
    float snareToneOffset_ = 0.0f;
    bool hatOpen_ = false;
};

}  // namespace monad
