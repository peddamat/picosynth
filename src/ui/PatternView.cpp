#include "ui/PatternView.h"

#include <algorithm>
#include <cstdio>

namespace monad {
namespace pat {

using namespace theme;

namespace {
int Selected(const UiState& s) { return s.selectedStep & (kSeqSteps - 1); }
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    Title t;
    const bool scenes = s.patternFocus == 1, copying = s.dupHeld && !scenes;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "PATTERN %d", (s.bank.activePat[s.track] & 3) + 1);
        std::snprintf(t.detail, sizeof t.detail, "%s",
                      copying              ? "pick where the copy goes"
                      : s.lockActive       ? "LOCK is on"
                      : s.patternFocus == 0 ? "pads 1-4 choose"
                                           : "");
        if (copying || s.lockActive) t.color = kNotice;
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "SCENE %d", (s.bank.activeScene & 7) + 1);
    if (scenes && (s.eraseHeld || s.dupHeld)) {
        std::snprintf(t.detail, sizeof t.detail, "%s", s.eraseHeld ? "pick a scene to empty" : "pick where to store it");
        t.color = kNotice;
        return t;
    }
    if (s.asked == Action::MixPatterns) {
        std::snprintf(t.detail, sizeof t.detail, "Pattern %d has steps! Press again.", (s.bank.dupTarget & 3) + 1);
        t.color = kNotice;
        return t;
    }
    std::snprintf(t.detail, sizeof t.detail, "%s", s.bank.songChain ? "SONG: plays the scenes in order"
                                                   : scenes ? "pads 1-8 choose"
                                                                         : "");
    if (s.bank.songChain) t.color = kPlay;
    return t;
}

static Knob SceneKnobOf(const UiState& s, int slot) {
    static constexpr int steps[kNumEncoders] = {
        kNumScenes, kMaxSceneBars, 2, int(QuantizeMode::Count), kNumTracks, kPatternSlots, 2, 0};
    Knob k = MakeKnob(SceneParamName(slot), SceneEncoderValue(slot, s.bank, s.track), steps[slot]);
    FormatSceneParam(slot, s.bank, s.track, k.text, sizeof k.text);
    return k;
}

Knob KnobOf(const UiState& s, int slot) {
    if (s.patternFocus == 1) return SceneKnobOf(s, slot);
    static constexpr int steps[kNumEncoders] = {kPatternSlots, kSeqSteps, 0, 0, kNumScenes, int(QuantizeMode::Count), kPatternSlots, 0};
    const PatternState& pat = PatternOf(s);
    Knob k = MakeKnob(PatternOverlayParamName(slot),
                      PatternOverlayEncoderValue(slot, pat, s.bank, s.track, Selected(s)), steps[slot]);
    FormatPatternOverlayParam(slot, pat, s.bank, s.track, Selected(s), k.text, sizeof k.text);
    const int numbers[kNumEncoders] = {(s.bank.activePat[s.track] & 3) + 1, int(pat.tracks[s.track].length), 0, 0,
                                       (s.bank.activeScene & 7) + 1, 0, (s.bank.dupTarget & 3) + 1, 0};
    if (numbers[slot] > 0) std::snprintf(k.text, sizeof k.text, "%d", numbers[slot]);
    return k;
}

void DrawPatterns(Framebuffer& fb, const UiState& s, int) {
    // A column for each slot, above the knobs. In each cell the steps of that pattern.
    constexpr int kRowStep = 15, kCellH = 13, kFirst = kPatterns.y + 15;
    fb.Fill(kPatterns, kBlack);
    for (int slot = 0; slot < kPatternSlots; ++slot) {
        const char number[2] = {char('1' + slot), 0};
        const bool active = (s.bank.activePat[s.track] & 3) == slot;
        fb.TextCentered(kFontLabel, slot * kColumnW + 18 + 49, kPatterns.y + 12, number, active ? kText : kFaint);
    }
    for (int t = 0; t < kNumTracks; ++t) {
        const int y = kFirst + t * kRowStep;
        const Color color = kTrackColors[t];
        const char number[2] = {char('1' + t), 0};
        if (t == s.track) fb.RoundFill({2, y - 1, 14, 14}, 3, color);
        fb.TextCentered(kFontLabel, 9, y + 11, number, t == s.track ? kBlack : color);
        for (int slot = 0; slot < kPatternSlots; ++slot) {
            const Rect cell{slot * kColumnW + 18, y, 98, kCellH};
            const bool active = (s.bank.activePat[t] & 3) == slot, queued = s.bank.queuedPat[t] == slot;
            const bool filled = (s.bank.filledMask[t] >> slot & 1) != 0;
            if (queued) {
                fb.RoundFill({cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2}, 3, kNotice);
                fb.RoundFill(cell, 2, kBlack);
            }
            else if (active)
                fb.RoundFill(cell, 3, Shade(color, t == s.track ? 40 : 28));
            else if (t == s.track)
                fb.RoundFill(cell, 3, kPanel);
            const Color note = active ? color : queued ? kNotice : kFaint, rest = active ? Shade(color, 55) : kRaised;
            const int steps = std::max(1, int(s.bank.pages[t][slot])) * kPageSteps, width = steps > 32 ? 1 : 64 / steps;
            for (int i = 0; i < steps; ++i) {
                const int x = cell.x + 2 + i * 96 / steps;
                if (filled && (s.bank.stepMask[t][slot] >> i & 1))
                    fb.Fill({x, y + 3, width, kCellH - 6}, note);
                else
                    fb.Fill({x, y + kCellH / 2 - 1, width, 2}, rest);
            }
        }
    }
}

