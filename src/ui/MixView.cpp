#include "ui/MixView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace monad {
namespace mix {

using namespace theme;

namespace {
constexpr float kRangeDb = 48.0f;         // of the meters
constexpr float kLimiterRangeDb = 24.0f;  // of the limiter's bar
constexpr int kStripW = 36, kMeterTop = 57, kMeterH = 96, kMeterBottom = kMeterTop + kMeterH;
constexpr int kBarX = kLeft + 60, kBarW = kRight - kBarX;

float Db(float gain) { return 20.0f * std::log10(std::max(gain, 1e-6f)); }

int MeterPixels(float peak, int length) {
    const float part = 1.0f + Db(peak) / kRangeDb;
    return int(std::max(0.0f, std::min(1.0f, part)) * float(length) + 0.5f);
}

int FxSlotOf(int slot, const UiState& s) { return FxSlotAt(s.fxPage, slot - 4); }
}  // namespace

Channel ChannelOf(const UiState& s, int track) {
    Channel c;
    c.selected = s.track == track;
    c.solo = (s.soloTracks >> track & 1) != 0;
    c.muted = (s.mutedTracks >> track & 1) != 0;
    c.silent = s.soloTracks != 0 ? !c.solo : c.muted;
    c.meter = s.audio ? MeterPixels(s.audio->meter[track], kMeterH) : 0;
    c.level = int(s.level[track] * float(kMeterH) + 0.5f);
    c.pan = int(s.pan[track] * float(kStripW) + 0.5f);
    return c;
}

int BarLength(const UiState& s, int bar) {
    if (!s.audio) return 0;
    if (bar < 2) return MeterPixels(s.audio->output[bar], kBarW);
    const float part = std::min(1.0f, -Db(s.audio->limiterGain) / kLimiterRangeDb);
    return int(std::max(0.0f, part) * float(kBarW) + 0.5f);
}

int RepeatMs(const UiState& s) {
    const float bpm = s.pattern ? s.pattern->bpm : 120.0f;
    return int(DelaySteps(s.fx[kDelayTime]) * 15000.0f / std::max(kSeqMinBpm, bpm) + 0.5f);
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "MIXER");
        std::snprintf(t.detail, sizeof t.detail, "%s", EngineTitle(s.engine));
        return t;
    }
    static const char* const names[kNumFxPages] = {"CLOUDS", "CLOUDS", "DELAY", "MASTER", "PUMP"};
    std::snprintf(t.text, sizeof t.text, "%s", names[s.fxPage]);
    if (s.fxPage < 2) {
        const bool frozen = FreezeOn(s.fx[kFxFreeze]);
        std::snprintf(t.detail, sizeof t.detail, "%s%s", FxModeName(FxModeIndex(s.fx[kFxMode])), frozen ? ", FROZEN" : "");
        if (frozen) t.color = kNotice;
    } else if (s.fxPage == 2) {
        std::snprintf(t.detail, sizeof t.detail, "repeats every %d ms", RepeatMs(s));
    } else if (s.fxPage == kPumpPage) {
        std::snprintf(t.detail, sizeof t.detail, "track %d ducks the others", PumpSource(s.fx[kPumpSource]) + 1);
    }
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    if (slot < 4) {
        static const char* const names[4] = {"LEVEL", "PAN", "SEND A", "SEND B"};
        static constexpr int locks[4] = {kLockLevel, kLockPan, kFxSend, kLockSendB};
        const float values[4] = {s.level[s.track], s.pan[s.track], s.params[kFxSend], s.sendB[s.track]};
        Knob k = MakeKnob(names[slot], values[slot], 0, slot == 1);
        if (slot == 0)
            FormatLevel(values[0], k.text, sizeof k.text);
        else if (slot == 1)
            FormatPan(values[1], k.text, sizeof k.text);
        else
            FormatParam(s.engine, kFxSend, values[slot], k.text, sizeof k.text);
        k.locked = Automated(s, locks[slot]);
        return k;
    }
    const int fx = FxSlotOf(slot, s);
    if (fx == kNoKnob) return {};
    if (fx == kPumpDepthKnob) {
        Knob k = MakeKnob("PUMP", s.pump[s.track]);
        FormatParam(s.engine, kFxSend, s.pump[s.track], k.text, sizeof k.text);
        return k;
    }
    const int steps = fx == kFxMode ? kNumFxModes : fx == kDelayTime ? kNumDelayTimes : fx == kFxFreeze ? 2 : fx == kPumpSource ? kNumTracks : 0;
    Knob k = MakeKnob(FxParamName(fx), s.fx[fx], steps, fx == kFxPitch || fx == kDelayTone || fx == kFxDensity);
    FormatFxParam(fx, s.fx[fx], k.text, sizeof k.text);
    if (fx == kPumpSource) std::snprintf(k.text, sizeof k.text, "%d", PumpSource(s.fx[fx]) + 1);
    if (fx == kDelayToClouds) std::snprintf(k.name, sizeof k.name, "DLY TO CLD");
    return k;
}

