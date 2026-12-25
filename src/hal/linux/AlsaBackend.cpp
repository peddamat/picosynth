#include "hal/linux/AlsaBackend.h"

#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <tinyalsa/pcm.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "core/Config.h"
#include "engine/AudioCore.h"
#include "hal/linux/GadgetPace.h"

namespace monad {

namespace {

constexpr size_t kAudioStackBytes = 256 * 1024;  // bounded stack so embedded targets stay within 64 MB RAM
constexpr int kMaxConsecutiveErrors = 10;

struct FormatSpec {
    pcm_format format;
    int bytes;
    const char* name;
};

const FormatSpec kFormats[] = {
    {PCM_FORMAT_S32_LE, 4, "S32_LE"},
    {PCM_FORMAT_S24_3LE, 3, "S24_3LE"},
    {PCM_FORMAT_S16_LE, 2, "S16_LE"},
};

std::string ReadSmallText(const std::string& path) {
    std::string text;
    if (FILE* f = std::fopen(path.c_str(), "r")) {
        char buf[256];
        const size_t n = std::fread(buf, 1, sizeof buf, f);
        text.assign(buf, n);
        std::fclose(f);
    }
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

bool FileExists(const std::string& path) { return access(path.c_str(), F_OK) == 0; }

// The same for the same device, whatever number it gets. Empty if there is no such card.
std::string CardName(int card) {
    const std::string folder = "/proc/asound/card" + std::to_string(card);
    const std::string usbid = ReadSmallText(folder + "/usbid");
    return usbid.empty() ? ReadSmallText(folder + "/id") : usbid;
}

int FindCard(const std::string& name) {
    for (int card = 0; card < 8; ++card)
        if (CardName(card) == name) return card;
    return -1;
}

int DiscoverCard() {
    for (int card = 0; card < 8; ++card) {
        const std::string usbid = ReadSmallText("/proc/asound/card" + std::to_string(card) + "/usbid");
        if (usbid.find("17cc:1600") != std::string::npos) return card;
    }
    for (int card = 0; card < 8; ++card) {
        if (FileExists("/proc/asound/card" + std::to_string(card) + "/usbid")) return card;
    }
    for (int card = 0; card < 8; ++card) {
        const std::string id = ReadSmallText("/proc/asound/card" + std::to_string(card) + "/id");
        if (id.find("UAC2") != std::string::npos) return card;
    }
    for (int card = 0; card < 8; ++card) {
        if (pcm_params* params = pcm_params_get(unsigned(card), 0, PCM_OUT)) {
            pcm_params_free(params);
            return card;
        }
    }
    return -1;
}

void Store(uint8_t* out, int bytes, float sample) {
    const float clamped = std::max(-1.0f, std::min(1.0f, sample));
    // 0.95 headroom keeps float-to-int conversion well below INT32_MAX wrap.
    const int32_t v = static_cast<int32_t>(clamped * (0.95f * 2147483392.0f));
    const uint32_t u = static_cast<uint32_t>(v);
    if (bytes == 4) {
        out[0] = uint8_t(u);
        out[1] = uint8_t(u >> 8);
        out[2] = uint8_t(u >> 16);
        out[3] = uint8_t(u >> 24);
    } else if (bytes == 3) {
        out[0] = uint8_t(u >> 8);
        out[1] = uint8_t(u >> 16);
        out[2] = uint8_t(u >> 24);
    } else if (bytes == 2) {
        out[0] = uint8_t(u >> 16);
        out[1] = uint8_t(u >> 24);
    }
}

void SleepMilliseconds(int ms) {
    timespec ts{};
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = long(ms % 1000) * 1000000L;
    nanosleep(&ts, nullptr);
}

const FormatSpec* FindFormatSpec(pcm_format fmt) {
    for (const FormatSpec& spec : kFormats) {
        if (spec.format == fmt) return &spec;
    }
    return nullptr;
}

}  // namespace

AlsaBackend::AlsaBackend(int cardOverride, unsigned periods) : cardOverride_(cardOverride), periodsWanted_(periods) {}

AlsaBackend::~AlsaBackend() { Stop(); }

bool AlsaBackend::Present() const {
    return cardOverride_ >= 0 ? !CardName(cardOverride_).empty() : !cardName_.empty() && FindCard(cardName_) >= 0;
}

std::string AlsaBackend::CardId() const {
    return pcm_ ? ReadSmallText("/proc/asound/card" + std::to_string(card_) + "/id") : std::string();
}

bool AlsaBackend::Start(Callback callback, void* user) {
    Stop();
    error_.clear();
    description_.clear();
    callback_ = callback;
    user_ = user;

    const int card = cardOverride_ >= 0 ? cardOverride_ : cardName_.empty() ? DiscoverCard() : FindCard(cardName_);
    if (card < 0) {
        error_ = "no ALSA playback device found";
        return false;
    }

    pcm_params* limits = pcm_params_get(unsigned(card), 0, PCM_OUT);
    if (!limits) {
        error_ = "card " + std::to_string(card) + " has no playback stream";
        return false;
    }
    const unsigned minChannels = pcm_params_get_min(limits, PCM_PARAM_CHANNELS);
    const unsigned minRate = pcm_params_get_min(limits, PCM_PARAM_RATE);
    const unsigned maxRate = pcm_params_get_max(limits, PCM_PARAM_RATE);
    const unsigned minPeriods = pcm_params_get_min(limits, PCM_PARAM_PERIODS);
    const unsigned maxPeriods = pcm_params_get_max(limits, PCM_PARAM_PERIODS);
    pcm_params_free(limits);

    const unsigned firstPeriod = std::max(2u, minPeriods);
    const unsigned lastPeriod = minPeriods > 4u ? minPeriods : std::min(4u, maxPeriods);
    std::vector<unsigned> lengths;
    if (periodsWanted_) lengths.push_back(periodsWanted_);
    for (unsigned periods = firstPeriod; periods <= lastPeriod; ++periods) lengths.push_back(periods);

    FormatSpec openedFormat{};
    std::string lastError = "no matching stream parameters";
    for (const unsigned periods : lengths) {
        for (unsigned rate : {48000u, 44100u, 96000u}) {
            if (rate < minRate || rate > maxRate) continue;
            for (unsigned channels : {2u, 4u, minChannels}) {
                if (channels == 0) continue;
                for (const FormatSpec& f : kFormats) {
                    pcm_config config{};
                    config.channels = channels;
                    config.rate = rate;
                    config.period_size = kAudioFrames;
                    config.period_count = periods;
                    config.format = f.format;
                    config.start_threshold = kAudioFrames * periods;
                    config.stop_threshold = kAudioFrames * periods;
                    pcm* stream = pcm_open(unsigned(card), 0, PCM_OUT | PCM_NORESTART, &config);
                    if (stream && pcm_is_ready(stream)) {
                        pcm_ = stream;
                        openedFormat = f;
                        break;
                    }
                    if (stream) {
                        lastError = pcm_get_error(stream);
                        pcm_close(stream);
                    }
                }
                if (pcm_) break;
            }
            if (pcm_) break;
        }
        if (pcm_) break;
    }

    if (!pcm_) {
        error_ = "could not open card " + std::to_string(card) + ": " + lastError;
        return false;
    }

    card_ = card;
    const pcm_config* real = pcm_get_config(pcm_);
    channels_ = real ? real->channels : 2u;
    rate_ = real ? real->rate : 48000u;
    periods_ = real ? real->period_count : firstPeriod;
    const FormatSpec* realSpec = real ? FindFormatSpec(real->format) : nullptr;
    if (realSpec) openedFormat = *realSpec;
    formatBytes_ = openedFormat.bytes;

    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
        error_ = "pthread_attr_init failed";
        Stop();
        return false;
    }
    pthread_attr_setstacksize(&attr, kAudioStackBytes);

