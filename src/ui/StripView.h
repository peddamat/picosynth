// What the touch strip does, opened by a tap on PERFORM. Left: the strip as it is now. Right: the effects to choose from.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace strip {

constexpr int kRows = 5;  // in each of the two columns
constexpr Rect kWhat{theme::kLeft, theme::kTop, theme::kWidth, 74};
constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawWhat(Framebuffer&, const UiState&, int);
void DrawList(Framebuffer&, const UiState&, int);

}  // namespace strip
}  // namespace monad