void DrawChannel(Framebuffer& fb, const UiState& s, int track) {
    const Channel c = ChannelOf(s, track);
    const Rect area = ChannelRect(track);
    const Color color = c.silent ? kFaint : kTrackColors[track];
    const Color meter = c.silent ? kLine : c.selected ? color : Shade(color, 65);
    const int x = area.x + (kChannelW - kStripW) / 2;
    fb.Fill(area, kBlack);
    if (c.selected) fb.RoundFill({x - 8, area.y, kStripW + 16, area.h}, 4, Shade(kTrackColors[track], 24));

    fb.RoundFill({x, kMeterTop, kStripW, kMeterH}, 3, c.selected ? kBlack : kPanel);
    fb.Fill({x + 4, kMeterBottom - c.meter, kStripW - 8, c.meter}, meter);
    const int fader = std::max(kMeterTop, std::min(kMeterBottom - 3, kMeterBottom - 2 - c.level));
    fb.Fill({x, fader - 1, kStripW, 5}, kBlack);
    fb.Fill({x, fader, kStripW, 3}, kText);

    const int middle = kStripW / 2, pan = std::max(1, std::min(kStripW - 1, c.pan));
    fb.Fill({x, kMeterBottom + 6, kStripW, 3}, c.selected ? kBlack : kRaised);
    fb.Fill({x + std::min(pan, middle) - 1, kMeterBottom + 6, std::abs(pan - middle) + 2, 3}, kText);

    char text[4] = {char('1' + track), 0};
    const Rect label{x, area.y + area.h - 19, kStripW, 16};
    const int base = label.y + 13;
    if (c.solo) {
        fb.RoundFill(label, 3, kText);
        fb.Text(kFontLabel, x + 6, base, text, kBlack);
        fb.TextRight(kFontLabel, x + kStripW - 5, base, "S", kBlack);
    } else if (c.muted) {
        fb.Text(kFontLabel, x + 6, base, text, kFaint);
        fb.TextRight(kFontLabel, x + kStripW - 5, base, "M", kText);
    } else {
        if (c.selected) fb.RoundFill(label, 3, color);
        fb.TextCentered(kFontLabel, x + middle, base, text, c.selected ? kBlack : color);
    }
}

void DrawPages(Framebuffer& fb, const UiState& s, int) {
    static const char* const names[kNumFxPages] = {"CLOUDS 1", "CLOUDS 2", "DELAY", "MASTER", "PUMP"};
    fb.Fill(kPages, kBlack);
    Segments(fb, kPages, names, kNumFxPages, s.fxPage, Accent(s));
}

// Shows what the knobs do, not the real grains. Those would have to be redrawn and sent all the time.
static void DrawGrains(Framebuffer& fb, const UiState& s) {
    const float position = s.fx[kFxPosition], size = s.fx[kFxSize], density = s.fx[kFxDensity], texture = s.fx[kFxTexture];
    const float right = float(kRight - 14), width = float(kWidth - 28);
    const float playhead = right - position * width;  // the newest sound is on the right
    const int count = 4 + int(std::fabs(density - 0.5f) * 2.0f * 44.0f);
    uint32_t random = 12345;
    const auto next = [&] {
        random = random * 1103515245u + 12345u;
        return float(random >> 16 & 0x7FFF) / 32767.0f - 0.5f;
    };
    fb.Fill({int(playhead), kEffect.y, 2, kEffect.h}, kLine);
    for (int i = 0; i < count; ++i) {
        const float x = playhead + next() * (24.0f + size * 120.0f);
        const float y = float(kEffect.y + kEffect.h / 2) + next() * (20.0f + texture * 58.0f);
        fb.Disc(std::max(float(kLeft + 12), std::min(float(kRight - 12), x)), y, 2.0f + size * 9.0f, Accent(s), 60 + i * 37 % 120);
    }
}

