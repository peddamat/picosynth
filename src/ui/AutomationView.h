// The recorded knobs of a pattern: one large over the steps of a page, and all of them small.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace automation {

constexpr Rect kGraph{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};
constexpr Rect kList{theme::kLeft, 58, theme::kWidth, 206};  // the right screen has no knobs
constexpr int kRows = 5;

// The slots that steps of the track lock, in the order of the list. Returns how many.
int RecordedSlots(const SeqTrackPattern& track, int (&slots)[kNumLockSlots]);
// The knob that the page is about: the wanted one if it is recorded, else the first. -1 if nothing is.
int ShownSlot(const SeqTrackPattern& track, int wanted);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawGraph(Framebuffer&, const UiState&, int);
void DrawList(Framebuffer&, const UiState&, int);
float Rest(const UiState& s, int slot);  // where the knob is, which steps without a lock have

}  // namespace automation
}  // namespace monad
