#include "ui/TransportView.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace monad {
namespace transport {

namespace {
constexpr Color kPanel = 0x0D1018, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B;
constexpr float kPi = 3.14159265f;

int ClampTrack(int track) { return std::max(0, std::min(kNumTracks - 1, track)); }
Color Accent(const UiState& s) { return kTrackColors[ClampTrack(s.track)]; }

const PatternState& PatternOf(const UiState& s) {
    if (s.pattern) return *s.pattern;
    static const PatternState kDefault = [] {
        PatternState p{};
        InitDefaultPatterns(p);
        return p;
    }();
    return kDefault;
}

PatternState EffectivePattern(const UiState& s) {
    PatternState p = PatternOf(s);
    p.repeat.enabled = s.noteRepeat;
    p.repeat.rate = s.repeatRate;
    p.repeat.gate = s.repeatGate;
    p.repeat.velocity = s.repeatVel;
    return p;
}

bool Playing(const UiState& s) {
    return (s.audio && s.audio->seqPlaying) || (s.pattern && s.pattern->playing);
}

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

void Pill(Framebuffer& fb, const Rect& r, const char* label, const char* sub, bool on, Color col) {
    fb.Fill(r, 0x12151F);
    if (on) fb.Fill(r, col, 40);
    fb.Outline(r, on ? col : 0x232838);
    if (sub && sub[0] != '\0') {
        fb.TextCentered(kFontBodyBold, r.x + r.w / 2, r.y + 15, label, on ? 0xFFFFFF : kDim);
        fb.TextCentered(kFontSmall, r.x + r.w / 2, r.y + 30, sub, on ? col : 0x475569);
    } else {
        fb.TextCentered(kFontBodyBold, r.x + r.w / 2, r.y + r.h / 2 + 4, label, on ? 0xFFFFFF : kDim);
    }
}
}  // namespace

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    static constexpr const char* const kFocusNames[4] = {"BPM", "SWING", "MASTER", "RATE"};
    const char* focus = kFocusNames[s.transportFocus & 3];
    char right[48];
    std::snprintf(right, sizeof right, "4D: %s", focus);
    Header(fb, "TRANSPORT & TEMPO", right, Accent(s));
}

void DrawTempoCard(Framebuffer& fb, const UiState& s, int) {
    const PatternState& pat = PatternOf(s);
    const Color accent = Accent(s);
    Box(fb, kTempoCard);
    fb.Text(kFontSmall, 22, 52, "MASTER TEMPO (BPM)", kDim);

    const float bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pat.bpm));
    char bpmText[24];
    std::snprintf(bpmText, sizeof bpmText, "%.1f", double(bpm));
    fb.Text(kFontHeader, 22, 86, bpmText, 0xF8FAFC);

    const Rect tapRect{166, 44, 60, 22};
    fb.Fill(tapRect, 0x141824);
    fb.Outline(tapRect, accent);
    fb.TextCentered(kFontSmall, tapRect.x + tapRect.w / 2, tapRect.y + 14, "TAP", 0xF8FAFC);

    fb.Text(kFontSmall, 22, 118, Playing(s) ? "CLOCK: INT  RUNNING" : "CLOCK: INT  STOPPED",
            Playing(s) ? 0x34D399 : 0x94A3B8);
}

void DrawStatusPills(Framebuffer& fb, const UiState& s, int) {
    const bool playing = Playing(s);
    Pill(fb, {12, 140, 70, 40}, "REC", s.rec ? "ARMED" : "OFF", s.rec, 0xFB7185);
    Pill(fb, {88, 140, 72, 40}, "FOLLOW", s.follow ? "LOCKED" : "FREE", s.follow, 0x34D399);
    Pill(fb, {166, 140, 70, 40}, "STOP", playing ? "RUN" : "HALTED", !playing, 0xFBBF24);
}

void DrawMetersCard(Framebuffer& fb, const UiState& s, int) {
    const PatternState& pat = PatternOf(s);
    const Color accent = Accent(s);
    Box(fb, kMetersCard);

    const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pat.swing));
    const float swingFrac = swing / kSeqMaxSwing;
    char swText[32];
    std::snprintf(swText, sizeof swText, "SWING: %d%%", int(swing * 100.0f + 0.5f));
    fb.Text(kFontSmall, 256, 54, swText, 0x94A3B8);
    fb.Fill({256, 64, 202, 14}, 0x181C28);
    const int swW = int(202.0f * swingFrac + 0.5f);
    if (swW > 0) fb.Fill({256, 64, swW, 14}, accent);
    fb.Text(kFontSmall, 256, 92, "16TH GROOVE OFFSET", kDim);

    const float vol = std::max(0.0f, std::min(1.0f, s.masterVolume));
    char volText[32];
    std::snprintf(volText, sizeof volText, "MASTER OUT: %d%%", int(vol * 100.0f + 0.5f));
    fb.Text(kFontSmall, 256, 118, volText, 0x94A3B8);
    fb.Fill({256, 128, 202, 14}, 0x181C28);
    const int volW = int(202.0f * vol + 0.5f);
    if (volW > 0) fb.Fill({256, 128, volW, 14}, vol > 0.85f ? 0xFBBF24 : 0x34D399);

    char rptText[32];
    std::snprintf(rptText, sizeof rptText, "REPEAT: %s %s", s.noteRepeat ? "ON" : "OFF",
                  RepeatRateName(s.repeatRate));
    fb.Text(kFontSmall, 256, 162, rptText, s.noteRepeat ? 0x34D399 : kDim);
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    char right[48];
    std::snprintf(right, sizeof right, "RATE %s %s", RepeatRateName(s.repeatRate),
                  s.noteRepeat ? "ON" : "OFF");
    Header(fb, "NOTE REPEAT & SMART STRIP", right, Accent(s));
}

