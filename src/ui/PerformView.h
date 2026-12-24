// The right screen while PERFORM is held: what each pad does, and the amount the strip has set.
#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace perform {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect PadRect(int pad) { return {12 + pad % 4 * 116, 36 + (3 - pad / 4) * 48, 108, 42}; }  // pad 0 bottom left
constexpr Rect kAmount{12, 232, 456, 32};

void DrawHeader(Framebuffer&, const UiState&, int);
void DrawPad(Framebuffer&, const UiState&, int pad);
void DrawAmount(Framebuffer&, const UiState&, int);

}  // namespace perform
}  // namespace monad
