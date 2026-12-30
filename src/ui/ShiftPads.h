// What SHIFT + pad does. App, the lights and the web page all ask here.
#pragma once
#include "ui/UiState.h"

namespace monad {

enum class PadEdit : uint8_t {
    None, Undo, Redo, NoteUndo, NoteRedo, Earlier, Later, Clear, ClearAuto, Copy, Paste, SemitoneDown, SemitoneUp, OctaveDown, OctaveUp,
    OnGrid, HalfWay
};

struct ShiftPad {
    const char* printed;  // on the MK3
    PadEdit edit;         // None: not made yet, so the pad stays dark
    const char* says;     // on the Shift page. A word may go on from the one of the pad before
};
const ShiftPad& ShiftPadOf(int pad);

// What the pads are about on a page. Nothing where the music is not on the screens: an edit would not be seen there.
enum class PadEdits : uint8_t { Pattern, Step, Scene, Nothing };
PadEdits PadEditsOn(Overlay overlay);

// The edits that need nothing but the pattern. False if it stays as it was.
bool EditPattern(PadEdit edit, SeqTrackPattern& track);
// The same for one of its steps. A step that is moved changes places with the one beside it.
bool EditStep(PadEdit edit, SeqTrackPattern& track, int step);

uint16_t OfferedShiftPads(const UiState& s);  // bit per pad that has a function on this page
uint16_t WorkingShiftPads(const UiState& s);  // and would change something now

}  // namespace monad
