// Also see CopyHold.cpp for DUPLICATE and ERASE.
// MUTE and SOLO: a short press is about the selected track, and while one of them is held the pads are about all
// eight, at once or at the next bar. All on the input thread.
#include "app/App.h"

namespace monad {

namespace {
// The same as for a step pad: a shorter press is not yet holding.
constexpr auto kButtonHold = std::chrono::milliseconds(250);
}  // namespace

void App::SyncTrackMutes() {
    TakeSwitchedMutes();  // what goes to the audio thread must not undo what it has done
    const auto relaxed = std::memory_order_relaxed;
    const uint8_t silent = SilentTracks(model_.muted.load(relaxed), model_.solo.load(relaxed));
    for (int t = 0; t < kNumTracks; ++t)
        SendToAudio({AudioEvent::Type::Mute, uint8_t(t), 0, silent >> t & 1 ? 1.0f : 0.0f});
}

uint32_t App::NextBar() const { return (core_.SeqStep() / 16u + 1u) * 16u; }

// The audio thread has switched: make the changes that waited the current state.
void App::TakeSwitchedMutes() {
    if (!planned_.mutes || core_.SwitchedMuteId() != nextSwitch_.muteId) return;
    // A scene of the same step comes first. It calls here when it has taken over.
    if (planned_.scene >= 0 && core_.SwitchedId() == nextSwitch_.id) return;
    const auto relaxed = std::memory_order_relaxed;
    const MixWait wait = model_.waiting.load(relaxed);
    model_.muted.store(wait.Muted(model_.muted.load(relaxed)), relaxed);
    model_.solo.store(wait.Solo(model_.solo.load(relaxed)), relaxed);
    model_.waiting.store({}, relaxed);
    planned_.mutes = false;
    planned_.muteStep = 0;
    planned_.silent = 0;
    // A change made just before the bar may have crossed with the switch. This makes both sides agree again.
    SyncTrackMutes();
}

void App::ToggleNow(int track, bool solo) {
    TakeSwitchedMutes();
    const auto relaxed = std::memory_order_relaxed;
    const uint8_t bit = uint8_t(1u << (track & 7));
    MixWait wait = model_.waiting.load(relaxed);
    (solo ? wait.soloMask : wait.muteMask) &= uint8_t(~bit);
    model_.waiting.store(wait, relaxed);
    std::atomic<uint8_t>& mask = solo ? model_.solo : model_.muted;
    mask.store(uint8_t(mask.load(relaxed) ^ bit), relaxed);
    SyncTrackMutes();
}

// A pad while the button is held.
void App::ToggleHeld(int track, bool solo) {
    TakeSwitchedMutes();
    const auto relaxed = std::memory_order_relaxed;
    const uint8_t bit = uint8_t(1u << (track & 7));
    MixWait wait = model_.waiting.load(relaxed);
    uint8_t& mask = solo ? wait.soloMask : wait.muteMask;
    uint8_t& value = solo ? wait.soloValue : wait.muteValue;
    if ((mask & bit) != 0) {
        mask &= uint8_t(~bit);  // a second hit takes it back
    } else if (model_.mixAtBar.load(relaxed) && pattern_.playing) {
        if (!wait.Any()) waitStep_ = NextBar();
        mask |= bit;
        const uint8_t now = (solo ? model_.solo : model_.muted).load(relaxed);
        value = uint8_t((value & ~bit) | (~now & bit));
    } else {
        ToggleNow(track, solo);
        return;
    }
    model_.waiting.store(wait, relaxed);
    SyncTrackMutes();  // in case the audio thread got the change that was taken back
}

void App::AllOn() {
    TakeSwitchedMutes();
    const auto relaxed = std::memory_order_relaxed;
    MixWait wait;
    if (model_.mixAtBar.load(relaxed) && pattern_.playing) {
        wait.muteMask = model_.muted.load(relaxed);
        wait.soloMask = model_.solo.load(relaxed);
        if (wait.Any() && !model_.waiting.load(relaxed).Any()) waitStep_ = NextBar();
    } else {
        model_.muted.store(0, relaxed);
        model_.solo.store(0, relaxed);
    }
    model_.waiting.store(wait, relaxed);
    SyncTrackMutes();
}

// Before a switch is planned.
void App::ServiceMutes() {
    TakeSwitchedMutes();
    const auto relaxed = std::memory_order_relaxed;
    MixWait wait = model_.waiting.load(relaxed);
    if (!wait.Any()) return;
    const uint8_t muted = model_.muted.load(relaxed), solo = model_.solo.load(relaxed);
    wait.muteMask &= uint8_t(muted ^ wait.muteValue);  // a scene may have done it already
    wait.soloMask &= uint8_t(solo ^ wait.soloValue);
    if (!pattern_.playing) {
        model_.muted.store(wait.Muted(muted), relaxed);
        model_.solo.store(wait.Solo(solo), relaxed);
        model_.waiting.store({}, relaxed);
        SyncTrackMutes();
        return;
    }
    model_.waiting.store(wait, relaxed);
    if (waitStep_ > core_.SeqStep() + 16u) waitStep_ = NextBar();  // the steps count from 0 again
}

// What the audio thread mutes at the bar. A scene that starts before or with it is taken into account.
void App::PlanMutes(PlannedSwitch& plan) const {
    const auto relaxed = std::memory_order_relaxed;
    const MixWait wait = model_.waiting.load(relaxed);
    if (!pattern_.playing || !wait.Any()) return;
    uint8_t muted = model_.muted.load(relaxed);
    if (plan.scene >= 0 && plan.atStep <= waitStep_) muted = scenes_[plan.scene].mutedMask;
    plan.mutes = true;
    plan.muteStep = waitStep_;
    plan.silent = SilentTracks(wait.Muted(muted), wait.Solo(model_.solo.load(relaxed)));
}

void App::ServiceHold() {
    ServiceEngines();
    const auto relaxed = std::memory_order_relaxed;
    model_.holding.store(uint8_t(HeldPage()), relaxed);
    model_.holdShown.store(hold_.Shown(ButtonHold::Clock::now(), kButtonHold), relaxed);
    ServiceCopy();
    ServiceShift();
}

// Comes before everything else in Handle. True if the event is done with. DUPLICATE and ERASE go on to Handle.
bool App::HandleHold(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    const bool button = e.type == InputEvent::Type::Button, down = e.value >= 0.5f;
    const Button b = Button(e.index);
    const bool mix = button && ButtonHold::IsMix(b);
    if (mix || (button && (b == Button::Duplicate || b == Button::Erase))) {
        const auto now = ButtonHold::Clock::now();
        if (down) {
            if (b != Button::Duplicate || !shiftHeld_) hold_.Down(b, now);  // SHIFT + DUPLICATE doubles
        } else {
            if (hold_.Up(b, now, kButtonHold) && mix) ToggleNow(model_.track.load(relaxed), b == Button::Solo);
            if (b == Button::Duplicate && Action(model_.asked.load(relaxed)) == Action::CopySound)
                model_.asked.store(uint8_t(Action::None), relaxed);
        }
        ServiceHold();
        return mix;
    }
    if (!hold_.Any()) return false;
    if (!ButtonHold::IsMix(hold_.Top())) return HandleCopyErase(e);
    const bool solo = hold_.Top() == Button::Solo;
    bool done = false;
    switch (e.type) {
        case InputEvent::Type::PadHit:
            if (e.value <= 0.0f) return false;  // a pad that was down before still ends its note
            hold_.Use();
            if ((e.index & 15) < kNumTracks) ToggleHeld(e.index & 15, solo);
            done = true;
            break;
        case InputEvent::Type::Button:
            if (!down || e.index == uint8_t(Button::Shift)) return false;
            hold_.Use();
            if (e.index >= uint8_t(Button::Action1) && e.index <= uint8_t(Button::Action4)) {
                RunAction(ActionOf(solo ? Overlay::Solo : Overlay::Mute, View::Sound, e.index - int(Button::Action1), false));
                done = true;
            } else {
                done = e.index == uint8_t(Button::NavPush);
            }
            break;
        // The page has no knobs, so they must not move what is under it.
        case InputEvent::Type::EncoderTouch: done = down; break;
        case InputEvent::Type::EncoderTurn:
        case InputEvent::Type::NavTurn:
        case InputEvent::Type::StepToggle: done = true; break;
        default: break;
    }
    ServiceHold();
    return done;
}

}  // namespace monad
