#include "ui/PadView.h"

#include <algorithm>
#include <cstdio>

namespace monad {
namespace pad {

namespace {
constexpr Color kPanel = 0x0C0E15, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B;
constexpr float kPi = 3.14159265f;

int ClampTrack(int track) { return std::max(0, std::min(kNumTracks - 1, track)); }
Color Accent(const UiState& s) { return kTrackColors[ClampTrack(s.track)]; }

void Box(Framebuffer& fb, const Rect& r) {
    fb.Fill(r, kPanel);
    fb.Outline(r, kPanelEdge);
}

void Header(Framebuffer& fb, const char* left, const char* right, Color accent) {
    fb.Fill(kHeader, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, accent);
    fb.Text(kFontHeader, 12, 18, left, kText);
    fb.TextRight(kFontBody, kScreenW - 12, 18, right, accent);
}
}  // namespace

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    char status[48];
    std::snprintf(status, sizeof status, "TRK %d " MONAD_BULLET " %s",
                  ClampTrack(s.track) + 1, PadModeName(s.padMode));
    Header(fb, "PAD MODE & SCALE", status, Accent(s));
}

void DrawLeftCard(Framebuffer& fb, const UiState& s, int) {
    static constexpr const char* const kModeLabels[4] = {"PAD", "KEY", "CHORD", "STEP"};
    const Color accent = Accent(s);
    const int track = ClampTrack(s.track);

    Box(fb, kLeftCard);

    for (int i = 0; i < 4; ++i) {
        const Rect pill{24 + i * 110, 46, 102, 28};
        const bool active = int(s.padMode) == i;
        fb.Fill(pill, 0x12151F);
        if (active) fb.Fill(pill, accent, 42);
        fb.Outline(pill, active ? accent : 0x232838);
        fb.TextCentered(kFontBodyBold, pill.x + pill.w / 2, 64, kModeLabels[i],
                        active ? 0xFFFFFF : kDim);
    }

    const Rect leftBlock{24, 88, 208, 80};
    fb.Fill(leftBlock, 0x11141E);
    fb.Outline(leftBlock, kPanelEdge);
    fb.Text(kFontSmall, 34, 106, "KEY / SCALE", kDim);

    char keyScale[40];
    std::snprintf(keyScale, sizeof keyScale, "%s %s", RootName(s.brain.root),
                  ScaleName(s.brain.scale));
    fb.Text(kFontHeader, 34, 132, keyScale, kText);

    char chordBuf[32];
    std::snprintf(chordBuf, sizeof chordBuf, "CHORD: %s", ChordTypeName(s.brain.chord));
    fb.Text(kFontBodyBold, 34, 155, chordBuf, accent);

    const Rect rightBlock{248, 88, 208, 80};
    fb.Fill(rightBlock, 0x11141E);
    fb.Outline(rightBlock, kPanelEdge);
    fb.Text(kFontSmall, 258, 106, "VELOCITY / BRAIN", kDim);

    char velVal[16];
    if (s.fixedVel)
        std::snprintf(velVal, sizeof velVal, "ON (%d)", int(s.fixedVelocity * 127.0f + 0.5f));
    else
        std::snprintf(velVal, sizeof velVal, "OFF");
    char velBuf[32];
    std::snprintf(velBuf, sizeof velBuf, "FIXED VEL: %s", velVal);
    fb.Text(kFontBodyBold, 258, 131, velBuf, s.fixedVel ? 0x34D399 : 0x94A3B8);

    const bool follow = ((s.brain.followMask >> track) & 1u) != 0;
    char followBuf[32];
    std::snprintf(followBuf, sizeof followBuf, "FOLLOW BRAIN: %s", follow ? "YES" : "NO");
    fb.Text(kFontBodyBold, 258, 155, followBuf, follow ? accent : kDim);
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    char status[48];
    std::snprintf(status, sizeof status, "OCT %d " MONAD_BULLET " %s", s.octave,
                  EngineName(s.engine));
    Header(fb, "16-PAD MAP", status, Accent(s));
}

void DrawPadGrid(Framebuffer& fb, const UiState& s, int) {
    const Color accent = Accent(s);
    const bool tonal = s.padMode == PadMode::Keyboard || s.padMode == PadMode::Chords;

    Box(fb, kPadGrid);

    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            const int padIdx = (3 - r) * 4 + c;
            const Rect cell{23 + c * 110, 44 + r * 34, 104, 28};
            const bool isRoot = padIdx == 0;

            fb.Fill(cell, 0x121520);
            if (tonal) fb.Fill(cell, accent, 20);
            fb.Outline(cell, isRoot ? accent : 0x232838);

            char label[16];
            FormatPadLabel(s.padMode, padIdx, s.octave, s.engine, s.brain, label, sizeof label, s.seqPage);
            fb.TextCentered(kFontSmall, cell.x + cell.w / 2, cell.y + 18, label, 0xE2E8F0);
        }
    }
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const int track = ClampTrack(s.track);
    const Color accent = Accent(s);
    const int column = slot % 4, x = column * kEncoderW, cx = x + kEncoderW / 2;
    const bool touched = s.touchedEncoder == slot;
    const float value = std::max(
        0.0f, std::min(1.0f, PadOverlayEncoderValue(slot, s.brain, track, s.octave, s.fixedVel,
                                                    s.fixedVelocity, s.engine)));

    fb.Fill({x, kEncoderTop, kEncoderW, kEncoderH}, 0x0D0F16);
    fb.Fill({x, kEncoderTop, kEncoderW, 1}, 0x1D2230);
    if (column > 0) fb.Fill({x, 196, 1, 72}, 0x181C28);
    if (touched) {
        fb.Fill({x + 3, 195, kEncoderW - 6, 74}, accent, 24);
        fb.Outline({x + 3, 195, kEncoderW - 6, 74}, accent, 136);
    }

    const float start = kPi * 0.75f, sweep = kPi * 1.5f;
    fb.Arc(float(cx), 228.0f, 18.0f, start, start + sweep, 3.5f, 0x232838);
    fb.Arc(float(cx), 228.0f, 18.0f, start, start + sweep * value, touched ? 4.5f : 3.5f,
           touched ? 0xFFFFFF : accent);

    char text[16];
    FormatPadOverlayParam(slot, s.brain, track, s.octave, s.fixedVel, s.fixedVelocity, s.engine,
                          text, sizeof text);
    fb.TextCentered(kFontSmall, cx, 231, text, touched ? 0xFFFFFF : 0xCBD5E1);
    fb.TextCentered(kFontBodyBold, cx, 262, PadOverlayParamName(slot), touched ? accent : kDim);
}

}  // namespace pad
}  // namespace monad
