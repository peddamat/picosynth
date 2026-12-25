// A page that only says something, in place of everything else: "No card".
#pragma once
#include "ui/Framebuffer.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

namespace monad {
namespace message {

void Draw(Framebuffer& fb, const UiState& s, int screen);

}  // namespace message
}  // namespace monad
