#include "ui/ShiftView.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "ui/ShiftPads.h"

namespace monad {
namespace shift {

using namespace theme;

namespace {

constexpr int kFirstLine = 74, kLineStep = 25, kKeyH = 16, kColumn2 = kScreenW / 2 + 12;

// A key and what it does, as theme::Hint, but without its ground when it does nothing now. Returns where it ends.
int Key(Framebuffer& fb, int x, int baseline, const char* key, bool works, int height = kKeyH) {
    const int w = TextWidth(kFontLabel, key) + 11;
    if (works) fb.RoundFill({x, baseline - 12, w, height}, 3, kRaised);
    fb.Text(kFontLabel, x + 6, baseline, key, works ? kText : kFaint);
    return x + w + 7;
}

}  // namespace

int ButtonCells(const UiState& s, Cell (&cells)[kNumShiftButtons]) {
    int count = 0;
    for (int i = 0; i < kNumShiftButtons; ++i) {
        const ShiftButton& b = ShiftButtonAt(i);
        const bool works = b.works(s);
        // The 4D push does something else on each page, and nothing on most: only what it does here is shown.
        if (b.button == Button::NavPush && !works) continue;
        if (b.button == Button::Settings && !works) continue;  // only where there is a log
        if (count > 0 && std::strcmp(cells[count - 1].key, b.key) == 0) {
            cells[count - 1].works |= works;
            continue;
        }
        cells[count++] = {b.key, b.name, works};
    }
    return count;
}

int PadLines(PadLine (&lines)[4]) {
    int count = 0;
    for (int row = 3; row >= 0; --row) {
        PadLine line{};
        for (int pad = row * 4; pad < row * 4 + 4; ++pad)
            if (ShiftPadOf(pad).edit != PadEdit::None) line.pads[line.count++] = pad;
        if (line.count == 0) continue;
        std::snprintf(line.key, sizeof line.key, "%d-%d", line.pads[0] + 1, line.pads[line.count - 1] + 1);
        lines[count++] = line;
    }
    return count;
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    std::snprintf(t.text, sizeof t.text, "%s", screen == 0 ? "WITH SHIFT" : "PADS");
    static constexpr const char* kAbout[] = {"about the pattern", "about this step", "about this scene", "not on this page"};
    std::snprintf(t.detail, sizeof t.detail, "%s", screen == 0 ? "as printed on the buttons" : kAbout[int(PadEditsOn(s.overlay))]);
    return t;
}

void DrawButtons(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kList, kBlack);
    Cell cells[kNumShiftButtons];
    const int count = ButtonCells(s, cells);
    // As many lines as it takes, and closer together if they are many.
    const int lines = std::max(5, (count + 1) / 2);
    const int step = std::min(kLineStep, (kBottom - kFirstLine) / (lines - 1)), height = std::min(kKeyH, step - 1);
    for (int i = 0; i < count && i < 2 * lines; ++i) {
        const int x = i < lines ? kLeft : kColumn2, y = kFirstLine - (kKeyH - height) + i % lines * step;
        const int at = Key(fb, x, y, cells[i].key, cells[i].works, height);
        fb.Text(kFontBody, at, y, cells[i].name, cells[i].works ? kText : kFaint);
    }
}

void DrawPads(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kList, kBlack);
    const uint16_t working = WorkingShiftPads(s), offered = OfferedShiftPads(s);
    PadLine lines[4];
    const int count = PadLines(lines);
    int y = kFirstLine;
    for (int i = 0; i < count; ++i, y += kLineStep) {
        bool any = false;
        for (int k = 0; k < lines[i].count; ++k) any |= (working >> lines[i].pads[k] & 1) != 0;
        int x = Key(fb, kLeft, y, lines[i].key, any);
        for (int k = 0; k < lines[i].count; ++k) {
            const int pad = lines[i].pads[k];
            if (k > 0) {
                fb.Text(kFontBody, x, y, ",", kFaint);
                x += TextWidth(kFontBody, ", ");
            }
            fb.Text(kFontBody, x, y, ShiftPadOf(pad).says,
                    (working >> pad & 1) != 0 ? kText : (offered >> pad & 1) != 0 ? kDim : kFaint);
            x += TextWidth(kFontBody, ShiftPadOf(pad).says);
        }
    }
    fb.Text(kFontBody, kLeft, kFirstLine + 4 * kLineStep, "Dim pads have nothing to do now. Knobs move in fine steps.", kDim);
}

}  // namespace shift
}  // namespace monad
