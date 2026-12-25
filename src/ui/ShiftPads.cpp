#include "ui/ShiftPads.h"

#include "ui/Theme.h"

namespace monad {

const ShiftPad& ShiftPadOf(int pad) {
    static constexpr ShiftPad kPads[16] = {
        {"Undo", PadEdit::Undo, "undo"}, {"Redo", PadEdit::Redo, "redo"},
        {"Step Undo", PadEdit::None, ""}, {"Step Redo", PadEdit::None, ""},
        {"Quantize", PadEdit::None, ""}, {"Quantize 50%", PadEdit::None, ""},
        {"Nudge <", PadEdit::Earlier, "nudge earlier"}, {"Nudge >", PadEdit::Later, "later"},
        {"Clear", PadEdit::Clear, "clear"}, {"Clear Auto", PadEdit::ClearAuto, "clear knobs"},
        {"Copy", PadEdit::Copy, "copy"}, {"Paste", PadEdit::Paste, "paste"},
        {"Semitone -", PadEdit::SemitoneDown, "semitone down"}, {"Semitone +", PadEdit::SemitoneUp, "up"},
        {"Octave -", PadEdit::OctaveDown, "octave down"}, {"Octave +", PadEdit::OctaveUp, "up"},
    };
    return kPads[pad & 15];
}

bool EditPattern(PadEdit edit, SeqTrackPattern& track) {
    switch (edit) {
        case PadEdit::Earlier: return NudgePattern(track, -1);
        case PadEdit::Later: return NudgePattern(track, 1);
        case PadEdit::Clear: return ClearNotes(track);
        case PadEdit::ClearAuto: return ClearAllLocks(track);
        case PadEdit::SemitoneDown: return TransposePattern(track, -1);
        case PadEdit::SemitoneUp: return TransposePattern(track, 1);
        case PadEdit::OctaveDown: return TransposePattern(track, -12);
        case PadEdit::OctaveUp: return TransposePattern(track, 12);
        case PadEdit::None:
        case PadEdit::Undo:
        case PadEdit::Redo:
        case PadEdit::Copy:
        case PadEdit::Paste: break;
    }
    return false;
}

uint16_t WorkingShiftPads(const UiState& s) {
    if (s.overlay == Overlay::Name) return 0;  // the pads are letters there, also with SHIFT
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    const bool step = s.overlay == Overlay::Step;  // COPY and PASTE are about the step there
    uint16_t pads = 0;
    for (int pad = 0; pad < 16; ++pad) {
        bool works = false;
        switch (const PadEdit edit = ShiftPadOf(pad).edit) {
            case PadEdit::None: break;
            case PadEdit::Undo: works = s.bank.undoCount > 0; break;
            case PadEdit::Redo: works = s.bank.redoCount > 0; break;
            case PadEdit::Copy:
                works = step ? StepUsed(track.steps[s.selectedStep & (kSeqSteps - 1)]) : TrackPatternHasSteps(track);
                break;
            case PadEdit::Paste: works = step ? s.stepCopied : s.bank.canPaste; break;
            default: {  // trying it is the only answer that cannot be wrong
                SeqTrackPattern tried = track;
                works = EditPattern(edit, tried);
                break;
            }
        }
        if (works) pads |= uint16_t(1u << pad);
    }
    return pads;
}

}  // namespace monad
