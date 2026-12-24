#include "ui/MixView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "ui/BrowserView.h"
#include "ui/SoundView.h"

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

static int FxSlotOf(int slot, const UiState& s) { return FxSlotAt(s.fxPage, slot - 4); }

bool KnobAutomated(int slot, const UiState& s) {
    static constexpr int kSlots[4] = {kLockLevel, kLockPan, kFxSend, kLockSendB};
    return slot < 4 && Automated(s, kSlots[slot]);
}

const char* ParamName(int slot, const UiState& s) {
    static const char* const names[4] = {"LEVEL", "PAN", "SEND A", "SEND B"};
    if (slot < 4) return names[slot];
    const int fx = FxSlotOf(slot, s);
    return fx == kPumpDepthKnob ? "PUMP" : fx == kNoKnob ? "" : FxParamName(fx);
}

float EncoderValue(int slot, const UiState& s) {
    if (slot == 0) return s.level[s.track];
    if (slot == 1) return s.pan[s.track];
    if (slot == 2) return s.params[kFxSend];
    if (slot == 3) return s.sendB[s.track];
    const int fx = FxSlotOf(slot, s);
    return fx == kPumpDepthKnob ? s.pump[s.track] : fx == kNoKnob ? 0.0f : s.fx[fx];
}

void FormatParam(int slot, const UiState& s, char* text, size_t size) {
    if (slot == 0)
        FormatLevel(s.level[s.track], text, size);
    else if (slot == 1)
        FormatPan(s.pan[s.track], text, size);
    else if (slot < 4 || FxSlotOf(slot, s) < 0)  // both sends and the pump are plain percentages
        monad::FormatParam(s.engine, kFxSend, EncoderValue(slot, s), text, size);
    else
        FormatFxParam(FxSlotOf(slot, s), EncoderValue(slot, s), text, size);
}

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    char text[32];
    std::snprintf(text, sizeof text, "TRK %d SELECTED", s.track + 1);
    Header(fb, "8-CH MIXER", text, kTrackColors[s.track]);
    sound::DrawAutoBadge(fb, s);
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    static const char* const names[kNumFxPages] = {"CLOUDS", "CLOUDS 2", "DELAY", "RETURNS & MASTER", "PUMP"};
    char text[32];
    if (s.fxPage < 2)
        std::snprintf(text, sizeof text, "SEND A " MONAD_BULLET " %s", FxModeName(FxModeIndex(s.fx[kFxMode])));
    else if (s.fxPage == 2)
        std::snprintf(text, sizeof text, "SEND B " MONAD_BULLET " %d ms", RepeatMs(s));
    else if (s.fxPage == kPumpPage)
        std::snprintf(text, sizeof text, "TRK %d DUCKS THE REST", PumpSource(s.fx[kPumpSource]) + 1);
    else
        std::snprintf(text, sizeof text, "LIMITER -0.3 dBFS");
    Header(fb, names[s.fxPage], text, kTrackColors[s.track]);
    for (int i = 0; i < kNumFxPages; ++i)
        fb.Fill({kScreenW / 2 - 28 + i * 12, 11, 6, 6}, i == s.fxPage ? kText : 0x334155);
}

int RepeatMs(const UiState& s) {
    const float bpm = s.pattern ? s.pattern->bpm : 120.0f;
    return int(DelaySteps(s.fx[kDelayTime]) * 15000.0f / std::max(kSeqMinBpm, bpm) + 0.5f);
}

// Shows what the knobs do, not the real grains. Those would have to be redrawn and sent all the time.
static void DrawGrains(Framebuffer& fb, const UiState& s) {
    const Color accent = kTrackColors[s.track];
    const float position = s.fx[kFxPosition], size = s.fx[kFxSize], density = s.fx[kFxDensity], texture = s.fx[kFxTexture];
    const auto shade = [&](int percent) {
        Color c = 0;
        for (int shift = 0; shift < 24; shift += 8) c |= ((accent >> shift & 255) * Color(percent) / 100) << shift;
        return c;
    };
    const float right = float(kPicture.x + kPicture.w - 16), width = float(kPicture.w - 32);
    const float playhead = right - position * width;  // the newest sound is on the right
    const int count = 4 + int(std::fabs(density - 0.5f) * 2.0f * 44.0f);
    uint32_t random = 12345;
    const auto next = [&] {
        random = random * 1103515245u + 12345u;
        return float(random >> 16 & 0x7FFF) / 32767.0f - 0.5f;
    };
    for (int i = 0; i < count; ++i) {
        const float x = playhead + next() * (24.0f + size * 120.0f), y = 111.0f + next() * (30.0f + texture * 76.0f);
        const float radius = 2.0f + size * 9.0f;
        fb.Disc(std::max(28.0f, std::min(452.0f, x)), y, radius, shade(30 + (i * 37) % 60));
    }
    fb.Fill({int(playhead), kPicture.y + 1, 1, kPicture.h - 2}, 0xE2E8F0);
    if (FreezeOn(s.fx[kFxFreeze])) fb.Text(kFontBodyBold, kPicture.x + 10, kPicture.y + 18, "FREEZE", 0x7DD3FC);
}

