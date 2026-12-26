#include "engine/PolyVoice.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace monad {

using namespace shapes;

namespace {
constexpr float kSilence = 0.0001f;
constexpr int kTailBlocks = 600;  // 200 ms for what is still in the effect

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

// Where the saws stand at full SPREAD, in the uneven steps that keep them from beating together, and their levels.
constexpr float kSawPlaces[8] = {0.0f, -0.18f, 0.18f, -0.57f, 0.56f, -1.0f, 0.97f, -0.36f};
constexpr float kSawLevels[8] = {0.55f, 0.36f, 0.36f, 0.36f, 0.36f, 0.33f, 0.33f, 0.24f};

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

void PolyVoice::Init(float) {
    LimitPoly(patch_);
    mode_ = PolyMode(patch_.bytes[kPolyMode]);
    filter_ = PolyFilter(patch_.bytes[kPolyFilter]);
    const auto saws = [this](int field) { return PolyWave(patch_.bytes[field]) == PolyWave::Saws; };
    limit_ = saws(kPolyWave1) && saws(kPolyWave2) ? 6 : kVoices;
    // Fitted to what the factory sounds take, on the scale of the board test of 26 December 2026.
    voiceLoad_ = 0.0105f + 0.0085f * float(saws(kPolyWave1) + saws(kPolyWave2));
    for (int field : {kPolyFm, kPolySub, kPolyFold, kPolyRing})
        if (patch_.bytes[field]) voiceLoad_ += 0.003f;
    for (Voice& v : voices_) v = {};
    for (Voice& v : voices_) {
        for (float& p : v.phase) p = 0.5f + 0.5f * dice_.Next();
        for (float& p : v.phase2) p = 0.5f + 0.5f * dice_.Next();
        v.pwmPhase = 0.5f + 0.5f * dice_.Next();
    }
    for (Voice& v : voices_) v.lfo.Init(PolyLfo(patch_.bytes[kPolyLfoWave]), Unit(kPolyLfoRate), Unit(kPolyLfoDelay));
    ColourSettings colour;
    colour.effect = PolyEffect(patch_.bytes[kPolyEffect]);
    colour.mix = Unit(kPolyEffectMix);
    colour.rate = Unit(kPolyEffectRate);
    colour.vowel = Unit(kPolyVowel);
    colour.vowelMix = Unit(kPolyVowelMix);
    colour.vowelMove = Middle(kPolyVowelMove) * (1.0f / 32.0f);
    colour.highPass = Unit(kPolyHighPass);
    colour.heat = Unit(kPolyHeat);
    colour.crush = Unit(kPolyCrush);
    colour_.Init(colour);
    BuildTables();
    blend_.Reset(0.5f);
    spread_.Reset(0.3f);
    cutoff_.Reset(0.7f);
    reso_.Reset(0.1f);
    SetRates();
}

void PolyVoice::SetRates() {
    constexpr size_t n = kControlFrames;
    constexpr float seconds = float(n) / kRate;
    Rates& r = rates_;
    r.pitchFall = FallTo60(0.005f * std::pow(400.0f, Unit(kPolyPitchDecay)), n);
    r.fadeFall = patch_.bytes[kPolyFade2] ? FallTo60(4.0f * std::pow(0.005f, Unit(kPolyFade2)), n) : 1.0f;
    r.clickFall = FallTo60(0.012f, n);
    r.pwmStep = 0.05f * std::pow(160.0f, Unit(kPolyPwmRate)) * seconds;
    r.filterRise = patch_.bytes[kPolyFilterAttack] ? seconds / PolyAttackSeconds(Unit(kPolyFilterAttack)) : 1.0f;
    r.rise = seconds / PolyAttackSeconds(attack_);
    r.fall = FallTo60(PolyDecaySeconds(decay_), n);
    r.filterFall = FallTo60(PolyDecaySeconds(envDecay_), n);
    colour_.SetMoveFall(r.filterFall);
    r.releaseFall = FallTo60(PolyReleaseSeconds(release_), n);
    r.filterReleaseFall = FallTo60(std::max(PolyReleaseSeconds(release_), 0.05f), n);
    r.cutFall = FallTo60(0.02f, n);
    r.drive = 0.5f * (1.0f + 9.0f * Unit(kPolyDrive) * Unit(kPolyDrive));
    r.makeup = 2.0f * std::pow(2.0f * r.drive, -0.7f);
    const float glide = GlideSeconds(glide_);
    r.glide = glide > 0.0f ? 1.0f - std::exp(-3.0f * seconds / glide) : 1.0f;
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
        case 2: attack_ = v; SetRates(); break;
        case 3: release_ = v; SetRates(); break;
        case kCutoff: set(cutoff_); break;
        case kReso: set(reso_); break;
        case kDecay: decay_ = v; SetRates(); break;
        case kEnvAmt: envAmount_ = v; break;
        case kEnvDecay: envDecay_ = v; SetRates(); break;
        case kGlide: glide_ = v; SetRates(); break;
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
        v.drift = dice_.Next();
        v.driftTo = dice_.Next();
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
    v.lfo.Start(dice_);
    // The voices take turns between left and right, so that chords are wide and single notes are not far out.
    const float side = Unit(kPolyPan) * (0.35f + 0.65f * float(notes_ / 2 % 3) * 0.5f) * (notes_ & 1 ? 1.0f : -1.0f);
    v.left = std::sqrt(0.5f * (1.0f - 0.8f * side)) * 1.4142f;
    v.right = std::sqrt(0.5f * (1.0f + 0.8f * side)) * 1.4142f;
    if (mode_ != PolyMode::Poly) v.left = v.right = 1.0f;
    colour_.NoteOn();
    tailBlocks_ = kTailBlocks;
}

PolyVoice::Voice& PolyVoice::FreeVoice(uint8_t key, float note) {
    Voice* best = nullptr;
    for (Voice& v : voices_)
        if (v.on && v.key == key && v.target == note) return v;  // the same key again
    for (int i = 0; i < limit_; ++i) {
        Voice& v = voices_[i];
        if (!v.on) return v;
        if (!best || (best->gate && !v.gate) || (best->gate == v.gate && v.started < best->started)) best = &v;
    }
    return *best;
}

float PolyVoice::Load() const {
    float load = 0.03f;  // the effect, and a filter that always works for four
    for (const Voice& v : voices_)
        if (v.on && (v.gate || !v.cut)) load += voiceLoad_;
    return load;
}

const PolyVoice::Voice* PolyVoice::Quietest() const {
    const Voice* best = nullptr;
    for (const Voice& v : voices_)
        if (v.on && !v.gate && !v.cut && (!best || v.env * VelocityGain(v) < best->env * VelocityGain(*best))) best = &v;
    return best;
}

float PolyVoice::QuietestTail() const {
    const Voice* const v = Quietest();
    return v ? v->env * VelocityGain(*v) : -1.0f;
}

void PolyVoice::EndQuietestTail() {
    if (const Voice* const v = Quietest()) voices_[v - voices_].cut = true;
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
        for (size_t i = 0; i < frames; ++i) out[i] = dice_.Next();
        return;
    }
    if (wave == PolyWave::Saws) {
        // The correction of Step without a branch: (1 - t)^2 before the jump and after it, 0 where t would be over 1.
        // All saws of a sample at once, so that the compiler can use NEON.
        float own[kSaws], over[kSaws], p[kSaws];
        for (int s = 0; s < kSaws; ++s) {
            own[s] = std::min(0.45f, inc * (1.0f + spread * kSawPlaces[s]));
            over[s] = 1.0f / own[s];
            p[s] = phases[s];
        }
        for (size_t i = 0; i < frames; ++i) {
            float y[kSaws];
            for (int s = 0; s < kSaws; ++s) {
                const float moved = p[s] + own[s];
                const float now = moved >= 1.0f ? moved - 1.0f : moved;
                const float a = now * over[s], b = (1.0f - now) * over[s];
                const float after = 1.0f - (a < 1.0f ? a : 1.0f), before = 1.0f - (b < 1.0f ? b : 1.0f);
                p[s] = now;
                y[s] = kSawLevels[s] * (2.0f * now - 1.0f + after * after - before * before);
            }
            out[i] = (y[0] + y[1] + y[2] + y[3]) + (y[4] + y[5] + y[6] + y[7]);
        }
        for (int s = 0; s < kSaws; ++s) phases[s] = p[s];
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

void PolyVoice::RenderVoice(Voice& v, Quad& quad, int lane, size_t frames) {
    const Rates& rates = rates_;
    v.letGo = false;

    // ---- What moves, once per control block
    if (v.note != v.target) {
        v.note += (v.target - v.note) * rates.glide;
        if (std::fabs(v.target - v.note) < 0.01f) v.note = v.target;
    }
    const float lfo = v.lfo.Step(dice_);
    v.drift += (v.driftTo - v.drift) * 0.0006f;
    if (std::fabs(v.driftTo - v.drift) < 0.05f) v.driftTo = dice_.Next();
    const float drift = v.drift * Unit(kPolyDrift);
    v.pitchEnv *= rates.pitchFall;
    v.fade2 *= rates.fadeFall;
    v.click *= rates.clickFall;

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

    v.pwmPhase += rates.pwmStep;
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
            v.noise += (dice_.Next() - v.noise) * tone;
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
        v.env *= v.cut ? rates.cutFall : rates.releaseFall;
    } else if (v.rising) {
        v.env += rates.rise;
        if (v.env >= 1.0f) v.env = 1.0f, v.rising = false;
    } else {
        v.env = sustain + (v.env - sustain) * rates.fall;
    }
    const float filterSustain = Unit(kPolyFilterSustain);
    if (v.filterRising) {
        v.filterEnv += rates.filterRise;
        if (v.filterEnv >= 1.0f) v.filterEnv = 1.0f, v.filterRising = false;
    } else {
        const float rest = v.gate ? filterSustain : 0.0f;
        v.filterEnv = rest + (v.filterEnv - rest) * (v.gate ? rates.filterFall : rates.filterReleaseFall);
    }
    if (v.env < kSilence && !v.rising) v.env = 0.0f;
    const float soft = VelocityGain(v);
    const float tremolo = 1.0f - Unit(kPolyLfoAmp) * (0.5f + 0.5f * lfo);
    const float level = 0.30f * soft * tremolo;

    // ---- Filter: how far it is open. The filter itself runs for four voices at once, see Filter.
    float open = cutoffNow_ + modOffset_ + (envAmount_ + vel_ * v.velocity) * v.filterEnv;
    open += Unit(kPolyKeyTrack) * (v.note - 60.0f) * (1.0f / 96.7f) + 0.5f * Unit(kPolyLfoCutoff) * lfo + 0.02f * drift;
    const float tangent = std::tan(kPi * std::min(18000.0f, CutoffHz(Clamp01(open))) / kRate);
    const float g = tangent / (1.0f + tangent), scale = 1.0f / (1.0f + quad.k * g * g * g * g);
    if (v.g == 0.0f) v.g = g, v.scale = scale;
    const float part = 1.0f / float(frames);
    quad.voice[lane] = &v;
    for (size_t i = 0; i < frames; ++i) quad.x[i][lane] = x[i];
    quad.g[lane] = v.g, quad.gStep[lane] = (g - v.g) * part;
    quad.scale[lane] = v.scale, quad.scaleStep[lane] = (scale - v.scale) * part;
    quad.env[lane] = from * level, quad.envStep[lane] = (v.env - from) * level * part;
    quad.left[lane] = v.left, quad.right[lane] = v.right;
    for (int pole = 0; pole < 4; ++pole) quad.pole[pole][lane] = v.pole[pole];
    v.g = g;
    v.scale = scale;
    if (v.env == 0.0f && (!v.gate || (!v.rising && sustain == 0.0f))) v.on = v.gate = false;
}

// Four poles in a row with feedback around them. Mixing their outputs gives the other shapes. The loops over the lanes
// are written for NEON: no branches, and the same work for all four.
void PolyVoice::Filter(Quad& quad, float* left, float* right, size_t frames) {
    float shape[5] = {0, 0, 0, 0, 1};
    const auto mix = [&](float a, float b, float c, float d, float e) {
        shape[0] = a, shape[1] = b, shape[2] = c, shape[3] = d, shape[4] = e;
    };
    float bass = 0.45f;  // how much of the level that feedback takes away is given back
    switch (filter_) {
        case PolyFilter::Low12: mix(0, 0, 1, 0, 0); break;
        case PolyFilter::Band: mix(0, 2, -2, 0, 0); break;
        case PolyFilter::High: mix(1, -2, 1, 0, 0); bass = 0.1f; break;
        case PolyFilter::Acid: mix(0, 0, 0, 1, 0); bass = 0.8f; break;
        case PolyFilter::Notch: mix(1, -2, 2, 0, 0); break;
        case PolyFilter::Off: mix(1, 0, 0, 0, 0); break;
        default: break;
    }
    const float k = quad.k, input = rates_.drive * (1.0f + bass * k), makeup = rates_.makeup;
    const float s0 = shape[0] * makeup, s1 = shape[1] * makeup, s2 = shape[2] * makeup, s3 = shape[3] * makeup, s4 = shape[4] * makeup;
    float z0[kLanes], z1[kLanes], z2[kLanes], z3[kLanes], g[kLanes], scale[kLanes], env[kLanes];
    for (int l = 0; l < kLanes; ++l) {
        z0[l] = quad.pole[0][l], z1[l] = quad.pole[1][l], z2[l] = quad.pole[2][l], z3[l] = quad.pole[3][l];
        g[l] = quad.g[l], scale[l] = quad.scale[l], env[l] = quad.env[l];
    }
    for (size_t i = 0; i < frames; ++i) {
        const float* const x = quad.x[i];
        float toLeft[kLanes], toRight[kLanes];
        for (int l = 0; l < kLanes; ++l) {
            g[l] += quad.gStep[l];
            scale[l] += quad.scaleStep[l];
            env[l] += quad.envStep[l];
            const float G = g[l], rest = 1.0f - G;
            const float state = rest * (z3[l] + G * (z2[l] + G * (z1[l] + G * z0[l])));
            const float in = (input * x[l] - k * state) * scale[l];
            const float held = in > 3.0f ? 3.0f : in < -3.0f ? -3.0f : in;
            const float square = held * held;
            const float u = held * (27.0f + square) / (27.0f + 9.0f * square);  // Clip
            const float d0 = (u - z0[l]) * G, y0 = d0 + z0[l];
            const float d1 = (y0 - z1[l]) * G, y1 = d1 + z1[l];
            const float d2 = (y1 - z2[l]) * G, y2 = d2 + z2[l];
            const float d3 = (y2 - z3[l]) * G, y3 = d3 + z3[l];
            z0[l] = y0 + d0;
            z1[l] = y1 + d1;
            z2[l] = y2 + d2;
            z3[l] = y3 + d3;
            const float y = (s0 * u + s1 * y0 + s2 * y1 + s3 * y2 + s4 * y3) * env[l];
            toLeft[l] = y * quad.left[l];
            toRight[l] = y * quad.right[l];
        }
        left[i] += toLeft[0] + toLeft[1] + toLeft[2] + toLeft[3];
        right[i] += toRight[0] + toRight[1] + toRight[2] + toRight[3];
    }
    for (int l = 0; l < kLanes; ++l) {
        if (!quad.voice[l]) continue;
        float* const pole = quad.voice[l]->pole;
        pole[0] = z0[l], pole[1] = z1[l], pole[2] = z2[l], pole[3] = z3[l];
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
    const float k = filter_ == PolyFilter::Off ? 0.0f : 4.1f * resoNow_ * (filter_ == PolyFilter::Acid ? 1.35f : 1.0f);
    int next = 0;
    while (next < kVoices) {
        Quad quad = {};
        quad.k = k;
        int lane = 0;
        for (; next < kVoices && lane < kLanes; ++next)
            if (voices_[next].on) RenderVoice(voices_[next], quad, lane++, frames);
        if (lane == 0) break;
        Filter(quad, left, right, frames);
        tailBlocks_ = kTailBlocks + 1;
    }
    if (tailBlocks_ > kTailBlocks) tailBlocks_ = kTailBlocks;
    else --tailBlocks_;

    colour_.Process(left, right, frames);
}

void PolyVoice::Process(float* out, size_t frames) {
    float right[kControlFrames];
    ProcessStereo(out, right, frames);
    for (size_t i = 0; i < frames; ++i) out[i] = 0.5f * (out[i] + right[i]);
}

}  // namespace monad