void DrawScenes(Framebuffer& fb, const UiState& s, int) {
    constexpr int kCardH = 50;
    fb.Fill(kScenes, kBlack);
    for (int i = 0; i < kNumScenes; ++i) {
        const Rect card{i % 4 * kColumnW + 4, kScenes.y + 2 + i / 4 * (kCardH + 4), kColumnW - 8, kCardH};
        const bool active = (s.bank.activeScene & 7) == i, queued = s.bank.queuedScene == i;
        const bool filled = (s.bank.sceneFilledMask >> i & 1) != 0;
        if (s.patternFocus == 1 && (s.bank.editScene & 7) == i)  // what the knobs change
            fb.RoundFill({card.x - 2, card.y - 2, card.w + 4, card.h + 4}, 5, kTrackColors[s.track]);
        if (active || queued) {
            fb.RoundFill(card, 4, active ? kText : kNotice);
            fb.RoundFill({card.x + 2, card.y + 2, card.w - 4, card.h - 4}, 3, filled ? 0x282828 : kPanel);
        } else {
            fb.RoundFill(card, 4, kPanel);
        }
        char number[4];
        std::snprintf(number, sizeof number, "%d", i + 1);
        fb.Text(kFontValue, card.x + 8, card.y + 22, number, active ? kText : filled ? kDim : kFaint);
        const char* const state = active ? "NOW" : queued ? "NEXT" : filled ? "" : "EMPTY";
        fb.TextRight(kFontLabel, card.x + card.w - 8, card.y + 18, state, active ? kText : queued ? kNotice : kFaint);
        if (s.bank.sceneInSong >> i & 1) {  // the bars say that it is in the song
            const int bars = s.bank.sceneBars[i];
            char text[12];
            std::snprintf(text, sizeof text, "%d BAR%s", bars, bars == 1 ? "" : "S");
            fb.Text(kFontLabel, card.x + 24, card.y + 18, text, kDim);
        }
        // The pattern of each track, or a dash if the scene mutes it.
        for (int t = 0; filled && t < kNumTracks; ++t) {
            const int x = card.x + 14 + t * 12;
            const char digit[2] = {char('1' + (s.bank.scenePattern[i][t] & 3)), 0};
            if (s.bank.sceneMuted[i] >> t & 1)
                fb.Fill({x - 3, card.y + 38, 6, 2}, kFaint);
            else
                fb.TextCentered(kFontLabel, x, card.y + 43, digit, kTrackColors[t]);
        }
    }
}

void DrawLocks(Framebuffer& fb, const UiState& s, int) {
    const SeqStep& step = PatternOf(s).tracks[s.track].steps[Selected(s)];
    constexpr int kBase = kLocks.y + 14;
    fb.Fill(kLocks, kBlack);
    if (LockCount(step) == 0) {
        if (s.eventsMode)
            fb.Text(kFontBody, kLocks.x, kBase, "Turn a knob to lock it to the selected step.", kText);
        else
            Hint(fb, kLocks.x, kBase, "EVENTS", "lock knobs to the selected step");
        return;
    }
    char text[24];
    std::snprintf(text, sizeof text, "STEP %d LOCKS", Selected(s) + 1);
    fb.Text(kFontLabel, kLocks.x, kBase, text, kDim);
    int x = kLocks.x + TextWidth(kFontLabel, text) + 12;
    for (const StepLock& lock : step.locks) {
        if (lock.slot < 0) continue;
        const char* const name = LockName(s.engine, lock.slot);
        std::snprintf(text, sizeof text, "%d%%", int(lock.Value01() * 100.0f + 0.5f));
        fb.Text(kFontBody, x, kBase, name, kDim);
        x += TextWidth(kFontBody, name) + 5;
        fb.Text(kFontBodyBold, x, kBase, text, kText);
        x += TextWidth(kFontBodyBold, text) + 12;
    }
}

}  // namespace pat
}  // namespace monad
