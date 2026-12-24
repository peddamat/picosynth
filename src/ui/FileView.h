// The FILE overlay: the list of projects, and what is in the current one.
#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace file {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kList{12, 38, 456, 144};
constexpr Rect kTracks{12, 38, 456, 144};
constexpr Rect kHelp{0, 192, kScreenW, kScreenH - 192};

const char* ParamName(int slot);  // only the first knob has a function
float EncoderValue(int slot, const ProjectState& state);

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawList(Framebuffer&, const UiState&, int);
void DrawTracks(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);
void DrawHelp(Framebuffer&, const UiState&, int);

}  // namespace file
}  // namespace monad
