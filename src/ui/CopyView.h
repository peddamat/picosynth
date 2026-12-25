// The page while DUPLICATE is held. Left: what is copied. Right: where it can go, and what is there now.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace copy {

constexpr Rect kFrom{0, 56, kScreenW, 140};
constexpr Rect kPads{0, 56, kScreenW, 68};
constexpr Rect kGroups{0, 126, kScreenW, 74};
constexpr Rect kHints{0, 204, kScreenW, 56};

int NotesIn(const SeqTrackPattern& pattern);  // the steps with a note, up to its length
int LocksIn(const SeqTrackPattern& pattern);

// What the tile of a pattern says: THIS ONE, REPLACES or EMPTY.
const char* PadWord(const UiState& s, int slot);
// Whether the tile of a track shows that something of it would be replaced.
bool GroupHolds(const UiState& s, int track);

theme::Title TitleOf(const UiState&, int screen);
void DrawFrom(Framebuffer&, const UiState&, int);
void DrawPads(Framebuffer&, const UiState&, int);
void DrawGroups(Framebuffer&, const UiState&, int);
void DrawHints(Framebuffer&, const UiState&, int);

}  // namespace copy
}  // namespace monad
