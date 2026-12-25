// The input of the sound card, for recording. It is separate from AudioBackend and closed most of the time, so a card
// whose input misbehaves cannot disturb the music. Implementations:
//   desktop: PortAudio (hal/desktop/PortAudioInput)
//   Linux:   ALSA (hal/linux/AlsaInput)
#pragma once
#include <cstddef>

namespace monad {

class AudioInput {
public:
    // Interleaved stereo at 48 kHz, on a thread of the implementation.
    using Callback = void (*)(void* user, const float* stereo, size_t frames);
    enum class State { Closed, Opening, Running, Failed };

    virtual ~AudioInput() = default;
    // Both on the same thread, and quick. After Stop the callback is not running and does not come any more.
    virtual void Start(Callback callback, void* user) = 0;
    virtual void Stop() = 0;
    virtual State Now() const = 0;
};

}  // namespace monad
