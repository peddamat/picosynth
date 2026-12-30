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

// Each view has its own, and so have most pages. The others have PLAY, ENGINE and MUTE. view only counts without a page.
bool HasOwnActions(Overlay overlay);
// With SHIFT, a page has four other actions or the same ones.
bool HasShiftActions(Overlay overlay, View view);
Action ActionOf(Overlay overlay, View view, int key, bool shift);
Action ClearKey(int key);  // while CLEAR asks
// The keys of a lesson, which SELECT puts over those of the page.
Action LessonKey(int key);
// A lesson has a song of its own, and that of the user waits. Nothing may touch the files of the user in the meantime.
bool AllowedInLesson(Action action, int lesson);

ActionKey ActionKeyOf(const UiState& s, int key);

// The pattern after the current one gives the notes.
constexpr int MixSource(int activeSlot) { return (activeSlot + 1) % kPatternSlots; }

}  // namespace monad
