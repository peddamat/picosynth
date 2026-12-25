#include "engine/Recorder.h"

#include <algorithm>
#include <cmath>

#include "core/Config.h"

namespace monad {

void Recorder::Listen(const RecordSettings& s) {
    if (Busy()) return;
    track_.store(s.track, std::memory_order_relaxed);
    gain_.store(s.gain, std::memory_order_relaxed);
    if (!Wants(s.source))
        for (auto& peak : peak_) peak.store(0.0f, std::memory_order_relaxed);
    source_.store(uint8_t(s.source), std::memory_order_relaxed);
}

bool Recorder::Arm(const RecordSettings& s, int16_t* buffer, uint32_t frames) {
    if (Busy() || !buffer || frames == 0) return false;
    Listen(s);
    start_ = s.start;
    threshold_ = s.threshold;
    armedBar_ = bars_.load(std::memory_order_acquire);
    buffer_ = buffer;
    limit_ = frames;
    written_.store(0, std::memory_order_relaxed);
    stop_.store(false, std::memory_order_relaxed);
    beforeCount_ = 0;  // the writing thread does not touch it now
    state_.store(State::Waiting, std::memory_order_release);
    return true;
}

void Recorder::Reset() {
    stop_.store(false, std::memory_order_relaxed);
    written_.store(0, std::memory_order_relaxed);
    source_.store(uint8_t(RecordSource::Count), std::memory_order_relaxed);
    for (auto& peak : peak_) peak.store(0.0f, std::memory_order_relaxed);
    state_.store(State::Idle, std::memory_order_release);
}

void Recorder::Put(const int16_t* frame) {
    const uint32_t at = written_.load(std::memory_order_relaxed);
    if (at >= limit_) return;
    buffer_[2 * at] = frame[0];
    buffer_[2 * at + 1] = frame[1];
    written_.store(at + 1, std::memory_order_release);
}

void Recorder::Write(RecordSource source, const float* left, const float* right, size_t stride, size_t frames) {
    if (!Wants(source) || frames == 0) return;
    const float gain = gain_.load(std::memory_order_relaxed);
    float top[2] = {};
    for (size_t i = 0; i < frames; ++i) {
        top[0] = std::max(top[0], std::fabs(left[i * stride]));
        top[1] = std::max(top[1], std::fabs(right[i * stride]));
    }
    const float fall = std::max(0.0f, 1.0f - 8.0f * float(frames) / float(kSampleRate));
    for (int c = 0; c < 2; ++c)
        peak_[c].store(std::max(top[c] * gain, peak_[c].load(std::memory_order_relaxed) * fall), std::memory_order_relaxed);

    State state = state_.load(std::memory_order_acquire);
    if (state != State::Waiting && state != State::Recording) return;
    if (!Wants(source)) return;  // it was started for another source just now, and that one's thread writes
    if (stop_.load(std::memory_order_acquire)) {
        state_.store(State::Done, std::memory_order_release);
        return;
    }
    if (state == State::Waiting && (start_ == RecordStart::Now ||
                                    (start_ == RecordStart::AtBar && bars_.load(std::memory_order_acquire) != armedBar_)))
        state = State::Recording;

    const auto convert = [gain](float v) {
        const float x = v * gain;
        return int16_t((x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x) * 32767.0f);
    };
    for (size_t i = 0; i < frames; ++i) {
        const int16_t frame[2] = {convert(left[i * stride]), convert(right[i * stride])};
        if (state == State::Waiting) {
            const float level = std::max(std::fabs(left[i * stride]), std::fabs(right[i * stride])) * gain;
            if (start_ != RecordStart::AtLevel || level < threshold_) {
                const uint32_t at = beforeCount_++ % kPreroll;
                before_[2 * at] = frame[0];
                before_[2 * at + 1] = frame[1];
                continue;
            }
            state = State::Recording;
            const uint32_t kept = std::min(beforeCount_, kPreroll);
            for (uint32_t k = beforeCount_ - kept; k != beforeCount_; ++k) Put(before_ + 2 * (k % kPreroll));
        }
        Put(frame);
    }
    if (state == State::Recording)
        state_.store(written_.load(std::memory_order_relaxed) >= limit_ ? State::Done : State::Recording,
                     std::memory_order_release);
}

}  // namespace monad
