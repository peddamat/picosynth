// The MIX / FX view. Left: level, pan and meter of all tracks. Right: five pages with the effects.
#pragma once
#include <cstddef>

#include "ui/Theme.h"

namespace monad {
namespace mix {

constexpr int kChannelW = theme::kColumnW / 2;
constexpr Rect ChannelRect(int track) { return {track * kChannelW, 54, kChannelW, 134}; }
constexpr Rect kPages{theme::kLeft, theme::kTop, theme::kWidth, 22};
constexpr Rect kEffect{theme::kLeft, 84, theme::kWidth, 102};
constexpr int kDelayPage = 2;
constexpr int kReturnsPage = 3;  // shows the output instead of a picture
constexpr int kPumpPage = 4;
constexpr int kMasterBars = 3;  // left, right, limiter
constexpr Rect BarRect(int bar) { return {theme::kLeft, 82 + bar * 26 + bar / 2 * 16, theme::kWidth, bar == 0 ? 26 : 38}; }

// What a channel shows, in pixels. Both the drawing and its key use this, so they cannot disagree.
struct Channel {
    int meter = 0, level = 0, pan = 0;
    bool selected = false, silent = false, muted = false, solo = false;
};
Channel ChannelOf(const UiState& s, int track);
int RepeatMs(const UiState& s);
int BarLength(const UiState& s, int bar);

theme::Title TitleOf(const UiState&, int screen);
theme::Knob KnobOf(const UiState&, int slot);
void DrawChannel(Framebuffer&, const UiState&, int track);
void DrawPages(Framebuffer&, const UiState&, int);
void DrawEffect(Framebuffer&, const UiState&, int);
void DrawBar(Framebuffer&, const UiState&, int bar);

}  // namespace mix
}  // namespace monad
