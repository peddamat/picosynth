// The PATTERN and SCENE overlay. Left: the four patterns of each track. Right: the scenes, and the locks of a step.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace pat {

constexpr Rect kPatterns{0, 54, kScreenW, 134};
constexpr Rect kScenes{0, 54, kScreenW, 108};
constexpr Rect kLocks{theme::kLeft, 166, theme::kWidth, 20};

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawPatterns(Framebuffer&, const UiState&, int);
void DrawScenes(Framebuffer&, const UiState&, int);
void DrawLocks(Framebuffer&, const UiState&, int);

}  // namespace pat
}  // namespace monad
