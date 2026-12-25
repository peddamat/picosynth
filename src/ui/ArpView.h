// The Arpeggio page (SHIFT + NOTE REPEAT). Left: the order of the notes. Right: their rate, and the strum of chords.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace arp {

enum ArpKnob { kOrder, kOctaves, kHold, kRate = 4, kGate, kStrumTime, kStrumOrder };

constexpr Rect kOrders{theme::kLeft, theme::kTop, theme::kWidth, 22};
constexpr Rect kShape{theme::kLeft, 84, theme::kWidth, theme::kBottom - 84};
constexpr Rect kStrum{theme::kLeft, 84, theme::kWidth, theme::kBottom - 84};

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawOrders(Framebuffer&, const UiState&, int);
void DrawShape(Framebuffer&, const UiState&, int);
void DrawStrum(Framebuffer&, const UiState&, int);

}  // namespace arp
}  // namespace monad
