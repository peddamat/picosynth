#include "engine/AudioCore.h"

#include <cmath>
#include <cstring>

#include "engine/Params.h"

#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace monad {

void EnableFlushToZero() {
#if defined(__SSE__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040);  // flush to zero, denormals are zero
#elif defined(__arm__)
    unsigned fpscr;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr | (1u << 24)));
#elif defined(__aarch64__)
    unsigned long fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    __asm__ volatile("msr fpcr, %0" : : "r"(fpcr | (1ul << 24)));
#endif
}

namespace {
// Straight line up to 0.5, then bends towards 1.0 and never reaches it.
float SoftClip(float x) {
    const float a = std::fabs(x);
    if (a <= 0.5f) return x;
    const float y = 1.0f - 0.25f / a;
    return x < 0.0f ? -y : y;
}
}  // namespace

AudioCore::AudioCore() {
    for (int t = 0; t < kNumTracks; ++t) {
        tracks_[t].engine.Init(float(kSampleRate));
        tracks_[t].strip.Init(float(kSampleRate));
        for (int p = 0; p < kNumParams; ++p)
            Apply({AudioEvent::Type::Param, uint8_t(t), uint8_t(p), DefaultParam(t, p)});
    }
}

void AudioCore::Apply(const AudioEvent& e) {
    Track& t = tracks_[e.track & 7];
    switch (e.type) {
        case AudioEvent::Type::NoteOn:
            if (t.heldCount == 8) {
                std::memmove(t.held, t.held + 1, 7);
                t.heldCount = 7;
            }
            t.held[t.heldCount++] = e.index;
            t.note = e.index;
            t.engine.NoteOn(e.index, e.value);
            t.strip.NoteOn(e.value);
            break;
        case AudioEvent::Type::NoteOff: {
            int kept = 0;
            for (int i = 0; i < t.heldCount; ++i)
                if (t.held[i] != e.index) t.held[kept++] = t.held[i];
            t.heldCount = kept;
            t.engine.NoteOff(e.index);
            if (kept == 0) {
                t.strip.NoteOff();
            } else if (t.note == e.index) {  // fall back to the note still held
                t.note = t.held[kept - 1];
                t.engine.NoteOn(t.note, 1.0f);
            }
            break;
        }
        case AudioEvent::Type::Param:
            t.engine.SetParam(e.index, e.value);
            t.strip.SetParam(e.index, e.value);
            break;
        case AudioEvent::Type::Mute: t.strip.SetMuted(e.value > 0.5f); break;
        case AudioEvent::Type::ScopeTrack:
            scopeTrack_ = e.track & 7;
            scopeFill_ = -1;
            scopeWait_ = 0;
            scopeWasSilent_ = false;
            break;
    }
}

void AudioCore::Process(float* stereo, size_t frames) {
    for (size_t i = 0; i < frames; ++i) {
        if (mixRead_ == kControlFrames) {
            AudioEvent event;
            while (events_.Pop(event)) Apply(event);

            std::memset(mix_, 0, sizeof mix_);
            for (int t = 0; t < kNumTracks; ++t) {
                float block[kControlFrames] = {};
                if (tracks_[t].strip.Active()) {
                    tracks_[t].engine.Process(block, kControlFrames);
                    tracks_[t].strip.Process(block, kControlFrames);
                }
                for (size_t n = 0; n < kControlFrames; ++n) mix_[n] += block[n];
                if (t == scopeTrack_) CaptureScope(block, kControlFrames);
            }
            mixRead_ = 0;
        }
        stereo[2 * i] = stereo[2 * i + 1] = SoftClip(mix_[mixRead_++] * 0.7f);
    }
}

// Records about four cycles of the selected track, starting where the wave crosses zero,
// so the picture stands still at any pitch.
void AudioCore::CaptureScope(const float* block, size_t frames) {
    const Track& track = tracks_[scopeTrack_];
    if (!track.strip.Active()) {
        if (!scopeWasSilent_) {
            std::memset(scopeBuffer_, 0, sizeof scopeBuffer_);
            PublishScope();
            scopeWasSilent_ = true;
        }
        scopeFill_ = -1;
        return;
    }
    scopeWasSilent_ = false;

    const float hz = 440.0f * std::exp2((float(track.note) - 69.0f) / 12.0f);
    const float step = 4.0f * float(kSampleRate) / (hz * float(kScopePoints));  // samples per point
    const float smooth = std::fmin(1.0f, 6.2832f * hz / float(kSampleRate));

    for (size_t i = 0; i < frames; ++i) {
        const float x = block[i];
        const float before = scopeFilter_;
        scopeFilter_ += (x - scopeFilter_) * smooth;  // the trigger ignores harmonics
        if (scopeFill_ < 0) {
            const bool crossing = before < 0.0f && scopeFilter_ >= 0.0f;
            if (crossing || ++scopeWait_ > 4096) {
                scopeFill_ = 0;
                scopeClock_ = 0.0f;
                scopeWait_ = 0;
            }
        }
        if (scopeFill_ >= 0) {
            while (scopeClock_ < 1.0f && scopeFill_ < kScopePoints) {
                scopeBuffer_[scopeFill_++] = scopePrevious_ + (x - scopePrevious_) * scopeClock_;
                scopeClock_ += step;
            }
            scopeClock_ -= 1.0f;
            if (scopeFill_ == kScopePoints) {
                PublishScope();
                scopeFill_ = -1;
            }
        }
        scopePrevious_ = x;
    }
}

void AudioCore::PublishScope() {
    AudioSnapshot& s = snapshot_.Back();
    s.sequence = ++sequence_;
    s.scopeTrack = uint8_t(scopeTrack_);
    s.activeVoices = 0;
    for (int t = 0; t < kNumTracks; ++t)
        if (tracks_[t].strip.Active()) s.activeVoices |= uint8_t(1u << t);
    std::memcpy(s.scope, scopeBuffer_, sizeof scopeBuffer_);
    snapshot_.Publish();
}

}  // namespace monad
