// The sound page, on BROWSER and PLUG-IN: sounds by engine, files of the sample folder and saved sounds. A sound
// is heard on the track before it is taken. See docs/PRESETS.md.
#pragma once
#include <cstddef>

#include "ui/Theme.h"

namespace monad {
namespace browser {

constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};
constexpr Rect kDetails{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};

// ENGINE chooses the tab. The fifth knob is LOAD KNOBS, or LOAD AS with a LEVEL beside it on the SAMPLER tab.
enum Slot { kTab, kEntry, kHear, kUnused, kLoad, kLevel };

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawList(Framebuffer&, const UiState&, int);
void DrawDetails(Framebuffer&, const UiState&, int);

}  // namespace browser
}  // namespace monad
