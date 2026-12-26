// Export to a DAW: the song or the patterns that play, as a list of parts, and as a standard MIDI file.
#pragma once
#include <string>
#include <vector>

#include "app/Project.h"

namespace monad {

struct ExportPart {
    int bars = 4;
    uint8_t muted = 0;              // bit per track
    uint8_t pattern[kNumTracks] = {};  // slot per track
};

// SONG on: its scenes, once each. Otherwise what plays now, four times through the longest pattern, so that every
// step condition comes round.
std::vector<ExportPart> ExportParts(const ProjectData& project);

// Format 1 with a tempo track and one track per groovebox track, on the MIDI channel of its number. Swing, note
// lengths, ratchets and step conditions are as played. Steps with a probability are all written. Locks are left out.
std::string WriteMidi(const ProjectData& project);

}  // namespace monad