static void DrawRepeats(Framebuffer& fb, const UiState& s) {
    constexpr int middle = kPicture.y + kPicture.h / 2, left = kPicture.x + 16, height = 60;
    constexpr float kPixelsPerMs = 0.105f;  // four seconds across
    const float feedback = 0.95f * s.fx[kDelayFeedback], width = s.fx[kDelayWidth];
    fb.Fill({kPicture.x + 1, middle, kPicture.w - 2, 1}, 0x334155);
    fb.Text(kFontSmall, kPicture.x + 6, kPicture.y + 14, "L", kDim);
    fb.Text(kFontSmall, kPicture.x + 6, kPicture.y + kPicture.h - 6, "R", kDim);
    fb.Fill({left, middle - height / 2, 3, height}, 0xE2E8F0);  // the note itself
    float level = 1.0f;
    for (int i = 1; i < 64; ++i, level *= feedback) {
        const int x = left + int(float(i * RepeatMs(s)) * kPixelsPerMs);
        if (x > kPicture.x + kPicture.w - 8) break;
        const float loud = level * 0.5f * (1.0f + width), quiet = level * 0.5f * (1.0f - width);
        const int up = int((i & 1 ? loud : quiet) * float(height)), down = int((i & 1 ? quiet : loud) * float(height));
        if (up + down < 1) break;
        fb.Fill({x, middle - up, 4, up}, kTrackColors[s.track]);
        fb.Fill({x, middle + 1, 4, down}, kTrackColors[s.track]);
    }
}

// The level of the selected track over two beats, with the source playing on each beat.
static void DrawPump(Framebuffer& fb, const UiState& s) {
    constexpr int left = kPicture.x + 16, width = kPicture.w - 32, top = kPicture.y + 22, height = kPicture.h - 40;
    const bool source = PumpSource(s.fx[kPumpSource]) == s.track;
    const float beat = 60.0f / std::max(kSeqMinBpm, s.pattern ? s.pattern->bpm : 120.0f);
    const float release = PumpReleaseSeconds(s.fx[kPumpRelease]);
    for (int x = 0; x < width; x += 2) {
        const float seconds = std::fmod(float(2 * x) / float(width), 1.0f) * beat;
        const float open = source ? 1.0f : 1.0f - s.pump[s.track] * PumpCurve(seconds / release);
        const int h = std::max(1, int(open * float(height) + 0.5f));
        fb.Fill({left + x, top + height - h, 2, h}, kTrackColors[s.track], 70);
        fb.Fill({left + x, top + height - h, 2, 2}, kTrackColors[s.track]);
    }
    for (int i = 0; i < 2; ++i) fb.Fill({left + i * width / 2, top, 1, height}, 0xE2E8F0);
    if (source) fb.Text(kFontBody, left + 10, kPicture.y + 16, "THIS TRACK IS THE SOURCE", kDim);
}

void DrawPicture(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kPicture, 0x0C0E15);
    fb.Outline(kPicture, 0x1B2030);
    if (s.fxPage < 2)
        DrawGrains(fb, s);
    else if (s.fxPage == kPumpPage)
        DrawPump(fb, s);
    else
        DrawRepeats(fb, s);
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
    browser::DrawKnob(fb, s, slot, slot < 4 || FxSlotOf(slot, s) != kNoKnob, EncoderValue(slot, s), text, ParamName(slot, s));
    if (KnobAutomated(slot, s)) sound::DrawAutomatedDot(fb, slot);
}

}  // namespace mix
}  // namespace monad
