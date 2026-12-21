#include "hal/desktop/PortAudioBackend.h"

#include <portaudio.h>
#ifdef _WIN32
#include <pa_win_wasapi.h>
#endif

#include <chrono>
#include <cstdio>

#include "core/Config.h"

namespace monad {

namespace {
int PaCallback(const void*, void* output, unsigned long frames, const PaStreamCallbackTimeInfo*,
               PaStreamCallbackFlags, void* self) {
    auto* backend = static_cast<PortAudioBackend*>(self);
    backend->callback_(backend->user_, static_cast<float*>(output), frames);
    return paContinue;
}

// Windows defaults to the old MME system, which is slow. Prefer WASAPI.
int DefaultDevice() {
#ifdef _WIN32
    const PaHostApiIndex api = Pa_HostApiTypeIdToHostApiIndex(paWASAPI);
    if (api >= 0) {
        const PaHostApiInfo* info = Pa_GetHostApiInfo(api);
        if (info && info->defaultOutputDevice != paNoDevice) return info->defaultOutputDevice;
    }
#endif
    return Pa_GetDefaultOutputDevice();
}
}  // namespace

bool PortAudioBackend::Start(Callback callback, void* user) {
    callback_ = callback;
    user_ = user;
    PaError result = Pa_Initialize();
    if (result != paNoError) {
        error_ = Pa_GetErrorText(result);
        return false;
    }
    initialized_ = true;

    const int device = device_ >= 0 ? device_ : DefaultDevice();
    const PaDeviceInfo* info = device >= 0 ? Pa_GetDeviceInfo(device) : nullptr;
    if (!info) {
        error_ = "no audio output device";
        Stop();
        return false;
    }
    PaStreamParameters out{};
    out.device = device;
    out.channelCount = 2;
    out.sampleFormat = paFloat32;
    out.suggestedLatency = info->defaultLowOutputLatency;
#ifdef _WIN32
    PaWasapiStreamInfo wasapi{};
    if (Pa_GetHostApiInfo(info->hostApi)->type == paWASAPI) {
        wasapi.size = sizeof wasapi;
        wasapi.hostApiType = paWASAPI;
        wasapi.version = 1;
        wasapi.flags = paWinWasapiAutoConvert;  // lets a 44.1 kHz device play our 48 kHz
        out.hostApiSpecificStreamInfo = &wasapi;
    }
#endif
    PaStream* stream = nullptr;
    result = Pa_OpenStream(&stream, nullptr, &out, kSampleRate, kAudioFrames, paNoFlag, PaCallback, this);
    if (result == paNoError) {
        stream_ = stream;
        result = Pa_StartStream(stream);
    }
    if (result != paNoError) {
        error_ = Pa_GetErrorText(result);
        Stop();
        return false;
    }
    char text[96];
    const PaStreamInfo* running = Pa_GetStreamInfo(stream);
    std::snprintf(text, sizeof text, "%s 48 kHz / %d  %.0f ms", Pa_GetHostApiInfo(info->hostApi)->name,
                  int(kAudioFrames), running ? running->outputLatency * 1000.0 : 0.0);
    description_ = text;
    return true;
}

void PortAudioBackend::Stop() {
    if (stream_) Pa_CloseStream(stream_);
    stream_ = nullptr;
    if (initialized_) Pa_Terminate();
    initialized_ = false;
}

void PortAudioBackend::ListDevices() {
    if (Pa_Initialize() != paNoError) return;
    for (int i = 0; i < Pa_GetDeviceCount(); ++i) {
        const PaDeviceInfo* d = Pa_GetDeviceInfo(i);
        if (d->maxOutputChannels >= 2)
            std::printf("%3d  %-12s %s\n", i, Pa_GetHostApiInfo(d->hostApi)->name, d->name);
    }
    Pa_Terminate();
}

bool NullAudioBackend::Start(Callback callback, void* user) {
    running_ = true;
    thread_ = std::thread([this, callback, user] {
        float buffer[kAudioFrames * 2];
        auto next = std::chrono::steady_clock::now();
        while (running_) {
            callback(user, buffer, kAudioFrames);
            next += std::chrono::microseconds(1000000LL * int(kAudioFrames) / kSampleRate);
            std::this_thread::sleep_until(next);
        }
    });
    return true;
}

void NullAudioBackend::Stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();
}

}  // namespace monad
