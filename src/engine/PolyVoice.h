// A polyphonic subtractive synth: two oscillators, a sub, noise, a four-pole filter for each voice, and one effect that
// makes it wide. What has no knob comes from the patch (Poly.h). It has its own filter and envelopes, so TrackStrip only
// mutes it.
#pragma once
#include "core/Config.h"
#include "engine/Poly.h"
#include "engine/Smoother.h"
#include "engine/VoiceEngine.h"

namespace monad {

class PolyVoice final : public VoiceEngine {
public:
    static constexpr int kVoices = 8;

    PolyVoice() : PolyVoice(DefaultPoly()) {}
    explicit PolyVoice(const EnginePatch& patch) : patch_(patch) {}

    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void SetPitchBend(float semitones) override { bend_ = semitones; }
    void SetModOffset(float offset01) override { modOffset_ = offset01; }
    void Process(float* out, size_t frames) override;
    bool IsStereo() const override { return true; }
    void ProcessStereo(float* left, float* right, size_t frames) override;
    void Panic() override;
    bool HasOwnEnvelope() const override { return true; }
    bool HasOwnFilter() const override { return true; }
    bool IsActive() const override { return tailBlocks_ > 0; }
    bool IsPolyphonic() const override { return mode_ == PolyMode::Poly; }

private:
    static constexpr int kSaws = 7;
    static constexpr int kTableSize = 256;
    static constexpr int kTableBands = 3;  // 16, 8 and 4 harmonics, for higher and higher notes
    static constexpr size_t kLine = 1024;
    static constexpr int kBands = 4;

    struct Voice {
        bool on = false, gate = false, rising = false, filterRising = false;
        bool letGo = false;  // in this control block. A mono engine may then be told which note is still held
        bool cut = false;    // has to be silent soon
        uint8_t key = 0;
        uint32_t started = 0;
        float velocity = 0.0f;
        float note = 60.0f, target = 60.0f;  // now, and where it glides to
        float phase[kSaws] = {}, phase2[kSaws] = {}, subPhase = 0.0f, pwmPhase = 0.0f;
        float held2 = 0.0f;  // the last sample of a synced oscillator, which the next one may still correct
        float env = 0.0f, filterEnv = 0.0f, pitchEnv = 0.0f, fade2 = 0.0f, click = 0.0f;
        float lfoPhase = 0.0f, lfoIn = 0.0f, lfoFrom = 0.0f, lfoTo = 0.0f;
        float drift = 0.0f, driftTo = 0.0f;
        float noise = 0.0f;
        float pole[4] = {}, g = 0.0f, scale = 1.0f;  // of the filter
        float left = 1.0f, right = 1.0f;
    };
    struct Svf {
        float a1 = 0, a2 = 0, a3 = 0, gain = 0, s1 = 0, s2 = 0;
    };

    float Unit(int field) const { return float(patch_.bytes[field]) * (1.0f / 255.0f); }
    float Middle(int field) const { return float(patch_.bytes[field]) - 128.0f; }
    float Chance();
    void BuildTables();
    void Start(Voice& v, uint8_t key, float note, float velocity, bool slide);
    Voice& FreeVoice(uint8_t key, float note);
    float Lfo(Voice& v, size_t frames);
    void Oscillate(PolyWave wave, float* phases, float inc, float width, float spread, const float* fm, float* out,
                   float* wraps, size_t frames);
    void Synced(PolyWave wave, Voice& v, float inc, float width, const float* wraps, float* out, size_t frames);
    float WaveAt(PolyWave wave, float phase, float inc, float width) const;
    void RenderVoice(Voice& v, float* left, float* right, size_t frames);
    void Vowel(float* left, float* right, size_t frames);
    void Effect(float* left, float* right, size_t frames);
    float Tap(float delay) const;

    EnginePatch patch_;
    PolyMode mode_ = PolyMode::Poly;
    PolyFilter filter_ = PolyFilter::Low24;
    Voice voices_[kVoices];
    float tables_[2][kTableBands][kTableSize + 1];
    Smoother blend_, spread_, cutoff_, reso_;
    float blendNow_ = 0.5f, spreadNow_ = 0.0f, cutoffNow_ = 1.0f, resoNow_ = 0.0f;
    float attack_ = 0.0f, release_ = 0.0f, decay_ = 0.5f, envAmount_ = 0.0f, envDecay_ = 0.35f, glide_ = 0.0f, vel_ = 0.0f;
    float bend_ = 0.0f, modOffset_ = 0.0f;
    uint32_t notes_ = 0, random_ = 0x6D2B79F5;
    int tailBlocks_ = 0;
    float lastNote_ = 60.0f;  // where a glide starts
    bool played_ = false;

    Svf body_[kBands];
    float vowelEnv_ = 0.0f;
    float line_[kLine];
    size_t write_ = 0;
    float effectPhase_ = 0.0f, effectPhase2_ = 0.0f;
    float allpass_[2][6] = {}, feedback_[2] = {};
    float high_[2] = {}, crushed_[2] = {}, crushAt_ = 0.0f;
};

}  // namespace monad
