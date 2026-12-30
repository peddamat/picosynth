// Tap and hold: the buttons of a page, and those that say what the pads are. What was tapped stays. What was held or
// used is only borrowed, and gone when the button is let go. All on the input thread.
#include "app/App.h"

namespace monad {

namespace {

using Clock = ButtonHold::Clock;

constexpr auto kTap = std::chrono::milliseconds(250);  // as for MUTE and for the pad of a step
constexpr auto kPadsNotice = std::chrono::milliseconds(2000);

bool ForNotes(Button b) { return b == Button::PadMode || b == Button::Keyboard || b == Button::Chords; }

Overlay PageOf(Button b) {
    switch (b) {
        case Button::Pattern: return Overlay::Pattern;
        case Button::Scene: return Overlay::Song;
        case Button::Tempo:
        case Button::Swing:
        case Button::Volume: return Overlay::Transport;
        case Button::StepMode: return Overlay::None;
        default: return Overlay::Pad;
    }
}

int FocusOf(Button b) { return b == Button::Tempo ? 0 : b == Button::Swing ? 1 : 2; }

// Where the pads are the same in every mode, so another one would do nothing that one can see.
bool PadsHaveTheirOwn(Overlay page) {
    return page == Overlay::Automation || page == Overlay::Pattern || page == Overlay::Song || page == Overlay::Name;
}

// Pages without a choice that is still open, so they can come back as they were.
bool ComesBack(Overlay page) {
    return page == Overlay::Pad || page == Overlay::Pattern || page == Overlay::Song || page == Overlay::Transport ||
           page == Overlay::Arpeggio || page == Overlay::Recording || page == Overlay::Automation || page == Overlay::Step;
}

}  // namespace

bool App::PageHeld(Button b) const { return pageHold_.button == int(b); }

int App::HeldPageButton() const {
    return pageHold_.used || Clock::now() - pageHold_.since >= kTap ? pageHold_.button : -1;
}

void App::StartPageHold(Button b) {
    const auto relaxed = std::memory_order_relaxed;
    if (pageHold_.button >= 0) {  // the last one counts
        pageHold_.used = pageHold_.used || pageHold_.button != int(b);
        EndPageHold();
    }
    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    PageHold h;
    h.button = int(b);
    h.mode = PadMode(model_.padMode.load(relaxed));
    h.view = model_.view.load(relaxed);
    h.since = Clock::now();
    // The page of a held pad goes with that pad.
    const bool passing = overlay == Overlay::Step && (model_.stepHeld.load(relaxed) || !model_.eventsMode.load(relaxed));
    h.before = ComesBack(overlay) && !passing ? overlay : Overlay::None;
    if (b == Button::StepMode) {
        h.wasOpen = h.mode == PadMode::Step && h.view == int(View::Seq) && overlay == Overlay::None;
        if (h.before == Overlay::Step) h.before = Overlay::None;  // the next line ends what it is for
        SetEventsMode(false);  // the pads are for the steps now, not for their notes
        model_.padMode.store(uint8_t(PadMode::Step), relaxed);
        model_.view.store(int(View::Seq), relaxed);
        model_.overlay.store(uint8_t(Overlay::None), relaxed);
    } else if (const PadMode target = PadMode(int(b) - int(Button::PadMode)); ForNotes(b) && target != h.mode) {
        model_.padMode.store(uint8_t(target), relaxed);
        model_.noteMode.store(uint8_t(target), relaxed);
        if (PadsHaveTheirOwn(overlay)) model_.overlay.store(uint8_t(Overlay::None), relaxed);
        ShowNotice(Notice::Pads, kPadsNotice);
        h.waits = true;
    } else {
        const Overlay page = PageOf(b);
        h.wasOpen = overlay == page && (page != Overlay::Transport || model_.transportFocus.load(relaxed) == FocusOf(b));
        if (page == Overlay::Transport) model_.transportFocus.store(uint8_t(FocusOf(b)), relaxed);
        model_.overlay.store(uint8_t(page), relaxed);
        h.opened = true;
    }
    pageHold_ = h;
}

void App::EndPageHold() {
    const auto relaxed = std::memory_order_relaxed;
    const PageHold h = pageHold_;
    pageHold_ = {};
    if (h.button < 0) return;
    const bool tap = !h.used && Clock::now() - h.since < kTap;
    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    if (Button(h.button) == Button::StepMode) {
        if (PadMode(model_.padMode.load(relaxed)) != PadMode::Step) return;  // another button has decided
        if (tap && h.wasOpen) {
            model_.padMode.store(model_.noteMode.load(relaxed), relaxed);
            ShowNotice(Notice::Pads, kPadsNotice);
        } else if (!tap && !h.wasOpen) {
            model_.padMode.store(uint8_t(h.mode), relaxed);
            if (overlay != Overlay::None || model_.view.load(relaxed) != int(View::Seq)) return;
            model_.view.store(h.view, relaxed);
            model_.overlay.store(uint8_t(h.before), relaxed);
        }
        return;
    }
    const Overlay page = PageOf(Button(h.button));
    if (!h.opened || overlay != page || (tap && !h.wasOpen)) return;
    const bool back = !tap && !h.wasOpen && h.before != page;
    model_.overlay.store(uint8_t(back ? h.before : Overlay::None), relaxed);
}

// The pads have changed at once. The page of their mode comes when the button stays down, or for its first knob.
void App::OpenWaitingPage() {
    if (!pageHold_.waits) return;
    pageHold_.waits = false;
    pageHold_.opened = true;
    model_.overlay.store(uint8_t(Overlay::Pad), std::memory_order_relaxed);
}

void App::ServicePageHold() {
    if (pageHold_.waits && Clock::now() - pageHold_.since >= kTap) OpenWaitingPage();
}

// Comes after MUTE, SOLO, DUPLICATE and ERASE. True if the event is done with.
bool App::HandlePageHold(const InputEvent& e) {
    const bool down = e.value >= 0.5f;
    if (e.type == InputEvent::Type::Button && HasTapAndHold(Button(e.index))) {
        if (down)
            StartPageHold(Button(e.index));
        else if (PageHeld(Button(e.index)))
            EndPageHold();
        return true;
    }
    if (pageHold_.button < 0) return false;
    switch (e.type) {
        case InputEvent::Type::Button:
            if (!down || e.index == uint8_t(Button::Shift)) break;
            pageHold_.used = true;
            pageHold_.waits = false;  // it may open a page of its own
            break;
        case InputEvent::Type::EncoderTurn:
        case InputEvent::Type::NavTurn:
            pageHold_.used = true;
            OpenWaitingPage();
            break;
        case InputEvent::Type::PadHit:
        case InputEvent::Type::StripTouch: pageHold_.used = pageHold_.used || e.value > 0.0f; break;
        case InputEvent::Type::StepToggle: pageHold_.used = true; break;
        default: break;
    }
    return false;
}

}  // namespace monad
