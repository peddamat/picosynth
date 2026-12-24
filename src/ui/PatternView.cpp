#include "ui/PatternView.h"

#include <algorithm>
#include <cstdio>

namespace monad {
namespace pat {

namespace {
constexpr Color kPanel = 0x0D1018, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B;
constexpr float kPi = 3.14159265f;

int ClampTrack(int track) { return std::max(0, std::min(kNumTracks - 1, track)); }
int ClampStep(int step) { return std::max(0, std::min(kSeqSteps - 1, step)); }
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

void Header(Framebuffer& fb, const char* left, const char* right, Color accent) {
    fb.Fill(kHeader, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, accent);
    fb.Text(kFontHeader, 12, 18, left, kText);
    fb.TextRight(kFontBody, kScreenW - 12, 18, right, accent);
}
}  // namespace

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    const int t = ClampTrack(s.track);
    char right[48];
    std::snprintf(right, sizeof right, "T%d P%d " MONAD_BULLET " LOCK %s", t + 1,
                  int(s.bank.activePat[t] & 3u) + 1, s.lockActive ? "ON" : "OFF");
    Header(fb, "PATTERN SLOTS (8x4)", right, s.lockActive ? 0xFBBF24 : Accent(s));
}

void DrawPatternGrid(Framebuffer& fb, const UiState& s, int) {
    const int activeTrack = ClampTrack(s.track);
    const PatternState& patState = PatternOf(s);
    const int len = std::max(1, std::min(kSeqSteps, int(patState.tracks[activeTrack].length)));

    fb.Fill(kPatternGrid, kPanel);
    fb.Outline(kPatternGrid, kPanelEdge);

    char sub[64];
    std::snprintf(sub, sizeof sub, "TRK %d  ACTIVE P%d  %d STP%s", activeTrack + 1,
                  int(s.bank.activePat[activeTrack] & 3u) + 1, len, s.dupHeld ? "  [DUP]" : "");
    fb.Text(kFontSmall, 20, 48, sub, 0x94A3B8);

    for (int p = 0; p < kPatternSlots; ++p) {
        char colLbl[8];
        std::snprintf(colLbl, sizeof colLbl, "P%d", p + 1);
        fb.TextCentered(kFontSmall, 44 + p * 105 + 50, 60, colLbl, kDim);
    }

    for (int t = 0; t < kNumTracks; ++t) {
        const int y = 64 + t * 15;
        const Color tc = kTrackColors[t];
        char tLbl[8];
        std::snprintf(tLbl, sizeof tLbl, "T%d", t + 1);
        fb.Text(kFontSmall, 20, y + 10, tLbl, t == activeTrack ? tc : kDim);

        for (int p = 0; p < kPatternSlots; ++p) {
            const Rect cell{44 + p * 105, y, 100, 13};
            const bool active = (s.bank.activePat[t] & 3u) == uint8_t(p);
            const bool queued = s.bank.queuedPat[t] == int8_t(p);
            const bool filled = ((s.bank.filledMask[t] >> p) & 1u) != 0;

            if (active) {
                fb.Fill(cell, 0x11141E);
                fb.Fill(cell, tc, 56);
                fb.Outline(cell, tc);
                fb.TextCentered(kFontSmall, cell.x + cell.w / 2, cell.y + 10, "ACTIVE", 0xFFFFFF);
            } else if (queued) {
                fb.Fill(cell, 0x191810);
                fb.Outline(cell, 0xFBBF24);
                fb.TextCentered(kFontSmall, cell.x + cell.w / 2, cell.y + 10, "QUEUED", 0xFBBF24);
            } else if (filled) {
                fb.Fill(cell, 0x161A26);
                fb.Outline(cell, tc, 96);
                char pLbl[12];
                std::snprintf(pLbl, sizeof pLbl, "PAT %d", p + 1);
                fb.TextCentered(kFontSmall, cell.x + cell.w / 2, cell.y + 10, pLbl, 0x94A3B8);
            } else {
                fb.Fill(cell, 0x0D0F17);
                fb.Outline(cell, 0x1E2333);
                fb.TextCentered(kFontSmall, cell.x + cell.w / 2, cell.y + 10, "EMPTY", 0x334155);
            }
        }
    }
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    char right[48];
    std::snprintf(right, sizeof right, "QUANT %s%s", QuantizeModeName(s.bank.quantize),
                  s.bank.songChain ? " CHN" : "");
    Header(fb, "SCENE SNAPSHOTS (S1..S8)", right, Accent(s));
}

void DrawSceneGrid(Framebuffer& fb, const UiState& s, int) {
    const Color accent = Accent(s);
    fb.Fill(kSceneGrid, 0x090A0F);

    for (int idx = 0; idx < kNumScenes; ++idx) {
        const int x = 14 + (idx % 4) * 114;
        const int y = 36 + (idx / 4) * 56;
        const Rect card{x, y, 109, 50};
        const bool active = (s.bank.activeScene & 7u) == uint8_t(idx);
        const bool queued = s.bank.queuedScene == int8_t(idx);
        const bool filled = ((s.bank.sceneFilledMask >> idx) & 1u) != 0;

        fb.Fill(card, active ? 0x141A28 : 0x11141E);
        if (active) fb.Fill(card, accent, 32);
        fb.Outline(card, active ? accent : (queued ? 0xFBBF24 : 0x22283A));
        const bool chosen = s.patternFocus == 1 && (s.bank.editScene & 7u) == uint8_t(idx);
        if (chosen) fb.Outline({x + 1, y + 1, 107, 48}, 0xFFFFFF);  // what the knobs change

        char name[8];
        std::snprintf(name, sizeof name, "S%d", idx + 1);
        fb.Text(kFontBodyBold, x + 7, y + 16, name, active ? 0xFFFFFF : 0xCBD5E1);
        fb.TextRight(kFontSmall, x + 102, y + 15,
                     active ? "LIVE" : (queued ? "NEXT" : (filled ? "RDY" : "CLR")),
                     active ? accent : (queued ? 0xFBBF24 : kDim));
        if (filled) {
            char bars[12];
            std::snprintf(bars, sizeof bars, "%d BAR", int(s.bank.sceneBars[idx]));
            fb.Text(kFontSmall, x + 28, y + 15, bars, kDim);
        }

        for (int t = 0; t < kNumTracks; ++t) {  // the tracks that can be heard in it
            const bool muted = (s.bank.sceneMuted[idx] >> t & 1u) != 0;
            const bool steps = (s.bank.filledMask[t] >> (s.bank.scenePattern[idx][t] & 3u) & 1u) != 0;
            const bool dotOn = filled && !muted && steps;
            fb.Disc(float(x + 11 + t * 12), float(y + 30), 2.8f, dotOn ? kTrackColors[t] : 0x232838);
        }
        const bool inSong = (s.bank.sceneInSong >> idx & 1u) != 0;
        fb.Fill({x + 7, y + 40, 95, 4}, !inSong ? 0x1B2030 : active ? accent : kDim);
    }
}

void DrawEventsBar(Framebuffer& fb, const UiState& s, int) {
    const PatternState& patState = PatternOf(s);
    const int t = ClampTrack(s.track);
    const int sel = ClampStep(s.selectedStep);
    const SeqStep& step = patState.tracks[t].steps[sel];

    fb.Fill(kEventsBar, 0x12151F);
    if (s.eventsMode) fb.Fill(kEventsBar, 0xFB7185, 34);
    fb.Outline(kEventsBar, s.eventsMode ? 0xFB7185 : 0x232838);

    fb.Text(kFontBodyBold, 24, 172, s.eventsMode ? "EVENTS: ON" : "EVENTS: OFF",
            s.eventsMode ? 0xFB7185 : kDim);

    char right[96];
    int at = std::snprintf(right, sizeof right, LockCount(step) > 0 ? "S%d" : "S%d NO P-LOCK", sel + 1);
    for (const StepLock& lock : step.locks)
        if (lock.slot >= 0)
            at += std::snprintf(right + at, sizeof right - size_t(at), " %s %d%%", LockName(s.engine, lock.slot),
                                int(lock.Value01() * 100.0f + 0.5f));
    fb.TextRight(kFontSmall, 456, 172, right, 0xF8FAFC);
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const PatternState& patState = PatternOf(s);
    const int track = ClampTrack(s.track);
    const int sel = ClampStep(s.selectedStep);
    const Color accent = Accent(s);
    const int column = slot % 4, x = column * kEncoderW, cx = x + kEncoderW / 2;
    const bool touched = s.touchedEncoder == slot;
    const bool scenes = s.patternFocus == 1;
    const char* name = scenes ? SceneParamName(slot) : PatternOverlayParamName(slot);
    const float value =
        std::max(0.0f, std::min(1.0f, scenes ? SceneEncoderValue(slot, s.bank, track)
                                             : PatternOverlayEncoderValue(slot, patState, s.bank, track, sel)));

    fb.Fill({x, kEncoderTop, kEncoderW, kEncoderH}, 0x0D0F16);
    fb.Fill({x, kEncoderTop, kEncoderW, 1}, 0x1D2230);
    if (column > 0) fb.Fill({x, 196, 1, 72}, 0x181C28);
    if (name[0] == '\0') return;  // a knob without a job
    if (touched) {
        fb.Fill({x + 3, 195, kEncoderW - 6, 74}, accent, 24);
        fb.Outline({x + 3, 195, kEncoderW - 6, 74}, accent, 136);
    }

    const float start = kPi * 0.75f, sweep = kPi * 1.5f;
    fb.Arc(float(cx), 228.0f, 18.0f, start, start + sweep, 3.5f, 0x232838);
    fb.Arc(float(cx), 228.0f, 18.0f, start, start + sweep * value, touched ? 4.5f : 3.5f,
           touched ? 0xFFFFFF : accent);

    char text[16];
    if (scenes)
        FormatSceneParam(slot, s.bank, track, text, sizeof text);
    else
        FormatPatternOverlayParam(slot, patState, s.bank, track, sel, text, sizeof text);
    fb.TextCentered(kFontSmall, cx, 231, text, touched ? 0xFFFFFF : 0xCBD5E1);
    fb.TextCentered(kFontBodyBold, cx, 262, name, touched ? accent : kDim);
}

}  // namespace pat
}  // namespace monad
