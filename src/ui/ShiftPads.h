// What SHIFT + pad does. App, the lights and the web page all ask here.
#pragma once
#include "ui/UiState.h"

namespace monad {

enum class PadEdit : uint8_t {
    None, Undo, Redo, Earlier, Later, Clear, ClearAuto, Copy, Paste, SemitoneDown, SemitoneUp, OctaveDown, OctaveUp
};

struct ShiftPad {
    const char* printed;  // on the MK3
    PadEdit edit;         // None: not made yet, so the pad stays dark
    const char* says;     // on the Shift page. A word may go on from the one of the pad before
};
const ShiftPad& ShiftPadOf(int pad);

// The edits that need nothing but the pattern. False if it stays as it was.
bool EditPattern(PadEdit edit, SeqTrackPattern& track);

uint16_t WorkingShiftPads(const UiState& s);  // bit per pad that would change something now

}  // namespace monad
