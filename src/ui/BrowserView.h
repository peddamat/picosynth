// The BROWSER overlay: the WAV files, SF2 files or DX7 banks of the sample folder, with a preview before loading.
#pragma once
#include <cstddef>

#include "ui/Theme.h"

namespace monad {
namespace browser {

constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, kBrowserRows * theme::kRowH};
constexpr Rect kDetails{theme::kLeft, theme::kTop, theme::kWidth, 108};

enum Slot { kType, kFile, kPreview, kLevel, kTrack, kLoadAs };  // the last two knobs have no function

const char* ParamName(int slot);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawList(Framebuffer&, const UiState&, int);
void DrawDetails(Framebuffer&, const UiState&, int);

}  // namespace browser
}  // namespace monad
