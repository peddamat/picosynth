// The page while ERASE is held: what a pad or a knob would clear.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace erase {

constexpr Rect kPicture{0, 56, kScreenW, 134};

// Whether ERASE + pad has something to take from the step: a note, or locks.
bool PadClears(const UiState& s, int pad);

theme::Title TitleOf(const UiState&, int screen);
// Only the knobs that have a recording to clear.
theme::Knob KnobOf(const UiState&, int slot);
void DrawSteps(Framebuffer&, const UiState&, int);
void DrawPads(Framebuffer&, const UiState&, int);

}  // namespace erase
}  // namespace monad
