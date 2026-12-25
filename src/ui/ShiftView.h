// The Shift page: what SHIFT does, on the buttons and on the pads. It shows while SHIFT is held.
#pragma once
#include "ui/ShiftButtons.h"
#include "ui/Theme.h"

namespace monad {
namespace shift {

constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};  // of both screens

// One line of the left screen.
struct Cell {
    const char* key;
    const char* name;
    bool works;  // otherwise dim, as its light is off
};
int ButtonCells(const UiState& s, Cell (&cells)[kNumShiftButtons]);

// One line of the right screen: a row of pads that have functions.
struct PadLine {
    char key[8];
    int pads[4];  // 0 to 15
    int count;
};
int PadLines(PadLine (&lines)[4]);  // the top row first

theme::Title TitleOf(const UiState&, int screen);
void DrawButtons(Framebuffer&, const UiState&, int);
void DrawPads(Framebuffer&, const UiState&, int);

}  // namespace shift
}  // namespace monad
