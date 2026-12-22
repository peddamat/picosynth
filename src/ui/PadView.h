#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace pad {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kLeftCard{12, 36, 456, 148};
constexpr Rect kPadGrid{12, 36, 456, 148};
constexpr int kEncoderTop = 192, kEncoderW = 120, kEncoderH = 80;

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawLeftCard(Framebuffer&, const UiState&, int);
void DrawPadGrid(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

}  // namespace pad
}  // namespace monad
