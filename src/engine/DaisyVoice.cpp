#include "engine/DaisyVoice.h"

#include <cmath>

#include "core/Config.h"
#include "engine/Params.h"

namespace monad {

void DaisyVoice::Init(float sampleRate) {
    for (auto& o : osc_) {
        o.Init(sampleRate);
        o.SetSync(false);
    }
    sub_.Init(sampleRate);
    sub_.SetWaveform(daisysp::Oscillator::WAVE_SIN);
    sub_.SetAmp(1.0f);
    folder_.Init();
    dcBlock_.Init(sampleRate);
    shape_.Reset(0.33f);
    detune_.Reset(0.0f);
    fold_.Reset(0.0f);
    subLevel_.Reset(0.0f);
    note_ = gliding_ = 45.0f;
    pitchBend_ = 0.0f;
    noteHz_ = 110.0f;
    glide_ = 0.0f;
    played_ = false;
}

void DaisyVoice::UpdatePitch() { noteHz_ = 440.0f * std::exp2((gliding_ + pitchBend_ - 69.0f) / 12.0f); }

void DaisyVoice::NoteOn(uint8_t note, float) {
    note_ = float(note);
    if (!played_ || GlideSeconds(glide_) <= 0.0f) gliding_ = note_;
    played_ = true;
    UpdatePitch();
}

void DaisyVoice::SetPitchBend(float semitones) {
    pitchBend_ = semitones;
    UpdatePitch();
}

// The envelope in TrackStrip ends the note. The oscillators run freely.
void DaisyVoice::NoteOff(uint8_t) {}

void DaisyVoice::SetParam(int slot, float v) {
    switch (slot) {
        case kShape: shape_.Set(v); break;
        case kDetune: detune_.Set(v); break;
        case kFold: fold_.Set(v); break;
        case kSub: subLevel_.Set(v); break;
        case kGlide: glide_ = v; break;
        default: break;
    }
}

void DaisyVoice::Process(float* out, size_t frames) {
    if (gliding_ != note_) {
        const float seconds = GlideSeconds(glide_);
        // A third of the time as time constant: 95 % of the way is done when GLIDE says.
        const float part = seconds > 0.0f ? 1.0f - std::exp(-3.0f * float(frames) / (seconds * float(kSampleRate))) : 1.0f;
        gliding_ += (note_ - gliding_) * part;
        if (std::fabs(note_ - gliding_) < 0.01f) gliding_ = note_;
        UpdatePitch();
    }
    // SHAPE sweeps triangle -> saw -> square -> narrow pulse without a jump.
    const float shape = shape_.Step();
    const float waveshape = std::fmin(shape * 1.5f, 1.0f);
    const float pulse = shape > 2.0f / 3.0f ? 0.5f + (shape - 2.0f / 3.0f) * 1.2f : 0.5f;

    const float spread = std::exp2(DetuneCents(detune_.Step()) / 2400.0f);
    const float hz[2] = {noteHz_ * spread, noteHz_ / spread};
    for (int i = 0; i < 2; ++i) {
        // In DaisySP's class the "sync" frequency is the audible one.
        osc_[i].SetSyncFreq(hz[i]);
        osc_[i].SetWaveshape(waveshape);
        osc_[i].SetPW(pulse);
    }
    sub_.SetFreq(noteHz_ * 0.5f);

    const float fold = fold_.Step();
    const float foldGain = 1.0f + 5.0f * fold * fold;
    const float subGain = subLevel_.Step();
    const float foldStep = (foldGain - foldGain_) / float(frames);
    const float subStep = (subGain - subGain_) / float(frames);

    for (size_t i = 0; i < frames; ++i) {
        foldGain_ += foldStep;
        subGain_ += subStep;
        folder_.SetGain(foldGain_);
        const float pair = 0.45f * (osc_[0].Process() + osc_[1].Process());
        const float tone = folder_.Process(pair) + subGain_ * sub_.Process();
        out[i] = 0.5f * dcBlock_.Process(tone);
    }
}

}  // namespace monad
