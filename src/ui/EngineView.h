// The page that chooses the engine of a track. Left: the six engines. Right: the pads and four knobs of the one that is
// heard.
#pragma once
#include "ui/PadView.h"
#include "ui/Theme.h"

namespace monad {
namespace engines {

constexpr Rect TileRect(int engine) { return {4 + engine % 3 * 158, 56 + engine / 3 * 82, 154, 76}; }
constexpr Rect kHints{0, 224, kScreenW, 36};

bool NeedsFile(const UiState& s, EngineId engine);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawTile(Framebuffer&, const UiState&, int engine);
void DrawHints(Framebuffer&, const UiState&, int);

}  // namespace engines
}  // namespace monad
