// The SETTINGS page. Left: the list of its pages. Right: what the chosen one shows, and its knobs.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace settings {

constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, 130};
constexpr int kCards = 4;  // two by two
constexpr Rect CardRect(int card) { return {theme::kLeft + card % 2 * 232, theme::kTop + card / 2 * 66, 224, 62}; }

// One value of a page. The drawing and the key are both made from this.
struct Card {
    char heading[24] = {};  // empty: no card here
    char text[64] = {};
    char detail[32] = {};
    float bar = -1.0f;  // 0..1, or none
    bool small = false;  // the text is long
};
Card CardOf(const UiState&, int card);
// What the list says about a page.
void Summary(const UiState&, DevicePage page, char* text, size_t size);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawList(Framebuffer&, const UiState&, int);
void DrawCard(Framebuffer&, const UiState&, int card);

}  // namespace settings
}  // namespace monad
