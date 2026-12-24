#include "ui/SeqView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <type_traits>

#include "ui/SoundView.h"

namespace monad {
namespace seq {

namespace {
constexpr Color kPanel = 0x0C0E15, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B;
constexpr float kPi = 3.14159265f;

int ClampTrack(int track) { return std::max(0, std::min(kNumTracks - 1, track)); }
int ClampStep(int step) { return std::max(0, std::min(kSeqSteps - 1, step)); }
// A track with fewer pages than the selected one shows its last.
int FirstStep(const UiState& s, const SeqTrackPattern& trk) {
    return std::max(0, std::min(PageCount(trk) - 1, s.seqPage)) * kPageSteps;
}
int ClampLen(int len) { return std::max(1, std::min(kSeqSteps, len)); }

Color Accent(const UiState& s) { return kTrackColors[ClampTrack(s.track)]; }

bool Playing(const UiState& s) { return s.audio && s.audio->seqPlaying; }
unsigned SeqStep(const UiState& s) { return s.audio ? unsigned(s.audio->seqStep) : 0u; }

const PatternState& PatternOf(const UiState& s) {
    if (s.pattern) return *s.pattern;
    static const PatternState kDefault = [] {
        PatternState p{};
        InitDefaultPatterns(p);
        return p;
    }();
    return kDefault;
}

template <typename T>
int SwingPercent(T swing) {
    if constexpr (std::is_floating_point<T>::value)
        return int(swing * T(100) + T(0.5));
    else
        return int(swing);
}

template <typename T>
int BpmInt(T bpm) {
    if constexpr (std::is_floating_point<T>::value)
        return int(bpm + T(0.5));
    else
        return int(bpm);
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

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    const PatternState& pat = PatternOf(s);
    const int track = ClampTrack(s.track);
    const auto& trk = pat.tracks[track];
    const int len = ClampLen(int(trk.length));
    const int sel = ClampStep(s.selectedStep);
    const auto& step = trk.steps[sel];

    char title[48];
    if (PageCount(trk) > 1)
        std::snprintf(title, sizeof title, "SEQ " MONAD_BULLET " TRK %d (%d STP) PAGE %d/%d", track + 1, len,
                      FirstStep(s, trk) / kPageSteps + 1, PageCount(trk));
    else
        std::snprintf(title, sizeof title, "SEQ " MONAD_BULLET " TRK %d (%d STP)", track + 1, len);

    char note[16];
    FormatNoteName(step.note, s.engine, note, sizeof note);

    char extra[32] = "";
    const char* pl = LockCount(step) > 0 ? " PL" : "";
    if (step.condB > 1 && step.ratchet > 1)
        std::snprintf(extra, sizeof extra, " %u:%u x%u%s", unsigned(step.condA), unsigned(step.condB),
                      unsigned(step.ratchet), pl);
    else if (step.condB > 1)
        std::snprintf(extra, sizeof extra, " %u:%u%s", unsigned(step.condA), unsigned(step.condB), pl);
    else if (step.ratchet > 1)
        std::snprintf(extra, sizeof extra, " x%u%s", unsigned(step.ratchet), pl);
    else if (pl[0] != '\0')
        std::snprintf(extra, sizeof extra, "%s", pl);

    char status[64];
    if (Playing(s)) {
        const unsigned ph = (SeqStep(s) % unsigned(len)) + 1u;
        std::snprintf(status, sizeof status, "S%d %s%s " MONAD_BULLET " STEP %u", sel + 1, note, extra, ph);
    } else {
        std::snprintf(status, sizeof status, "S%d %s%s " MONAD_BULLET " STOP", sel + 1, note, extra);
    }
    Header(fb, title, status, Accent(s));
}

void DrawStepGrid(Framebuffer& fb, const UiState& s, int) {
    Box(fb, kStepGrid);
    const PatternState& pat = PatternOf(s);
    const auto& trk = pat.tracks[ClampTrack(s.track)];
    const int len = ClampLen(int(trk.length));
    const int sel = ClampStep(s.selectedStep);
    const Color accent = Accent(s);
    const int playhead = Playing(s) ? int(SeqStep(s) % unsigned(len)) : -1;

    const int first = FirstStep(s, trk);

    for (int column = 0; column < kPageSteps; ++column) {
        const int i = first + column;
        const auto& step = trk.steps[i];
        const int x = kStepColX + column * kStepColW;
        const Rect colRect{x + 1, 40, 26, 140};
        const bool inLen = i < len;
        const bool isPlayhead = i == playhead;

        if (isPlayhead)
            fb.Fill(colRect, accent, 42);
        else
            fb.Fill(colRect, i % 4 == 0 ? 0x121520 : 0x0D0F17);

        if (i == sel) fb.Outline(colRect, 0xFFFFFF);

        const Color markerCol =
            LockCount(step) > 0
                ? 0xFB7185
                : (step.ratchet > 1 ? 0x38BDF8 : ((step.prob < 100 || step.condB > 1) ? 0xFBBF24 : 0x262C3D));
        fb.Fill({x + 5, 46, 18, 3}, markerCol);

        if (step.active && inLen) {
            const int barH = std::max(4, int(step.velocity) * 84 / 127);
            fb.Fill({x + 4, 156 - barH, 20, barH}, isPlayhead ? 0xFFFFFF : accent);
        }

        char num[12];
        std::snprintf(num, sizeof num, "%d", i + 1);
        const Color numColor = isPlayhead ? 0xFFFFFF : (inLen ? kDim : 0x282E3E);
        fb.TextCentered(kFontSmall, x + 14, 172, num, numColor);
    }
    // How long each note sounds: a line under the bars, up to the next note that is sure to come. A note that goes on
    // past the last step comes back in on the left.
    for (int i = 0; i < len; ++i) {
        if (!trk.steps[i].active) continue;
        int left = trk.steps[i].ratchet > 1 ? kGateUnits : int(trk.steps[i].gate);
        for (int k = 0; k < len && left > 0; ++k, left -= kGateUnits) {
            const int at = (i + k) % len;
            const auto& there = trk.steps[at];
            if (k > 0 && there.active && there.prob >= 100 && there.condB <= 1) break;
            if (at < first || at >= first + kPageSteps) continue;
            const int width = std::max(2, std::min(left, kGateUnits) * kStepColW / kGateUnits);
            fb.Fill({kStepColX + (at - first) * kStepColW, 158, width, 3}, k == 0 ? 0xFFFFFF : accent);
        }
    }
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    const PatternState& pat = PatternOf(s);
    char status[48];
    std::snprintf(status, sizeof status, "%d BPM " MONAD_BULLET " SWG %d%%", BpmInt(pat.bpm),
                  SwingPercent(pat.swing));
    Header(fb, "8-TRACK MATRIX", status, Accent(s));
    sound::DrawAutoBadge(fb, s);
}

void DrawMatrix(Framebuffer& fb, const UiState& s, int) {
    Box(fb, kMatrix);
    const PatternState& pat = PatternOf(s);
    const int activeTrack = ClampTrack(s.track);
    const bool playing = Playing(s);
    const unsigned seqStep = SeqStep(s);

    for (int r = 0; r < kNumTracks; ++r) {
        const auto& tRow = pat.tracks[r];
        const int len = ClampLen(int(tRow.length));
        const int y = 43 + r * 17;
        const int rowPh = playing ? int(seqStep % unsigned(len)) : -1;

        char label[8];
        std::snprintf(label, sizeof label, "T%d", r + 1);
        fb.Text(kFontSmall, 18, y + 10, label, r == activeTrack ? kTrackColors[r] : kDim);

        const int first = FirstStep(s, tRow);
        for (int c = 0; c < kPageSteps; ++c) {
            const bool active = tRow.steps[first + c].active && first + c < len;
            const bool isPh = first + c == rowPh;
            const Color color =
                active ? (isPh ? 0xFFFFFF : kTrackColors[r]) : (isPh ? 0x272D3F : 0x141824);
            fb.Fill({42 + c * 16, y, 15, 13}, color);
        }
    }
}

void DrawEuclidRing(Framebuffer& fb, const UiState& s, int) {
    Box(fb, kEuclidRing);
    const PatternState& pat = PatternOf(s);
    const auto& trk = pat.tracks[ClampTrack(s.track)];
    const int len = ClampLen(int(trk.length));
    const Color accent = Accent(s);
    const int playhead = Playing(s) ? int(SeqStep(s) % unsigned(len)) : -1;

    constexpr float cx = 396.0f, cy = 110.0f, radius = 50.0f;
    fb.Arc(cx, cy, radius, 0.0f, 2.0f * kPi, 1.5f, 0x1E2333);

    Point pts[kSeqSteps + 1];
    int ptsCount = 0;
    for (int i = 0; i < len; ++i) {
        if (!trk.steps[i].active) continue;
        const float a = -kPi * 0.5f + (float(i) / float(len)) * 2.0f * kPi;
        pts[ptsCount++] = {cx + std::cos(a) * radius, cy + std::sin(a) * radius};
    }
    if (ptsCount > 1) {
        pts[ptsCount] = pts[0];
        fb.Polyline(pts, ptsCount + 1, 1.5f, accent);
    }

    const float large = len > 32 ? 3.0f : 4.0f, small = len > 32 ? 1.25f : 2.0f;
    for (int i = 0; i < len; ++i) {
        const float a = -kPi * 0.5f + (float(i) / float(len)) * 2.0f * kPi;
        const float px = cx + std::cos(a) * radius;
        const float py = cy + std::sin(a) * radius;
        const bool active = trk.steps[i].active;
        const bool isPh = i == playhead;
        fb.Disc(px, py, active ? large : small, isPh ? 0xFFFFFF : (active ? accent : 0x334155));
    }

    char label[24];
    std::snprintf(label, sizeof label, "E(%d,%d)", int(trk.euclidK), len);
    fb.TextCentered(kFontBodyBold, 396, 114, label, 0xE2E8F0);
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const PatternState& pat = PatternOf(s);
    const int track = ClampTrack(s.track);
    const int sel = ClampStep(s.selectedStep);
    const Color accent = Accent(s);
    const int column = slot % 4, x = column * kEncoderW, cx = x + kEncoderW / 2;
    const bool touched = s.touchedEncoder == slot;
    const float value = std::max(0.0f, std::min(1.0f, SeqEncoderValue(slot, pat, track, sel)));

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
    FormatSeqParam(slot, pat, track, sel, text, sizeof text);
    fb.TextCentered(kFontSmall, cx, 231, text, touched ? 0xFFFFFF : 0xCBD5E1);
    fb.TextCentered(kFontBodyBold, cx, 262, SeqParamName(slot), touched ? accent : kDim);
}

}  // namespace seq
}  // namespace monad
