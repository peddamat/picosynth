// The sound page, on BROWSER and PLUG-IN: sounds by kind and by engine, saved sounds, DX7 banks and the files of the
// sample folder. A sound is heard on the track before it is taken. See docs/PRESETS.md.
#pragma once
#include <cstddef>

#include "ui/SamplerState.h"
#include "ui/Theme.h"

namespace monad {
namespace browser {

constexpr Rect kList{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};
constexpr Rect kDetails{theme::kLeft, theme::kTop, theme::kWidth, theme::kBottom - theme::kTop};

// The fifth knob is LOAD KNOBS, or LOAD AS with a LEVEL beside it on the FILES tab.
enum Slot { kTab, kEntry, kEngine, kHear, kLoad, kLevel };

const char* TabName(int tab);
// The tab of a category in a file of sounds, which is the name of the tab in small letters. -1 if there is none.
int TabOfCategory(const char* category);
// The banks and the files are of one engine anyway.
constexpr bool HasFilter(int tab) { return tab != BrowserState::Files && tab != BrowserState::Banks; }
EngineId FilterEngine(int filter);  // Count: all of them

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawList(Framebuffer&, const UiState&, int);
void DrawDetails(Framebuffer&, const UiState&, int);

}  // namespace browser
}  // namespace monad
