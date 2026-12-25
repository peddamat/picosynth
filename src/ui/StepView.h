// One step: what it plays, for how long, and which knobs are different on it.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace step {

constexpr Rect kStrip{theme::kLeft, theme::kTop, theme::kWidth, 22};
constexpr Rect kNote{theme::kLeft, 84, 112, 102};
constexpr Rect kLength{136, 84, theme::kRight - 136, 102};
constexpr Rect kHead{theme::kLeft, theme::kTop, theme::kWidth, 18};
constexpr Rect LockRect(int row) { return {theme::kLeft, 76 + row * 28, theme::kWidth, 24}; }

constexpr int kShownSteps = 4;  // in kLength, from the selected one on
int StepAfter(const UiState& s, int count);

// What a lock says. The other value is what all steps without a lock have.
struct LockText {
    char name[16] = {};  // empty: a free place
    char here[24] = {}, rest[24] = {};
};
LockText LockOf(const UiState& s, int row);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawStrip(Framebuffer&, const UiState&, int);
void DrawNote(Framebuffer&, const UiState&, int);
void DrawLength(Framebuffer&, const UiState&, int);
void DrawHead(Framebuffer&, const UiState&, int);
void DrawLock(Framebuffer&, const UiState&, int row);

}  // namespace step
}  // namespace monad
