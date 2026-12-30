// The Recording page (SHIFT + REC). Left: the count-in and the click. Right: how the notes were played, and what TIGHT
// makes of it.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace recording {

enum RecordingKnob { kClick, kClickLevel, kCountIn, kTempo, kTight, kNoteLength, kOverlap };

// NOTE LENGTH: 0 is as long as the pad is held.
constexpr int kGates[] = {0, kGateUnits / 2, kGateUnits, 2 * kGateUnits, 4 * kGateUnits, 8 * kGateUnits, 16 * kGateUnits};
constexpr int kNumGates = int(sizeof kGates / sizeof kGates[0]);
int GateIndex(int gate);
constexpr int kLevelSteps = 20, kTightSteps = 20;  // 5 % each

constexpr Rect kCount{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};
constexpr Rect kNotes{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};

// What the left picture shows: beats to go, the beat that plays, or while stopped how many will be counted.
struct Count {
    int number = 0, beat = -1;
    const char* says = "";
};
Count CountOf(const UiState&);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawCount(Framebuffer&, const UiState&, int);
void DrawNotes(Framebuffer&, const UiState&, int);

}  // namespace recording
}  // namespace monad
