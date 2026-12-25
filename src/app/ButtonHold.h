// Buttons that open a page while they are held: MUTE and SOLO. A short press is something else, so the page only
// shows after a while or once it is used. Input thread only.
#pragma once
#include <chrono>

#include "core/Events.h"

namespace monad {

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

    // While another one is down, a press is not a short press of its own, and nor is that other one.
    void Down(Button button, Clock::time_point now) {
        for (int i = 0; i < count; ++i)
            if (held[i].button == button) return;
        if (count == kMax) return;
        Use();
        held[count] = {button, count > 0, now};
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
