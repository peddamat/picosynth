// The right screen while PERFORM is held: what each pad does, and the amount the strip has set.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace perform {

constexpr Rect PadRect(int pad) {  // pad 0 is bottom left
    return {pad % 4 * theme::kColumnW + 4, 54 + (3 - pad / 4) * 44, theme::kColumnW - 8, 40};
}
constexpr Rect kAmount{theme::kLeft, 236, theme::kWidth, 30};

theme::Title TitleOf(const UiState&, int screen);
void DrawPad(Framebuffer&, const UiState&, int pad);
void DrawAmount(Framebuffer&, const UiState&, int);

}  // namespace perform
}  // namespace monad
