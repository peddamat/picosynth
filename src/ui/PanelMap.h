// The controller as a small picture, to say where a button is. The places are those of the MK3.
#pragma once
#include "ui/Framebuffer.h"
#include "ui/LearnState.h"

namespace monad {
namespace panelmap {

// Of the whole front, in the units of the table. About a quarter of a millimetre.
constexpr int kW = 1160, kH = 856;
// The size of the picture for a width in pixels.
constexpr int HeightOf(int width) { return (width * kH + kW / 2) / kW; }

// How many, and where. Several only for pads. A view is the key above the left screen, not the button at the left.
int PlacesOf(const LearnTarget& target, Rect (&out)[16]);
int PlacesOf(Button button, Rect (&out)[16]);

// Everything in `quiet`, on `ground`. The caller paints single controls over it.
void Draw(Framebuffer& fb, int x, int y, int width, Color ground, Color quiet, Color screens);
// The controls of a target. grow: pixels around them, so that small ones are found.
void Mark(Framebuffer& fb, int x, int y, int width, const LearnTarget& target, Color color, int grow = 1);
void Mark(Framebuffer& fb, int x, int y, int width, Button button, Color color, int grow = 1);

}  // namespace panelmap
}  // namespace monad
