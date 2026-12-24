// Reads WAV files into 16-bit samples. Never call this from the audio thread.
// PCM 16 and 24 bit and 32-bit float, mono or stereo, 8 to 192 kHz.
#pragma once
#include <atomic>
#include <istream>
#include <string>

#include "engine/Sample.h"

namespace monad {

enum class WavError { None, CannotOpen, NotWav, Unsupported, Empty, PoolFull, ReadFailed, Cancelled };
const char* WavErrorText(WavError error);

struct WavOptions {
    bool downmix = false;  // stereo to mono, for half the RAM
    std::string name;      // for the screen
    // Optional, for a caller on another thread.
    const std::atomic<bool>* keepGoing = nullptr;  // reading stops when this turns false
    std::atomic<int>* percent = nullptr;
    size_t* bytesNeeded = nullptr;  // set as soon as it is known, also when the pool is full
};

// The stream must be seekable: its real length is checked before any memory is reserved, because
// recorders that lost power leave files whose header promises more than there is.
SamplePtr ReadWav(std::istream& in, SamplePool& pool, const WavOptions& options, WavError& error);
SamplePtr ReadWavFile(const std::string& path, SamplePool& pool, const WavOptions& options, WavError& error);

}  // namespace monad