void DrawRateStrip(Framebuffer& fb, const UiState& s, int) {
    const Color accent = Accent(s);
    const int count = int(RepeatRate::Count);
    const int rw = 72;
    const int gap = 4;
    for (int i = 0; i < count; ++i) {
        const Rect r{12 + i * (rw + gap), 36, rw, 26};
        Pill(fb, r, RepeatRateName(RepeatRate(i)), nullptr, int(s.repeatRate) == i, accent);
    }

    const Rect barBox{12, 68, 456, 28};
    Box(fb, barBox);
    const float gate = std::max(0.0f, std::min(1.0f, s.repeatGate));
    const float vel = std::max(0.0f, std::min(1.0f, s.repeatVel));
    char gateText[24];
    std::snprintf(gateText, sizeof gateText, "GATE %d%%", int(gate * 100.0f + 0.5f));
    fb.Text(kFontSmall, 20, 86, gateText, 0x94A3B8);
    fb.Fill({124, 77, 236, 10}, 0x181C28);
    const int gw = int(236.0f * gate + 0.5f);
    if (gw > 0) fb.Fill({124, 77, gw, 10}, accent);
    char velText[24];
    std::snprintf(velText, sizeof velText, "VEL %d", int(vel * 127.0f + 0.5f));
    fb.TextRight(kFontSmall, 458, 86, velText, 0xCBD5E1);
}

void DrawStripCard(Framebuffer& fb, const UiState& s, int) {
    const Color accent = Accent(s);
    const int count = int(StripMode::Count);
    const int sw = 111;
    const int gap = 4;
    for (int i = 0; i < count; ++i) {
        const Rect r{12 + i * (sw + gap), 104, sw, 22};
        Pill(fb, r, StripModeName(StripMode(i)), nullptr, int(s.stripMode) == i, accent);
    }

    const Rect ribBox{12, 132, 456, 48};
    Box(fb, ribBox);

    const bool touched = s.stripPos >= 0.0f;
    const float pos = touched ? std::max(0.0f, std::min(1.0f, s.stripPos)) : 0.5f;
    const int aLed = int(pos * 24.0f + 0.5f);
    for (int i = 0; i < 25; ++i) {
        bool lit = false;
        if (touched) {
            if (s.stripMode == StripMode::Pitch)
                lit = i >= std::min(12, aLed) && i <= std::max(12, aLed);
            else if (s.stripMode == StripMode::Mod || s.stripMode == StripMode::Perform)
                lit = i <= aLed;
            else
                lit = std::abs(i - aLed) <= 1;
        } else if (s.stripMode == StripMode::Pitch && i == 12) {
            lit = true;
        }
        fb.Disc(24.0f + float(i) * 18.0f, 144.0f, lit ? 3.5f : 2.2f, lit ? accent : 0x252B3B);
    }

    const Rect slot{20, 155, 440, 18};
    fb.Fill(slot, 0x141824);
    fb.Outline(slot, 0x252B3B);
    if (touched) {
        const int cx = 22 + int(pos * 432.0f + 0.5f);
        fb.Fill({cx, 156, 4, 16}, 0xFFFFFF);
    }
    char ribLabel[48];
    std::snprintf(ribLabel, sizeof ribLabel, "25-LED RIBBON (%s)", StripModeName(s.stripMode));
    fb.Text(kFontSmall, 26, 168, ribLabel, 0x94A3B8);
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const Color accent = Accent(s);
    const PatternState pat = EffectivePattern(s);
    const int column = slot % 4, x = column * kEncoderW, cx = x + kEncoderW / 2;
    const bool touched = s.touchedEncoder == slot;
    const float value = std::max(
        0.0f, std::min(1.0f, TransportOverlayEncoderValue(slot, pat, s.masterVolume, s.follow, s.stripMode)));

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
    FormatTransportOverlayParam(slot, pat, s.masterVolume, s.follow, s.stripMode, text, sizeof text);
    fb.TextCentered(kFontSmall, cx, 231, text, touched ? 0xFFFFFF : 0xCBD5E1);
    fb.TextCentered(kFontBodyBold, cx, 262, TransportOverlayParamName(slot), touched ? accent : kDim);
}

}  // namespace transport
}  // namespace monad
