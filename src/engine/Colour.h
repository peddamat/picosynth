// What makes a finished voice wide or gives it a body: a mouth or an instrument's box, saturation, fewer bits, and one
// moving effect (chorus, ensemble, rotary speaker, phaser, flanger, pan). Used by POLY, and by DAISY VA and PLAITS when
// they have a patch.
#pragma once
#include <cstddef>
#include <cstdint>

#include "engine/Shapes.h"

namespace monad {

// Saved in patches by number: add at the end.
enum class PolyEffect : uint8_t { None, Chorus, Chorus2, Ensemble, Rotary, Phaser, Flanger, AutoPan, Count };
enum class PolyLfo : uint8_t { Sine, Triangle, Fall, Square, Steps, Wander, Count };

struct ColourSettings {
    PolyEffect effect = PolyEffect::None;
    float mix = 0.0f, rate = 0.0f;
    float vowel = 0.0f, vowelMix = 0.0f, vowelMove = 0.0f;  // place in the row of bodies, 0..1. Move: places
    float highPass = 0.0f, heat = 0.0f, crush = 0.0f;
};

class Colour {
public:
    void Init(const ColourSettings& settings);
    void NoteOn() { vowelEnv_ = 1.0f; }
    void SetMoveFall(float perBlock) { moveFall_ = perBlock; }  // how fast the vowel arrives
    void Process(float* left, float* right, size_t frames);

private:
    static constexpr size_t kLine = 1024;
    static constexpr int kBands = 4;
    struct Svf {
        float a1 = 0, a2 = 0, a3 = 0, gain = 0, s1 = 0, s2 = 0;
    };
    void Vowel(float* left, float* right, size_t frames);
    void Effect(float* left, float* right, size_t frames);
    float Tap(float delay) const;

    ColourSettings set_;
    Svf body_[kBands];
    float vowelEnv_ = 0.0f, moveFall_ = 1.0f;
    float line_[kLine] = {};
    size_t write_ = 0;
    float effectPhase_ = 0.0f, effectPhase2_ = 0.0f;
    float allpass_[2][6] = {}, feedback_[2] = {};
    float high_[2] = {}, crushed_[2] = {}, crushAt_ = 0.0f;
};

// A slow wave for one voice, stepped once per control block.
class VoiceLfo {
public:
    // rate, delay: 0..1. Rates from 0.05 to 20 Hz, delays up to 3 s.
    void Init(PolyLfo wave, float rate, float delay);
    void Start(shapes::Dice& dice);
    float Step(shapes::Dice& dice);  // -1..1

private:
    PolyLfo wave_ = PolyLfo::Sine;
    float step_ = 0.0f, inStep_ = 1.0f, phase_ = 0.0f, in_ = 0.0f, from_ = 0.0f, to_ = 0.0f;
};

}  // namespace monad
