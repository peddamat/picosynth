// SoundFont 2 files (.sf2), played by TinySoundFont. Its samples stay 16-bit in RAM (see cmake/deps.cmake).
#pragma once
#include <istream>
#include <memory>
#include <string>
#include <utility>

#include "engine/Params.h"
#include "engine/Sample.h"
#include "engine/VoiceEngine.h"

struct tsf;

namespace monad {

// One font in RAM. Never changes after loading, so any number of tracks can play it without locks.
struct SoundFont {
    SoundFont() = default;
    ~SoundFont();
    SoundFont(const SoundFont&) = delete;
    SoundFont& operator=(const SoundFont&) = delete;

    std::string name;
    size_t bytes = 0;
    FontPresets presets;
    tsf* synth = nullptr;  // presets and samples only, no voices
    std::shared_ptr<void> reservation;
};
using SoundFontPtr = std::shared_ptr<const SoundFont>;

// Never call this from the audio thread. The stream must be seekable. TinySoundFont trusts the tables
// in a file, so everything it uses as an index is checked first.
SoundFontPtr ReadSoundFont(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error);

constexpr int kFontNotes = 4;    // per track
constexpr int kFontVoices = 16;  // one note takes a voice per layer, and stereo sounds have at least two

class SoundFontVoice final : public VoiceEngine {
public:
    explicit SoundFontVoice(SoundFontPtr font = nullptr) : font_(std::move(font)) {}
    ~SoundFontVoice() override;
    SoundFontVoice(const SoundFontVoice&) = delete;
    SoundFontVoice& operator=(const SoundFontVoice&) = delete;

    void Init(float sampleRate) override;  // allocates the voices
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void SetPitchBend(float semitones) override { bend_ = semitones; }
    void Panic() override;

    void Process(float* out, size_t frames) override;
    void ProcessStereo(float* left, float* right, size_t frames) override;
    bool IsStereo() const override { return true; }

    bool HasOwnEnvelope() const override { return true; }
    bool IsPolyphonic() const override { return true; }
    bool IsActive() const override;

private:
    void MakeRoom();

    SoundFontPtr font_;
    tsf* synth_ = nullptr;  // the font's presets and samples with this track's voices
    float bank_ = 0.0f, preset_ = 0.0f;
    float detune_ = 0.0f, bend_ = 0.0f;  // semitones
    float pitch_ = 0.0f;                 // both together, smoothed
    float width_ = 1.0f;
    float decayDb_ = 0.0f;  // per sample, on top of the font's own envelope
};

}  // namespace monad
