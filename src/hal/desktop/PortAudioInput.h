// Records from the default input of the PC.
#pragma once
#include <atomic>

#include "hal/AudioInput.h"

namespace monad {

class PortAudioInput : public AudioInput {
public:
    ~PortAudioInput() override { Stop(); }

    void Start(Callback callback, void* user) override;
    void Stop() override;
    State Now() const override { return state_.load(std::memory_order_relaxed); }

    // For the PortAudio callback.
    void Take(const float* stereo, size_t frames) { callback_(user_, stereo, frames); }

private:
    Callback callback_ = nullptr;
    void* user_ = nullptr;
    void* stream_ = nullptr;
    bool initialized_ = false;
    std::atomic<State> state_{State::Closed};
};

}  // namespace monad
