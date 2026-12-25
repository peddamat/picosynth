// The files that a project misses, and what could take their place. Drawn like missing.png.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace missing {

enum Slot { kFile = 0, kChoice = 4, kHear = 5 };  // the knobs

constexpr Rect kList{0, theme::kTop, kScreenW, theme::kBottom - theme::kTop};
constexpr Rect kChoices = kList;

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawList(Framebuffer&, const UiState&, int);
void DrawChoices(Framebuffer&, const UiState&, int);

}  // namespace missing
}  // namespace monad
