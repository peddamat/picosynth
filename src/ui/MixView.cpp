#include "ui/MixView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "ui/BrowserView.h"

namespace monad {
namespace mix {

namespace {
constexpr Color kPanel = 0x121520, kPanelEdge = 0x1E2333, kText = 0xF1F5F9, kDim = 0x64748B;
constexpr float kRangeDb = 48.0f;         // of the meters
constexpr float kLimiterRangeDb = 24.0f;  // of the limiter's bar
constexpr int kMeterH = 104, kMeterBottom = 148;
constexpr int kBarX = 76, kBarW = 384;

float Db(float gain) { return 20.0f * std::log10(std::max(gain, 1e-6f)); }

int MeterPixels(float peak, int length) {
    const float part = 1.0f + Db(peak) / kRangeDb;
    return int(std::max(0.0f, std::min(1.0f, part)) * float(length) + 0.5f);
}

void Header(Framebuffer& fb, const char* left, const char* right, Color accent) {
    fb.Fill(kHeader, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, accent);
    fb.Text(kFontHeader, 12, 18, left, kText);
    fb.TextRight(kFontBody, kScreenW - 12, 18, right, accent);
}
}  // namespace

Channel ChannelOf(const UiState& s, int track) {
    Channel c;
    c.selected = s.track == track;
    c.solo = (s.soloTracks >> track & 1) != 0;
    c.silent = s.soloTracks != 0 ? !c.solo : (s.mutedTracks >> track & 1) != 0;
    c.meter = s.audio ? MeterPixels(s.audio->meter[track], kMeterH) : 0;
    c.level = int(s.level[track] * float(kMeterH) + 0.5f);
    c.pan = int(s.pan[track] * float(kChannelW - 20) + 0.5f);
    return c;
}

int BarLength(const UiState& s, int bar) {
    if (!s.audio) return 0;
    if (bar < 2) return MeterPixels(s.audio->output[bar], kBarW);
    const float part = std::min(1.0f, -Db(s.audio->limiterGain) / kLimiterRangeDb);
    return int(std::max(0.0f, part) * float(kBarW) + 0.5f);
}

const char* ParamName(int slot) {
    static const char* const names[8] = {"LEVEL", "PAN", "SEND A", "SEND B", "", "", "", ""};
    return names[slot & 7];
}

bool KnobUsed(int slot) { return slot < 3; }

float EncoderValue(int slot, const UiState& s) {
    if (slot == 0) return s.level[s.track];
    if (slot == 1) return s.pan[s.track];
    return slot == 2 ? s.params[kFxSend] : 0.0f;
}

void FormatParam(int slot, const UiState& s, char* text, size_t size) {
    text[0] = 0;
    if (slot == 0)
        FormatLevel(s.level[s.track], text, size);
    else if (slot == 1)
        FormatPan(s.pan[s.track], text, size);
    else if (slot == 2)
        monad::FormatParam(s.engine, kFxSend, s.params[kFxSend], text, size);
}

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    char text[32];
    std::snprintf(text, sizeof text, "TRK %d SELECTED", s.track + 1);
    Header(fb, "8-CH MIXER", text, kTrackColors[s.track]);
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    Header(fb, "MASTER", "LIMITER -0.3 dBFS", kTrackColors[s.track]);
}

void DrawChannel(Framebuffer& fb, const UiState& s, int track) {
    const Channel c = ChannelOf(s, track);
    const Rect area = ChannelRect(track);
    const Color color = kTrackColors[track];
    const int x = area.x;
    fb.Fill(area, 0x090A0F);
    if (c.selected) fb.Fill({x + 2, area.y, kChannelW - 4, area.h}, color, 22);

    fb.Fill({x + 14, 42, kChannelW - 28, 108}, kPanel);
    fb.Fill({x + 16, kMeterBottom - c.meter, kChannelW - 32, c.meter}, c.silent ? 0x334155 : color);
    const int fader = std::min(kMeterBottom - 2, kMeterBottom - 1 - c.level);
    fb.Fill({x + 10, fader, kChannelW - 20, 2}, 0xE2E8F0);

    fb.Fill({x + 8, 156, kChannelW - 16, 4}, kPanelEdge);
    fb.Fill({x + 8 + c.pan, 155, 4, 6}, 0xE2E8F0);

    const char number[3] = {'T', char('1' + track), 0};
    const char* const text = c.solo ? "S" : c.silent ? "M" : number;
    const Color label = c.solo ? 0xFBBF24 : c.silent ? 0xFB7185 : c.selected ? 0xFFFFFF : 0x94A3B8;
    fb.TextCentered(kFontBodyBold, x + kChannelW / 2, 178, text, label);
}

void DrawBar(Framebuffer& fb, const UiState& s, int bar) {
    static const char* const names[kMasterBars] = {"OUT L", "OUT R", "LIMITER"};
    const Rect area = BarRect(bar);
    const int length = BarLength(s, bar), y = area.y + 12;
    fb.Fill(area, 0x0C0E15);
    fb.Outline(area, 0x1B2030);
    fb.Text(kFontSmall, area.x + 8, area.y + 25, names[bar], kDim);
    fb.Fill({kBarX, y, kBarW, 20}, kPanel);
    if (bar < 2)
        fb.Fill({kBarX, y, length, 20}, kTrackColors[s.track]);
    else  // grows from the right, because it shows what is taken away
        fb.Fill({kBarX + kBarW - length, y, length, 20}, 0xFB7185);
    for (int i = 1; i < 4; ++i) fb.Fill({kBarX + i * kBarW / 4, y, 1, 20}, 0x334155);  // 12 dB, or 6 for the limiter
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    char text[16];
    FormatParam(slot, s, text, sizeof text);
    browser::DrawKnob(fb, s, slot, KnobUsed(slot), EncoderValue(slot, s), text, ParamName(slot));
}

}  // namespace mix
}  // namespace monad
