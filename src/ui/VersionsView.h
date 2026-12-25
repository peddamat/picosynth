// The VERSIONS page, opened from FILE: the older saves of a project, and what is different in the chosen one.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace versions {

constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, kVersionRows * theme::kRowH};
constexpr Rect kTracks{theme::kLeft, 54, theme::kWidth, 134};
constexpr Rect kSong{0, theme::kKnobTop, kScreenW, kScreenH - theme::kKnobTop};

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawList(Framebuffer&, const UiState&, int);
void DrawTracks(Framebuffer&, const UiState&, int);
void DrawSong(Framebuffer&, const UiState&, int);

}  // namespace versions
}  // namespace monad
