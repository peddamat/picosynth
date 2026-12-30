#include "ui/EraseView.h"

#include <cstdio>

#include "ui/CopyView.h"
#include "ui/MixView.h"
#include "ui/SoundView.h"

namespace monad {
namespace erase {

using namespace theme;

namespace {

const SeqStep& StepAt(const UiState& s, int pad) {
    return PatternOf(s).tracks[s.track].steps[(s.seqPage * kPageSteps + pad) & (kSeqSteps - 1)];
}

}  // namespace

bool PadClears(const UiState& s, int pad) { return StepAt(s, pad).active || LockCount(StepAt(s, pad)) > 0; }

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "ERASE");
        std::snprintf(t.detail, sizeof t.detail, "while ERASE is held");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "PADS");
    const int pages = (PatternOf(s).tracks[s.track].length + kPageSteps - 1) / kPageSteps;
    if (pages > 1)
        std::snprintf(t.detail, sizeof t.detail, "page %d of %d, < and > turn", s.seqPage + 1, pages);
    else
        std::snprintf(t.detail, sizeof t.detail, "hit a pad to empty its step");
    return t;
}

Knob KnobOf(const UiState& s, int knob) {
    const int slot = EraseSlotOf(s.view, s.under, s.engine, s.soundPage, knob);
    if (slot < 0) return {};
    int steps = 0;
    for (const SeqStep& step : PatternOf(s).tracks[s.track].steps) steps += FindLock(step, slot) != nullptr;
    if (steps == 0) return {};
    UiState view = s;
    view.overlay = Overlay::None;
    Knob k = view.view == View::Mix ? mix::KnobOf(view, knob) : sound::KnobOf(view, knob);
    std::snprintf(k.text, sizeof k.text, "%d step%s", steps, steps == 1 ? "" : "s");
    k.steps = 0;
    k.bipolar = k.locked = false;
    k.value = float(steps) / float(kSeqSteps);
    return k;
}

void DrawSteps(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kPicture, kBlack);
    const SeqTrackPattern& pattern = PatternOf(s).tracks[s.track];
    const Color accent = Accent(s);
    Caption(fb, kLeft, 70, "THIS PAGE");
    fb.RoundFill({kLeft, 80, kWidth, 72}, kRadius, Shade(accent, 22));
    char name[40], detail[40];
    std::snprintf(name, sizeof name, "Track %c, pattern %d", TrackLetter(s.track), (s.bank.activePat[s.track] & 3) + 1);
    const int notes = copy::NotesIn(pattern), locks = copy::LocksIn(pattern);
    std::snprintf(detail, sizeof detail, "%d note%s, %d lock%s", notes, notes == 1 ? "" : "s", locks,
                  locks == 1 ? "" : "s");
    fb.Text(kFontTitle, kLeft + 12, 102, name, kText);
    fb.TextRight(kFontBody, kRight - 12, 102, detail, kDim);
    for (int i = 0; i < kPageSteps; ++i) {
        const int w = kWidth - 22, left = i * w / kPageSteps, right = (i + 1) * w / kPageSteps - 2;
        fb.Fill({kLeft + 12 + left, 118, right - left, 20}, PadClears(s, i) ? accent : Shade(accent, 35));
    }
    bool knobs = false;
    for (int i = 0; i < 8; ++i) knobs = knobs || KnobOf(s, i).name[0] != 0;
    fb.Text(kFontBody, kLeft, 172,
            knobs ? "Touching a knob with a name below clears its recording." : "A pad takes the note and the locks.", kDim);
}

// Pad 1 is at the bottom left, as on the controller.
void DrawPads(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kPicture, kBlack);
    for (int pad = 0; pad < kPageSteps; ++pad) {
        const Rect r{pad % 4 * kColumnW + 4, 154 - pad / 4 * 32, kColumnW - 8, 30};
        const SeqStep& step = StepAt(s, pad);
        const bool clears = PadClears(s, pad);
        fb.RoundFill(r, kRadius, clears ? Shade(kRecord, 30) : kPanel);
        char number[4];
        std::snprintf(number, sizeof number, "%d", pad + 1);
        fb.Text(kFontBodyBold, r.x + 8, r.y + 20, number, clears ? kText : kFaint);
        if (!clears) continue;
        const int locks = LockCount(step);
        char text[24] = {};
        if (!step.active)
            std::snprintf(text, sizeof text, "%d lock%s", locks, locks == 1 ? "" : "s");
        else
            std::snprintf(text, sizeof text, "%s%s", "note", locks > 0 ? ", locks" : "");
        fb.TextRight(kFontLabel, r.x + r.w - 8, r.y + 19, text, kText);
    }
}

}  // namespace erase
}  // namespace monad
