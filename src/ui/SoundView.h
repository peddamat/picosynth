#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace sound {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kEngineStrip{0, 34, kScreenW, 22};
constexpr Rect kScope{12, 62, 456, 120};
constexpr Rect kFilter{12, 38, 222, 144};
constexpr Rect kEnvelope{246, 38, 222, 144};
constexpr int kEncoderTop = 192, kEncoderW = 120, kEncoderH = 80;

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawEngineStrip(Framebuffer&, const UiState&, int);
void DrawScope(Framebuffer&, const UiState&, int);
void DrawFilter(Framebuffer&, const UiState&, int);
void DrawEnvelope(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

}  // namespace sound
}  // namespace monad
