#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace seq {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kStepGrid{12, 36, 456, 148};
constexpr Rect kMatrix{12, 36, 300, 148};
constexpr Rect kEuclidRing{324, 36, 144, 148};
constexpr int kEncoderTop = 192, kEncoderW = 120, kEncoderH = 80;
constexpr int kStepColX = 16, kStepColW = 28;

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawStepGrid(Framebuffer&, const UiState&, int);
void DrawMatrix(Framebuffer&, const UiState&, int);
void DrawEuclidRing(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

}  // namespace seq
}  // namespace monad
