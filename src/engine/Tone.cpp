#include "engine/Tone.h"

#include <algorithm>
#include <cmath>

#include "engine/Poly.h"

namespace monad {

using namespace shapes;

namespace {
constexpr float kSilence = 0.0001f;
constexpr int kTailBlocks = 600;  // 200 ms for what is still in the effect
}  // namespace

void LimitTone(EnginePatch& patch) {
    uint8_t* const b = patch.bytes;
    if (b[kToneFilter] >= int(ToneFilter::Count)) b[kToneFilter] = 0;
    if (b[kToneLfoWave] >= int(PolyLfo::Count)) b[kToneLfoWave] = 0;
    if (b[kToneEffect] >= int(PolyEffect::Count)) b[kToneEffect] = 0;
    b[kToneStruck] = b[kToneStruck] ? 1 : 0;
}

EnginePatch DefaultTone(EngineId engine) {
    EnginePatch p;
    p.engine = engine;
    for (int field : {kTonePitch, kToneTranspose, kToneLfo1, kToneLfo2, kToneLfo3, kToneEnv1, kToneEnv2, kToneEnv3,
                      kToneVowelMove, kToneInterval})
        p.bytes[field] = 128;
    p.bytes[kToneRelease] = 80;
    p.bytes[kToneVelAmp] = 200;
    p.bytes[kToneNoiseTone] = 200;
    return p;
}

void ToneStage::Init(const EnginePatch& patch) {
    patch_ = patch;
    LimitTone(patch_);
    dice_ = Dice();
    lfo_.Init(PolyLfo(patch_.bytes[kToneLfoWave]), Unit(kToneLfoRate), Unit(kToneLfoDelay));
    ColourSettings colour;
    colour.effect = PolyEffect(patch_.bytes[kToneEffect]);
    colour.mix = Unit(kToneEffectMix);
    colour.rate = Unit(kToneEffectRate);
    colour.vowel = Unit(kToneVowel);
    colour.vowelMix = Unit(kToneVowelMix);
    colour.vowelMove = Middle(kToneVowelMove) * (1.0f / 32.0f);
    colour.highPass = Unit(kToneHighPass);
    colour.heat = Unit(kToneHeat);
    colour.crush = Unit(kToneCrush);
    colour_.Init(colour);
    cutoff_.Reset(0.7f);
    reso_.Reset(0.1f);
    for (auto& side : svf_)
        for (Svf& f : side) f = {};
    g_ = env_ = filterEnv_ = pitchEnv_ = modEnv_ = lfoNow_ = gain_ = pitch_ = modOffset_ = 0.0f;
    for (float& k : knob_) k = 0.0f;
    gate_ = rising_ = filterRising_ = cut_ = false;
    tailBlocks_ = 0;
    SetRates();
}

void ToneStage::SetRates() {
    constexpr size_t n = kControlFrames;
    constexpr float seconds = float(n) / kRate;
    rise_ = seconds / PolyAttackSeconds(Unit(kToneAttack));
    fall_ = FallTo60(DecaySeconds(decay_), n);
    releaseFall_ = FallTo60(PolyReleaseSeconds(Unit(kToneRelease)), n);
    filterRise_ = patch_.bytes[kToneFilterAttack] ? seconds / PolyAttackSeconds(Unit(kToneFilterAttack)) : 1.0f;
    filterFall_ = FallTo60(DecaySeconds(envDecay_), n);
    pitchFall_ = FallTo60(0.005f * std::pow(400.0f, Unit(kTonePitchDecay)), n);
    modFall_ = FallTo60(PolyDecaySeconds(Unit(kToneModDecay)), n);
    colour_.SetMoveFall(modFall_);
}

void ToneStage::SetParam(int slot, float v) {
    switch (slot) {
        case kCutoff: cutoff_.Set(v); break;
        case kReso: reso_.Set(v); break;
        case kDecay: decay_ = v; SetRates(); break;
        case kEnvAmt: envAmount_ = v; break;
        case kEnvDecay: envDecay_ = v; SetRates(); break;
        case kVel: vel_ = v; break;
        default: break;
    }
    if (!Active()) cutoff_.Snap(), reso_.Snap();
}

void ToneStage::NoteOn(float velocity) {
    if (!Active()) g_ = 0.0f;
    velocity_ = velocity;
    gate_ = rising_ = filterRising_ = true;
    cut_ = false;
    pitchEnv_ = modEnv_ = 1.0f;
    lfo_.Start(dice_);
    colour_.NoteOn();
    tailBlocks_ = kTailBlocks;
}

void ToneStage::Step() {
    lfoNow_ = lfo_.Step(dice_);
    pitchEnv_ *= pitchFall_;
    modEnv_ *= modFall_;
    const float wobble = Unit(kToneLfoPitch);
    pitch_ = Middle(kToneTranspose) + 0.5f * Middle(kTonePitch) * pitchEnv_ + 12.0f * wobble * wobble * wobble * lfoNow_;
    for (int n = 0; n < 3; ++n)
        knob_[n] = (Middle(kToneLfo1 + n) * lfoNow_ + Middle(kToneEnv1 + n) * modEnv_) * (1.0f / 127.0f);
}

void ToneStage::Process(float* left, float* right, bool stereo, float note, size_t frames) {
    // Envelopes
    const float sustain = DecayHolds(decay_) || patch_.bytes[kToneStruck] ? 1.0f : Unit(kToneSustain);
    if (!gate_) {
        rising_ = filterRising_ = false;
        env_ *= cut_ ? FallTo60(0.02f, frames) : releaseFall_;
    } else if (rising_) {
        env_ += rise_;
        if (env_ >= 1.0f) env_ = 1.0f, rising_ = false;
    } else {
        env_ = sustain + (env_ - sustain) * fall_;
    }
    if (filterRising_) {
        filterEnv_ += filterRise_;
        if (filterEnv_ >= 1.0f) filterEnv_ = 1.0f, filterRising_ = false;
    } else {
        const float rest = gate_ ? Unit(kToneFilterSustain) : 0.0f;
        filterEnv_ = rest + (filterEnv_ - rest) * filterFall_;
    }
    if (env_ < kSilence && !rising_) {
        env_ = 0.0f;
        if (!gate_ || sustain == 0.0f) {
            gate_ = false;
            if (tailBlocks_ > 0) --tailBlocks_;
        }
    } else {
        tailBlocks_ = kTailBlocks;
    }

    // Filter: one or two state variable filters in a row
    const float drive = 1.0f + 12.0f * Unit(kToneDrive) * Unit(kToneDrive);
    const float back = drive > 1.0f ? 0.4f / Clip(0.4f * drive) * std::pow(drive, -0.1f) : 1.0f;
    float open = cutoff_.Step() + modOffset_ + (envAmount_ + vel_ * velocity_) * filterEnv_;
    open += Unit(kToneKeyTrack) * (note - 60.0f) * (1.0f / 96.7f) + 0.5f * Unit(kToneLfoCutoff) * lfoNow_;
    const float hz = std::min(18000.0f, CutoffHz(Clamp01(open)));
    const float g = std::tan(kPi * hz / kRate), reso = reso_.Step();
    const float k = 2.0f - 1.93f * reso, tame = 1.0f - 0.45f * reso;
    if (g_ == 0.0f) g_ = g;
    const float gStep = (g - g_) / float(frames);
    const ToneFilter kind = ToneFilter(patch_.bytes[kToneFilter]);
    const float low = kind == ToneFilter::Low12 || kind == ToneFilter::Low24 || kind == ToneFilter::Notch ? 1.0f : 0.0f;
    const float band = kind == ToneFilter::Band ? k : 0.0f, high = kind == ToneFilter::High || kind == ToneFilter::Notch ? 1.0f : 0.0f;
    const float soft = 1.0f - Unit(kToneVelAmp) * (1.0f - velocity_);
    const float gain = env_ * soft * (1.0f - Unit(kToneLfoAmp) * (0.5f + 0.5f * lfoNow_));
    const float gainStep = (gain - gain_) / float(frames);
    float* const sides[2] = {left, right};
    for (int c = 0; c < (stereo ? 2 : 1); ++c) {
        float* const x = sides[c];
        if (drive > 1.0f)
            for (size_t i = 0; i < frames; ++i) x[i] = Clip(x[i] * drive) * back;
        const int poles = kind == ToneFilter::Off ? 0 : kind == ToneFilter::Low24 ? 2 : 1;
        for (int p = 0; p < poles; ++p) {
            Svf& f = svf_[c][p];
            const float damp = p == 0 ? k : 1.6f;  // only the first one rings
            const float in = p == 0 ? tame : 1.0f;
            float now = g_, s1 = f.s1, s2 = f.s2;
            for (size_t i = 0; i < frames; ++i) {
                now += gStep;
                const float h = (x[i] * in - (damp + now) * s1 - s2) / (1.0f + now * (now + damp));
                const float b = now * h + s1, l = now * b + s2;
                s1 = now * h + b;
                s2 = now * b + l;
                x[i] = low * l + band * b + high * h;
            }
            f.s1 = s1, f.s2 = s2;
        }
        float level = gain_;
        for (size_t i = 0; i < frames; ++i) {
            level += gainStep;
            x[i] *= level;
        }
    }
    g_ = g;
    gain_ = gain;
    if (!stereo)
        for (size_t i = 0; i < frames; ++i) right[i] = left[i];
    colour_.Process(left, right, frames);
}

}  // namespace monad
