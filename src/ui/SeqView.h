#pragma once
#include "ui/Theme.h"

namespace monad {
namespace seq {

constexpr Rect kStepGrid{0, theme::kTop, kScreenW, 130};
constexpr Rect kMatrix{0, theme::kTop, 3 * theme::kColumnW, 130};
constexpr Rect kRing{3 * theme::kColumnW, theme::kTop, theme::kColumnW, 130};

// The bar of a step. The web page (WebUiHtml.h) has these numbers too.
constexpr int kStepW = 24;
constexpr Rect StepRect(int column) { return {theme::ColumnX(column / 4) + column % 4 * kStepW, theme::kTop + 17, 22, 86}; }
// The step of the page at a place on the left screen, for the simulator's mouse. -1 if there is none.
int StepAt(int x, int y);

// Of the page that is shown. A track with fewer pages than the selected one shows its last.
int FirstStep(const UiState& s, const SeqTrackPattern& track);
int Hits(const SeqTrackPattern& track);  // active steps within its length
void FormatGate(int gate, char* text, size_t size);
int NoteOf(const UiState& s, const SeqStep& step);  // of an empty step: what it gets when it is added

// While the pads are the steps of a kit, the right screen shows its drums, and knob 5 chooses the one for new steps.
bool ChoosesDrum(const UiState& s);
int NewDrum(const UiState& s);  // its note
int NewDrumPad(const UiState& s);  // the pad that it is on, or -1

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawStepGrid(Framebuffer&, const UiState&, int);
void DrawMatrix(Framebuffer&, const UiState&, int);
void DrawRing(Framebuffer&, const UiState&, int);
void DrawDrums(Framebuffer&, const UiState&, int);  // in pad::kPads

}  // namespace seq
}  // namespace monad
