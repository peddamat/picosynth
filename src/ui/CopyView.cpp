#include "ui/CopyView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SamplerView.h"

namespace monad {
namespace copy {

using namespace theme;

namespace {

int LengthOf(const SeqTrackPattern& p) { return std::max(1, std::min(kSeqSteps, int(p.length))); }

bool Asks(const UiState& s, int track) { return s.asked == Action::CopySound && s.copy.asks == track; }

// The first 16 steps of a pattern. bit per step: it plays.
void Steps(Framebuffer& fb, const Rect& r, uint64_t mask, Color lit, Color unlit) {
    for (int i = 0; i < kPageSteps; ++i) {
        const int left = i * r.w / kPageSteps, right = (i + 1) * r.w / kPageSteps - 2;
        fb.Fill({r.x + left, r.y, right - left, r.h}, (mask >> i & 1) != 0 ? lit : unlit);
    }
}

}  // namespace

int NotesIn(const SeqTrackPattern& pattern) {
    int notes = 0;
    for (int i = 0; i < LengthOf(pattern); ++i) notes += pattern.steps[i].active;
    return notes;
}

int LocksIn(const SeqTrackPattern& pattern) {
    int locks = 0;
    for (int i = 0; i < LengthOf(pattern); ++i) locks += LockCount(pattern.steps[i]);
    return locks;
}

const char* PadWord(const UiState& s, int slot) {
    if (slot == (s.bank.activePat[s.track] & 3)) return "THIS ONE";
    return s.bank.stepMask[s.track][slot] != 0 ? "REPLACES" : "EMPTY";
}

bool GroupHolds(const UiState& s, int track) {
    if (s.copy.what == CopyWhat::Sound) return true;  // a track always has a sound
    return s.bank.stepMask[track][s.bank.activePat[s.track] & 3] != 0;
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "COPY");
        std::snprintf(t.detail, sizeof t.detail, "while DUPLICATE is held");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "TO");
    if (s.asked == Action::CopySound) {
        std::snprintf(t.detail, sizeof t.detail, "This replaces its sound! Press %c again.", TrackLetter(s.copy.asks));
        t.color = kNotice;
    } else {
        std::snprintf(t.detail, sizeof t.detail, "%s",
                      s.copy.what == CopyWhat::Sound ? "hit a group button" : "hit a pad or a group button");
    }
    return t;
}

void DrawFrom(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kFrom, kBlack);
    const Color accent = Accent(s);
    const bool sound = s.copy.what != CopyWhat::Pattern, pattern = s.copy.what != CopyWhat::Sound;
    const int slot = s.bank.activePat[s.track] & 3;
    const SeqTrackPattern& from = PatternOf(s).tracks[s.track];
    Caption(fb, kLeft, 70, "FROM");
    fb.RoundFill({kLeft, 80, kWidth, 72}, kRadius, Shade(accent, 22));

    char name[48], detail[48];
    std::snprintf(name, sizeof name, sound && pattern ? "Track %c, sound and pattern %d"
                  : sound                             ? "Track %c, sound"
                                                      : "Track %c, pattern %d",
                  TrackLetter(s.track), slot + 1);
    if (sound) {
        std::snprintf(detail, sizeof detail, "%s", EngineTitle(s.engine));
    } else {
        const int notes = NotesIn(from), locks = LocksIn(from);
        std::snprintf(detail, sizeof detail, "%d note%s, %d lock%s", notes, notes == 1 ? "" : "s", locks,
                      locks == 1 ? "" : "s");
    }
    const int right = TextWidth(kFontBody, detail);
    fb.TextRight(kFontBody, kRight - 12, 102, detail, kDim);
    fb.TextFit(kFontTitle, kLeft + 12, 102, kWidth - 36 - right, name, kText);
    if (pattern) {
        Steps(fb, {kLeft + 12, 118, kWidth - 22, 20}, s.bank.stepMask[s.track][slot], accent, Shade(accent, 35));
    } else {
        const char* const file = sampler::StateOf(s).project.tracks[s.track].file;
        fb.TextFit(kFontBodyBold, kLeft + 12, 134, kWidth - 24, file[0] ? file : "its knobs, filter and decay", kText);
    }
    fb.Text(kFontBody, kLeft, 172, "Let go of DUPLICATE to leave without copying.", kDim);
    if (sound) fb.Text(kFontBody, kLeft, 190, "LEVEL, PAN, the sends and PUMP stay with each track.", kDim);
}

void DrawPads(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kPads, kBlack);
    for (int i = 0; i < kPatternSlots; ++i) {
        const Rect r{i * kColumnW + 4, 58, kColumnW - 8, 62};
        const bool own = i == (s.bank.activePat[s.track] & 3), holds = s.bank.stepMask[s.track][i] != 0;
        fb.RoundFill(r, kRadius, kPanel);
        const char number[2] = {char('1' + i), 0};
        fb.Text(kFontDisplay, r.x + 8, r.y + 28, number, own ? kFaint : kText);
        fb.TextRight(kFontLabel, r.x + r.w - 8, r.y + 19, PadWord(s, i), !own && holds ? kNotice : kFaint);
        Steps(fb, {r.x + 8, r.y + 40, r.w - 14, 12}, s.bank.stepMask[s.track][i], own ? kLine : Accent(s), kRaised);
    }
}

// The engine of each track, and below it what a copy would replace: its pattern of the same number, or its file.
void DrawGroups(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kGroups, kBlack);
    const int slot = s.bank.activePat[s.track] & 3;
    for (int t = 0; t < kNumTracks; ++t) {
        const Rect r{t % 4 * kColumnW + 4, 128 + t / 4 * 36, kColumnW - 8, 34};
        const bool own = t == s.track, asks = Asks(s, t);
        const bool works = !own && (s.copy.changes >> t & 1) != 0;
        const Color color = kTrackColors[t];
        fb.RoundFill(r, kRadius, asks ? kNotice : works ? Shade(color, 28) : kPanel);
        const char letter[2] = {TrackLetter(t), 0};
        fb.Text(kFontTitle, r.x + 8, r.y + 16, letter, asks ? kBlack : works ? color : kFaint);
        const Color ink = asks ? kBlack : works ? kText : kFaint;
        fb.TextRight(kFontLabel, r.x + r.w - 8, r.y + 15, asks ? "AGAIN" : EngineLabel(s.engines[t]), ink);
        if (s.copy.what == CopyWhat::Sound) {
            const char* const file = sampler::StateOf(s).project.tracks[t].file;
            fb.TextFit(kFontBody, r.x + 8, r.y + 30, r.w - 16, file, ink);
        } else {
            Steps(fb, {r.x + 8, r.y + 23, r.w - 14, 6}, s.bank.stepMask[t][slot],
                  asks ? kBlack : works ? color : kLine, asks ? Shade(kNotice, 60) : kRaised);
        }
    }
}

void DrawHints(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kHints, kBlack);
    Hint(fb, kLeft, 222, "PADS 1-4", "a pattern of this track");
    Hint(fb, kLeft, 246, "A-H",
         s.copy.what == CopyWhat::Pattern ? "the same pattern on another track"
         : s.copy.what == CopyWhat::Sound ? "this sound on another track"
                                          : "sound and pattern on another track");
}

}  // namespace copy
}  // namespace monad
