#pragma once
#include <atomic>
#include <string>
#include <thread>

#include "hal/AudioBackend.h"

namespace monad {

class PortAudioBackend final : public AudioBackend {
public:
    explicit PortAudioBackend(int device = -1) : device_(device) {}
    ~PortAudioBackend() override { Stop(); }

    bool Start(Callback callback, void* user) override;
    void Stop() override;
    const char* Error() const override { return error_.c_str(); }
    const char* Description() const override { return description_.c_str(); }

    Callback callback_ = nullptr;
    void* user_ = nullptr;

    static void ListDevices();

private:
    int device_;
    void* stream_ = nullptr;
    bool initialized_ = false;
    std::string error_, description_;
};

// Runs the audio code on a timer without a sound card, so the simulator also works silently.
class NullAudioBackend final : public AudioBackend {
public:
    ~NullAudioBackend() override { Stop(); }
    bool Start(Callback callback, void* user) override;
    void Stop() override;
    const char* Error() const override { return ""; }
    const char* Description() const override { return "NO SOUND OUTPUT"; }

private:
    std::atomic<bool> running_{false};
    std::thread thread_;
};

}  // namespace monad
