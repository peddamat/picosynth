// The DAISY VA engine: two detuned DaisySP oscillators plus a sub, into a wavefolder.
// Monophonic, last note wins. Filter and envelope are in TrackStrip.
#pragma once
#include "Effects/wavefolder.h"
#include "Synthesis/oscillator.h"
#include "Synthesis/variableshapeosc.h"
#include "Utility/dcblock.h"
#include "engine/Smoother.h"
#include "engine/VoiceEngine.h"

namespace monad {

class DaisyVoice final : public VoiceEngine {
public:
    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void SetPitchBend(float semitones) override;
    void Process(float* out, size_t frames) override;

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
    float glide_ = 0.0f;       // knob
    float gliding_ = 45.0f;    // the note that sounds now, on its way to note_
    bool played_ = false;      // the first note does not slide from nowhere
};

}  // namespace monad
