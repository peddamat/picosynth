// The Sampling page (SAMPLING). Left: what is recorded, and from where. Right: the take, and where it goes.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace sampling {

enum SamplingKnob { kFrom, kGain, kStart, kLevel, kLength, kToTrack, kSlices, kSaveAs };

constexpr Rect kLive{theme::kLeft, theme::kTop, 396, 130};
constexpr Rect kMeters{theme::kLeft + 408, theme::kTop, theme::kWidth - 408, 130};
constexpr Rect kTake{theme::kLeft, theme::kTop, theme::kWidth, 90};
constexpr Rect kMemory{theme::kLeft, 150, theme::kWidth, 36};

const SamplingState& StateOf(const UiState&);  // never null

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawLive(Framebuffer&, const UiState&, int);
void DrawMeters(Framebuffer&, const UiState&, int);
void DrawTake(Framebuffer&, const UiState&, int);
void DrawMemory(Framebuffer&, const UiState&, int);

}  // namespace sampling
}  // namespace monad
