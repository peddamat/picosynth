// WAV stems: the song rendered once for each track, with everything else turned down. It has its own AudioCore,
// so it runs beside the one that plays, on a thread that may take as long as it needs.
#pragma once
#include <atomic>
#include <string>

#include "app/Project.h"
#include "app/SampleLoader.h"

namespace monad {

struct StemJob {
    ProjectData project;
    LoadedFile files[kNumTracks];  // of the sample and SoundFont tracks
    std::string folder;            // track1.wav to track8.wav go here
};

// Tracks without a note in the song get no file. A stem holds what the track sends into the effects, with their tail.
// percent goes to 100. False if a file could not be written, or cancel was set.
bool RenderStems(const StemJob& job, std::atomic<int>& percent, const std::atomic<bool>& cancel);

}  // namespace monad
