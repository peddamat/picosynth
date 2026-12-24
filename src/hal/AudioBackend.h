// The sound card. Implementations:
//   desktop: PortAudio (hal/desktop/PortAudioBackend)
//   Linux:   ALSA, on the MK3 or another sound card (hal/linux/AlsaBackend)
#pragma once
#include <cstddef>

namespace monad {

class AudioBackend {
public:
    // Fills interleaved stereo floats. Runs on the real-time audio thread.
    using Callback = void (*)(void* user, float* stereo, size_t frames);

    virtual ~AudioBackend() = default;
    virtual bool Start(Callback callback, void* user) = 0;
    virtual void Stop() = 0;
    virtual const char* Error() const = 0;
    virtual const char* Description() const = 0;
};

}  // namespace monad
