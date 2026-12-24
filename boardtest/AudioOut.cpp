// Plays the groovebox's audio engine through a USB sound card, with the timing the groovebox needs.
#include <limits.h>
#include <pthread.h>
#include <sys/mman.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <tinyalsa/pcm.h>

#include "Report.h"
#include "engine/AudioCore.h"
#include "engine/Params.h"

using namespace monad;

namespace {

struct Format {
    pcm_format format;
    int bytes;
    const char* name;
};
const Format kFormats[] = {{PCM_FORMAT_S32_LE, 4, "S32_LE"}, {PCM_FORMAT_S24_3LE, 3, "S24_3LE"}, {PCM_FORMAT_S16_LE, 2, "S16_LE"}};

void Store(uint8_t* out, const Format& f, float sample) {
    const int32_t v = int32_t(sample * 2147483392.0f);
    if (f.bytes == 4) std::memcpy(out, &v, 4);
    if (f.bytes == 3) out[0] = uint8_t(v >> 8), out[1] = uint8_t(v >> 16), out[2] = uint8_t(v >> 24);
    if (f.bytes == 2) out[0] = uint8_t(v >> 16), out[1] = uint8_t(v >> 24);
}

bool Open(int card, unsigned periods, pcm*& stream, pcm_config& config, Format& format) {
    pcm_params* limits = pcm_params_get(unsigned(card), 0, PCM_OUT);
    if (!limits) {
        Say("card %d has no playback\n", card);
        return false;
    }
    const unsigned minChannels = pcm_params_get_min(limits, PCM_PARAM_CHANNELS);
    const unsigned minRate = pcm_params_get_min(limits, PCM_PARAM_RATE), maxRate = pcm_params_get_max(limits, PCM_PARAM_RATE);
    const unsigned minPeriod = pcm_params_get_min(limits, PCM_PARAM_PERIOD_SIZE);
    const unsigned minPeriods = pcm_params_get_min(limits, PCM_PARAM_PERIODS);
    pcm_params_free(limits);
    if (periods < minPeriods) return false;
    const unsigned periodFrames = std::max<unsigned>(unsigned(kAudioFrames), minPeriod);

    std::string error;
    for (unsigned rate : {48000u, 44100u, 96000u}) {
        if (rate < minRate || rate > maxRate) continue;
        for (unsigned channels : {2u, 4u, minChannels}) {
            for (const Format& f : kFormats) {
                std::memset(&config, 0, sizeof config);
                config.channels = channels;
                config.rate = rate;
                config.period_size = periodFrames;
                config.period_count = periods;
                config.format = f.format;
                config.start_threshold = periodFrames * periods;
                config.stop_threshold = periodFrames * periods;
                stream = pcm_open(unsigned(card), 0, PCM_OUT | PCM_NORESTART, &config);
                if (stream && pcm_is_ready(stream)) {
                    format = f;
                    return true;
                }
                if (stream) error = pcm_get_error(stream), pcm_close(stream);
                stream = nullptr;
            }
        }
    }
    Say("could not open card %d at %u-%u Hz: %s\n", card, minRate, maxRate, error.c_str());
    return false;
}

}  // namespace

int PlaySound(int seconds) {
    Say("\n== SOUND\n");
    const int card = FindUsbSoundCard();
    if (card < 0) {
        Say("no USB sound card found\n");
        return 1;
    }
    bool anyOpened = false;
    for (unsigned periods : {2u, 3u, 4u}) {
        pcm* stream = nullptr;
        pcm_config config;
        Format format{};
        if (!Open(card, periods, stream, config, format)) continue;
        anyOpened = true;
        const pcm_config* real = pcm_get_config(stream);
        Say("%u Hz, %u channels, %s, %u x %u frames (%.1f ms): ", real->rate, real->channels, format.name, real->period_count,
            real->period_size, 1000.0 * real->period_count * real->period_size / real->rate);

        int dropouts = 0;
        bool failed = false, realTime = false;
        auto audioFn = [&] {
            realTime = RealTime(85);
            EnableFlushToZero();
            auto core = std::make_unique<AudioCore>();
            const size_t pf = real->period_size;
            std::vector<float> mix(pf * 2);
            std::vector<uint8_t> out(pf * config.channels * size_t(format.bytes));
            mlockall(MCL_CURRENT | MCL_FUTURE);
            const int total = seconds * int(config.rate) / int(pf);
            static const uint8_t notes[8] = {45, 52, 57, 60, 64, 60, 57, 52};
            for (int i = 0; i < total && !failed; ++i) {
                if (i % 48 == 0 && i < total - 96)
                    core->Send({AudioEvent::Type::NoteOn, uint8_t(i / 48 % 4), notes[i / 48 % 8], 0.8f});
                core->Process(mix.data(), pf);
                for (size_t n = 0; n < pf; ++n)
                    for (unsigned c = 0; c < config.channels; ++c)
                        Store(&out[(n * config.channels + c) * size_t(format.bytes)], format, mix[2 * n + (c & 1)] * 0.25f);
                for (int attempt = 0; pcm_writei(stream, out.data(), pf) < 0;) {
                    if (errno != EPIPE || ++attempt > 3) {
                        failed = true;
                        break;
                    }
                    ++dropouts;
                    pcm_prepare(stream);
                }
            }
            munlockall();
        };
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, std::max<size_t>(256 * 1024, size_t(PTHREAD_STACK_MIN)));
        pthread_t audio{};
        const auto trampoline = [](void* arg) -> void* {
            (*static_cast<decltype(audioFn)*>(arg))();
            return nullptr;
        };
        pthread_create(&audio, &attr, trampoline, &audioFn);
        pthread_attr_destroy(&attr);
        pthread_join(audio, nullptr);
        if (failed)
            Say("stopped: %s\n", pcm_get_error(stream));
        else
            Say("%d dropouts in %d s%s\n", dropouts, seconds, realTime ? "" : " (no real-time priority, run as root)");
        pcm_close(stream);
    }
    return anyOpened ? 0 : 1;
}
