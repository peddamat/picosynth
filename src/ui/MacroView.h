// The MACRO overlay. Left: the four macros and their targets. Right: how far the selected one moves each target.
#pragma once
#include <cstddef>

#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace macro {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect ColumnRect(int i) { return {6 + i * 120, 38, 108, 146}; }  // above its knob
constexpr Rect RowRect(int target) { return {12, 38 + target * 30, 456, 28}; }
constexpr Rect kHelp{12, 160, 456, 24};

const char* ParamName(int slot);
float EncoderValue(int slot, const UiState& s);  // 0..1
void FormatParam(int slot, const UiState& s, char* text, size_t size);
const char* TargetName(const UiState& s, const MacroTarget& target);

// One target of the selected macro, as it is drawn: where the knob is, and where the macro takes it from and to.
struct Row {
    bool used = false;
    float knob = 0.0f, from = 0.0f, to = 0.0f;
};
Row RowOf(const UiState& s, int target);

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawColumn(Framebuffer&, const UiState&, int i);
void DrawRow(Framebuffer&, const UiState&, int target);
void DrawHelp(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

}  // namespace macro
}  // namespace monad