static void DrawRepeats(Framebuffer& fb, const UiState& s) {
    constexpr int middle = kEffect.y + kEffect.h / 2, left = kEffect.x + 24, height = kEffect.h / 2 - 6;
    constexpr float kPixelsPerMs = 0.105f;  // four seconds across
    const float feedback = 0.95f * s.fx[kDelayFeedback], width = s.fx[kDelayWidth];
    fb.Fill({kEffect.x, middle, kEffect.w, 1}, kLine);
    fb.Text(kFontSmall, kEffect.x + 8, kEffect.y + 14, "L", kFaint);
    fb.Text(kFontSmall, kEffect.x + 8, kEffect.y + kEffect.h - 7, "R", kFaint);
    fb.RoundFill({left, middle - height, 6, 2 * height + 1}, 2, kText);  // the note itself
    float level = 1.0f;
    for (int i = 1; i < 64; ++i, level *= feedback) {
        const int x = left + int(float(i * RepeatMs(s)) * kPixelsPerMs);
        if (x > kEffect.x + kEffect.w - 10) break;
        const float loud = level * 0.5f * (1.0f + width), quiet = level * 0.5f * (1.0f - width);
        const int up = int((i & 1 ? loud : quiet) * float(height)), down = int((i & 1 ? quiet : loud) * float(height));
        if (up + down < 1) break;
        fb.RoundFill({x, middle - up, 6, up}, 2, Accent(s));
        fb.RoundFill({x, middle + 1, 6, down}, 2, Accent(s));
    }
}

// The level of the selected track over two beats, with the source playing on each beat.
static void DrawPump(Framebuffer& fb, const UiState& s) {
    constexpr int top = kEffect.y + 14, bottom = kEffect.y + kEffect.h, points = kEffect.w / 2 + 1;
    const bool source = PumpSource(s.fx[kPumpSource]) == s.track;
    const float beat = 60.0f / std::max(kSeqMinBpm, s.pattern ? s.pattern->bpm : 120.0f);
    const float release = PumpReleaseSeconds(s.fx[kPumpRelease]);
    if (source) {
        fb.TextCentered(kFontTitle, kScreenW / 2, kEffect.y + 48, "THIS TRACK IS THE SOURCE", kDim);
        fb.TextCentered(kFontBody, kScreenW / 2, kEffect.y + 67, "Select another track to set how far it ducks.", kFaint);
        return;
    }
    Point line[points];
    for (int i = 0; i < points; ++i) {
        const float seconds = std::fmod(2.0f * float(i) / float(points), 1.0f) * beat;
        const float open = 1.0f - s.pump[s.track] * PumpCurve(seconds / release);
        line[i] = {float(kEffect.x + 2 * i), float(bottom) - open * float(bottom - top)};
    }
    fb.Area(line, points, float(bottom), Accent(s), 72);
    fb.Polyline(line, points, 2.0f, Accent(s));
    for (int i = 0; i < 2; ++i)
        fb.Fill({kEffect.x + i * kEffect.w / 2, kEffect.y, 2, kEffect.h}, kTrackColors[PumpSource(s.fx[kPumpSource])]);
}

void DrawEffect(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kEffect, kBlack);
    fb.RoundFill(kEffect, 4, kPanel);
    if (s.fxPage < 2)
        DrawGrains(fb, s);
    else if (s.fxPage == kPumpPage)
        DrawPump(fb, s);
    else
        DrawRepeats(fb, s);
    fb.RoundCorners(kEffect, kRadius, kBlack);
}

void DrawBar(Framebuffer& fb, const UiState& s, int bar) {
    static const char* const names[kMasterBars] = {"LEFT", "RIGHT", "LIMITER"};
    constexpr int kBarH = 22;
    const Rect area = BarRect(bar);
    const int length = BarLength(s, bar), y = area.y + 2;
    fb.Fill(area, kBlack);
    fb.Text(kFontLabel, area.x, y + 15, names[bar], kDim);
    fb.RoundFill({kBarX, y, kBarW, kBarH}, 3, kPanel);
    if (bar < 2) {
        const int hot = kBarW - kBarW / 8;  // the last 6 dB
        fb.Fill({kBarX, y, std::min(length, hot), kBarH}, Accent(s));
        fb.Fill({kBarX + hot, y, std::max(0, length - hot), kBarH}, kNotice);
    } else {  // grows from the right, because it shows what is taken away
        fb.Fill({kBarX + kBarW - length, y, length, kBarH}, kNotice);
    }
    for (int i = 1; i < 4; ++i) {
        const int x = kBarX + i * kBarW / 4;
        fb.Fill({x, y, 1, kBarH}, kBlack);
        char text[8];
        std::snprintf(text, sizeof text, "%d", (i - 4) * (bar == 2 ? 6 : 12));
        if (bar > 0) fb.TextCentered(kFontSmall, x, y + kBarH + 13, text, kFaint);
    }
}

}  // namespace mix
}  // namespace monad
