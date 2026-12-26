#include "engine/Colour.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace monad {

using namespace shapes;

namespace {
// Three or four resonances that make a mouth or the body of an instrument: Hz, sharpness, level.
struct Body {
    float hz[4], q[4], level[4];
};
constexpr Body kBodies[] = {
    {{700, 1150, 2700, 3400}, {7, 9, 12, 12}, {1.0f, 0.65f, 0.28f, 0.16f}},   // ah
    {{420, 1750, 2500, 3400}, {6, 11, 13, 12}, {1.0f, 0.42f, 0.32f, 0.15f}},  // eh
    {{290, 2150, 2950, 3600}, {5, 13, 14, 12}, {1.0f, 0.32f, 0.26f, 0.12f}},  // ee
    {{430, 820, 2650, 3300}, {6, 8, 12, 12}, {1.0f, 0.55f, 0.13f, 0.07f}},    // oh
    {{330, 700, 2400, 3300}, {5, 7, 11, 12}, {1.0f, 0.30f, 0.06f, 0.04f}},    // oo
    {{285, 520, 1150, 2900}, {4, 4, 2.2f, 1.8f}, {0.75f, 0.8f, 0.7f, 0.75f}}, // violin
    {{110, 230, 420, 1700}, {4, 4, 3, 1.4f}, {0.8f, 0.9f, 0.7f, 0.5f}},       // cello
    {{480, 1250, 1900, 2600}, {2.2f, 2, 2, 2}, {0.8f, 1.0f, 0.5f, 0.3f}},     // brass
    {{1050, 1700, 2600, 900}, {2.5f, 2, 2, 2}, {1.0f, 0.8f, 0.5f, 0.6f}},     // small speaker
};
constexpr int kNumBodies = int(sizeof kBodies / sizeof kBodies[0]);
}  // namespace

void VoiceLfo::Init(PolyLfo wave, float rate, float delay) {
    constexpr float seconds = float(kControlFrames) / kRate;
    wave_ = wave;
    step_ = 0.05f * std::pow(400.0f, rate) * seconds;
    inStep_ = delay <= 0.0f ? 1.0f : seconds / (0.05f + 3.0f * delay);
}

void VoiceLfo::Start(Dice& dice) {
    const bool inTime = wave_ == PolyLfo::Fall || wave_ == PolyLfo::Square || wave_ == PolyLfo::Steps;
    phase_ = inTime ? 0.0f : 0.5f + 0.5f * dice.Next();
    in_ = inStep_ >= 1.0f ? 1.0f : 0.0f;
    from_ = dice.Next();
    to_ = dice.Next();
}

float VoiceLfo::Step(Dice& dice) {
    phase_ += step_;
    if (phase_ >= 1.0f) {
        phase_ -= 1.0f;
        from_ = to_;
        to_ = dice.Next();
    }
    in_ = std::min(1.0f, in_ + inStep_);
    const float in = in_ * in_, p = phase_;
    switch (wave_) {
        case PolyLfo::Triangle: return in * (p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p);
        case PolyLfo::Fall: return in * (1.0f - 2.0f * p);
        case PolyLfo::Square: return in * (p < 0.5f ? 1.0f : -1.0f);
        case PolyLfo::Steps: return in * from_;
        case PolyLfo::Wander: return in * (from_ + (to_ - from_) * p * p * (3.0f - 2.0f * p));
        default: return in * Sine(p);
    }
}

void Colour::Init(const ColourSettings& settings) {
    set_ = settings;
    for (Svf& f : body_) f = {};
    std::memset(line_, 0, sizeof line_);
    std::memset(allpass_, 0, sizeof allpass_);
    write_ = 0;
    vowelEnv_ = effectPhase_ = effectPhase2_ = crushAt_ = 0.0f;
    for (int c = 0; c < 2; ++c) feedback_[c] = high_[c] = crushed_[c] = 0.0f;
}

