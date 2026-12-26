#pragma once
#include <pthread.h>

#include <atomic>
#include <string>

#include "hal/AudioBackend.h"

struct pcm;

namespace monad {

class AlsaBackend final : public AudioBackend {
public:
    // periods: buffer length in periods of 128 frames, 0 for the shortest that opens.
    explicit AlsaBackend(int cardOverride = -1, unsigned periods = 0);
    ~AlsaBackend() override;

    AlsaBackend(const AlsaBackend&) = delete;
    AlsaBackend& operator=(const AlsaBackend&) = delete;

    bool Start(Callback callback, void* user) override;
    void Stop() override;
    const char* Error() const override { return error_.c_str(); }
    const char* Description() const override { return description_.c_str(); }
    // For the next Start, 0 for the shortest that opens. If that length does not open, the shortest is taken.
    void SetPeriods(unsigned periods) { periodsWanted_ = periods; }
    unsigned Periods() const { return pcm_ ? periods_ : 0; }
    std::string CardId() const;  // of the open card, as Linux calls it

    int Xruns() const { return xruns_.load(std::memory_order_relaxed); }  // since the program started
    bool Lost() const override { return lost_.load(std::memory_order_acquire); }
    bool Present() const override;

private:
    static void* ThreadEntry(void* arg);
    void Run();

    int cardOverride_ = -1;
    std::string cardName_;  // of the first card that opened. After it was unplugged, no other one will do
    unsigned periodsWanted_ = 0;
    Callback callback_ = nullptr;
    void* user_ = nullptr;
    struct pcm* pcm_ = nullptr;
    unsigned channels_ = 0;
    unsigned rate_ = 0;
    unsigned periods_ = 0;
    int card_ = -1;
    int formatBytes_ = 0;
    pthread_t thread_{};
    bool threadStarted_ = false;
    std::atomic<bool> running_{false}, lost_{false};
    std::atomic<int> xruns_{0};
    std::string error_;
    std::string description_;
};

class LinuxNullAudioBackend final : public AudioBackend {
public:
    LinuxNullAudioBackend() = default;
    ~LinuxNullAudioBackend() override;

    LinuxNullAudioBackend(const LinuxNullAudioBackend&) = delete;
    LinuxNullAudioBackend& operator=(const LinuxNullAudioBackend&) = delete;

    bool Start(Callback callback, void* user) override;
    void Stop() override;
    const char* Error() const override { return error_.c_str(); }
    const char* Description() const override { return "Null audio 48 kHz / 128"; }

private:
    static void* ThreadEntry(void* arg);
    void Run();

    Callback callback_ = nullptr;
    void* user_ = nullptr;
    pthread_t thread_{};
    bool threadStarted_ = false;
    std::atomic<bool> running_{false};
    std::string error_;
};

}  // namespace monad
