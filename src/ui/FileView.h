// The FILE overlay: the list of projects, and what is in the current one.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace file {

constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, kBrowserRows * theme::kRowH};
constexpr Rect kTracks{theme::kLeft, 54, theme::kWidth, 134};
constexpr Rect kHelp{0, theme::kKnobTop, kScreenW, kScreenH - theme::kKnobTop};

const char* ParamName(int slot);  // only the first knob has a function

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawList(Framebuffer&, const UiState&, int);
void DrawTracks(Framebuffer&, const UiState&, int);
void DrawHelp(Framebuffer&, const UiState&, int);

}  // namespace file
}  // namespace monad
