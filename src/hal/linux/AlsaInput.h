// Records from an ALSA card on a thread of its own: the MK3's line input, or another card that has one.
#pragma once
#include <atomic>
#include <thread>

#include "hal/AudioInput.h"

namespace monad {

class AlsaInput : public AudioInput {
public:
    explicit AlsaInput(int cardOverride = -1) : cardOverride_(cardOverride) {}
    ~AlsaInput() override { Stop(); }

    void Start(Callback callback, void* user) override;
    void Stop() override;
    State Now() const override { return state_.load(std::memory_order_relaxed); }

private:
    void Run();

    int cardOverride_;
    Callback callback_ = nullptr;
    void* user_ = nullptr;
    std::atomic<bool> running_{false};
    std::atomic<State> state_{State::Closed};
    std::thread thread_;
};

}  // namespace monad
