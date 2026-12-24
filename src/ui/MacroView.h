// The MACRO overlay. Left: the four macros and their targets. Right: how far the selected one moves each target.
#pragma once
#include <cstddef>

#include "ui/Theme.h"

namespace monad {
namespace macro {

constexpr Rect ColumnRect(int i) { return {i * theme::kColumnW, 54, theme::kColumnW, 134}; }  // above its knob
constexpr Rect TargetRect(int i) { return {i * theme::kColumnW, 54, theme::kColumnW, 104}; }
constexpr Rect kHelp{theme::kLeft, 166, theme::kWidth, 20};

const char* ParamName(int slot);
const char* TargetName(const UiState& s, const MacroTarget& target);

// One target of the selected macro, as it is drawn: where the knob is, and where the macro takes it from and to.
struct Range {
    bool used = false;
    float knob = 0.0f, from = 0.0f, to = 0.0f;
};
Range RangeOf(const UiState& s, int target);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawColumn(Framebuffer&, const UiState&, int i);
void DrawTarget(Framebuffer&, const UiState&, int target);
void DrawHelp(Framebuffer&, const UiState&, int);

}  // namespace macro
}  // namespace monad
