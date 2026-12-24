#pragma once
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace sampler {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kWave{12, 38, 456, 144};
constexpr Rect kFiles{12, 38, 456, 116};
constexpr Rect kPool{12, 156, 456, 28};

// The part of a SoundFont's preset list that fits on the screen, around the selected one.
struct PresetRows {
    int first, end, selected;
};
PresetRows VisiblePresets(const UiState&);

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawWave(Framebuffer&, const UiState&, int);
void DrawFiles(Framebuffer&, const UiState&, int);
void DrawPool(Framebuffer&, const UiState&, int);

}  // namespace sampler
}  // namespace monad
