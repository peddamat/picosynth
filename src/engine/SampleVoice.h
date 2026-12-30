// Plays a WAV sample: up to 4 notes, mono or stereo, whole or cut into 2 to 16 slices.
//
// One slice:   notes play the sample chromatically around note 48 and stop on release.
// More slices: each note plays one slice at the original pitch, and always to its end. The 16 pads
//              at the default octave start at note 36, so pad 1 is slice 1.
#pragma once
#include <cstddef>
#include <cstdint>
#include <utility>

#include "engine/Sample.h"
#include "engine/VoiceEngine.h"

namespace monad {

constexpr int kSampleVoices = 4;
constexpr int kSampleRootNote = 48;  // also the sequencer's default note
constexpr int kFirstSliceNote = 36;
inline int SliceOfNote(int note, int slices) { return ((note - kFirstSliceNote) % slices + slices) % slices; }

class SampleVoice final : public VoiceEngine {
public:
    explicit SampleVoice(SamplePtr sample = nullptr) : sample_(std::move(sample)) {}

    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void SetPitchBend(float semitones) override { bend_ = semitones; }
    void Panic() override;

    void Process(float* out, size_t frames) override;
    void ProcessStereo(float* left, float* right, size_t frames) override;
    bool IsStereo() const override { return sample_ && sample_->channels == 2; }

    bool HasOwnEnvelope() const override { return true; }
    bool IsPolyphonic() const override { return true; }
    bool IsActive() const override;

private:
    struct Voice {
        bool active = false;
        bool held = false;
        bool oneShot = false;
        uint8_t note = 0;
        uint32_t age = 0;
        uint32_t end = 0;
        uint64_t phase = 0;       // 32.32 fixed point frames
        float ratio = 1.0f;       // speed without the PITCH knob and bend
        float semitones = 0.0f;   // PITCH knob and bend, smoothed
        float knob = 0.0f;        // PITCH knob when the note started
        float gain = 0.0f;
        float envelope = 1.0f;
        int attack = 0;           // samples left of the fade-in
        int fade = -1;            // samples left of the fade-out, -1 = not fading
    };

    template <bool Stereo>
    void RenderVoice(Voice& v, float* left, float* right, size_t frames);
    static void StartFade(Voice& v);
    Voice& FreeVoice();

    // Stolen notes fade out in the spare half while the new note already plays.
    static constexpr int kSlots = kSampleVoices * 2;

    SamplePtr sample_;
    Voice voices_[kSlots];
    uint32_t ageCounter_ = 0;
    float sampleRate_ = 48000.0f;
    float start_ = 0.0f, end_ = 1.0f;
    int slices_ = 1;
    float pitch_ = 0.0f, bend_ = 0.0f;
    float decayCoef_ = 1.0f, releaseCoef_ = 1.0f;
};

}  // namespace monad