    lost_.store(false, std::memory_order_relaxed);
    running_.store(true, std::memory_order_release);
    const int rc = pthread_create(&thread_, &attr, &AlsaBackend::ThreadEntry, this);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        running_.store(false, std::memory_order_relaxed);
        error_ = std::string("pthread_create failed: ") + std::strerror(rc);
        Stop();
        return false;
    }
    threadStarted_ = true;

    sched_param sp{};
    sp.sched_priority = 85;
    const bool realTime = (pthread_setschedparam(thread_, SCHED_FIFO, &sp) == 0);

    const std::string cardId = ReadSmallText("/proc/asound/card" + std::to_string(card) + "/id");
    char rateText[24];
    if (rate_ % 1000u == 0u) {
        std::snprintf(rateText, sizeof rateText, "%u kHz", rate_ / 1000u);
    } else {
        std::snprintf(rateText, sizeof rateText, "%.1f kHz", double(rate_) / 1000.0);
    }
    const double latencyMs = 1000.0 * double(periods_) * double(kAudioFrames) / double(rate_);
    char desc[160];
    if (!cardId.empty()) {
        std::snprintf(desc, sizeof desc, "ALSA card %d (%s) %s %uch %s %ux%u (%.1f ms)%s", card, cardId.c_str(),
                      rateText, channels_, openedFormat.name, periods_, unsigned(kAudioFrames), latencyMs,
                      realTime ? "" : " (no RT)");
    } else {
        std::snprintf(desc, sizeof desc, "ALSA card %d %s %uch %s %ux%u (%.1f ms)%s", card, rateText, channels_,
                      openedFormat.name, periods_, unsigned(kAudioFrames), latencyMs, realTime ? "" : " (no RT)");
    }
    description_ = desc;
    if (cardName_.empty()) cardName_ = CardName(card);
    return true;
}

