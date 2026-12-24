#include "ui/PerformView.h"

#include <cstdio>

namespace monad {
namespace perform {

namespace {
// Repeats, filters, pitch, and what changes who plays or where it goes.
Color PadColor(int pad) {
    if (IsStutter(pad)) return 0xFBBF24;
    if (pad == kLowPassThrow || pad == kHighPassThrow || pad == kBitcrush) return 0x38BDF8;
    if (pad == kOctaveDown || pad == kOctaveUp) return 0xA78BFA;
    if (pad == kDrumBreak || pad == kSoloThrow) return 0xFB7185;
    return 0x34D399;
}
}  // namespace

void DrawHeader(Framebuffer& fb, const UiState& s, int) {
    const Color accent = kTrackColors[s.track];
    fb.Fill(kHeader, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, accent);
    fb.Text(kFontHeader, 12, 18, "PERFORM", 0xF1F5F9);
    char text[40];
    std::snprintf(text, sizeof text, "SOLO, DELAY, CLOUDS: TRK %d", s.track + 1);
    fb.TextRight(kFontBody, kScreenW - 12, 18, text, accent);
}

void DrawPad(Framebuffer& fb, const UiState& s, int pad) {
    const Rect area = PadRect(pad);
    const Color color = PadColor(pad);
    const bool held = (s.throwHeld >> pad & 1) != 0;
    fb.Fill(area, 0x121520);
    fb.Fill(area, color, held ? 200 : 24);
    fb.Outline(area, color, held ? 255 : 90);
    fb.TextCentered(kFontBodyBold, area.x + area.w / 2, area.y + 26, ThrowName(pad), held ? 0x090A0F : 0xE2E8F0);
}

void DrawAmount(Framebuffer& fb, const UiState& s, int) {
    const int length = int(s.throwAmount * float(kAmount.w - 2) + 0.5f);
    fb.Fill(kAmount, 0x0C0E15);
    fb.Fill({kAmount.x + 1, kAmount.y + 1, length, kAmount.h - 2}, kTrackColors[s.track], 110);
    fb.Outline(kAmount, 0x1B2030);
    char text[24];
    std::snprintf(text, sizeof text, "%d%%", int(s.throwAmount * 100.0f + 0.5f));
    fb.Text(kFontBodyBold, kAmount.x + 12, kAmount.y + 20, "AMOUNT", 0xE2E8F0);
    fb.TextRight(kFontBodyBold, kAmount.x + kAmount.w - 12, kAmount.y + 20, text, 0xE2E8F0);
}

}  // namespace perform
}  // namespace monad
