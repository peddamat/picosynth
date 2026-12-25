#include "hal/linux/AlsaInput.h"

#include <pthread.h>
#include <sched.h>
#include <tinyalsa/pcm.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "core/Config.h"

namespace monad {

namespace {

constexpr unsigned kPeriods = 4;
constexpr int kMaxErrors = 10;  // in a row

struct Format {
    pcm_format format;
    int bytes;
};
constexpr Format kFormats[] = {{PCM_FORMAT_S32_LE, 4}, {PCM_FORMAT_S24_3LE, 3}, {PCM_FORMAT_S16_LE, 2}};

bool IsMk3(int card) {
    const std::string path = "/proc/asound/card" + std::to_string(card) + "/usbid";
    char id[32] = {};
    if (FILE* f = std::fopen(path.c_str(), "r")) {
        if (!std::fgets(id, sizeof id, f)) id[0] = 0;
        std::fclose(f);
    }
    return std::string(id).find("17cc:1600") != std::string::npos;
}

// The MK3 first, then the first card with an input.
int FindInput() {
    int found = -1;
    for (int card = 7; card >= 0; --card) {
        pcm_params* params = pcm_params_get(unsigned(card), 0, PCM_IN);
        if (!params) continue;
        pcm_params_free(params);
        if (IsMk3(card)) return card;
        found = card;
    }
    return found;
}

float Load(const uint8_t* in, int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= uint32_t(in[i]) << (8 * (4 - bytes + i));
    return float(int32_t(v)) / 2147483648.0f;
}

}  // namespace

void AlsaInput::Start(Callback callback, void* user) {
    Stop();
    callback_ = callback;
    user_ = user;
    state_.store(State::Opening, std::memory_order_relaxed);
    running_.store(true, std::memory_order_release);
    thread_ = std::thread([this] { Run(); });
}

void AlsaInput::Stop() {
    running_.store(false, std::memory_order_release);
    if (thread_.joinable()) thread_.join();
    state_.store(State::Closed, std::memory_order_relaxed);
}

void AlsaInput::Run() {
    // Above the screens, below the sound: with four periods it can wait for a block of the music.
    sched_param priority{};
    priority.sched_priority = 60;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &priority);

    const int card = cardOverride_ >= 0 ? cardOverride_ : FindInput();
    pcm* stream = nullptr;
    unsigned channels = 0;
    int bytes = 0;
    if (pcm_params* limits = card >= 0 ? pcm_params_get(unsigned(card), 0, PCM_IN) : nullptr) {
        const unsigned fewest = std::max(1u, pcm_params_get_min(limits, PCM_PARAM_CHANNELS));
        pcm_params_free(limits);
        for (const unsigned count : {2u, 4u, fewest}) {
            for (const Format& f : kFormats) {
                pcm_config config{};
                config.channels = count;
                config.rate = kSampleRate;
                config.period_size = kAudioFrames;
                config.period_count = kPeriods;
                config.format = f.format;
                stream = pcm_open(unsigned(card), 0, PCM_IN, &config);
                if (stream && pcm_is_ready(stream)) {
                    channels = count;
                    bytes = f.bytes;
                    break;
                }
                if (stream) pcm_close(stream);
                stream = nullptr;
            }
            if (stream) break;
        }
    }
    if (!stream) {
        state_.store(State::Failed, std::memory_order_relaxed);
        return;
    }

    std::vector<uint8_t> in(kAudioFrames * size_t(channels) * size_t(bytes));
    float stereo[kAudioFrames * 2];
    int errors = 0;
    while (running_.load(std::memory_order_acquire)) {
        if (pcm_readi(stream, in.data(), kAudioFrames) < 0) {
            if (++errors > kMaxErrors || errno == ENODEV) {
                state_.store(State::Failed, std::memory_order_relaxed);
                break;
            }
            pcm_prepare(stream);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        errors = 0;
        state_.store(State::Running, std::memory_order_relaxed);
        for (size_t n = 0; n < kAudioFrames; ++n)
            for (unsigned c = 0; c < 2; ++c)
                stereo[2 * n + c] = Load(&in[(n * channels + std::min(c, channels - 1)) * size_t(bytes)], bytes);
        callback_(user_, stereo, kAudioFrames);
    }
    pcm_close(stream);
}

}  // namespace monad
