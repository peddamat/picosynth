// The TEMPO / SWING / VOLUME overlay. Left: tempo and levels. Right: note repeat and the touch strip.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace transport {

constexpr Rect kTempo{theme::kLeft, theme::kTop, theme::kColumnW + theme::kInnerW, 130};  // above BPM and SWING
constexpr Rect kMaster{theme::ColumnX(2), theme::kTop, theme::kInnerW, 130};
constexpr Rect kFollow{theme::ColumnX(3), theme::kTop, theme::kInnerW, 130};
constexpr Rect kRates{theme::kLeft, theme::kTop, theme::kWidth, 22};
constexpr Rect kPulses{theme::kLeft, 84, theme::kWidth, 46};
constexpr Rect kStripModes{theme::kLeft, 138, theme::kWidth, 22};
constexpr Rect kStrip{theme::kLeft, 166, theme::kWidth, 20};

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawTempo(Framebuffer&, const UiState&, int);
void DrawMaster(Framebuffer&, const UiState&, int);
void DrawFollow(Framebuffer&, const UiState&, int);
void DrawRates(Framebuffer&, const UiState&, int);
void DrawPulses(Framebuffer&, const UiState&, int);
void DrawStripModes(Framebuffer&, const UiState&, int);
void DrawStrip(Framebuffer&, const UiState&, int);

}  // namespace transport
}  // namespace monad
