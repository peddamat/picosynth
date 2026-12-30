// What SHIFT + button does. The Shift page and the lights both ask here. The pads are in ui/ShiftPads.h, and the four
// keys above the right screen in ui/Actions.h.
#pragma once
#include "hal/Mk3Backend.h"
#include "ui/UiState.h"

namespace monad {

struct ShiftButton {
    Button button;
    const char* key;   // on the MK3. Rows that follow each other with the same key are one line on the page
    const char* name;  // of the function
    bool (*works)(const UiState&);
};
constexpr int kNumShiftButtons = 13;
const ShiftButton& ShiftButtonAt(int i);  // in the order of the page

uint16_t WorkingShiftButtons(const UiState& s);  // bit per row that does something now

}  // namespace monad
