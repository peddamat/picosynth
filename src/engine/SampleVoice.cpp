#include "engine/SampleVoice.h"

#include <algorithm>
#include <cmath>

#include "engine/Params.h"

namespace monad {

namespace {
constexpr float kSilence = 0.0001f;  // -80 dB
constexpr float kReleaseSeconds = 0.080f;
constexpr int kAttackSamples = 16;  // 0.3 ms: no click when START is inside the sound, and drums stay sharp
constexpr int kFadeSamples = 96;    // 2 ms
constexpr float kMaxRatio = 64.0f;

float CoefFor(float seconds, float sampleRate) { return std::exp(-6.9078f / (seconds * sampleRate)); }

// Four-point, third-order Hermite. Drums played low sound dull with straight lines.
inline float Interpolate(const int16_t* p, int step, float t) {
    const float a = float(p[-step]), b = float(p[0]), c = float(p[step]), d = float(p[2 * step]);
    const float c1 = 0.5f * (c - a);
    const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
    const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
    return ((c3 * t + c2) * t + c1) * t + b;
}
}  // namespace

void SampleVoice::Init(float sampleRate) {
    sampleRate_ = sampleRate;
    releaseCoef_ = CoefFor(kReleaseSeconds, sampleRate);
    for (Voice& v : voices_) v = {};
}

bool SampleVoice::IsActive() const {
    for (const Voice& v : voices_)
        if (v.active) return true;
    return false;
}

void SampleVoice::StartFade(Voice& v) {
    if (v.active && v.fade < 0) v.fade = kFadeSamples;
}

void SampleVoice::Panic() {
    for (Voice& v : voices_) StartFade(v);
}

SampleVoice::Voice& SampleVoice::FreeVoice() {
    int playing = 0;
    Voice* oldest = nullptr;
    for (Voice& v : voices_) {
        if (!v.active || v.fade >= 0) continue;
        ++playing;
        // Released notes go first, then the oldest.
        if (!oldest || (oldest->held && !v.held) || (oldest->held == v.held && int32_t(v.age - oldest->age) < 0))
            oldest = &v;
    }
    if (playing >= kSampleVoices) StartFade(*oldest);

    Voice* quietest = nullptr;
    for (Voice& v : voices_) {
        if (!v.active) return v;
        if (v.fade >= 0 && (!quietest || v.fade < quietest->fade)) quietest = &v;
    }
    return *quietest;  // only after more than 4 steals within 2 ms
}

void SampleVoice::NoteOn(uint8_t note, float velocity) {
    if (!sample_) return;
    for (Voice& v : voices_)
        if (v.note == note) StartFade(v);  // the same note again replaces itself

    Voice& v = FreeVoice();
    const bool sliced = slices_ > 1;
    const int slice = ((int(note) - kFirstSliceNote) % slices_ + slices_) % slices_;
    const SampleRegion region = SliceRegion(sample_->frames, start_, end_, slices_, slice);
    v = {};
    v.active = true;
    v.held = true;
    v.oneShot = sliced;
    v.note = note;
    v.age = ++ageCounter_;
    v.phase = uint64_t(region.start) << 32;
    v.end = region.end;
    v.ratio = float(sample_->sampleRate) / sampleRate_;
    if (!sliced) v.ratio *= std::exp2(float(int(note) - kSampleRootNote) / 12.0f);
    v.knob = pitch_;
    v.semitones = pitch_ + bend_;
    v.gain = (0.15f + 0.85f * velocity) / 32768.0f;
    v.attack = kAttackSamples;
}

void SampleVoice::NoteOff(uint8_t note) {
    for (Voice& v : voices_)
        if (v.active && v.note == note) v.held = false;
}

void SampleVoice::SetParam(int slot, float v) {
    // START, END and SLICES apply from the next note, so a step lock never moves a playing sound.
    switch (slot) {
        case 0: start_ = v; break;
        case 1: end_ = v; break;
        case 2: slices_ = SampleSlices(v); break;
        case 3: pitch_ = SamplePitchSemitones(v); break;
        case kDecay: decayCoef_ = DecayHolds(v) ? 1.0f : CoefFor(DecaySeconds(v), sampleRate_); break;
        default: break;
    }
}

template <bool Stereo>
void SampleVoice::RenderVoice(Voice& v, float* left, float* right, size_t frames) {
    constexpr int kStep = Stereo ? 2 : 1;
    // A slice keeps the pitch it started with, or a PITCH lock on the next step would bend its tail.
    const float target = (v.oneShot ? v.knob : pitch_) + bend_;
    v.semitones += (target - v.semitones) * 0.12f;
    const float ratio = std::min(kMaxRatio, v.ratio * std::exp2(v.semitones / 12.0f));
    const uint64_t increment = uint64_t(double(ratio) * 4294967296.0);
    const float endSlope = 1.0f / (float(kFadeSamples) * std::max(1.0f, ratio));
    const float fall = v.held || v.oneShot ? decayCoef_ : std::min(decayCoef_, releaseCoef_);
    const int16_t* data = sample_->Data();

    for (size_t i = 0; i < frames; ++i) {
        const uint32_t at = uint32_t(v.phase >> 32);
        if (at >= v.end || v.fade == 0 || v.envelope < kSilence) {
            v.active = false;
            return;
        }
        float gain = v.gain * v.envelope;
        v.envelope *= fall;
        const float toEnd = float(v.end - at) * endSlope;
        if (toEnd < 1.0f) gain *= toEnd;
        if (v.attack > 0) gain *= 1.0f - float(v.attack--) / float(kAttackSamples);
        if (v.fade > 0) gain *= float(v.fade--) / float(kFadeSamples);

        const float t = float(uint32_t(v.phase)) * (1.0f / 4294967296.0f);
        const int16_t* p = data + size_t(at) * size_t(kStep);
        left[i] += Interpolate(p, kStep, t) * gain;
        if (Stereo) right[i] += Interpolate(p + 1, kStep, t) * gain;
        v.phase += increment;
    }
}

void SampleVoice::Process(float* out, size_t frames) {
    std::fill(out, out + frames, 0.0f);
    if (!sample_) return;
    if (!IsStereo()) {
        for (Voice& v : voices_)
            if (v.active) RenderVoice<false>(v, out, nullptr, frames);
        return;
    }
    while (frames > 0) {  // a stereo sample asked for in mono
        float right[16];
        const size_t count = std::min<size_t>(frames, 16);
        ProcessStereo(out, right, count);
        for (size_t i = 0; i < count; ++i) out[i] = 0.5f * (out[i] + right[i]);
        out += count;
        frames -= count;
    }
}

void SampleVoice::ProcessStereo(float* left, float* right, size_t frames) {
    if (!IsStereo()) {
        Process(left, frames);
        std::copy(left, left + frames, right);
        return;
    }
    std::fill(left, left + frames, 0.0f);
    std::fill(right, right + frames, 0.0f);
    for (Voice& v : voices_)
        if (v.active) RenderVoice<true>(v, left, right, frames);
}

}  // namespace monad
