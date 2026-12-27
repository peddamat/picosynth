// LEARN: the page with the lessons (SHIFT + SELECT), and the card that a lesson puts over whatever page is open.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace learn {

// No knobs, so the picture has their room too.
constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, kScreenH - theme::kTop - 4};
constexpr Rect kAbout{theme::kLeft, theme::kTop, theme::kWidth, kScreenH - theme::kTop - 4};

theme::Title TitleOf(const UiState&, int screen);
void DrawList(Framebuffer&, const UiState&, int);
void DrawAbout(Framebuffer&, const UiState&, int);

// The card covers the lower part of the picture, and never the knobs or the title. It has the whole width, with a
// margin in black, so that it does not blend with the page.
constexpr Rect kCard{0, 108, kScreenW, 82};
// The screen that has it: the right one, unless that shows what the pads are. -1 without a lesson.
int CardScreen(const UiState& s);
void DrawCard(Framebuffer& fb, const UiState& s);
uint64_t CardKey(const UiState& s);

// The room for the words, for the test that all of them fit.
constexpr int kWordsWidth = 352, kRememberWidth = 264;

}  // namespace learn
}  // namespace monad
