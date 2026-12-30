// The Shift page shows after SHIFT was held for half a second, and goes when it is let go. It is only a picture: every
// SHIFT function works at once. Using anything before or after it shows puts it away until SHIFT is pressed again, so
// that it never comes over what was opened or changed. All on the input thread.
#include "app/App.h"

namespace monad {

namespace {
constexpr auto kShiftPage = std::chrono::milliseconds(500);
}  // namespace

// Comes before everything else in Handle, and takes nothing away from it.
void App::WatchShift(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    bool used = false;
    switch (e.type) {
        case InputEvent::Type::Button:
            if (e.index == uint8_t(Button::Shift)) {
                const auto now = ButtonHold::Clock::now();
                if (e.value < 0.5f) {
                    shiftHold_.Up(Button::Shift, now, kShiftPage);
                } else if (!shiftHold_.Any()) {
                    shiftHold_.Down(Button::Shift, now);
                    // With something else held already, SHIFT is pressed to go with it.
                    if (hold_.Any() || pageHold_.button >= 0 || eraseHeld_ || dupHeld_ || performHeld_ || stepOwner_ >= 0 ||
                        model_.padsHeld.load(relaxed) != 0)
                        shiftHold_.Use();
                }
            } else {
                used = e.value >= 0.5f;
            }
            break;
        case InputEvent::Type::PadHit:
        case InputEvent::Type::StripTouch: used = e.value > 0.0f; break;
        case InputEvent::Type::EncoderTurn:
        case InputEvent::Type::NavTurn:
        case InputEvent::Type::StepToggle:
        case InputEvent::Type::NoteOn: used = true; break;
        default: break;  // a hand that rests on a knob is not a use
    }
    if (used) shiftHold_.Use();
    ServiceShift();
}

void App::ServiceShift() {
    const bool shown = shiftHold_.Any() && !shiftHold_.held[0].used &&
                       ButtonHold::Clock::now() - shiftHold_.held[0].since >= kShiftPage;
    model_.shiftShown.store(shown, std::memory_order_relaxed);
}

}  // namespace monad
