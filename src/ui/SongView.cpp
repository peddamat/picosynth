#include "ui/SongView.h"

#include <algorithm>
#include <cstdio>

namespace monad {
namespace song {

using namespace theme;

namespace {
bool InSong(const PatternBankSummary& b, int scene) { return (b.sceneInSong >> scene & 1) != 0; }
bool Used(const PatternBankSummary& b, int scene) { return (b.sceneFilledMask >> scene & 1) != 0; }
int BarsBefore(const PatternBankSummary& b, int scene) {
    int bars = 0;
    for (int i = 0; i < scene; ++i)
        if (InSong(b, i)) bars += b.sceneBars[i];
    return bars;
}
// The track is not muted there, and its pattern has steps.
bool Sounds(const PatternBankSummary& b, int scene, int track) {
    return (b.sceneMuted[scene] >> track & 1) == 0 && (b.filledMask[track] >> (b.scenePattern[scene][track] & 3) & 1) != 0;
}

void FormatLength(const UiState& s, int bars, char* text, size_t size) {
    const int seconds = int(float(bars) * 240.0f / std::max(1.0f, PatternOf(s).bpm) + 0.5f);
    std::snprintf(text, size, "%d bar%s, %d:%02d", bars, bars == 1 ? "" : "s", seconds / 60, seconds % 60);
}
}  // namespace

Notice NoticeOf(const UiState& s, uint8_t& scene) {
    const PatternBankSummary& b = s.bank;
    if (!b.songChain || !Playing(s) || b.queuedScene >= 0) return Notice::None;
    const int active = b.activeScene & 7;
    int next = active;
    for (int i = 0; i < kNumScenes; ++i) {
        next = (next + 1) % kNumScenes;
        if (InSong(b, next)) break;
    }
    if (next == active || s.audio->seqStep < b.sceneStartStep) return Notice::None;  // it only goes round
    // A scene of one bar has no room for both, so there each has half of it.
    const uint32_t step = s.audio->seqStep - b.sceneStartStep, length = std::max(1u, uint32_t(b.sceneBars[active])) * 16u;
    if (step < 8) return scene = uint8_t(active), Notice::SongNow;
    if (step < length && step + 16 >= length) return scene = uint8_t(next), Notice::SongNext;
    return Notice::None;
}

Rect CardRect(const PatternBankSummary& bank, int scene) {
    constexpr int kNarrow = 26, kGap = 6, kSpare = kWidth - kNumScenes * kNarrow - (kNumScenes - 1) * kGap;
    const int all = BarsBefore(bank, kNumScenes);
    const auto left = [&](int i) {
        return kLeft + i * (kNarrow + kGap) + (all > 0 ? kSpare * BarsBefore(bank, i) / all : kSpare * i / kNumScenes);
    };
    return {left(scene), 58, left(scene + 1) - kGap - left(scene), 100};
}

int PlayheadX(const UiState& s) {
    if (!Playing(s) || !s.bank.songChain) return -1;
    const int scene = s.bank.activeScene & (kNumScenes - 1);
    const Rect card = CardRect(s.bank, scene);
    const uint32_t steps = std::max(1u, uint32_t(s.bank.sceneBars[scene])) * 16u, now = s.audio->seqStep;
    // The bank and the step come from two threads, so for a moment they can be about different scenes.
    const uint32_t passed = now < s.bank.sceneStartStep ? 0u : std::min(steps, now - s.bank.sceneStartStep);
    return card.x + 2 + int(uint32_t(card.w - 6) * passed / steps);
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    const PatternBankSummary& b = s.bank;
    char length[32];
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "SONG");
        if (s.eraseHeld || s.dupHeld) {
            std::snprintf(t.detail, sizeof t.detail, "%s", s.eraseHeld ? "pick a scene to empty" : "pick where to store it");
            t.color = kNotice;
            return t;
        }
        int scenes = 0;
        for (int i = 0; i < kNumScenes; ++i) scenes += InSong(b, i);
        FormatLength(s, BarsBefore(b, kNumScenes), length, sizeof length);
        if (scenes == 0)
            std::snprintf(t.detail, sizeof t.detail, "no scene is in the song");
        else
            std::snprintf(t.detail, sizeof t.detail, "%d scene%s, %s", scenes, scenes == 1 ? "" : "s", length);
        return t;
    }
    const int scene = b.editScene & (kNumScenes - 1);
    std::snprintf(t.text, sizeof t.text, "SCENE %d", scene + 1);
    if (s.asked == Action::StoreScene || s.asked == Action::ClearScene) {
        std::snprintf(t.detail, sizeof t.detail, "%s Press again.",
                      s.asked == Action::StoreScene ? "This replaces it!" : "This empties it!");
        t.color = kNotice;
        return t;
    }
    if (!Used(b, scene)) {
        std::snprintf(t.detail, sizeof t.detail, "empty");
        return t;
    }
    FormatLength(s, b.sceneBars[scene], length, sizeof length);
    std::snprintf(t.detail, sizeof t.detail, "%s%s", length, InSong(b, scene) ? "" : ", not in the song");
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    static constexpr int kSteps[kNumEncoders] = {
        kNumScenes, kMaxSceneBars, 2, int(QuantizeMode::Count), kNumTracks, kPatternSlots, 2, kNumScenes};
    Knob k = MakeKnob(SceneParamName(slot), SceneEncoderValue(slot, s.bank, s.track), kSteps[slot]);
    FormatSceneParam(slot, s.bank, s.track, k.text, sizeof k.text);
    if (slot == 4) std::snprintf(k.text, sizeof k.text, "%c", TrackLetter(s.track));
    return k;
}

