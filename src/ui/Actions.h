// What the four keys above the right screen do. The screens, the lights, the simulators and App all ask here.
#pragma once
#include "ui/UiState.h"

namespace monad {

constexpr int kActionKeys = 4;

// One key as it is now.
struct ActionKey {
    enum State : uint8_t {
        Off,    // no action, or it cannot do anything now
        Ready,
        On,
        Asks    // pressed once, and waits for the second press
    };
    Action action = Action::None;
    uint8_t state = Off;
    char name[16] = {};
};

// A page without actions of its own has PLAY, ENGINE and MUTE.
bool HasOwnActions(Overlay overlay, uint8_t patternFocus);
// With SHIFT, a page has four other actions or the same ones.
bool HasShiftActions(Overlay overlay, uint8_t patternFocus);
Action ActionOf(Overlay overlay, uint8_t patternFocus, int key, bool shift);

ActionKey ActionKeyOf(const UiState& s, int key);

// The pattern after the current one gives the notes.
constexpr int MixSource(int activeSlot) { return (activeSlot + 1) % kPatternSlots; }

}  // namespace monad
