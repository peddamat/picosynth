// The page that chooses the engine of the track, and what a push of the 4D encoder means. Holding the encoder borrows
// the page, except on SEQ: letting go takes the engine. ENGINE and PLUG-IN open the same page to stay, and then a push takes.
//
// Turning puts an engine on the track at once, so that it is heard. Until it is taken, the track can go back.
#include <algorithm>
#include <cstring>

#include "app/App.h"
#include "ui/BrowserView.h"
#include "ui/EngineView.h"

namespace monad {

namespace {
using Clock = std::chrono::steady_clock;
constexpr auto kHoldEncoder = std::chrono::milliseconds(350);  // longer than a push, which should not open it
}  // namespace

// Where a push is about the view, so it can wait for the encoder to come up again. On the other pages it works at once.
bool App::CanHoldEncoder() const {
    const Overlay page = Overlay(model_.overlay.load(std::memory_order_relaxed));
    return (page == Overlay::None || page == Overlay::Pad) && !shiftHeld_ && !hold_.Any();
}

bool App::HasEngine(int track, EngineId engine) const {
    const LoadedFile& file = trackFile_[track];
    return engine == EngineId::Sampler     ? file.sample != nullptr
           : engine == EngineId::SoundFont ? file.font != nullptr
                                           : EngineAvailable(engine);
}

void App::OpenEngines(bool held) {
    const auto relaxed = std::memory_order_relaxed;
    const Overlay under = Overlay(model_.overlay.load(relaxed));
    model_.overlay.store(uint8_t(Overlay::Engines), relaxed);
    SyncSoundPage();  // a sound that was only tried goes first
    const int track = model_.track.load(relaxed);
    pick_.open = true;
    pick_.held = held;
    pick_.changed = false;
    pick_.track = track;
    pick_.back = under == Overlay::Pad ? Overlay::Pad : Overlay::None;
    pick_.before = SoundStepOf(track);
    pick_.choice = pick_.now = pick_.before.engine;
    std::memcpy(pick_.knobs, engineKnobs_[track], sizeof pick_.knobs);
    std::memcpy(pick_.kept, engineKept_[track], sizeof pick_.kept);
    PublishPick();
}

void App::PublishPick() {
    const auto relaxed = std::memory_order_relaxed;
    model_.pickHeld.store(pick_.held, relaxed);
    model_.pickChoice.store(uint8_t(pick_.choice), relaxed);
    model_.pickBefore.store(uint8_t(pick_.before.engine), relaxed);
}

void App::TryEngine(EngineId engine) {
    if (engine == pick_.choice) return;
    const int track = pick_.track;
    if (recordingTrack_ == track) StopAutomation();
    pick_.choice = engine;
    // Without a file there is nothing to hear, so it is the old sound meanwhile.
    if (engine != pick_.before.engine && HasEngine(track, engine)) {
        SetEngine(track, engine);
        pick_.changed = true;
    } else {
        PutBackEngine();
    }
    pick_.now = EngineId(model_.engine[track].load(std::memory_order_relaxed));
    PublishPick();
}

void App::PutBackEngine() {
    const int track = pick_.track;
    if (pick_.changed) RestoreSound(track, pick_.before);
    pick_.changed = false;
    std::memcpy(engineKnobs_[track], pick_.knobs, sizeof pick_.knobs);
    std::memcpy(engineKept_[track], pick_.kept, sizeof pick_.kept);
}

void App::CloseEngines() {
    pick_.open = false;
    if (Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Engines)
        model_.overlay.store(uint8_t(pick_.back), std::memory_order_relaxed);
}

void App::CancelEngines() {
    if (!pick_.open) return;
    PutBackEngine();
    CloseEngines();
    PublishSampler();
}

void App::TakeEngine() {
    const EngineId choice = pick_.choice;
    if (HasEngine(pick_.track, choice) || !NeedsFile(choice)) {  // DRUM of an old song is only there while it has it
        CloseEngines();
        return;
    }
    // SAMPLER and SF2 need a file first, and their sounds bring one.
    CancelEngines();
    ToggleSoundPage();
    SetSoundTab(BrowserState::All);
    for (int i = 1; i < BrowserState::kFilters; ++i)
        if (browser::FilterEngine(i) == choice) SetSoundFilter(i);
    AuditionSoon(std::chrono::milliseconds(0));  // the engine was asked for, so it is heard
}

void App::ToggleEngines() {
    if (pick_.open)
        CancelEngines();
    else
        OpenEngines(false);
}

// Another page or track, or a file that has arrived, ends it.
void App::SyncEngines() {
    if (!pick_.open) return;
    const auto relaxed = std::memory_order_relaxed;
    if (EngineId(model_.engine[pick_.track].load(relaxed)) != pick_.now)
        CloseEngines();  // something else has decided
    else if (Overlay(model_.overlay.load(relaxed)) != Overlay::Engines || model_.track.load(relaxed) != pick_.track)
        CancelEngines();
}

void App::ServiceEngines() {
    if (encoderDown_ && !CanHoldEncoder()) encoderDown_ = false;
    if (encoderDown_ && Clock::now() - encoderSince_ >= kHoldEncoder) {
        encoderDown_ = false;
        // On SEQ a push is about the step, so there this is the way to the sounds. The engines have PLUG-IN.
        if (model_.view.load(std::memory_order_relaxed) == int(View::Seq)) {
            ToggleSoundPage();
            SyncSoundPage();
        } else {
            OpenEngines(true);
        }
    }
    SyncEngines();
}

// Before everything else that a button or the encoder does. True if the event is done with.
bool App::HandleEngines(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    const bool button = e.type == InputEvent::Type::Button, down = e.value >= 0.5f;
    const Button b = Button(e.index);
    if (button && b == Button::NavPush) {
        if (!down) listen_.down = false;
        if (down) {
            if (pick_.open) {
                TakeEngine();
                return true;
            }
            if (!CanHoldEncoder()) return false;
            encoderDown_ = true;
            encoderSince_ = Clock::now();
        } else if (pick_.open && pick_.held) {
            TakeEngine();
        } else if (encoderDown_) {
            encoderDown_ = false;
            PushEncoder();
        }
        return true;
    }
    // A push can slip into a turn. Neither is meant then until the page is there.
    if ((encoderDown_ || listen_.down) && e.type == InputEvent::Type::NavTurn) return true;
    if (encoderDown_ && button && down) encoderDown_ = false;
    if (!pick_.open) return false;

    const auto move = [&](int by) {
        const int to = engines::PlaceOf(pick_.choice) + by;
        if (to >= 0 && to < engines::Offered(pick_.before.engine)) TryEngine(kEngineOrder[to]);
    };
    switch (e.type) {
        case InputEvent::Type::NavTurn:
            if (e.value != 0.0f) move(e.value > 0.0f ? 1 : -1);
            return true;
        case InputEvent::Type::EncoderTurn: {  // knobs 5 to 8 are the first four of the engine
            const int knob = (e.index & 7) - 4;
            if (knob < 0) return true;
            SetKnob(pick_.track, knob, std::min(1.0f, std::max(0.0f, Knob(pick_.track, knob) + e.value)));
            pick_.changed = true;
            PublishMacros();
            return true;
        }
        case InputEvent::Type::StepToggle: return true;
        case InputEvent::Type::Button: break;
        default: return false;
    }
    if (!down) return false;
    switch (b) {
        case Button::PrevTrack: move(-1); return true;
        case Button::NextTrack: move(1); return true;
        case Button::OctaveUp: move(-engines::kColumns); return true;
        case Button::OctaveDown: move(engines::kColumns); return true;
        // To hear the engine in the pattern, or in another octave.
        case Button::PagePrev:
        case Button::PageNext:
        case Button::Shift:
        case Button::Play:
        case Button::Restart:
        case Button::Stop:
        case Button::Tap: return false;
        case Button::Engine: CancelEngines(); return true;
        // Dark with SHIFT, so nothing happens.
        case Button::Variation:
            if (shiftHeld_) return true;
            break;
        case Button::Lock:
            if (shiftHeld_ && !model_.lockActive.load(relaxed)) return true;
            break;
        default: break;
    }
    // All other buttons leave the track as it was, and then do what they always do.
    if (b >= Button::Action1 && b <= Button::Action4) {
        const Action action = ActionOf(Overlay::Engines, View(model_.view.load(relaxed)), int(b) - int(Button::Action1), false);
        if (action == Action::None) return true;
        CancelEngines();
        if (action == Action::OpenSounds) ToggleSoundPage();
        return true;
    }
    CancelEngines();
    return false;
}

}  // namespace monad
