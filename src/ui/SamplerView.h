#pragma once
#include "ui/Theme.h"

namespace monad {
namespace sampler {

constexpr Rect kWave{theme::kLeft, theme::kTop, theme::kWidth, 130};
constexpr Rect kFiles{theme::kLeft, theme::kTop, theme::kWidth, kFileRows * theme::kRowH};
constexpr Rect kPool{theme::kLeft, 168, theme::kWidth, 20};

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
// The sample with its slices, on the SAMPLER view or on the left screen of SOUND.
constexpr int kInSound = 1;
constexpr Rect kWaveInSound{theme::kLeft, 84, theme::kWidth, 102};
void DrawWave(Framebuffer&, const UiState&, int place);
uint16_t HeldSlices(const UiState&);  // bit per slice whose pad is down
void DrawFiles(Framebuffer&, const UiState&, int);
void DrawPool(Framebuffer&, const UiState&, int browser);  // browser = 1: with the numbers of the browser's list

}  // namespace sampler
}  // namespace monad
