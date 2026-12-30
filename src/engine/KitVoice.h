// A drum machine with 16 pads. Every pad has one of the models of KitCircuits with its own tuning, decay, tone, punch,
// level, place and drive, all from the patch. The knobs move the whole kit, and their middle leaves it as designed.
#pragma once
#include "engine/Kit.h"
#include "engine/VoiceEngine.h"
#include "engine/gpl/KitCircuits.h"

namespace monad {

class KitVoice final : public VoiceEngine {
public:
    KitVoice() : KitVoice(DefaultKit()) {}
    explicit KitVoice(const EnginePatch& kit) : kit_(kit) {}

    void Init(float sampleRate) override;
    void NoteOn(uint8_t note, float velocity) override;
    void NoteOff(uint8_t) override {}  // a drum rings as long as it does
    void SetParam(int slot, float value01) override;
    void Process(float* out, size_t frames) override;
    bool IsStereo() const override { return true; }
    void ProcessStereo(float* left, float* right, size_t frames) override;
    void Panic() override;
    bool HasOwnEnvelope() const override { return true; }
    bool IsActive() const override;
    bool IsPolyphonic() const override { return true; }

private:
    static constexpr int kMostAtOnce = 10;

    struct Pad {
        DrumHit hit;
        float left = 0.0f, right = 0.0f;
        uint32_t started = 0;
    };

    EnginePatch kit_;
    Pad pads_[kKitPads];
    float knobs_[4] = {0.5f, 0.5f, 0.5f, 0.5f};   // TUNE, DECAY, TONE, PUNCH
    float groups_[4] = {0.5f, 0.5f, 0.5f, 0.5f};  // levels
    uint32_t hits_ = 0, seed_ = 0x2F6E2B1;
};

}  // namespace monad
