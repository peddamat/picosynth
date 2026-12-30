// What the controls do on the Automation page (SHIFT + AUTO). See App::Handle.
#include <algorithm>

#include "app/App.h"
#include "ui/AutomationView.h"

namespace monad {

namespace {
constexpr float kKnobChoice = 0.045f;  // of a turn, to the next knob of the list
}

void App::ToggleAutomationPage() {
    const bool open = Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Automation;
    EndStepHold();  // a held step belongs to the page that was there before
    model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Automation), std::memory_order_relaxed);
}

int App::ShownAutomation() const {
    const int track = model_.track.load(std::memory_order_relaxed);
    return automation::ShownSlot(pattern_.tracks[track], model_.autoSlot.load(std::memory_order_relaxed));
}

void App::ChooseAutomationKnob(int direction) {
    const int track = model_.track.load(std::memory_order_relaxed);
    int slots[kNumLockSlots];
    const int count = automation::RecordedSlots(pattern_.tracks[track], slots);
    if (count == 0) return;
    const int at = int(std::find(slots, slots + count, ShownAutomation()) - slots);
    const int next = std::max(0, std::min(count - 1, at + direction));
    if (next != at) model_.autoSlot.store(slots[next], std::memory_order_relaxed);  // at an end nothing moves
}

// KNOB, STEP and VALUE. The other knobs have no function here.
void App::TurnAutomationKnob(int knob, float change) {
    if (eraseHeld_) return;  // a touch has already cleared the knob
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed), slot = ShownAutomation();
    if (slot < 0) return;
    if (knob == 0) {
        autoTurn_[0] += change / kKnobChoice;
        const int moves = int(autoTurn_[0]);
        autoTurn_[0] -= float(moves);
        if (moves != 0) ChooseAutomationKnob(moves);
    } else if (knob == 1) {
        if (model_.stepHeld.load(relaxed)) return;  // the held step stays
        const int last = SelectableSteps(pattern_.tracks[track]) - 1;
        autoTurn_[1] += change * float(last);
        const int moves = int(autoTurn_[1]);
        autoTurn_[1] -= float(moves);
        if (moves != 0) SelectStep(track, model_.selectedStep[track].load(relaxed) + moves);
    } else if (knob == 2) {
        SelectStep(track, model_.selectedStep[track].load(relaxed));  // FOLLOW may show another page
        SeqStep& step = SelectedStep(track);
        const StepLock* const lock = FindLock(step, slot);
        const float value = (lock ? lock->Value01() : Knob(track, slot)) + change;
        model_.autoSlot.store(slot, relaxed);
        model_.stepFull.store(!SetLock(step, slot, value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value), relaxed);
        PublishPattern();
    }
}

// A step pad chooses its step, and holding it makes the strip set the value. It never changes notes.
void App::AutomationPadDown(int pad) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed), step = model_.seqPage.load(relaxed) * kPageSteps + pad;
    if (AfterEnd(track, step)) return;
    stepPads_[pad] = {true, false, false, uint8_t(track), uint8_t(step), pattern_.source[track],
                      std::chrono::steady_clock::now()};
    stepOwner_ = pad;
    model_.padsHeld.store(uint16_t(model_.padsHeld.load(relaxed) | 1u << pad), relaxed);
    SelectStep(track, step);
}

// ERASE + pad: the value of the shown knob at that step.
void App::AutomationPadErase(int pad) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed), slot = ShownAutomation();
    if (slot < 0) return;
    if (!ClearLock(pattern_.tracks[track].steps[model_.seqPage.load(relaxed) * kPageSteps + pad], slot)) return;
    model_.autoSlot.store(slot, relaxed);
    model_.stepFull.store(false, relaxed);
    PublishPattern();
}

// While a step is held, a finger on the strip sets the value of the shown knob there. Returns true if the touch was
// used for that, also when the pad has been let go before the finger.
bool App::AutomationStrip(float pos) {
    const auto relaxed = std::memory_order_relaxed;
    // Not while a held button shows its page over this one, where nothing under it must change unseen. ERASE does
    // not do that here.
    const bool here =
        Overlay(model_.overlay.load(relaxed)) == Overlay::Automation && stepOwner_ >= 0 && HeldPage() == Overlay::None;
    if (pos < 0.0f) {
        const bool editing = stripEditing_;
        stripEditing_ = false;
        if (editing) model_.stepFull.store(false, relaxed);
        return editing;
    }
    if (!stripEditing_) {
        if (!here) return false;
        ReleaseStripState();  // the finger may have been bending the pitch
        stripEditing_ = true;
        ++stripTouches_;
    }
    const int slot = here ? ShownAutomation() : -1;
    if (slot < 0) return true;
    OpenHeldStep();
    const StepPad& held = stepPads_[stepOwner_];
    model_.autoSlot.store(slot, relaxed);
    model_.stepFull.store(!SetLock(pattern_.tracks[held.track].steps[held.step], slot, std::min(1.0f, pos)), relaxed);
    PublishPattern();
    return true;
}

// ERASE + touching a knob clears what is recorded for it: in the pattern, or in the step that knobs are locked to.
void App::EraseTouched(int encoder) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    if (overlay == Overlay::Automation) {
        const int slot = ShownAutomation();
        if (slot < 0 || (encoder != 0 && encoder != 2)) return;  // KNOB and VALUE are about the shown knob
        if (!model_.stepHeld.load(relaxed))
            EraseAutomation(track, slot);
        else
            AutomationPadErase(stepPads_[stepOwner_].step % kPageSteps);
        return;
    }
    // Elsewhere only the knobs that turn something of the track.
    const View view = View(model_.view.load(relaxed));
    if (overlay != Overlay::None || view == View::Seq || macros_.assigning) return;
    if (encoder >= 4 && (view == View::Mix || model_.perform.load(relaxed))) return;
    const EngineId engine = EngineId(model_.engine[track].load(relaxed));
    if (view == View::Sampler && engine != EngineId::Sampler && engine != EngineId::SoundFont) return;
    static constexpr int kMixSlots[4] = {kLockLevel, kLockPan, kFxSend, kLockSendB};
    TurnTrackKnob(view == View::Mix ? kMixSlots[encoder] : SoundKnob(encoder), encoder, 0.0f);  // ERASE is held, so it clears
}

}  // namespace monad
