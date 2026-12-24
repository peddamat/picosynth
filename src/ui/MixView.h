// The MIX / FX view. Left: level, pan and meter of all tracks. Right: five pages with the effects.
#pragma once
#include <cstddef>

#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace mix {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr int kChannelW = 57;
constexpr Rect ChannelRect(int track) { return {12 + track * kChannelW, 34, kChannelW, 152}; }
constexpr Rect kPicture{12, 38, 456, 146};
constexpr int kReturnsPage = 3;  // shows the output instead of a picture
constexpr int kPumpPage = 4;
constexpr int kMasterBars = 3;  // left, right, limiter
constexpr Rect BarRect(int bar) { return {12, 40 + bar * 48, 456, 44}; }

// What a channel shows, in pixels. Both the drawing and its key use this, so they cannot disagree.
struct Channel {
    int meter = 0, level = 0, pan = 0;
    bool selected = false, silent = false, solo = false;
};
Channel ChannelOf(const UiState& s, int track);
int RepeatMs(const UiState& s);
int BarLength(const UiState& s, int bar);

const char* ParamName(int slot, const UiState& s);
bool KnobAutomated(int slot, const UiState& s);
float EncoderValue(int slot, const UiState& s);  // 0..1
void FormatParam(int slot, const UiState& s, char* text, size_t size);

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawChannel(Framebuffer&, const UiState&, int track);
void DrawPicture(Framebuffer&, const UiState&, int);
void DrawBar(Framebuffer&, const UiState&, int bar);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

}  // namespace mix
}  // namespace monad
