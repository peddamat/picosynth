// The Song page. Left: the scenes in the order they play. Right: what each track does in the chosen scene.
#pragma once
#include "ui/Theme.h"

namespace monad {
namespace song {

// What the title says about the running song by itself: one bar before the next scene, and when it has come. Otherwise
// Notice::None. scene: which one, counted from 0.
Notice NoticeOf(const UiState& s, uint8_t& scene);

constexpr Rect kScenes{0, 54, kScreenW, 134};
constexpr Rect kTracks{0, 54, kScreenW, 134};

// The cards stand side by side. A scene in the song gets wider with its bars, the others are narrow.
Rect CardRect(const PatternBankSummary& bank, int scene);
// Where the song is, in pixels. -1 if it does not play.
int PlayheadX(const UiState& s);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawScenes(Framebuffer&, const UiState&, int);
void DrawTracks(Framebuffer&, const UiState&, int);

}  // namespace song
}  // namespace monad
