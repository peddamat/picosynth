#include "hal/desktop/PortAudioInput.h"

#include <portaudio.h>
#ifdef _WIN32
#include <pa_win_wasapi.h>
#endif

#include "core/Config.h"

namespace monad {

namespace {
int PaInput(const void* input, void*, unsigned long frames, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags,
            void* self) {
    if (input) static_cast<PortAudioInput*>(self)->Take(static_cast<const float*>(input), frames);
    return paContinue;
}

int DefaultInput() {
#ifdef _WIN32
    const PaHostApiIndex api = Pa_HostApiTypeIdToHostApiIndex(paWASAPI);
    if (api >= 0) {
        const PaHostApiInfo* info = Pa_GetHostApiInfo(api);
        if (info && info->defaultInputDevice != paNoDevice) return info->defaultInputDevice;
    }
#endif
    return Pa_GetDefaultInputDevice();
}
}  // namespace

void PortAudioInput::Start(Callback callback, void* user) {
    Stop();
    callback_ = callback;
    user_ = user;
    state_.store(State::Failed, std::memory_order_relaxed);
    if (Pa_Initialize() != paNoError) return;
    initialized_ = true;
    const int device = DefaultInput();
    const PaDeviceInfo* info = device >= 0 ? Pa_GetDeviceInfo(device) : nullptr;
    if (!info) return;
    PaStreamParameters in{};
    in.device = device;
    in.channelCount = 2;
    in.sampleFormat = paFloat32;
    in.suggestedLatency = info->defaultLowInputLatency;
#ifdef _WIN32
    PaWasapiStreamInfo wasapi{};
    if (Pa_GetHostApiInfo(info->hostApi)->type == paWASAPI) {
        wasapi.size = sizeof wasapi;
        wasapi.hostApiType = paWASAPI;
        wasapi.version = 1;
        wasapi.flags = paWinWasapiAutoConvert;  // also turns a mono microphone into stereo
        in.hostApiSpecificStreamInfo = &wasapi;
    }
#endif
    PaStream* stream = nullptr;
    if (Pa_OpenStream(&stream, &in, nullptr, kSampleRate, kAudioFrames, paNoFlag, PaInput, this) != paNoError) return;
    stream_ = stream;
    if (Pa_StartStream(stream) == paNoError) state_.store(State::Running, std::memory_order_relaxed);
}

void PortAudioInput::Stop() {
    if (stream_) Pa_CloseStream(stream_);
    stream_ = nullptr;
    if (initialized_) Pa_Terminate();
    initialized_ = false;
    state_.store(State::Closed, std::memory_order_relaxed);
}

}  // namespace monad
