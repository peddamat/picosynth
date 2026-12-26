// The page that chooses the engine of a track. Left: the engines. Right: the pads and four knobs of the one that is
// heard.
#pragma once
#include "ui/PadView.h"
#include "ui/Theme.h"

namespace monad {
namespace engines {

constexpr int kColumns = 4;
constexpr Rect TileRect(int place) { return {4 + place % kColumns * 119, 56 + place / kColumns * 82, 115, 76}; }
constexpr Rect kHints{0, 224, kScreenW, 36};

constexpr int PlaceOf(EngineId engine) {
    int place = 0;
    while (place + 1 < kNumEngines && kEngineOrder[place] != engine) ++place;
    return place;
}
// DAISY DRUM, the last one, is only there for a track that has it.
constexpr int Offered(EngineId onTrack) { return onTrack == EngineId::DaisyDrum ? kNumEngines : kNumEngines - 1; }
bool MissesFile(const UiState& s, EngineId engine);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawTile(Framebuffer&, const UiState&, int place);
void DrawHints(Framebuffer&, const UiState&, int);

}  // namespace engines
}  // namespace monad
