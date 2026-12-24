// What every light on the controller shows. The MK3, the simulator and the web page only translate it into
// their own colours, so they cannot disagree. The rules are in docs/UI_PLAN.md, section 1.
#pragma once
#include <cstdint>
#include <cstring>

#include "core/Events.h"
#include "hal/Mk3Backend.h"

namespace monad {

struct Light {
    enum Level : uint8_t { Off, Dim, Bright };
    static constexpr uint8_t kWhite = 8, kRed = 9;  // 0 to 7 are the tracks

    uint8_t color = kWhite;
    uint8_t level = Off;
};

constexpr int kStripLights = 25;

struct PanelLights {
    Light buttons[int(Button::Last) + 1];  // by function: all buttons with the same one look the same
    Light pads[16];                        // 0 is bottom left
    Light strip[kStripLights];

    Light& operator[](Button b) { return buttons[int(b)]; }
    const Light& operator[](Button b) const { return buttons[int(b)]; }
    bool operator!=(const PanelLights& o) const { return std::memcmp(this, &o, sizeof o) != 0; }
};
static_assert(sizeof(PanelLights) == sizeof(Light) * (int(Button::Last) + 1 + 16 + kStripLights),
              "padding would break the comparison");

PanelLights LightsFor(const PanelState& state);
uint32_t LightRgb(uint8_t color);  // for the simulators

}  // namespace monad
