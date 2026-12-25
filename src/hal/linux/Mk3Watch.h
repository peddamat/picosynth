// What to do while there is no usable MK3: wait, say why, or reset its USB port. No system calls, so that a test can
// run it.
//
// Seen once on the board (docs/HARDWARE.md): after a power-up the MK3 was on USB, but usbhid gave up on it with
// error -110, so there was no /dev/hidraw. Rebinding usbhid and toggling "authorized" did not help. A port reset had not
// been tried. It is the strongest thing software can do here, because the supply of the port cannot be switched.
#pragma once
#include <chrono>

namespace monad {

class Mk3Watch {
public:
    using Time = std::chrono::steady_clock::time_point;

    static constexpr int kResets = 3;
    static constexpr std::chrono::seconds kNormal{2};  // Linux needs well under a second when all goes well
    // More than the 5 s that the kernel gives each request before it is a time-out.
    static constexpr std::chrono::seconds kFirstReset{10};
    static constexpr std::chrono::seconds kBetweenResets{20};
    // Off the bus for this long is a cable that was pulled. A reset takes less.
    static constexpr std::chrono::seconds kUnplugged{2};

    struct Advice {
        bool reset = false;         // reset the port now
        const char* say = nullptr;  // for the log, said once each time it becomes true
    };

    // Call it every time the MK3 could not be opened.
    Advice Look(bool onUsb, bool hasHidraw, Time now) {
        Advice advice;
        if (!onUsb) {
            if (state_ != State::Absent) {
                state_ = State::Absent;
                since_ = now;
                advice.say = "No MK3 on USB. Waiting for it.";
            }
            if (now - since_ >= kUnplugged) resets_ = 0;
            return advice;
        }
        if (hasHidraw) {
            // Something else keeps it from opening. The caller knows the reason and a reset would not help.
            state_ = State::Usable;
            return advice;
        }
        if (state_ != State::NoControls) {
            state_ = State::NoControls;
            since_ = now;
            said_ = false;
            next_ = now + (resets_ == 0 ? kFirstReset : kBetweenResets);
            return advice;
        }
        if (!said_ && now - since_ >= kNormal) {
            said_ = true;
            advice.say = "The MK3 is on USB, but Linux has not set up its controls (no hidraw). Waiting.";
            return advice;
        }
        if (now < next_ || resets_ > kResets) return advice;
        next_ = now + kBetweenResets;
        if (++resets_ > kResets) {
            advice.say = "The MK3 does not answer. Power-cycle it: pull its USB cable (and its own supply, if it has one) "
                         "and plug it in again. The kernel's reason: dmesg | grep -iE 'usb|hid'";
            return advice;
        }
        advice.reset = true;
        advice.say = "Still no controls from the MK3. Resetting its USB port.";
        return advice;
    }

    void Opened() { *this = Mk3Watch{}; }

private:
    enum class State { Unknown, Absent, NoControls, Usable };
    State state_ = State::Unknown;
    Time since_{};
    Time next_{};
    int resets_ = 0;
    bool said_ = false;
};

}  // namespace monad
