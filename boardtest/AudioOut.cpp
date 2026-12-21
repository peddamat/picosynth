// Plays the Milestone 1 synth through a USB sound card, with the timing the groovebox needs.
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
    pcm_params_free(limits);

    std::string error;
    for (unsigned rate : {48000u, 44100u, 96000u}) {
        if (rate < minRate || rate > maxRate) continue;
        for (unsigned channels : {2u, 4u, minChannels}) {
            for (const Format& f : kFormats) {
                std::memset(&config, 0, sizeof config);
                config.channels = channels;
                config.rate = rate;
                config.period_size = kAudioFrames;
                config.period_count = periods;
                config.format = f.format;
                config.start_threshold = kAudioFrames * periods;
                config.stop_threshold = kAudioFrames * periods;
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
        if (!Open(card, periods, stream, config, format)) break;
        anyOpened = true;
        const pcm_config* real = pcm_get_config(stream);
        Say("%u Hz, %u channels, %s, %u x %u frames (%.1f ms): ", real->rate, real->channels, format.name, real->period_count,
            real->period_size, 1000.0 * real->period_count * real->period_size / real->rate);

        int dropouts = 0;
        bool failed = false, realTime = false;
        std::thread audio([&] {
            realTime = RealTime(85);
            EnableFlushToZero();
            auto core = std::make_unique<AudioCore>();
            float mix[kAudioFrames * 2];
            std::vector<uint8_t> out(kAudioFrames * config.channels * size_t(format.bytes));
            mlockall(MCL_CURRENT | MCL_FUTURE);
            const int total = seconds * int(config.rate) / int(kAudioFrames);
            static const uint8_t notes[8] = {45, 52, 57, 60, 64, 60, 57, 52};
            for (int i = 0; i < total && !failed; ++i) {
                if (i % 48 == 0 && i < total - 96)
                    core->Send({AudioEvent::Type::NoteOn, uint8_t(i / 48 % 4), notes[i / 48 % 8], 0.8f});
                core->Process(mix, kAudioFrames);
                for (size_t n = 0; n < kAudioFrames; ++n)
                    for (unsigned c = 0; c < config.channels; ++c)
                        Store(&out[(n * config.channels + c) * size_t(format.bytes)], format, mix[2 * n + (c & 1)] * 0.25f);
                for (int attempt = 0; pcm_writei(stream, out.data(), kAudioFrames) < 0;) {
                    if (errno != EPIPE || ++attempt > 3) {
                        failed = true;
                        break;
                    }
                    ++dropouts;
                    pcm_prepare(stream);
                }
            }
            munlockall();
        });
        audio.join();
        if (failed)
            Say("stopped: %s\n", pcm_get_error(stream));
        else
            Say("%d dropouts in %d s%s\n", dropouts, seconds, realTime ? "" : " (no real-time priority, run as root)");
        pcm_close(stream);
    }
    return anyOpened ? 0 : 1;
}
