// The patch of DAISY VA and PLAITS, and what comes after their oscillators when they have one: envelope, filter, LFO and
// effect. Without a patch they play as they always did, and TrackStrip does the envelope and the filter.
#pragma once
#include <cstddef>
#include <cstdint>

#include "engine/Colour.h"
#include "engine/EnginePatch.h"
#include "engine/Smoother.h"

namespace monad {

// Bytes of the patch. "middle" means that 128 is none, otherwise 0 is. Projects hold them by number: add at the end.
enum ToneField : uint8_t {
    kToneAttack,
    kToneSustain,        // where DECAY ends
    kToneRelease,
    kToneVelAmp,         // how much quieter soft notes are
    kToneFilter,         // ToneFilter
    kToneDrive,
    kToneKeyTrack,
    kToneFilterAttack,
    kToneFilterSustain,
    kTonePitch,          // the pitch envelope starts this far away: half semitones, middle
    kTonePitchDecay,
    kToneTranspose,      // semitones, middle
    kToneLfoWave,        // PolyLfo
    kToneLfoRate,
    kToneLfoDelay,
    kToneLfoPitch,
    kToneLfoCutoff,
    kToneLfoAmp,
    kToneLfo1,           // moves knob 1, 2 and 3: HARMONICS TIMBRE MORPH, or SHAPE DETUNE FOLD. Middle
    kToneLfo2,
    kToneLfo3,
    kToneEnv1,           // the same knobs start this far away and arrive while MOD DECAY lasts. Middle
    kToneEnv2,
    kToneEnv3,
    kToneModDecay,
    kToneEffect,         // PolyEffect
    kToneEffectMix,
    kToneEffectRate,
    kToneVowel,
    kToneVowelMix,
    kToneVowelMove,      // middle
    kToneHighPass,
    kToneHeat,
    kToneCrush,
    kToneAux,            // PLAITS: from its first output to its second
    kToneWide,           // PLAITS: the first output to the left, the second to the right
    kToneStruck,         // PLAITS: 1 = its own envelope shapes the note as well, for plucks
    kToneInterval,       // DAISY VA, of the second oscillator: semitones, middle
    kToneRing,           // DAISY VA: one oscillator times the other
    kToneNoise,          // DAISY VA
    kToneNoiseTone,
    kNumToneFields
};
enum class ToneFilter : uint8_t { Low12, Low24, Band, High, Notch, Off, Count };

void LimitTone(EnginePatch& patch);
EnginePatch DefaultTone(EngineId engine);

class ToneStage {
public:
    void Init(const EnginePatch& patch);
    void SetParam(int slot, float value01);  // the slots from kCutoff on
    void SetModOffset(float offset01) { modOffset_ = offset01; }
    void NoteOn(float velocity);
    void NoteOff() { gate_ = false; }
    void Panic() { gate_ = false, cut_ = true; }

    // Once per control block, before the oscillators run.
    void Step();
    float Pitch() const { return pitch_; }              // semitones to add to the note
    float Knob(int n) const { return knob_[n]; }        // what to add to knob 1, 2 and 3 (n = 0..2)

    // In place. Without stereo only left holds sound, and both are written.
    void Process(float* left, float* right, bool stereo, float note, size_t frames);
    bool Active() const { return tailBlocks_ > 0; }
    bool Gate() const { return gate_; }
    float Unit(int field) const { return float(patch_.bytes[field]) * (1.0f / 255.0f); }
    float Middle(int field) const { return float(patch_.bytes[field]) - 128.0f; }

private:
    struct Svf {
        float s1 = 0.0f, s2 = 0.0f;
    };
    void SetRates();

    EnginePatch patch_;
    shapes::Dice dice_;
    VoiceLfo lfo_;
    Colour colour_;
    Smoother cutoff_, reso_;
    Svf svf_[2][2];
    float g_ = 0.0f;
    float decay_ = 0.5f, envAmount_ = 0.0f, envDecay_ = 0.35f, vel_ = 0.0f;
    float rise_ = 1.0f, fall_ = 1.0f, releaseFall_ = 0.0f, filterRise_ = 1.0f, filterFall_ = 1.0f, pitchFall_ = 1.0f, modFall_ = 1.0f;
    float modOffset_ = 0.0f, velocity_ = 1.0f;
    float env_ = 0.0f, filterEnv_ = 0.0f, pitchEnv_ = 0.0f, modEnv_ = 0.0f, lfoNow_ = 0.0f, gain_ = 0.0f;
    float pitch_ = 0.0f, knob_[3] = {};
    bool gate_ = false, rising_ = false, filterRising_ = false, cut_ = false;
    int tailBlocks_ = 0;
};

}  // namespace monad
