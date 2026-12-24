// The PAD MODE overlay. Left: what the pads play. Right: the note or chord on each pad.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace pad {

constexpr Rect kModes{theme::kLeft, theme::kTop, theme::kWidth, 22};
constexpr Rect kKey{theme::kLeft, 84, theme::kColumnW + theme::kInnerW, 102};        // above ROOT and SCALE
constexpr Rect kChord{theme::ColumnX(2), 84, theme::kInnerW, 102};
constexpr Rect kVelocity{theme::ColumnX(3), 84, theme::kInnerW, 102};
constexpr Rect kPads{0, theme::kTop, kScreenW, 130};

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawModes(Framebuffer&, const UiState&, int);
void DrawKey(Framebuffer&, const UiState&, int);
void DrawChord(Framebuffer&, const UiState&, int);
void DrawVelocity(Framebuffer&, const UiState&, int);
void DrawPads(Framebuffer&, const UiState&, int);

}  // namespace pad
}  // namespace monad
