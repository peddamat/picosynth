#include "ui/PerformView.h"

#include <cstdio>
#include <cstring>

namespace monad {
namespace perform {

using namespace theme;

namespace {
// Repeats, filters, pitch, and what changes who plays or where it goes.
Color PadColor(int pad) {
    if (pad >= kDrumThrows) return kTrackColors[pad >= kRestThrows ? 2 : 1];
    if (IsStutter(pad)) return kTrackColors[4];
    if (pad == kLowPassThrow || pad == kHighPassThrow || pad == kBitcrush) return kTrackColors[0];
    if (pad == kOctaveDown || pad == kOctaveUp) return kTrackColors[2];
    if (pad == kDrumBreak || pad == kSoloThrow) return kTrackColors[1];
    return kTrackColors[3];
}
}  // namespace

Title TitleOf(const UiState& s, int) {
    Title t;
    std::snprintf(t.text, sizeof t.text, "PERFORM %d", s.throwPage + 1);
    if (s.throwPage > 0) {
        std::snprintf(t.detail, sizeof t.detail, "lower pads: drums. Upper: the rest");
        return t;
    }
    std::snprintf(t.detail, sizeof t.detail, "SOLO, DELAY and CLOUDS use track %c", TrackLetter(s.track));
    return t;
}

void DrawPad(Framebuffer& fb, const UiState& s, int place) {
    const Rect area = PadRect(place);
    const int pad = s.throwPage * kThrowPads + place;
    const Color color = PadColor(pad);
    const bool held = (s.throwHeld >> pad & 1) != 0;
    fb.Fill(area, kBlack);
    fb.RoundFill(area, 4, held ? color : Shade(color, 24));
    // "REPEAT 1/8": what it does small, and the difference between the pads large.
    const char* const name = ThrowName(pad);
    const bool two = std::strncmp(name, "REPEAT", 6) == 0 || pad == kOctaveDown || pad == kOctaveUp;
    const char* const last = two ? std::strrchr(name, ' ') : nullptr;
    if (last) {
        char first[16];
        std::snprintf(first, sizeof first, "%.*s", int(last - name), name);
        fb.Text(kFontSmall, area.x + 8, area.y + 14, first, held ? kBlack : color);
        const char* const rest = pad == kOctaveDown ? "DOWN" : pad == kOctaveUp ? "UP" : last + 1;
        fb.Text(kFontTitle, area.x + 8, area.y + 32, rest, held ? kBlack : kText);
    } else {
        fb.Text(kFontBodyBold, area.x + 8, area.y + 25, name, held ? kBlack : kText);
    }
    // Recorded.
    if (PatternOf(s).lane.Any() >> pad & 1) fb.Fill({area.x + area.w - 12, area.y + 6, 6, 6}, held ? kBlack : kText);
}

void DrawAmount(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kAmount, kBlack);
    char text[24];
    std::snprintf(text, sizeof text, "%d%%", int(s.throwAmount * 100.0f + 0.5f));
    fb.Text(kFontLabel, kAmount.x, kAmount.y + 14, "AMOUNT", kDim);
    fb.Text(kFontBody, kAmount.x + TextWidth(kFontLabel, "AMOUNT") + 10, kAmount.y + 14, "touch strip", kFaint);
    Hint(fb, kAmount.x + 200, kAmount.y + 14, "< >", "more effects");
    fb.TextRight(kFontTitle, kAmount.x + kAmount.w, kAmount.y + 15, text, kText);
    fb.Fill({kAmount.x, kAmount.y + 22, kAmount.w, 4}, kRaised);
    fb.Fill({kAmount.x, kAmount.y + 22, int(s.throwAmount * float(kAmount.w) + 0.5f), 4}, Accent(s));
}

}  // namespace perform
}  // namespace monad
