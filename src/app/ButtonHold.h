// Buttons that open a page while they are held: MUTE, SOLO, DUPLICATE and ERASE. A short press is something else, so
// the page only shows after a while or once it is used. Input thread only.
#pragma once
#include <chrono>

#include "core/Events.h"

namespace monad {

// The keys above the right screen.
inline bool IsActionKey(Button b) { return b >= Button::Action1 && b <= Button::Action4; }

// A tap opens a page or changes what the pads are, and a hold only borrows it. See PageHold.cpp.
inline bool HasTapAndHold(Button b) {
    return (b >= Button::PadMode && b <= Button::StepMode) || (b >= Button::Tempo && b <= Button::Volume) ||
           b == Button::Scene || b == Button::Pattern;
}

struct ButtonHold {
    using Clock = std::chrono::steady_clock;
    static constexpr int kMax = 4;
    struct Entry {
        Button button = Button::Mute;
        bool used = false;  // not a short press any more
        Clock::time_point since{};
    };
    Entry held[kMax];  // in the order they went down. The last one decides the page
    int count = 0;

    bool Any() const { return count > 0; }
    Button Top() const { return held[count - 1].button; }  // only if Any

    static bool IsMix(Button b) { return b == Button::Mute || b == Button::Solo; }
    bool Has(Button button) const {
        for (int i = 0; i < count; ++i)
            if (held[i].button == button) return true;
        return false;
    }

    // While MUTE or SOLO is down, a press of the other is not a short press of its own, and nor is that other one.
    void Down(Button button, Clock::time_point now) {
        for (int i = 0; i < count; ++i)
            if (held[i].button == button) return;
        if (count == kMax) return;
        const bool combined = Has(Button::Mute) || Has(Button::Solo);
        Use();
        held[count] = {button, combined, now};
        ++count;
    }
    // True if it was a short press.
    bool Up(Button button, Clock::time_point now, Clock::duration shortPress) {
        for (int i = 0; i < count; ++i) {
            if (held[i].button != button) continue;
            const bool tap = !held[i].used && now - held[i].since < shortPress;
            --count;
            for (int k = i; k < count; ++k) held[k] = held[k + 1];
            return tap;
        }
        return false;
    }
    void Use() {
        for (int i = 0; i < count; ++i) held[i].used = true;
    }
    bool Shown(Clock::time_point now, Clock::duration delay) const {
        return Any() && (held[count - 1].used || now - held[count - 1].since >= delay);
    }
};

}  // namespace monad
