#include "ui/ShiftPads.h"

#include <algorithm>
#include <utility>

#include "ui/Actions.h"
#include "ui/Theme.h"

namespace monad {

const ShiftPad& ShiftPadOf(int pad) {
    static constexpr ShiftPad kPads[16] = {
        {"Undo", PadEdit::Undo, "undo"}, {"Redo", PadEdit::Redo, "redo"},
        {"Step Undo", PadEdit::NoteUndo, "undo one note"}, {"Step Redo", PadEdit::NoteRedo, "redo it"},
        {"Quantize", PadEdit::OnGrid, "on the grid"}, {"Quantize 50%", PadEdit::HalfWay, "half way"},
        {"Nudge <", PadEdit::Earlier, "nudge earlier"}, {"Nudge >", PadEdit::Later, "later"},
        {"Clear", PadEdit::Clear, "clear"}, {"Clear Auto", PadEdit::ClearAuto, "clear knobs"},
        {"Copy", PadEdit::Copy, "copy"}, {"Paste", PadEdit::Paste, "paste"},
        {"Semitone -", PadEdit::SemitoneDown, "semitone down"}, {"Semitone +", PadEdit::SemitoneUp, "up"},
        {"Octave -", PadEdit::OctaveDown, "octave down"}, {"Octave +", PadEdit::OctaveUp, "up"},
    };
    return kPads[pad & 15];
}

bool EditPattern(PadEdit edit, SeqTrackPattern& track) {
    const auto tighten = [&](int percent) {  // the second time as played again
        if (!HasTiming(track) && track.tight == 0) return false;
        track.tight = uint8_t(track.tight == percent ? 0 : percent);
        return true;
    };
    switch (edit) {
        case PadEdit::Earlier: return NudgePattern(track, -1);
        case PadEdit::Later: return NudgePattern(track, 1);
        case PadEdit::Clear: return ClearNotes(track);
        case PadEdit::ClearAuto: return ClearAllLocks(track);
        case PadEdit::SemitoneDown: return TransposePattern(track, -1);
        case PadEdit::SemitoneUp: return TransposePattern(track, 1);
        case PadEdit::OctaveDown: return TransposePattern(track, -12);
        case PadEdit::OctaveUp: return TransposePattern(track, 12);
        case PadEdit::OnGrid: return tighten(100);
        case PadEdit::HalfWay: return tighten(50);
        case PadEdit::None:
        case PadEdit::Undo:
        case PadEdit::Redo:
        case PadEdit::NoteUndo:
        case PadEdit::NoteRedo:
        case PadEdit::Copy:
        case PadEdit::Paste: break;
    }
    return false;
}

bool EditStep(PadEdit edit, SeqTrackPattern& track, int step) {
    const int length = std::max(1, std::min(kSeqSteps, int(track.length)));
    SeqStep& s = track.steps[step & (kSeqSteps - 1)];
    const auto move = [&](int by) {
        SeqStep& other = track.steps[(step + by + length) % length];
        if (step >= length || &other == &s || !StepUsed(s)) return false;
        std::swap(s, other);
        return true;
    };
    const auto transpose = [&](int by) {
        return s.active && TransposeNotes(s, by);
    };
    switch (edit) {
        case PadEdit::Earlier: return move(-1);
        case PadEdit::Later: return move(1);
        case PadEdit::Clear: {
            const bool used = StepUsed(s);
            if (used) ClearStep(s);
            return used;
        }
        case PadEdit::ClearAuto: {
            const bool any = LockCount(s) > 0;
            if (any) ClearLocks(s);
            return any;
        }
        case PadEdit::SemitoneDown: return transpose(-1);
        case PadEdit::SemitoneUp: return transpose(1);
        case PadEdit::OctaveDown: return transpose(-12);
        case PadEdit::OctaveUp: return transpose(12);
        default: return false;
    }
}

PadEdits PadEditsOn(Overlay overlay) {
    switch (overlay) {
        case Overlay::Step: return PadEdits::Step;
        case Overlay::Song: return PadEdits::Scene;
        case Overlay::Browser:
        case Overlay::File:
        case Overlay::Versions:
        case Overlay::Export:
        case Overlay::Missing:
        case Overlay::Settings:
        case Overlay::Sampling:
        case Overlay::NoCard:
        case Overlay::Goodbye:
        case Overlay::Learn:
        case Overlay::Name: return PadEdits::Nothing;  // the pads are letters on the last one, also with SHIFT
        default: return PadEdits::Pattern;
    }
}

uint16_t OfferedShiftPads(const UiState& s) {
    const PadEdits about = PadEditsOn(s.overlay);
    uint16_t pads = 0;
    for (int pad = 0; pad < 16 && about != PadEdits::Nothing; ++pad) {
        const PadEdit edit = ShiftPadOf(pad).edit;
        bool has = edit != PadEdit::None;
        if (about == PadEdits::Scene) has = edit == PadEdit::Copy || edit == PadEdit::Clear;
        // For the whole pattern only.
        if (about == PadEdits::Step) has &= edit != PadEdit::OnGrid && edit != PadEdit::HalfWay;
        // A pad that is held is the place of its step.
        if (about == PadEdits::Step && s.stepHeld) has &= edit != PadEdit::Earlier && edit != PadEdit::Later;
        if (has) pads |= uint16_t(1u << pad);
    }
    return pads;
}

uint16_t WorkingShiftPads(const UiState& s) {
    const SeqTrackPattern& track = theme::PatternOf(s).tracks[s.track];
    const PadEdits about = PadEditsOn(s.overlay);
    const int selected = s.selectedStep & (kSeqSteps - 1);
    const uint16_t offered = OfferedShiftPads(s);
    uint16_t pads = 0;
    for (int pad = 0; pad < 16; ++pad) {
        if (!(offered >> pad & 1)) continue;
        const PadEdit edit = ShiftPadOf(pad).edit;
        bool works = false;
        if (about == PadEdits::Scene) {
            works = ActionKeyOf(s, edit == PadEdit::Copy ? 1 : 2).state != ActionKey::Off;  // the same as these keys
        } else if (edit == PadEdit::Undo) {
            works = s.bank.undoCount > 0;
        } else if (edit == PadEdit::Redo) {
            works = s.bank.redoCount > 0;
        } else if (edit == PadEdit::NoteUndo) {
            works = s.bank.noteUndoCount > 0;
        } else if (edit == PadEdit::NoteRedo) {
            works = s.bank.noteRedoCount > 0;
        } else if (edit == PadEdit::Copy) {
            works = about == PadEdits::Step ? StepUsed(track.steps[selected]) : TrackPatternHasSteps(track);
        } else if (edit == PadEdit::Paste) {
            works = about == PadEdits::Step ? s.stepCopied : s.bank.canPaste;
        } else {  // trying it is the only answer that cannot be wrong
            SeqTrackPattern tried = track;
            works = about == PadEdits::Step ? EditStep(edit, tried, selected) : EditPattern(edit, tried);
        }
        if (works) pads |= uint16_t(1u << pad);
    }
    return pads;
}

}  // namespace monad
