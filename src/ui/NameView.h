// The Name page. Left: the name and the knobs. Right: which pad has which letters.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace naming {

constexpr Rect kField{0, 56, kScreenW, 72};
constexpr Rect kStrip{0, 132, kScreenW, 54};
constexpr Rect kPads{0, theme::kTop, kScreenW, 130};

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawField(Framebuffer&, const UiState&, int);
void DrawStrip(Framebuffer&, const UiState&, int);
void DrawPads(Framebuffer&, const UiState&, int);

}  // namespace naming
}  // namespace monad
