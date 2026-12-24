#pragma once
#include "ui/Theme.h"

namespace monad {
namespace seq {

constexpr Rect kStepGrid{0, theme::kTop, kScreenW, 130};
constexpr Rect kMatrix{0, theme::kTop, 3 * theme::kColumnW, 130};
constexpr Rect kRing{3 * theme::kColumnW, theme::kTop, theme::kColumnW, 130};

// The bar of a step. The web page (WebUiHtml.h) has these numbers too.
constexpr int kStepW = 24;
constexpr Rect StepRect(int step) { return {theme::ColumnX(step / 4) + step % 4 * kStepW, theme::kTop + 17, 22, 90}; }
// The step at a place on the left screen, for the simulator's mouse. -1 if there is none.
int StepAt(int x, int y);

int Hits(const SeqTrackPattern& track);  // active steps within its length

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawStepGrid(Framebuffer&, const UiState&, int);
void DrawMatrix(Framebuffer&, const UiState&, int);
void DrawRing(Framebuffer&, const UiState&, int);

}  // namespace seq
}  // namespace monad
