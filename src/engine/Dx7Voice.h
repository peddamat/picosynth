// 8-voice polyphonic FM synthesizer engine wrapping Google's MSFA (DX7) in fixed storage.
// MSFA headers stay out of this header because synth.h defines global N, min, and max.
#pragma once
#include <cstddef>
#include <cstdint>

#include "engine/Dx7Bank.h"
#include "engine/VoiceEngine.h"

namespace monad {

constexpr int kDx7Voices = 8;

class Dx7Voice final : public VoiceEngine {
public:
    Dx7Voice() = default;  // the built-in electric piano
    explicit Dx7Voice(const Dx7Patch& patch) : custom_(true), patch_(patch) {}
    ~Dx7Voice() override;
    Dx7Voice(const Dx7Voice&) = delete;
    Dx7Voice& operator=(const Dx7Voice&) = delete;

    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t note) override;
    void SetParam(int slot, float value01) override;
    void SetPitchBend(float semitones) override;
    void Process(float* out, size_t frames) override;

    bool HasOwnEnvelope() const override { return true; }
    bool IsPolyphonic() const override { return true; }
    bool IsActive() const override;

private:
    struct Impl;

    void RebuildPatch();

    static constexpr size_t kImplSize = 12288;
    alignas(16) std::byte implStorage_[kImplSize] = {};
    Impl* impl_ = nullptr;
    bool custom_ = false;
    Dx7Patch patch_;

    float algo_ = 4.0f / 31.0f;
    float ratio_ = 0.50f;
    float index_ = 0.50f;
    float feedback_ = 6.0f / 7.0f;
    float decay_ = 0.55f;
    float pitchBend_ = 0.0f;
};

}  // namespace monad
