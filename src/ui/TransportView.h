#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace transport {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kTempoCard{12, 36, 224, 96};
constexpr Rect kStatusPills{12, 140, 224, 42};
constexpr Rect kMetersCard{246, 36, 222, 146};
constexpr Rect kRateStrip{12, 36, 456, 62};
constexpr Rect kStripCard{12, 104, 456, 78};
constexpr int kEncoderTop = 192, kEncoderW = 120, kEncoderH = 80;

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawTempoCard(Framebuffer&, const UiState&, int);
void DrawStatusPills(Framebuffer&, const UiState&, int);
void DrawMetersCard(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawRateStrip(Framebuffer&, const UiState&, int);
void DrawStripCard(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

}  // namespace transport
}  // namespace monad
