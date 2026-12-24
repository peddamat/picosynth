// The BROWSER overlay: the WAV files, SF2 files or DX7 banks of the sample folder, with a preview before loading.
#pragma once
#include <cstddef>

#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace browser {

constexpr Rect kHeader{0, 0, kScreenW, 28};
constexpr Rect kList{12, 38, 456, 144};
constexpr Rect kDetails{12, 38, 456, 116};
constexpr int kEncoderTop = 192, kEncoderW = kScreenW / 4, kEncoderH = kScreenH - 192;

enum Slot { kType, kFile, kPreview, kLevel, kTrack, kLoadAs };  // the last two knobs have no function

const char* ParamName(int slot);
float EncoderValue(int slot, const BrowserState& state, int track);  // 0..1
void FormatParam(int slot, const BrowserState& state, int track, char* text, size_t size);

void DrawHeaderLeft(Framebuffer&, const UiState&, int);
void DrawHeaderRight(Framebuffer&, const UiState&, int);
void DrawList(Framebuffer&, const UiState&, int);
void DrawDetails(Framebuffer&, const UiState&, int);
void DrawEncoder(Framebuffer&, const UiState&, int slot);

// Shared with the FILE overlay. An unused knob has a name only.
void DrawKnob(Framebuffer&, const UiState&, int slot, bool used, float value, const char* text, const char* name);

}  // namespace browser
}  // namespace monad
