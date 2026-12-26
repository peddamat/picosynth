// The DAISY VA engine: two detuned DaisySP oscillators plus a sub, into a wavefolder.
// Monophonic, last note wins. Filter and envelope are in TrackStrip, or in ToneStage when it has a patch.
#pragma once
#include "Effects/wavefolder.h"
#include "Synthesis/oscillator.h"
#include "Synthesis/variableshapeosc.h"
#include "Utility/dcblock.h"
#include "engine/Smoother.h"
#include "engine/Tone.h"
#include "engine/VoiceEngine.h"

namespace monad {

class DaisyVoice final : public VoiceEngine {
public:
    DaisyVoice() = default;
    explicit DaisyVoice(const EnginePatch& patch) : patch_(patch), patched_(true) {}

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
    bool HasOwnEnvelope() const override { return patched_; }
    bool HasOwnFilter() const override { return patched_; }
    bool IsActive() const override { return tone_.Active(); }

private:
    daisysp::VariableShapeOscillator osc_[2];
    daisysp::Oscillator sub_;
    daisysp::Wavefolder folder_;
    daisysp::DcBlock dcBlock_;
    Smoother shape_, detune_, fold_, subLevel_;
    float foldGain_ = 1.0f, subGain_ = 0.0f;
    float note_ = 45.0f;
    float pitchBend_ = 0.0f;
    float noteHz_ = 110.0f;
    void UpdatePitch();
    EnginePatch patch_;
    bool patched_ = false;
    ToneStage tone_;
    shapes::Dice dice_;
    float noise_ = 0.0f;
    float glide_ = 0.0f;       // knob
    float gliding_ = 45.0f;    // the note that sounds now, on its way to note_
    bool played_ = false;      // the first note does not slide from nowhere
};

}  // namespace monad
