#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace pat {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kPatternGrid{12, 34, 456, 152};
constexpr Rect kSceneGrid{12, 34, 456, 114};
constexpr Rect kEventsBar{14, 154, 452, 28};
constexpr int kEncoderTop = 192, kEncoderW = 120, kEncoderH = 80;

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawPatternGrid(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawSceneGrid(Framebuffer&, const UiState&, int);
void DrawEventsBar(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

}  // namespace pat
}  // namespace monad
