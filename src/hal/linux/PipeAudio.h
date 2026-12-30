#pragma once
#include <atomic>
#include <cstdio>
#include <string>
#include <thread>

#include "hal/AudioBackend.h"

namespace monad {

// Sound for a PC that has the MK3 on USB but nothing to listen to it with: raw S16 stereo at 48 kHz into a shell
// command, such as tools/play_on_windows.py in WSL. The command sets the pace, because a write waits until it has taken the last one.
class PipeAudioBackend final : public AudioBackend {
public:
    explicit PipeAudioBackend(std::string command) : command_(std::move(command)) {}
    ~PipeAudioBackend() override { Stop(); }

    PipeAudioBackend(const PipeAudioBackend&) = delete;
    PipeAudioBackend& operator=(const PipeAudioBackend&) = delete;

    bool Start(Callback callback, void* user) override;
    void Stop() override;
    const char* Error() const override { return error_.c_str(); }
    const char* Description() const override { return description_.c_str(); }
    // A command that ended is not started again: AudioFallback then goes on silently.
    bool Lost() const override { return lost_.load(std::memory_order_acquire); }
    bool Present() const override { return false; }

private:
    void Run();
    bool Write(const void* data, size_t bytes);

    std::string command_, description_, error_;
    Callback callback_ = nullptr;
    void* user_ = nullptr;
    FILE* pipe_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{false}, lost_{false};
};

}  // namespace monad