void DrawScenes(Framebuffer& fb, const UiState& s, int) {
    constexpr int kBarY = 178, kBarH = 3;
    const PatternBankSummary& b = s.bank;
    fb.Fill(kScenes, kBlack);
    for (int i = 0; i < kNumScenes; ++i) {
        const Rect card = CardRect(b, i);
        const bool used = Used(b, i), chosen = (b.editScene & 7) == i, active = (b.activeScene & 7) == i;
        const bool queued = b.queuedScene == i;
        const int middle = card.x + card.w / 2;
        if (chosen) fb.RoundFill({card.x - 2, card.y - 2, card.w + 4, card.h + 4}, 5, kText);
        fb.RoundFill(card, 3, chosen ? kRaised : kPanel);

        const char number[2] = {char('1' + i), 0};
        const Color ink = queued ? kNotice : active ? (Playing(s) ? kPlay : kText) : used ? kDim : kLine;
        fb.TextCentered(kFontValue, middle, card.y + 24, number, ink);
        for (int t = 0; used && t < kNumTracks; ++t) {
            const Color line = !Sounds(b, i, t) ? (chosen ? kLine : kRaised)
                               : chosen || active ? kTrackColors[t]
                                                  : Shade(kTrackColors[t], 55);
            fb.Fill({card.x + 5, card.y + 32 + t * 8, card.w - 10, 5}, line);
        }

        // Its bars, or why it has none.
        char text[16];
        std::snprintf(text, sizeof text, "%s", used ? "OUT" : "");
        if (InSong(b, i)) {
            const int bars = b.sceneBars[i];
            std::snprintf(text, sizeof text, "%d BAR%s", bars, bars == 1 ? "" : "S");
            if (!chosen || TextWidth(kFontLabel, text) > card.w + 4) std::snprintf(text, sizeof text, "%d", bars);
        }
        fb.TextCentered(kFontLabel, middle, card.y + card.h + 15, text, chosen ? kText : kDim);
    }
    const int playhead = PlayheadX(s);
    fb.Fill({kLeft, kBarY, kWidth, kBarH}, kRaised);
    if (playhead < 0) return;
    fb.Fill({kLeft, kBarY, playhead + 2 - kLeft, kBarH}, kPlay);
    const Rect card = CardRect(b, b.activeScene & 7);
    fb.Fill({playhead, card.y, 2, card.h}, kPlay);
}

void DrawTracks(Framebuffer& fb, const UiState& s, int) {
    // The rows of the PATTERN page.
    constexpr int kRowStep = 15, kCellH = 13, kFirst = kTracks.y + 15, kCellX = 164, kCellStep = 62, kCellW = 58;
    const PatternBankSummary& b = s.bank;
    const int scene = b.editScene & (kNumScenes - 1);
    fb.Fill(kTracks, kBlack);
    for (int slot = 0; slot < kPatternSlots; ++slot) {
        const char number[2] = {char('1' + slot), 0};
        const bool chosen = (b.scenePattern[scene][s.track] & 3) == slot;
        fb.TextCentered(kFontLabel, kCellX + slot * kCellStep + kCellW / 2, kTracks.y + 12, number, chosen ? kText : kFaint);
    }
    for (int t = 0; t < kNumTracks; ++t) {
        const int y = kFirst + t * kRowStep;
        const bool muted = (b.sceneMuted[scene] >> t & 1) != 0, selected = t == s.track;
        const Color color = muted ? kFaint : kTrackColors[t];
        const char number[2] = {TrackLetter(t), 0};
        if (selected) fb.RoundFill({kLeft, y - 1, 16, 14}, 3, color);
        fb.TextCentered(kFontLabel, kLeft + 8, y + 11, number, selected ? kBlack : color);
        fb.Text(kFontLabel, kLeft + 26, y + 11, EngineLabel(s.engines[t]), muted ? kFaint : selected ? kText : kDim);
        for (int slot = 0; slot < kPatternSlots; ++slot) {
            const Rect cell{kCellX + slot * kCellStep, y, kCellW, kCellH};
            const bool filled = (b.filledMask[t] >> slot & 1) != 0;
            fb.RoundFill(cell, 3, kPanel);
            if ((b.scenePattern[scene][t] & 3) == slot) {
                fb.RoundFill(cell, 3, muted ? kLine : color);
                if (!filled) fb.RoundFill({cell.x + 2, cell.y + 2, cell.w - 4, cell.h - 4}, 2, kBlack);  // nothing to play
            } else if (filled) {
                fb.Fill({cell.x + 4, cell.y + cell.h / 2 - 1, cell.w - 8, 2}, kLine);  // has steps
            }
        }
        if (muted) fb.TextRight(kFontLabel, kRight, y + 11, "MUTED", kFaint);
    }
}

}  // namespace song
}  // namespace monad