void Colour::Vowel(float* left, float* right, size_t frames) {
    const float mix = set_.vowelMix;
    if (mix <= 0.0f) return;
    vowelEnv_ *= moveFall_;
    const float place = set_.vowel * float(kNumBodies - 1) + set_.vowelMove * vowelEnv_;
    const float at = std::max(0.0f, std::min(float(kNumBodies) - 1.001f, place));
    const Body &a = kBodies[int(at)], &b = kBodies[int(at) + 1];
    const float part = at - float(int(at));
    for (int n = 0; n < kBands; ++n) {
        Svf& f = body_[n];
        const float hz = a.hz[n] * std::pow(b.hz[n] / a.hz[n], part), q = a.q[n] + (b.q[n] - a.q[n]) * part;
        const float g = std::tan(kPi * hz / kRate), k = 1.0f / q;
        f.a1 = 1.0f / (1.0f + g * (g + k));
        f.a2 = g * f.a1;
        f.a3 = g * f.a2;
        f.gain = k * (a.level[n] + (b.level[n] - a.level[n]) * part) * 2.6f;
    }
    for (size_t i = 0; i < frames; ++i) {
        const float x = 0.5f * (left[i] + right[i]);
        float y = 0.0f;
        for (Svf& f : body_) {
            const float v3 = x - f.s2, v1 = f.a1 * f.s1 + f.a2 * v3, v2 = f.s2 + f.a2 * f.s1 + f.a3 * v3;
            f.s1 = 2.0f * v1 - f.s1;
            f.s2 = 2.0f * v2 - f.s2;
            y += v1 * f.gain;
        }
        left[i] += (y - left[i]) * mix;
        right[i] += (y - right[i]) * mix;
    }
}

inline float Colour::Tap(float delay) const {
    const int whole = int(delay);
    const float part = delay - float(whole);
    const float a = line_[(write_ - size_t(whole)) & (kLine - 1)], b = line_[(write_ - size_t(whole) - 1) & (kLine - 1)];
    return a + (b - a) * part;
}

void Colour::Effect(float* left, float* right, size_t frames) {
    const PolyEffect effect = set_.effect;
    const float mix = set_.mix;
    if (effect == PolyEffect::None || mix <= 0.0f) return;
    const float knob = set_.rate;
    const float hz = effect == PolyEffect::Chorus     ? 0.25f + 1.2f * knob
                     : effect == PolyEffect::Chorus2  ? 0.7f + 2.5f * knob
                     : effect == PolyEffect::Ensemble ? 0.45f + 0.5f * knob
                     : effect == PolyEffect::Rotary   ? 0.7f + 6.5f * knob
                     : effect == PolyEffect::AutoPan  ? 0.3f + 9.0f * knob
                                                      : 0.05f + 1.5f * knob * knob;
    const float move = hz * float(frames) / kRate;
    const float phase = effectPhase_;
    effectPhase_ += move;
    if (effectPhase_ >= 1.0f) effectPhase_ -= 1.0f;
    const float phase2 = effectPhase2_;
    effectPhase2_ += 5.9f * float(frames) / kRate;
    if (effectPhase2_ >= 1.0f) effectPhase2_ -= 1.0f;
    const float part = 1.0f / float(frames);
    // Every moving value runs in a straight line from the start of the block to its end.
    struct Line { float at, step; };
    const auto between = [part](float from, float to) { return Line{from, (to - from) * part}; };
    const auto wave = [&](float shift) { return between(Sine(phase + shift), Sine(phase + move + shift)); };

    switch (effect) {
        case PolyEffect::Chorus:
        case PolyEffect::Chorus2: {
            const float depth = effect == PolyEffect::Chorus ? 78.0f : 34.0f, middle = effect == PolyEffect::Chorus ? 190.0f : 120.0f;
            Line w = wave(0.0f);
            const float dry = 1.0f - 0.35f * mix, wet = 0.75f * mix;
            for (size_t i = 0; i < frames; ++i) {
                write_ = (write_ + 1) & (kLine - 1);
                line_[write_] = 0.5f * (left[i] + right[i]);
                w.at += w.step;
                left[i] = dry * left[i] + wet * Tap(middle + depth * w.at);
                right[i] = dry * right[i] + wet * Tap(middle - depth * w.at);
            }
            break;
        }
        case PolyEffect::Ensemble: {  // three taps a third of a turn apart, each with a slow and a fast swing
            Line taps[3];
            for (int n = 0; n < 3; ++n) {
                const float shift = float(n) / 3.0f, fast = 5.9f * float(frames) / kRate;
                taps[n] = between(230.0f + 85.0f * Sine(phase + shift) + 9.0f * Sine(phase2 + shift),
                                  230.0f + 85.0f * Sine(phase + move + shift) + 9.0f * Sine(phase2 + fast + shift));
            }
            const float dry = 1.0f - 0.7f * mix, wet = 0.62f * mix;
            for (size_t i = 0; i < frames; ++i) {
                write_ = (write_ + 1) & (kLine - 1);
                line_[write_] = 0.5f * (left[i] + right[i]);
                float t[3];
                for (int n = 0; n < 3; ++n) {
                    taps[n].at += taps[n].step;
                    t[n] = Tap(taps[n].at);
                }
                left[i] = dry * left[i] + wet * (t[0] + 0.6f * t[1]);
                right[i] = dry * right[i] + wet * (t[2] + 0.6f * t[1]);
            }
            break;
        }
        case PolyEffect::Rotary: {  // a horn that turns: nearer is higher and louder
            Line w = wave(0.0f), quarter = wave(0.25f);
            for (size_t i = 0; i < frames; ++i) {
                write_ = (write_ + 1) & (kLine - 1);
                line_[write_] = 0.5f * (left[i] + right[i]);
                w.at += w.step;
                quarter.at += quarter.step;
                const float horn = Tap(40.0f + 16.0f * mix * w.at), other = Tap(40.0f - 16.0f * mix * w.at);
                left[i] = 0.75f * horn * (1.0f + 0.5f * mix * quarter.at) + 0.25f * other;
                right[i] = 0.75f * other * (1.0f - 0.5f * mix * quarter.at) + 0.25f * horn;
            }
            break;
        }
        case PolyEffect::Phaser: {
            for (int c = 0; c < 2; ++c) {
                const float* const from = c == 0 ? left : right;
                float* const to = c == 0 ? left : right;
                const float notch = 320.0f * std::exp2(1.9f * (1.0f + Sine(phase + 0.18f * float(c))));
                const float t = std::tan(kPi * notch / kRate), a = (t - 1.0f) / (t + 1.0f);
                float last = feedback_[c];
                for (size_t i = 0; i < frames; ++i) {
                    float y = from[i] + 0.55f * last;
                    for (float& s : allpass_[c]) {
                        const float out = a * y + s;
                        s = y - a * out;
                        y = out;
                    }
                    last = y;
                    to[i] = from[i] + (0.5f * (from[i] + y) * 1.2f - from[i]) * mix;
                }
                feedback_[c] = last;
            }
            break;
        }
        case PolyEffect::Flanger: {
            Line w = wave(0.0f), late = wave(0.25f);
            for (size_t i = 0; i < frames; ++i) {
                w.at += w.step;
                late.at += late.step;
                write_ = (write_ + 1) & (kLine - 1);
                line_[write_] = 0.0f;
                const float a = Tap(100.0f + 88.0f * w.at), b = Tap(100.0f + 88.0f * late.at);
                line_[write_] = 0.5f * (left[i] + right[i]) + 0.6f * a;
                left[i] += (0.65f * (left[i] + a) - left[i]) * mix;
                right[i] += (0.65f * (right[i] + b) - right[i]) * mix;
            }
            break;
        }
        case PolyEffect::AutoPan: {
            Line w = wave(0.0f);
            for (size_t i = 0; i < frames; ++i) {
                w.at += w.step;
                left[i] *= 1.0f - 0.5f * mix * (1.0f + w.at);
                right[i] *= 1.0f - 0.5f * mix * (1.0f - w.at);
            }
            break;
        }
        default: break;
    }
}