void AlsaBackend::Stop() {
    running_.store(false, std::memory_order_release);
    if (threadStarted_) {
        pthread_join(thread_, nullptr);
        threadStarted_ = false;
    }
    if (pcm_) {
        pcm_close(pcm_);
        pcm_ = nullptr;
    }
}

void* AlsaBackend::ThreadEntry(void* arg) {
    static_cast<AlsaBackend*>(arg)->Run();
    return nullptr;
}

void AlsaBackend::Run() {
    EnableFlushToZero();

    float mix[kAudioFrames * 2] = {};
    std::vector<uint8_t> out(kAudioFrames * size_t(channels_) * size_t(formatBytes_));
    // Linux calls our own USB gadget so. A card that is plugged into us always takes the sound.
    const bool toComputer = CardId().find("UAC2") != std::string::npos;
    GadgetPace pace(1000000000LL * int(kAudioFrames) / rate_, periods_);
    const auto roomForBlock = [&] {
        return pace.RoomForBlock(
            [this](int ms) { return pcm_wait(pcm_, ms) != 0; },  // errors are for the write below
            [] {
                timespec ts{};
                clock_gettime(CLOCK_MONOTONIC, &ts);
                return int64_t(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
            },
            [](int64_t ns) {
                timespec ts{};
                ts.tv_sec = time_t(ns / 1000000000LL);
                ts.tv_nsec = long(ns % 1000000000LL);
                clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr);
            });
    };

    while (running_.load(std::memory_order_acquire)) {
        callback_(user_, mix, kAudioFrames);
        for (size_t n = 0; n < kAudioFrames; ++n) {
            for (unsigned c = 0; c < channels_; ++c) {
                Store(&out[(n * channels_ + c) * size_t(formatBytes_)], formatBytes_, mix[2 * n + (c & 1u)]);
            }
        }

        if (toComputer && !roomForBlock()) continue;

        int failures = 0, underruns = 0;
        while (running_.load(std::memory_order_relaxed)) {
            const int rc = pcm_writei(pcm_, out.data(), kAudioFrames);
            if (rc >= 0) break;
            if (!running_.load(std::memory_order_relaxed)) break;
            // A card that is gone may say EPIPE too, and those are no dropouts.
            if (++failures > kMaxConsecutiveErrors || errno == ENODEV) {
                xruns_.fetch_sub(underruns, std::memory_order_relaxed);
                lost_.store(true, std::memory_order_release);
                return;
            }
            if (errno == EPIPE) {
                ++underruns;
                xruns_.fetch_add(1, std::memory_order_relaxed);
                pcm_prepare(pcm_);
            } else if (errno == ESTRPIPE) {
                pcm_prepare(pcm_);
                SleepMilliseconds(5);
            } else {
                SleepMilliseconds(2);
            }
        }
    }
}

LinuxNullAudioBackend::~LinuxNullAudioBackend() { Stop(); }

bool LinuxNullAudioBackend::Start(Callback callback, void* user) {
    Stop();
    error_.clear();
    callback_ = callback;
    user_ = user;

    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
        error_ = "pthread_attr_init failed";
        return false;
    }
    pthread_attr_setstacksize(&attr, kAudioStackBytes);

    running_.store(true, std::memory_order_release);
    const int rc = pthread_create(&thread_, &attr, &LinuxNullAudioBackend::ThreadEntry, this);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        running_.store(false, std::memory_order_relaxed);
        error_ = std::string("pthread_create failed: ") + std::strerror(rc);
        return false;
    }
    threadStarted_ = true;
    return true;
}

void LinuxNullAudioBackend::Stop() {
    running_.store(false, std::memory_order_release);
    if (threadStarted_) {
        pthread_join(thread_, nullptr);
        threadStarted_ = false;
    }
}

void* LinuxNullAudioBackend::ThreadEntry(void* arg) {
    static_cast<LinuxNullAudioBackend*>(arg)->Run();
    return nullptr;
}

void LinuxNullAudioBackend::Run() {
    EnableFlushToZero();

    float buffer[kAudioFrames * 2] = {};
    const auto period = std::chrono::microseconds(1000000LL * int(kAudioFrames) / kSampleRate);
    auto next = std::chrono::steady_clock::now();
    while (running_.load(std::memory_order_acquire)) {
        callback_(user_, buffer, kAudioFrames);
        next += period;
        const auto now = std::chrono::steady_clock::now();
        if (next > now) {
            std::this_thread::sleep_until(next);
        } else {
            next = now;
        }
    }
}

}  // namespace monad
