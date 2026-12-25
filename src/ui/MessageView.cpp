#include "ui/MessageView.h"

namespace monad {
namespace message {

using namespace theme;

namespace {
constexpr int kX = 40;
}  // namespace

void DrawGoodbye(Framebuffer& fb, const UiState& s, int screen) {
    fb.Fill({0, 0, kScreenW, kScreenH}, kBlack);
    if (screen != 0) return;
    static constexpr const char* kLines[] = {"Saving what is not saved yet. Do not pull the power.",
                                             "Everything is saved. You can pull the power now.",
                                             "Your changes are kept for the next start. You can pull the power now.",
                                             "Changes that were not saved are lost. You can pull the power now."};
    fb.Text(kFontDisplay, kX, 104, s.goodbye == Goodbye::Wait ? "Shutting down" : "Safe to unplug", kText);
    fb.Text(kFontBody, kX, 132, kLines[int(s.goodbye)], s.goodbye == Goodbye::Lost ? kNotice : kDim);
}

void Draw(Framebuffer& fb, const UiState&, int screen) {
    fb.Fill({0, 0, kScreenW, kScreenH}, kBlack);
    if (screen != 0) return;
    fb.Text(kFontDisplay, kX, 104, "No card", kText);
    fb.Text(kFontBody, kX, 132, "You can play and make patterns, but nothing can be saved.", kDim);
    fb.Text(kFontBody, kX, 150, "Switch off, put the card in and switch on again.", kDim);
    Hint(fb, kX, 192, "PLAY", "go on without a card");
}

}  // namespace message
}  // namespace monad
