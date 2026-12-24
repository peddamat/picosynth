#include "ui/SoundView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace monad {
namespace sound {

namespace {
// Colors from the mockup.
constexpr Color kPanel = 0x0C0E15, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B;
constexpr float kPi = 3.14159265f;

Color Accent(const UiState& s) { return kTrackColors[s.track]; }

bool TrackSounding(const UiState& s) {
    return s.audio && (s.audio->activeVoices >> s.track & 1);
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
}  // namespace

int AutoBadge(const UiState& s) {
    if (s.macros.assigning) return 4 + s.macros.selected * 4 + int(s.macros.note);
    const bool playing = s.pattern && s.pattern->playing;
    return s.stepFull ? 3 : !s.automation ? 0 : playing ? 2 : 1;
}

void DrawAutoBadge(Framebuffer& fb, const UiState& s) {
    const int badge = AutoBadge(s);
    if (badge == 0) return;
    const Rect area{202, 5, 76, 17};
    if (badge >= 4) {
        static const char* const texts[4] = {"TURN KNOB: M%d", "ADDED TO M%d", "M%d IS FULL", "NOT THIS KNOB"};
        char text[16];
        std::snprintf(text, sizeof text, texts[(badge - 4) % 4], (badge - 4) / 4 + 1);
        fb.Fill(area, 0xFBBF24);
        fb.TextCentered(kFontSmall, area.x + area.w / 2, 17, text, 0x11131B);
        return;
    }
    fb.Fill(area, badge == 1 ? 0x11131B : 0xFB7185);  // filled while it records
    fb.Outline(area, 0xFB7185);
    fb.TextCentered(kFontSmall, area.x + area.w / 2, 17, badge == 3 ? "STEP FULL" : "AUTO",
                    badge == 1 ? 0xFB7185 : 0x11131B);
}

void DrawAutomatedDot(Framebuffer& fb, int column) {
    fb.Disc(float(column * kEncoderW + kEncoderW - 14), 206.0f, 3.0f, 0xFB7185);
}

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    char title[32];
    std::snprintf(title, sizeof title, "TRK %d " MONAD_BULLET " %s", s.track + 1, EngineName(s.engine));
    Header(fb, title, s.muted ? "MUTED" : TrackSounding(s) ? "VOICE ACTIVE" : "READY", Accent(s));
    DrawAutoBadge(fb, s);
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    Header(fb, "SVF FILTER & ENVELOPE", "", Accent(s));
}

void DrawEngineStrip(Framebuffer& fb, const UiState& s, int) {
    for (int i = 0; i < kNumEngines; ++i) {
        const EngineId id = EngineId(i);
        const Rect cell{12 + i * 77, 35, 71, 20};
        const bool active = id == s.engine;
        const bool available = EngineAvailable(id);
        fb.Fill(cell, 0x12151F);
        if (active) fb.Fill(cell, Accent(s), 38);
        fb.Outline(cell, active ? Accent(s) : 0x232838);
        const Color labelColor = active ? 0xFFFFFF : available ? 0x94A3B8 : 0x475569;
        fb.TextCentered(kFontSmall, cell.x + cell.w / 2, 48, EngineName(id), labelColor);
    }
}

void DrawScope(Framebuffer& fb, const UiState& s, int) {
    Box(fb, kScope);
    fb.Fill({kScope.x, 122, kScope.w, 1}, kPanelEdge);
    const float* wave = s.audio && s.audio->scopeTrack == s.track ? s.audio->scope : nullptr;
    float peak = 0.0f;
    for (int i = 0; wave && i < kScopePoints; ++i) peak = std::max(peak, std::fabs(wave[i]));
    // The shape is exact, but the height follows loudness more slowly than the signal does.
    // Drawn to scale, a fading note would look flat while it is still clearly audible.
    const float scale = peak > 1e-4f ? 54.0f * std::min(1.0f, std::pow(peak * 1.5f, 0.45f)) / peak : 0.0f;
    Point points[kScopePoints];
    for (int i = 0; i < kScopePoints; ++i)
        points[i] = {16.0f + float(i), 122.0f - (wave ? wave[i] * scale : 0.0f)};
    fb.Polyline(points, kScopePoints, 2.0f, s.muted ? kDim : Accent(s));
}

void DrawFilter(Framebuffer& fb, const UiState& s, int) {
    Box(fb, kFilter);
    fb.Text(kFontSmall, 20, 52, "LPF 12dB/OCT", kDim);

    // Magnitude of the same two-pole filter the engine runs, 20 Hz to 20 kHz.
    const float cutoff = CutoffHz(s.params[kCutoff]);
    const float damping = 2.0f * (1.0f - std::pow(Resonance(s.params[kReso]), 0.25f));
    Point points[106];
    for (int i = 0; i < 106; ++i) {
        const float w = 20.0f * std::pow(1000.0f, float(i) / 105.0f) / cutoff;
        const float a = 1.0f - w * w, b = std::max(damping, 0.02f) * w;
        const float db = -10.0f * std::log10(a * a + b * b);
        points[i] = {18.0f + float(i) * 2.0f, std::min(176.0f, std::max(60.0f, 112.0f - db * 1.6f))};
    }
    fb.Polyline(points, 106, 2.0f, Accent(s));
}

void DrawEnvelope(Framebuffer& fb, const UiState& s, int) {
    Box(fb, kEnvelope);
    fb.Text(kFontSmall, 254, 52, "AMP ENV", kDim);

    // Two seconds across and 60 dB high, so the line reaches the floor at the time DECAY shows.
    constexpr float left = 254.0f, floor = 172.0f, height = 106.0f, pxPerSecond = 102.0f;
    const float peakX = left + std::max(1.0f, kAttackSeconds * pxPerSecond);
    const float endX = peakX + DecaySeconds(s.params[kDecay]) * pxPerSecond;
    const Point points[4] = {{left, floor}, {peakX, floor - height}, {endX, floor}, {460.0f, floor}};
    const Point hold[3] = {points[0], points[1], {460.0f, floor - height}};
    if (DecayHolds(s.params[kDecay]))
        fb.Polyline(hold, 3, 2.0f, 0xE2E8F0);
    else
        fb.Polyline(points, 4, 2.0f, 0xE2E8F0);
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const Color accent = Accent(s);
    const int column = slot % 4, x = column * kEncoderW, cx = x + kEncoderW / 2;
    const bool touched = s.touchedEncoder == slot;
    const float value = s.params[slot];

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
    if (s.engine == EngineId::SoundFont && s.sampler)
        FormatFontParam(s.sampler->font, slot, s.params, text, sizeof text);
    else
        FormatParam(s.engine, slot, value, text, sizeof text);
    fb.TextCentered(kFontSmall, cx, 231, text, touched ? 0xFFFFFF : 0xCBD5E1);
    fb.TextCentered(kFontBodyBold, cx, 262, ParamName(s.engine, slot), touched ? accent : kDim);
    if (Automated(s, slot)) DrawAutomatedDot(fb, column);
}

}  // namespace sound
}  // namespace monad
