// The Snapshot page: what has moved since LOCK. Left: the tracks, and the effects and macros. Right: the knobs of the
// selected track that moved, then those that belong to no track, with their values then and now.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace snapshot {

constexpr int kRows = 3;  // of the list that fit, the others are reached with LIST
constexpr int kMaxTrackRows = kNumLockSlots + 1;  // and PUMP
constexpr int kMaxSharedRows = kNumFxParams + kNumMacros;
constexpr int kMaxRows = kMaxTrackRows + kMaxSharedRows;

constexpr Rect kCards{0, 56, kScreenW, 130};
constexpr Rect kShared{theme::kColumnW, theme::kKnobTop, kScreenW - theme::kColumnW, kScreenH - theme::kKnobTop};
constexpr Rect kList{0, 54, kScreenW, 134};

struct Row {
    char name[16] = {};
    char then[24] = {}, now[24] = {};
    float from = 0.0f, to = 0.0f;  // 0..1
    Color color = 0;
};

// How many knobs have moved, and with rows, which. The engine knobs of a track that has another engine now are left
// out: the stored values mean something else to it.
int MovedOnTrack(const UiState&, int track, Row* rows = nullptr);
int MovedShared(const UiState&, Row* rows = nullptr);  // effects and macros
int Moved(const UiState&);                             // all of them
// Something is not as it was, if only an engine. Then NEW has something to store.
bool Differs(const UiState&);
// The first row of the list that is shown.
int FirstRow(const UiState&);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawCards(Framebuffer&, const UiState&, int);
void DrawShared(Framebuffer&, const UiState&, int);
void DrawList(Framebuffer&, const UiState&, int);

}  // namespace snapshot
}  // namespace monad
