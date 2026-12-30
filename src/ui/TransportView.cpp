#include "ui/TransportView.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace monad {
namespace transport {

using namespace theme;

namespace {
PatternState WithRepeat(const UiState& s) {
    PatternState p = PatternOf(s);
    p.repeat.enabled = s.noteRepeat;
    p.repeat.rate = s.repeatRate;
    p.repeat.gate = s.repeatGate;
    p.repeat.velocity = s.repeatVel;
    return p;
}

float Limit(float v) { return std::max(0.0f, std::min(1.0f, v)); }
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        static const char* const targets[4] = {"tempo", "swing", "volume", "repeat rate"};
        std::snprintf(t.text, sizeof t.text, "TEMPO & LEVEL");
        std::snprintf(t.detail, sizeof t.detail, "4D encoder: %s", targets[s.transportFocus & 3]);
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "NOTE REPEAT");
    std::snprintf(t.detail, sizeof t.detail, "%s", s.noteRepeat ? "ON" : "OFF");
    if (s.noteRepeat) t.color = kPlay;
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    static constexpr int steps[kNumEncoders] = {0, 0, 0, 2, int(RepeatRate::Count), 0, 0, int(StripMode::Count)};
    const PatternState pat = WithRepeat(s);
    Knob k = MakeKnob(TransportOverlayParamName(slot),
                      TransportOverlayEncoderValue(slot, pat, s.masterVolume, s.follow, s.stripMode), steps[slot]);
    FormatTransportOverlayParam(slot, pat, s.masterVolume, s.follow, s.stripMode, k.text, sizeof k.text);
    static constexpr int kTurned[4] = {0, 1, 2, 4};  // by the 4D encoder, for each button that opens the page
    k.marked = slot == kTurned[s.transportFocus & 3];
    return k;
}

void DrawTempo(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kTempo, kBlack);
    const PatternState& pat = PatternOf(s);
    char text[16];
    std::snprintf(text, sizeof text, "%.1f", double(std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pat.bpm))));
    fb.Text(kFontHuge, kTempo.x - 2, kTempo.y + 52, text, kText);
    fb.Text(kFontLabel, kTempo.x + TextWidth(kFontHuge, text) + 4, kTempo.y + 52, "BPM", kDim);

    // Sixteen steps. Swing makes every second one late.
    constexpr int kTicksY = kTempo.y + 84, kTicksH = 28;
    const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pat.swing)), step = float(kTempo.w) / 16.0f;
    fb.Text(kFontLabel, kTempo.x, kTicksY - 8, "SWING", kDim);
    for (int i = 0; i < 16; ++i) {
        const float late = i & 1 ? swing * 0.5f * step : 0.0f;
        const int x = kTempo.x + int((float(i) * step + late) + 0.5f), h = i % 4 == 0 ? kTicksH : i & 1 ? kTicksH / 2 : kTicksH * 3 / 4;
        fb.Fill({x, kTicksY + kTicksH - h, 3, h}, i & 1 ? Accent(s) : i % 4 == 0 ? kText : kFaint);
    }
    fb.Fill({kTempo.x, kTicksY + kTicksH + 3, kTempo.w, 1}, kLine);
}

void DrawMaster(Framebuffer& fb, const UiState& s, int) {
    Level(fb, kMaster, "OUTPUT", s.masterVolume, Accent(s));
}

void DrawFollow(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kFollow, kBlack);
    const auto lamp = [&](int y, const char* name, bool on, const char* text, Color fill, Color ink) {
        const Rect r{kFollow.x, y, kFollow.w, 61};
        fb.RoundFill(r, 4, on ? fill : kPanel);
        fb.Text(kFontTitle, r.x + 8, r.y + 27, name, on ? ink : kDim);
        fb.Text(kFontBody, r.x + 8, r.y + 46, on ? text : "off", on ? ink : kFaint);
    };
    lamp(kFollow.y, "REC", s.rec, "records pads", kRecord, kBlack);
    lamp(kFollow.y + 69, "FOLLOW", s.follow, "the screen does", kRaised, kText);
}

void DrawRates(Framebuffer& fb, const UiState& s, int) {
    const char* names[int(RepeatRate::Count)];
    for (int i = 0; i < int(RepeatRate::Count); ++i) names[i] = RepeatRateName(RepeatRate(i));
    fb.Fill(kRates, kBlack);
    Segments(fb, kRates, names, int(RepeatRate::Count), int(s.repeatRate), Accent(s));
}

void DrawPulses(Framebuffer& fb, const UiState& s, int) {
    // One bar of held notes: how often, how long and how loud.
    fb.Fill(kPulses, kBlack);
    fb.RoundFill(kPulses, 4, kPanel);
    const int count = std::max(1, int(16.0 / RepeatRateSteps(s.repeatRate) + 0.5));
    const int h = std::max(3, int(Limit(s.repeatVel) * float(kPulses.h - 10) + 0.5f));
    const float step = float(kPulses.w - 16) / (float(count - 1) + Limit(s.repeatGate));
    for (int i = 0; i < count; ++i) {
        const int x = kPulses.x + 8 + int(float(i) * step), w = std::max(2, int(Limit(s.repeatGate) * step));
        fb.RoundFill({x, kPulses.y + kPulses.h - 5 - h, w, h}, 2, s.noteRepeat ? Accent(s) : kFaint);
    }
}

void DrawStripModes(Framebuffer& fb, const UiState& s, int) {
    const char* names[int(StripMode::Count)];
    for (int i = 0; i < int(StripMode::Count); ++i) names[i] = StripModeName(StripMode(i));
    fb.Fill(kStripModes, kBlack);
    Segments(fb, kStripModes, names, int(StripMode::Count), int(s.stripMode), Accent(s));
}

void DrawStrip(Framebuffer& fb, const UiState& s, int) {
    // The 25 lights above the touch strip.
    constexpr int kLights = 25;
    fb.Fill(kStrip, kBlack);
    const bool touched = s.stripPos >= 0.0f;
    const int at = int((touched ? Limit(s.stripPos) : 0.5f) * float(kLights - 1) + 0.5f);
    for (int i = 0; i < kLights; ++i) {
        // As the lights of the controller: these do nothing in the middle.
        const bool middle = s.stripMode == StripMode::Pitch || s.stripMode == StripMode::Mod ||
                            (s.stripMode == StripMode::Perform && s.stripEffect == 0);
        bool lit = !touched && middle && i == kLights / 2;
        if (touched && middle)
            lit = i >= std::min(kLights / 2, at) && i <= std::max(kLights / 2, at);
        else if (touched && s.stripMode == StripMode::Notes)
            lit = std::abs(i - at) <= 1;
        else if (touched)
            lit = i <= at;
        const int left = i * (kStrip.w + 3) / kLights, right = (i + 1) * (kStrip.w + 3) / kLights - 3;
        fb.RoundFill({kStrip.x + left, kStrip.y + 3, right - left, 14}, 2, touched && i == at ? kText : lit ? Accent(s) : kRaised);
    }
}

}  // namespace transport
}  // namespace monad
