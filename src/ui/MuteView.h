// The page while MUTE or SOLO is held (s.overlay says which). Left: the eight tracks, laid out as pads 1 to 8.
// Right: what waits for the bar.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace mute {

// Track 1 is at the bottom left.
constexpr Rect TileRect(int track) { return {4 + track % 4 * 120, track < 4 ? 164 : 58, 112, 100}; }
constexpr Rect kWaiting{0, 56, kScreenW, 148};
constexpr Rect kHints{0, 204, kScreenW, 56};

theme::Title TitleOf(const UiState&, int screen);
void DrawTile(Framebuffer&, const UiState&, int track);
void DrawWaiting(Framebuffer&, const UiState&, int);
void DrawHints(Framebuffer&, const UiState&, int);

}  // namespace mute
}  // namespace monad