void Colour::Process(float* left, float* right, size_t frames) {
    Vowel(left, right, frames);
    float* const sides[2] = {left, right};
    const float crush = set_.crush, heat = set_.heat;
    if (heat > 0.0f) {
        const float gain = 1.0f + 24.0f * heat * heat, back = 0.35f / Clip(0.35f * gain) * std::pow(gain, -0.15f);
        for (float* x : sides)
            for (size_t i = 0; i < frames; ++i) x[i] = Clip(x[i] * gain) * back;
    }
    if (crush > 0.0f) {  // fewer samples and fewer steps, as in an early sampler
        const float rate = std::pow(0.06f, crush), steps = 128.0f * std::pow(0.05f, crush);
        for (size_t i = 0; i < frames; ++i) {
            crushAt_ += rate;
            if (crushAt_ >= 1.0f) {
                crushAt_ -= 1.0f;
                for (int c = 0; c < 2; ++c) crushed_[c] = std::floor(sides[c][i] * steps + 0.5f) / steps;
            }
            left[i] = crushed_[0];
            right[i] = crushed_[1];
        }
    }
    Effect(left, right, frames);
    const float low = set_.highPass, cut = 2.0f * kPi * (4.0f + 900.0f * low * low) / kRate;
    for (int c = 0; c < 2; ++c)
        for (size_t i = 0; i < frames; ++i) {
            high_[c] += (sides[c][i] - high_[c]) * cut;
            sides[c][i] -= high_[c];
        }
}

}  // namespace monad
