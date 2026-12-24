// Reads WAV files into 16-bit samples. Never call this from the audio thread.
// PCM 16 and 24 bit and 32-bit float, mono or stereo, 8 to 192 kHz.
#pragma once
#include <istream>
#include <string>

#include "engine/Sample.h"

namespace monad {

// The stream must be seekable: its real length is checked before any memory is reserved, because
// recorders that lost power leave files whose header promises more than there is.
SamplePtr ReadWav(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error);
SamplePtr ReadWavFile(const std::string& path, SamplePool& pool, const LoadOptions& options, LoadError& error);

}  // namespace monad
