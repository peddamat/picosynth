#pragma once
#include "ui/Theme.h"

namespace monad {
namespace sound {

constexpr Rect kEngines{theme::kLeft, theme::kTop, theme::kWidth, 22};
constexpr Rect kScope{theme::kLeft, 84, theme::kWidth, 102};
// The three pictures on the right are above the knobs that change them.
constexpr Rect kFilter{theme::ColumnX(0), theme::kTop, theme::kColumnW + theme::kInnerW, 130};
constexpr Rect kEnvelope{theme::ColumnX(2), theme::kTop, theme::kInnerW, 130};
constexpr Rect kSend{theme::ColumnX(3), theme::kTop, theme::kInnerW, 130};

unsigned AvailableEngines(const UiState&);  // bit per engine: those that ENGINE can reach

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);  // also on the SAMPLER view
theme::Knob KnobOfSlot(const UiState&, int slot);
void DrawEngines(Framebuffer&, const UiState&, int);
void DrawScope(Framebuffer&, const UiState&, int);
void DrawFilter(Framebuffer&, const UiState&, int);
void DrawEnvelope(Framebuffer&, const UiState&, int);
void DrawSend(Framebuffer&, const UiState&, int);

}  // namespace sound
}  // namespace monad
