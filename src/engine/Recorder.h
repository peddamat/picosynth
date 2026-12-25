// Records into RAM: the sound card's input, the output of the groovebox, or one track.
//
// One thread writes: the audio thread, or for the line input the thread of hal/AudioInput.h. It never allocates or
// waits. Everything else is for the input thread. Whoever wants the memory back has to wait until Now() is Idle or Done.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace monad {

enum class RecordSource : uint8_t { LineIn, Output, Track, Count };
enum class RecordStart : uint8_t { Now, AtLevel, AtBar, Count };

struct RecordSettings {
    RecordSource source = RecordSource::LineIn;
    RecordStart start = RecordStart::Now;
    int track = 0;           // for RecordSource::Track
    float gain = 1.0f;
    float threshold = 0.1f;  // for RecordStart::AtLevel, after the gain
};

class Recorder {
public:
    enum class State : uint8_t { Idle, Waiting, Recording, Done };

    // ---- Input thread ----
    void Listen(const RecordSettings& settings);  // for the meters. Ignored while something is recorded
    // Starts, or waits for the start. buffer holds `frames` stereo frames, and recording ends when it is full.
    // False if something is still being recorded.
    bool Arm(const RecordSettings& settings, int16_t* buffer, uint32_t frames);
    void Finish() { stop_.store(true, std::memory_order_release); }  // Now() is Done soon after
    void Reset();  // only when the writing thread is known to have stopped, or when Now() is Idle or Done

    State Now() const { return state_.load(std::memory_order_acquire); }
    bool Busy() const { return Now() == State::Waiting || Now() == State::Recording; }
    uint32_t Frames() const { return written_.load(std::memory_order_acquire); }  // that can be read
    float Peak(int channel) const { return peak_[channel & 1].load(std::memory_order_relaxed); }

    // ---- The writing thread ----
    bool Wants(RecordSource source) const { return source_.load(std::memory_order_relaxed) == uint8_t(source); }
    int Track() const { return track_.load(std::memory_order_relaxed); }
    // left and right are `stride` values apart from one frame to the next.
    void Write(RecordSource source, const float* left, const float* right, size_t stride, size_t frames);
    void Bar() { bars_.fetch_add(1, std::memory_order_release); }  // audio thread: a bar starts now

private:
    static constexpr uint32_t kPreroll = 240;  // 5 ms before the level was reached, so the attack is whole

    void Put(const int16_t* frame);

    std::atomic<State> state_{State::Idle};
    std::atomic<bool> stop_{false};
    std::atomic<uint32_t> written_{0};
    std::atomic<uint32_t> bars_{0};
    std::atomic<uint8_t> source_{uint8_t(RecordSource::Count)};
    std::atomic<int> track_{0};
    std::atomic<float> gain_{1.0f};
    std::atomic<float> peak_[2] = {{0.0f}, {0.0f}};
    // Written before state_ becomes Waiting, then only read.
    RecordStart start_ = RecordStart::Now;
    float threshold_ = 0.0f;
    uint32_t armedBar_ = 0;
    int16_t* buffer_ = nullptr;
    uint32_t limit_ = 0;
    // The writing thread's own.
    int16_t before_[kPreroll * 2] = {};
    uint32_t beforeCount_ = 0;
};

}  // namespace monad
