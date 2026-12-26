// A page that only says something, in place of everything else: "No card", and "Safe to unplug" at the end.
#pragma once
#include "ui/Framebuffer.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

namespace monad {
namespace message {

void Draw(Framebuffer& fb, const UiState& s, int screen);
void DrawGoodbye(Framebuffer& fb, const UiState& s, int screen);

}  // namespace message
}  // namespace monad
