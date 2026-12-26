#include "engine/PolyVoice.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace monad {

namespace {
constexpr float kRate = float(kSampleRate);
constexpr float kPi = 3.14159265f;
constexpr float kSilence = 0.0001f;
constexpr int kTailBlocks = 600;  // 200 ms for what is still in the effect

float Clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
float FallTo60(float seconds, size_t frames) { return std::exp(-6.9078f * float(frames) / (std::max(0.001f, seconds) * kRate)); }

inline float Sine(float turns) {  // any phase
    turns -= std::floor(turns);
    float y = 4.0f * turns;
    y = y > 3.0f ? y - 4.0f : y > 1.0f ? 2.0f - y : y;
    const float z = y * y;
    return y * (1.5707963f - z * (0.6459640f - z * (0.0796926f - z * 0.0046817f)));
}
inline float Clip(float x) {  // close to tanh
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float z = x * x;
    return x * (27.0f + z) / (27.0f + 9.0f * z);
}
// What a jump of 2 downwards at the end of a wave has to be corrected by, one sample before and after it.
inline float Step(float phase, float inc) {
    if (phase < inc) {
        const float t = phase / inc;
        return t + t - t * t - 1.0f;
    }
    if (phase > 1.0f - inc) {
        const float t = (phase - 1.0f) / inc;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

// Where the seven saws stand at full SPREAD, in the uneven steps that keep them from beating together.
constexpr float kSawPlaces[7] = {0.0f, -0.18f, 0.18f, -0.57f, 0.56f, -1.0f, 0.97f};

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

float PolyAttackSeconds(float v) { return 0.001f * std::pow(4000.0f, v); }
float PolyDecaySeconds(float v) { return 0.020f * std::pow(600.0f, v); }
float PolyReleaseSeconds(float v) { return 0.010f * std::pow(1000.0f, v); }

void LimitPoly(EnginePatch& patch) {
    uint8_t* const b = patch.bytes;
    const auto limit = [b](int field, int count) {
        if (b[field] >= count) b[field] = 0;
    };
    limit(kPolyMode, int(PolyMode::Count));
    limit(kPolyWave1, int(PolyWave::Count));
    limit(kPolyWave2, int(PolyWave::Count));
    limit(kPolySubWave, int(PolySub::Count));
    limit(kPolyFilter, int(PolyFilter::Count));
    limit(kPolyLfoWave, int(PolyLfo::Count));
    limit(kPolyEffect, int(PolyEffect::Count));
}

const EnginePatch& DefaultPoly() {
    static const EnginePatch patch = [] {
        EnginePatch p;
        p.engine = EngineId::Poly;
        for (int field : {kPolyInterval, kPolyFine, kPolyPitch, kPolyChord1, kPolyChord2, kPolyChord3, kPolyTranspose,
                          kPolyVowelMove})
            p.bytes[field] = 128;
        p.bytes[kPolySustain] = 200;
        p.bytes[kPolyNoiseTone] = 200;
        p.bytes[kPolyFilterSustain] = 60;
        p.bytes[kPolyDrift] = 50;
        p.bytes[kPolyKeyTrack] = 100;
        p.bytes[kPolyVelAmp] = 150;
        p.bytes[kPolyPan] = 80;
        p.bytes[kPolyEffect] = uint8_t(PolyEffect::Chorus);
        p.bytes[kPolyEffectMix] = 130;
        p.bytes[kPolyTable1] = p.bytes[kPolyTable2] = 0xF0;
        return p;
    }();
    return patch;
}

float PolyVoice::Chance() {  // -1 .. 1
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return float(int32_t(random_)) * (1.0f / 2147483648.0f);
}

void PolyVoice::Init(float) {
    LimitPoly(patch_);
    mode_ = PolyMode(patch_.bytes[kPolyMode]);
    filter_ = PolyFilter(patch_.bytes[kPolyFilter]);
    for (Voice& v : voices_) v = {};
    for (Voice& v : voices_) {
        for (float& p : v.phase) p = 0.5f + 0.5f * Chance();
        for (float& p : v.phase2) p = 0.5f + 0.5f * Chance();
        v.pwmPhase = 0.5f + 0.5f * Chance();
    }
    std::memset(line_, 0, sizeof line_);
    BuildTables();
    blend_.Reset(0.5f);
    spread_.Reset(0.3f);
    cutoff_.Reset(0.7f);
    reso_.Reset(0.1f);
}

void PolyVoice::BuildTables() {
    for (int t = 0; t < 2; ++t) {
        const uint8_t* const levels = patch_.bytes + (t == 0 ? kPolyTable1 : kPolyTable2);
        float amp[kPolyHarmonics], power = 0.0f;
        for (int h = 0; h < kPolyHarmonics; ++h) {
            const int n = h % 2 == 0 ? levels[h / 2] >> 4 : levels[h / 2] & 15;
            amp[h] = n == 0 ? 0.0f : std::exp2(float(n - 15) * 0.5f);
            power += amp[h] * amp[h];
        }
        const float gain = power > 0.0f ? 0.8f / std::sqrt(power) : 0.0f;
        for (int band = 0; band < kTableBands; ++band)
            for (int i = 0; i <= kTableSize; ++i) {
                float y = 0.0f;
                for (int h = 0; h < kPolyHarmonics >> band; ++h)  // every third one turned round keeps the peak low
                    y += amp[h] * (h % 3 == 1 ? -1.0f : 1.0f) * std::sin(2.0f * kPi * float((h + 1) * (i % kTableSize)) / float(kTableSize));
                tables_[t][band][i] = y * gain;
            }
    }
}

void PolyVoice::SetParam(int slot, float v) {
    const auto set = [&](Smoother& s) {
        s.Set(v);
        if (tailBlocks_ == 0) s.Snap();
    };
    switch (slot) {
        case 0: set(blend_); break;
        case 1: set(spread_); break;
        case 2: attack_ = v; break;
        case 3: release_ = v; break;
        case kCutoff: set(cutoff_); break;
        case kReso: set(reso_); break;
        case kDecay: decay_ = v; break;
        case kEnvAmt: envAmount_ = v; break;
        case kEnvDecay: envDecay_ = v; break;
        case kGlide: glide_ = v; break;
        case kVel: vel_ = v; break;
        default: break;
    }
}

void PolyVoice::Start(Voice& v, uint8_t key, float note, float velocity, bool slide) {
    if (!v.on) {  // silent, so nothing can click
        v.env = v.filterEnv = 0.0f;
        for (float& p : v.pole) p = 0.0f;
        v.g = 0.0f;
        v.held2 = 0.0f;
        v.drift = Chance();
        v.driftTo = Chance();
        if (spread_.Target() < 0.1f) {  // two waves in tune start together, or some notes would cancel each other
            std::memset(v.phase, 0, sizeof v.phase);
            std::memset(v.phase2, 0, sizeof v.phase2);
            v.subPhase = 0.0f;
        }
    }
    v.key = key;
    v.target = note;
    if (!slide || GlideSeconds(glide_) <= 0.0f) v.note = note;
    v.velocity = velocity;
    v.started = ++notes_;
    v.on = v.gate = v.rising = v.filterRising = true;
    v.cut = false;
    v.pitchEnv = v.fade2 = v.click = 1.0f;
    const PolyLfo lfo = PolyLfo(patch_.bytes[kPolyLfoWave]);
    const bool inTime = lfo == PolyLfo::Fall || lfo == PolyLfo::Square || lfo == PolyLfo::Steps;
    v.lfoPhase = inTime ? 0.0f : 0.5f + 0.5f * Chance();
    v.lfoIn = patch_.bytes[kPolyLfoDelay] == 0 ? 1.0f : 0.0f;
    v.lfoFrom = Chance();
    v.lfoTo = Chance();
    // The voices take turns between left and right, so that chords are wide and single notes are not far out.
    const float side = Unit(kPolyPan) * (0.35f + 0.65f * float(notes_ / 2 % 3) * 0.5f) * (notes_ & 1 ? 1.0f : -1.0f);
    v.left = std::sqrt(0.5f * (1.0f - 0.8f * side)) * 1.4142f;
    v.right = std::sqrt(0.5f * (1.0f + 0.8f * side)) * 1.4142f;
    if (mode_ != PolyMode::Poly) v.left = v.right = 1.0f;
    vowelEnv_ = 1.0f;
    tailBlocks_ = kTailBlocks;
}

PolyVoice::Voice& PolyVoice::FreeVoice(uint8_t key, float note) {
    Voice* best = nullptr;
    for (Voice& v : voices_)
        if (v.on && v.key == key && v.target == note) return v;  // the same key again
    for (Voice& v : voices_) {
        if (!v.on) return v;
        if (!best || (best->gate && !v.gate) || (best->gate == v.gate && v.started < best->started)) best = &v;
    }
    return *best;
}

void PolyVoice::NoteOn(uint8_t key, float velocity) {
    const float base = float(key) + Middle(kPolyTranspose);
    float offsets[4] = {0.0f};
    int count = 1;
    for (int field : {kPolyChord1, kPolyChord2, kPolyChord3})
        if (patch_.bytes[field] != 128) offsets[count++] = Middle(field);
    if (mode_ == PolyMode::Poly) {
        for (int i = 0; i < count; ++i) {
            Voice& v = FreeVoice(key, base + offsets[i]);
            const bool slide = played_ && !v.on;
            if (slide) v.note = lastNote_ + offsets[i];
            Start(v, key, base + offsets[i], velocity, slide);
        }
        lastNote_ = base;
        played_ = true;
        return;
    }
    for (int i = 0; i < count; ++i) {
        Voice& v = voices_[i];
        const bool tied = v.on && (v.gate || v.letGo);
        if (tied && mode_ == PolyMode::Legato) {
            v.key = key;
            v.target = base + offsets[i];
            if (GlideSeconds(glide_) <= 0.0f) v.note = v.target;
            v.gate = true;
            v.letGo = false;
        } else {
            // AudioCore falls back to a held note with a velocity of 1. It keeps the loudness of the note it follows.
            const float loud = v.letGo && velocity == 1.0f ? v.velocity : velocity;
            Start(v, key, base + offsets[i], loud, mode_ == PolyMode::Mono ? played_ : tied);
            v.letGo = false;
        }
    }
    played_ = true;
}

void PolyVoice::NoteOff(uint8_t key) {
    for (Voice& v : voices_)
        if (v.on && v.gate && v.key == key) {
            v.gate = false;
            v.letGo = true;
        }
}

void PolyVoice::Panic() {
    for (Voice& v : voices_) v.gate = false, v.cut = true;
}

float PolyVoice::Lfo(Voice& v, size_t frames) {
    const float hz = 0.05f * std::pow(400.0f, Unit(kPolyLfoRate));
    v.lfoPhase += hz * float(frames) / kRate;
    if (v.lfoPhase >= 1.0f) {
        v.lfoPhase -= 1.0f;
        v.lfoFrom = v.lfoTo;
        v.lfoTo = Chance();
    }
    if (v.lfoIn < 1.0f) {
        const float seconds = 0.05f + 3.0f * Unit(kPolyLfoDelay);
        v.lfoIn = std::min(1.0f, v.lfoIn + float(frames) / (seconds * kRate));
    }
    const float in = v.lfoIn * v.lfoIn, p = v.lfoPhase;
    switch (PolyLfo(patch_.bytes[kPolyLfoWave])) {
        case PolyLfo::Triangle: return in * (p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p);
        case PolyLfo::Fall: return in * (1.0f - 2.0f * p);
        case PolyLfo::Square: return in * (p < 0.5f ? 1.0f : -1.0f);
        case PolyLfo::Steps: return in * v.lfoFrom;
        case PolyLfo::Wander: return in * (v.lfoFrom + (v.lfoTo - v.lfoFrom) * p * p * (3.0f - 2.0f * p));
        default: return in * Sine(p);
    }
}

inline float PolyVoice::WaveAt(PolyWave wave, float phase, float inc, float width) const {
    switch (wave) {
        case PolyWave::Pulse: {
            float other = phase - width;
            if (other < 0.0f) other += 1.0f;
            // Two saws, half a wave apart. Their difference has no direct current.
            return (2.0f * phase - 1.0f - Step(phase, inc)) - (2.0f * other - 1.0f - Step(other, inc));
        }
        case PolyWave::Triangle: return phase < 0.5f ? 4.0f * phase - 1.0f : 3.0f - 4.0f * phase;
        case PolyWave::Sine: return Sine(phase);
        case PolyWave::Table1:
        case PolyWave::Table2: {
            const int band = inc < 0.028f ? 0 : inc < 0.056f ? 1 : 2;
            const float at = phase * float(kTableSize);
            const int i = std::min(int(at), kTableSize - 1);
            const float* const table = tables_[wave == PolyWave::Table2][band];
            return table[i] + (table[i + 1] - table[i]) * (at - float(i));
        }
        default: return 2.0f * phase - 1.0f - Step(phase, inc);
    }
}

// wraps: how far into the sample the first wave began, in samples, or -1.
void PolyVoice::Oscillate(PolyWave wave, float* phases, float inc, float width, float spread, const float* fm, float* out,
                          float* wraps, size_t frames) {
    if (wave == PolyWave::Noise) {
        for (size_t i = 0; i < frames; ++i) out[i] = Chance();
        return;
    }
    if (wave == PolyWave::Saws) {
        std::memset(out, 0, frames * sizeof(float));
        for (int s = 0; s < kSaws; ++s) {
            const float own = std::min(0.45f, inc * (1.0f + spread * kSawPlaces[s]));
            const float level = s == 0 ? 0.55f : 0.36f;
            float p = phases[s];
            for (size_t i = 0; i < frames; ++i) {
                p += own;
                if (p >= 1.0f) p -= 1.0f;
                out[i] += level * (2.0f * p - 1.0f - Step(p, own));
            }
            phases[s] = p;
        }
        return;
    }
    float p = phases[0];
    if (fm) {
        for (size_t i = 0; i < frames; ++i) {
            const float now = inc * (1.0f + fm[i]);  // may run backwards
            p += now;
            p -= std::floor(p);
            out[i] = WaveAt(wave, p, std::min(0.45f, std::fabs(now) + 1e-5f), width);
        }
    } else {
        for (size_t i = 0; i < frames; ++i) {
            p += inc;
            if (wraps) wraps[i] = -1.0f;
            if (p >= 1.0f) {
                p -= 1.0f;
                if (wraps) wraps[i] = p / inc;
            }
            out[i] = WaveAt(wave, p, inc, width);
        }
    }
    phases[0] = p;
}

void PolyVoice::Synced(PolyWave wave, Voice& v, float inc, float width, const float* wraps, float* out, size_t frames) {
    float p = v.phase2[0], held = v.held2;
    for (size_t i = 0; i < frames; ++i) {
        p += inc;
        if (p >= 1.0f) p -= 1.0f;
        float before = 0.0f, after = 0.0f;
        if (wraps[i] >= 0.0f) {  // cut off here: spread the jump over the samples on both sides
            const float t = wraps[i], from = WaveAt(wave, p, inc, width);
            p = t * inc;
            const float jump = WaveAt(wave, p, 1e-5f, width) - from;
            before = 0.5f * jump * t * t;
            after = -0.5f * jump * (1.0f - t) * (1.0f - t);
            out[i] = held + before;
            held = from + jump + after;
            continue;
        }
        out[i] = held;
        held = WaveAt(wave, p, inc, width);
    }
    v.phase2[0] = p;
    v.held2 = held;
}

void PolyVoice::RenderVoice(Voice& v, float* left, float* right, size_t frames) {
    const float seconds = float(frames) / kRate;
    v.letGo = false;

    // ---- What moves, once per control block
    if (v.note != v.target) {
        const float time = GlideSeconds(glide_);
        v.note += (v.target - v.note) * (time > 0.0f ? 1.0f - std::exp(-3.0f * seconds / time) : 1.0f);
        if (std::fabs(v.target - v.note) < 0.01f) v.note = v.target;
    }
    const float lfo = Lfo(v, frames);
    v.drift += (v.driftTo - v.drift) * 0.0006f;
    if (std::fabs(v.driftTo - v.drift) < 0.05f) v.driftTo = Chance();
    const float drift = v.drift * Unit(kPolyDrift);
    v.pitchEnv *= FallTo60(0.005f * std::pow(400.0f, Unit(kPolyPitchDecay)), frames);
    v.fade2 *= patch_.bytes[kPolyFade2] ? FallTo60(4.0f * std::pow(0.005f, Unit(kPolyFade2)), frames) : 1.0f;
    v.click *= FallTo60(0.012f, frames);

    const float wobble = Unit(kPolyLfoPitch);
    const float pitch = v.note + bend_ + 0.15f * drift + 12.0f * wobble * wobble * wobble * lfo;
    const float swept = 0.5f * Middle(kPolyPitch) * v.pitchEnv;
    const bool sync = patch_.bytes[kPolySync] != 0;
    const float detune = DetuneCents(spreadNow_) * 0.01f;
    const auto step = [](float note) { return std::min(0.45f, 440.0f / kRate * std::exp2((note - 69.0f) * (1.0f / 12.0f))); };
    const PolyWave wave1 = PolyWave(patch_.bytes[kPolyWave1]), wave2 = PolyWave(patch_.bytes[kPolyWave2]);
    const float inc1 = step(pitch + (sync ? 0.0f : swept) - 0.5f * detune);
    const float inc2 = step(pitch + swept + 0.5f * detune + Middle(kPolyInterval) + 0.005f * Middle(kPolyFine));
    const float saws = 0.03f * spreadNow_ * (0.3f + 0.7f * spreadNow_);

    v.pwmPhase += (0.05f * std::pow(160.0f, Unit(kPolyPwmRate))) * seconds;
    if (v.pwmPhase >= 1.0f) v.pwmPhase -= 1.0f;
    const float swing = 0.23f * Unit(kPolyPwm) * (1.0f + Sine(v.pwmPhase));
    const auto width = [&](int field) { return std::max(0.02f, 0.5f - 0.48f * Unit(field) - swing); };

    // ---- Oscillators
    float one[kControlFrames], two[kControlFrames], wraps[kControlFrames];
    const float g2 = std::min(1.0f, 2.0f * blendNow_) * v.fade2, g1 = std::min(1.0f, 2.0f - 2.0f * blendNow_);
    const float fm = Unit(kPolyFm), ring = Unit(kPolyRing) * v.fade2;
    const bool need2 = g2 > 0.0001f || fm > 0.0f || ring > 0.0f;
    if (fm > 0.0f && !sync) {
        Oscillate(wave2, v.phase2, inc2, width(kPolyWidth2), saws, nullptr, two, nullptr, frames);
        float bent[kControlFrames];
        const float depth = 10.0f * fm * fm * v.fade2 * (0.4f + 0.6f * v.velocity);
        for (size_t i = 0; i < frames; ++i) bent[i] = depth * two[i];
        Oscillate(wave1, v.phase, inc1, width(kPolyWidth1), saws, bent, one, nullptr, frames);
    } else {
        for (size_t i = 0; i < frames; ++i) wraps[i] = -1.0f;
        Oscillate(wave1, v.phase, inc1, width(kPolyWidth1), saws, nullptr, one, wraps, frames);
        if (sync) Synced(wave2, v, inc2, width(kPolyWidth2), wraps, two, frames);
        else if (need2) Oscillate(wave2, v.phase2, inc2, width(kPolyWidth2), saws, nullptr, two, nullptr, frames);
        else std::memset(two, 0, sizeof two);
    }
    float x[kControlFrames];
    for (size_t i = 0; i < frames; ++i) x[i] = g1 * one[i] + g2 * two[i] + ring * one[i] * two[i];

    const float sub = Unit(kPolySub);
    if (sub > 0.0f) {
        const PolySub kind = PolySub(patch_.bytes[kPolySubWave]);
        const float inc = inc1 * (kind == PolySub::Sine2 || kind == PolySub::Square2 ? 0.25f : 0.5f);
        const PolyWave wave = kind == PolySub::Square || kind == PolySub::Square2 ? PolyWave::Pulse : PolyWave::Sine;
        const float level = wave == PolyWave::Pulse ? 0.8f * sub : 1.2f * sub;
        for (size_t i = 0; i < frames; ++i) {
            v.subPhase += inc;
            if (v.subPhase >= 1.0f) v.subPhase -= 1.0f;
            x[i] += level * WaveAt(wave, v.subPhase, inc, 0.5f);
        }
    }
    const float hiss = Unit(kPolyNoise) * Unit(kPolyNoise) + 1.5f * Unit(kPolyClick) * v.click;
    if (hiss > 0.0001f) {
        const float tone = 0.02f + 0.98f * Unit(kPolyNoiseTone) * Unit(kPolyNoiseTone);
        const float level = hiss * (1.0f + 1.5f * (1.0f - tone));
        for (size_t i = 0; i < frames; ++i) {
            v.noise += (Chance() - v.noise) * tone;
            x[i] += level * v.noise;
        }
    }
    const float fold = Unit(kPolyFold);
    if (fold > 0.0f)
        for (size_t i = 0; i < frames; ++i) x[i] += fold * (1.2f * Sine(x[i] * (0.25f + 1.1f * fold)) - x[i]);

    // ---- Envelopes
    const float from = v.env;
    const float sustain = DecayHolds(decay_) ? 1.0f : Unit(kPolySustain);
    if (!v.gate) {
        v.rising = v.filterRising = false;
        v.env *= FallTo60(v.cut ? 0.02f : PolyReleaseSeconds(release_), frames);
    } else if (v.rising) {
        v.env += seconds / PolyAttackSeconds(attack_);
        if (v.env >= 1.0f) v.env = 1.0f, v.rising = false;
    } else {
        v.env = sustain + (v.env - sustain) * FallTo60(PolyDecaySeconds(decay_), frames);
    }
    const float filterSustain = Unit(kPolyFilterSustain);
    if (v.filterRising) {
        v.filterEnv += patch_.bytes[kPolyFilterAttack] ? seconds / PolyAttackSeconds(Unit(kPolyFilterAttack)) : 1.0f;
        if (v.filterEnv >= 1.0f) v.filterEnv = 1.0f, v.filterRising = false;
    } else {
        const float rest = v.gate ? filterSustain : 0.0f;
        const float time = v.gate ? PolyDecaySeconds(envDecay_) : std::max(PolyReleaseSeconds(release_), 0.05f);
        v.filterEnv = rest + (v.filterEnv - rest) * FallTo60(time, frames);
    }
    if (v.env < kSilence && !v.rising) v.env = 0.0f;
    const float soft = 1.0f - Unit(kPolyVelAmp) * (1.0f - v.velocity);
    const float tremolo = 1.0f - Unit(kPolyLfoAmp) * (0.5f + 0.5f * lfo);
    const float level = 0.30f * soft * tremolo;

    // ---- Filter: four poles in a row with feedback around them. Mixing their outputs gives the other shapes.
    float shape[5] = {0, 0, 0, 0, 1};
    float bass = 0.45f;  // how much of the level that feedback takes away is given back
    const auto mix = [&](float a, float b, float c, float d, float e) {
        shape[0] = a, shape[1] = b, shape[2] = c, shape[3] = d, shape[4] = e;
    };
    switch (filter_) {
        case PolyFilter::Low12: mix(0, 0, 1, 0, 0); break;
        case PolyFilter::Band: mix(0, 2, -2, 0, 0); break;
        case PolyFilter::High: mix(1, -2, 1, 0, 0); bass = 0.1f; break;
        case PolyFilter::Acid: mix(0, 0, 0, 1.0f, 0); bass = 0.8f; break;
        case PolyFilter::Notch: mix(1, -2, 2, 0, 0); break;
        case PolyFilter::Off: mix(1, 0, 0, 0, 0); break;
        default: break;
    }
    const float drive = 0.5f * (1.0f + 9.0f * Unit(kPolyDrive) * Unit(kPolyDrive));
    const float makeup = 2.0f * std::pow(2.0f * drive, -0.7f);
    float open = cutoffNow_ + modOffset_ + (envAmount_ + vel_ * v.velocity) * v.filterEnv;
    open += Unit(kPolyKeyTrack) * (v.note - 60.0f) * (1.0f / 96.7f) + 0.5f * Unit(kPolyLfoCutoff) * lfo + 0.02f * drift;
    const float hz = std::min(18000.0f, CutoffHz(Clamp01(open)));
    const float tangent = std::tan(kPi * hz / kRate), g = tangent / (1.0f + tangent);
    const float k = filter_ == PolyFilter::Off ? 0.0f : 4.1f * resoNow_ * (filter_ == PolyFilter::Acid ? 1.35f : 1.0f);
    const float scale = 1.0f / (1.0f + k * g * g * g * g);
    if (v.g == 0.0f) v.g = g, v.scale = scale;
    const float gStep = (g - v.g) / float(frames), scaleStep = (scale - v.scale) / float(frames);
    const float input = drive * (1.0f + bass * k), envStep = (v.env - from) / float(frames);
    float env = from;
    float z0 = v.pole[0], z1 = v.pole[1], z2 = v.pole[2], z3 = v.pole[3];
    for (size_t i = 0; i < frames; ++i) {
        v.g += gStep;
        v.scale += scaleStep;
        env += envStep;
        const float G = v.g, rest = 1.0f - G;
        const float state = rest * (z3 + G * (z2 + G * (z1 + G * z0)));
        const float u = Clip((input * x[i] - k * state) * v.scale);
        const float d0 = (u - z0) * G, y0 = d0 + z0;
        const float d1 = (y0 - z1) * G, y1 = d1 + z1;
        const float d2 = (y1 - z2) * G, y2 = d2 + z2;
        const float d3 = (y2 - z3) * G, y3 = d3 + z3;
        z0 = y0 + d0;
        z1 = y1 + d1;
        z2 = y2 + d2;
        z3 = y3 + d3;
        const float y = (shape[0] * u + shape[1] * y0 + shape[2] * y1 + shape[3] * y2 + shape[4] * y3) * makeup * env * level;
        left[i] += y * v.left;
        right[i] += y * v.right;
    }
    v.pole[0] = z0, v.pole[1] = z1, v.pole[2] = z2, v.pole[3] = z3;
    v.g = g;
    v.scale = scale;
    if (v.env == 0.0f && !v.gate) v.on = false;
    if (v.env == 0.0f && !v.rising && sustain == 0.0f) v.on = v.gate = false;
}

void PolyVoice::Vowel(float* left, float* right, size_t frames) {
    const float mix = Unit(kPolyVowelMix);
    if (mix <= 0.0f) return;
    vowelEnv_ *= FallTo60(PolyDecaySeconds(envDecay_), frames);
    const float place = Unit(kPolyVowel) * float(kNumBodies - 1) + Middle(kPolyVowelMove) * (1.0f / 32.0f) * vowelEnv_;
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

inline float PolyVoice::Tap(float delay) const {
    const int whole = int(delay);
    const float part = delay - float(whole);
    const float a = line_[(write_ - size_t(whole)) & (kLine - 1)], b = line_[(write_ - size_t(whole) - 1) & (kLine - 1)];
    return a + (b - a) * part;
}

void PolyVoice::Effect(float* left, float* right, size_t frames) {
    const PolyEffect effect = PolyEffect(patch_.bytes[kPolyEffect]);
    const float mix = Unit(kPolyEffectMix);
    if (effect == PolyEffect::None || mix <= 0.0f) return;
    const float knob = Unit(kPolyEffectRate);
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

void PolyVoice::ProcessStereo(float* left, float* right, size_t frames) {
    std::memset(left, 0, frames * sizeof(float));
    std::memset(right, 0, frames * sizeof(float));
    if (tailBlocks_ == 0) return;
    blendNow_ = blend_.Step();
    spreadNow_ = spread_.Step();
    cutoffNow_ = cutoff_.Step();
    resoNow_ = reso_.Step();
    bool any = false;
    for (Voice& v : voices_) {
        if (!v.on) continue;
        RenderVoice(v, left, right, frames);
        any = true;
    }
    if (any) tailBlocks_ = kTailBlocks;
    else --tailBlocks_;

    Vowel(left, right, frames);
    float* const sides[2] = {left, right};
    const float crush = Unit(kPolyCrush), heat = Unit(kPolyHeat);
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
    const float low = Unit(kPolyHighPass), cut = 2.0f * kPi * (4.0f + 900.0f * low * low) / kRate;
    for (int c = 0; c < 2; ++c)
        for (size_t i = 0; i < frames; ++i) {
            high_[c] += (sides[c][i] - high_[c]) * cut;
            sides[c][i] -= high_[c];
        }
}

void PolyVoice::Process(float* out, size_t frames) {
    float right[kControlFrames];
    ProcessStereo(out, right, frames);
    for (size_t i = 0; i < frames; ++i) out[i] = 0.5f * (out[i] + right[i]);
}

}  // namespace monad
