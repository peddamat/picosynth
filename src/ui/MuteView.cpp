#include "ui/MuteView.h"

#include <cstdio>

namespace monad {
namespace mute {

using namespace theme;

namespace {

bool SoloPage(const UiState& s) { return s.overlay == Overlay::Solo; }

// What the bar will bring for one kind of a track, or null.
const char* Change(const MixWait& w, int track, bool solo) {
    const int bit = 1 << track;
    if (solo) return (w.soloMask & bit) == 0 ? nullptr : (w.soloValue & bit) != 0 ? "solo" : "solo ends";
    return (w.muteMask & bit) == 0 ? nullptr : (w.muteValue & bit) != 0 ? "goes out" : "comes in";
}

int WaitingTracks(const UiState& s) {
    int count = 0;
    for (int t = 0; t < kNumTracks; ++t) count += ((s.waiting.muteMask | s.waiting.soloMask) >> t & 1);
    return count;
}

// In capitals, for a tile. The change of the page's own kind goes first.
const char* TileWord(const UiState& s, int track, bool& waits) {
    const bool solo = SoloPage(s);
    const int bit = 1 << track;
    for (const bool kind : {solo, !solo}) {
        if (!Change(s.waiting, track, kind)) continue;
        waits = true;
        if (kind) return (s.waiting.soloValue & bit) != 0 ? "TO SOLO" : "UNSOLO";
        return (s.waiting.muteValue & bit) != 0 ? "GOES OUT" : "COMES IN";
    }
    waits = false;
    if (solo && (s.soloTracks & bit) != 0) return "SOLO";
    if ((s.mutedTracks & bit) != 0 && (!solo || s.soloTracks == 0)) return "MUTED";
    return "";
}

}  // namespace

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        const char* const button = SoloPage(s) ? "SOLO" : "MUTE";
        std::snprintf(t.text, sizeof t.text, "%s", button);
        std::snprintf(t.detail, sizeof t.detail, "while %s is held", button);
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "%s", s.mixAtBar ? "NEXT BAR" : "NOW");
    const int count = WaitingTracks(s);
    if (count > 0) std::snprintf(t.detail, sizeof t.detail, "%d change%s", count, count == 1 ? " waits" : "s wait");
    return t;
}

void DrawTile(Framebuffer& fb, const UiState& s, int track) {
    const Rect r = TileRect(track);
    const Color color = kTrackColors[track];
    const bool heard = (SilentTracks(s.mutedTracks, s.soloTracks) >> track & 1) == 0;
    fb.Fill(r, kBlack);
    fb.RoundFill(r, kRadius, heard ? Shade(color, 45) : kPanel);
    const Color ink = heard ? kText : kFaint;
    const char number[2] = {TrackLetter(track), 0};
    fb.Text(kFontDisplay, r.x + 10, r.y + 36, number, ink);
    fb.Text(kFontBodyBold, r.x + 10, r.y + 57, EngineLabel(s.engines[track]), ink);
    bool waits = false;
    const char* const word = TileWord(s, track, waits);
    fb.TextRight(kFontLabel, r.x + r.w - 10, r.y + 19, word, waits ? kNotice : kFaint);
    // How loud it is in the mix.
    const Rect bar{r.x + 10, r.y + r.h - 19, r.w - 20, 5};
    fb.Fill(bar, heard ? Shade(color, 25) : kRaised);
    if (heard) fb.Fill({bar.x, bar.y, int(s.level[track] * float(bar.w) + 0.5f), bar.h}, color);
}

void DrawWaiting(Framebuffer& fb, const UiState& s, int) {
    constexpr int kMiddle = 90, kListX = 200, kListW = 268, kRowStep = 36, kRowsInColumn = 4;
    fb.Fill(kWaiting, kBlack);
    const int count = WaitingTracks(s);
    if (count > 0 || (s.mixAtBar && Playing(s))) {
        const int beats = Playing(s) ? 4 - int(s.audio->seqStep / 4 % 4) : 4;
        const char number[2] = {char('0' + beats), 0};
        fb.TextCentered(kFontHuge, kMiddle, 134, number, kText);
        fb.TextCentered(kFontLabel, kMiddle, 160, beats == 1 ? "BEAT TO THE BAR" : "BEATS TO THE BAR", kDim);
    } else {
        fb.TextCentered(kFontDisplay, kMiddle, 126, "NOW", kText);
        fb.TextCentered(kFontLabel, kMiddle, 160, s.mixAtBar ? "SEQUENCER STOPPED" : "CHANGES AT ONCE", kDim);
    }
    const int width = count > kRowsInColumn ? (kListW - 4) / 2 : kListW;
    int row = 0;
    for (int t = 0; t < kNumTracks; ++t) {
        const char* const muted = Change(s.waiting, t, false);
        const char* const solo = Change(s.waiting, t, true);
        if (!muted && !solo) continue;
        const Rect r{kListX + row / kRowsInColumn * (width + 4), 62 + row % kRowsInColumn * kRowStep, width, 32};
        ++row;
        fb.RoundFill(r, kRadius, kPanel);
        fb.RoundFill({r.x + 10, r.y + 9, 14, 14}, 3, kTrackColors[t]);
        const char number[2] = {TrackLetter(t), 0};
        fb.TextCentered(kFontLabel, r.x + 17, r.y + 21, number, kBlack);
        char text[32];
        if (muted && solo && r.w < kListW)  // both do not fit into a narrow row
            std::snprintf(text, sizeof text, "%s, %s", (s.waiting.muteValue >> t & 1) ? "out" : "in",
                          (s.waiting.soloValue >> t & 1) ? "solo" : "unsolo");
        else
            std::snprintf(text, sizeof text, "%s%s%s", muted ? muted : "", muted && solo ? ", " : "", solo ? solo : "");
        fb.TextFit(kFontBodyBold, r.x + 32, r.y + 21, r.w - 36, text, kText);
    }
}

void DrawHints(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kHints, kBlack);
    const bool solo = SoloPage(s);
    Hint(fb, kLeft, 222, "PADS 1-8",
         solo ? "solo or end it, as many as you like" : "mute or bring back, as many as you like");
    Hint(fb, kLeft, 246, solo ? "MUTE" : "SOLO",
         solo ? "hold it for the same page with mute" : "hold it for the same page with solo");
}

}  // namespace mute
}  // namespace monad
