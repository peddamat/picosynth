#pragma once
#include "ui/Theme.h"

namespace monad {
namespace sampler {

constexpr Rect kWave{theme::kLeft, theme::kTop, theme::kWidth, 130};
constexpr Rect kFiles{theme::kLeft, theme::kTop, theme::kWidth, kFileRows * theme::kRowH};
constexpr Rect kPool{theme::kLeft, 170, theme::kWidth, 18};

// The part of a SoundFont's preset list that fits on the screen, around the selected one.
struct PresetRows {
    int first, end, selected;
};
PresetRows VisiblePresets(const UiState&);

const SamplerState& StateOf(const UiState&);  // never null
// "Message" in the middle of an empty list, with a second line that says what to do.
void Empty(Framebuffer&, const Rect& area, const char* text, const char* help = "");
void FileRow(Framebuffer&, int row, bool selected, const SamplerState::Row& file, Color accent);

theme::Title TitleOf(const UiState&, int screen);
void DrawWave(Framebuffer&, const UiState&, int);
void DrawFiles(Framebuffer&, const UiState&, int);
void DrawPool(Framebuffer&, const UiState&, int browser);  // browser = 1: with the numbers of the browser's list

}  // namespace sampler
}  // namespace monad
