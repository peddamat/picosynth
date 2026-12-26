// DUPLICATE and ERASE, held: a page shows the source and what the targets hold, and a group button copies to another
// track. The pads do what they did before, in App::HandlePadHit. All on the input thread.
#include <cmath>
#include <cstdio>

#include "app/App.h"

namespace monad {

// DUPLICATE and ERASE stay away where they are about something else than the pads and patterns.
Overlay App::HeldPage() const {
    if (!hold_.Any()) return Overlay::None;
    const Button top = hold_.Top();
    if (top == Button::Mute) return Overlay::Mute;
    if (top == Button::Solo) return Overlay::Solo;
    const Overlay under = Overlay(model_.overlay.load(std::memory_order_relaxed));
    if (under == Overlay::Name || under == Overlay::Song || PerformActive()) return Overlay::None;
    if (!hold_.Has(Button::Erase)) return Overlay::Copy;
    // With both down, the pads erase. On these pages ERASE is about a step or a macro.
    if (under == Overlay::Step || under == Overlay::Macro || LocksKnobs()) return Overlay::None;
    // On the Automation page it is about the shown knob, and while a macro waits, a knob does not clear.
    if (under == Overlay::Automation || macros_.assigning) return Overlay::None;
    return Overlay::Erase;
}

bool App::HandleCopyErase(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    const Overlay page = HeldPage();
    if (page == Overlay::None) return false;
    const bool copy = page == Overlay::Copy;
    bool done = false;
    switch (e.type) {
        case InputEvent::Type::PadHit:
            if (e.value > 0.0f) hold_.Use();
            return false;
        case InputEvent::Type::Button: {
            if (e.value < 0.5f || e.index == uint8_t(Button::Shift)) return false;
            hold_.Use();
            const int key = e.index - int(Button::Action1), group = e.index - int(Button::Track1);
            if (key >= 0 && key < kActionKeys) {
                RunAction(ActionOf(page, View::Sound, key, false));
                done = true;
            } else if (copy && group >= 0 && group < kNumTracks) {
                CopyToTrack(group);
                done = true;
            } else {
                done = e.index == uint8_t(Button::NavPush);
            }
            break;
        }
        // The page of DUPLICATE has no knobs. That of ERASE shows the knobs that have something to clear.
        // A touch clears like a turn, so both leave the same knobs alone.
        case InputEvent::Type::EncoderTouch:
        case InputEvent::Type::EncoderTurn: {
            const bool turn = e.type == InputEvent::Type::EncoderTurn;
            if (!turn && e.value < 0.5f) break;  // letting go
            const bool clears = !copy && EraseSlotOf(View(model_.view.load(relaxed)),
                                                     Overlay(model_.overlay.load(relaxed)),
                                                     EngineId(model_.engine[model_.track.load(relaxed)].load(relaxed)),
                                                     model_.soundPage.load(relaxed), e.index & 7) >= 0;
            if (turn || (clears && e.value > kHoverTouch)) hold_.Use();
            done = !clears;
            break;
        }
        case InputEvent::Type::NavTurn:
        case InputEvent::Type::StepToggle: done = true; break;
        default: break;
    }
    ServiceHold();
    return done;
}

// The second press of a group button must not count as "no" to the question of the first.
bool App::AnswersCopy(const InputEvent& e) const {
    return e.type == InputEvent::Type::Button && HeldPage() == Overlay::Copy &&
           Action(model_.asked.load(std::memory_order_relaxed)) == Action::CopySound &&
           e.index == int(Button::Track1) + model_.copyAsks.load(std::memory_order_relaxed);
}

const SeqTrackPattern& App::PatternIn(int track, int slot) const {
    return slot == (bank_.activePat[track] & 3) ? pattern_.tracks[track] : patternBank_[track][slot];
}

// What a copy has replaced can be had back with UNDO, once that slot plays.
void App::KeepOverwritten(int track, int slot, const SeqTrackPattern& old) {
    if (!TrackPatternHasSteps(old) || SamePattern(old, PatternIn(track, slot))) return;
    history_[track].Clear();
    history_[track].slot = uint8_t(slot);
    history_[track].Add(old, PatternHistory::kNoGesture, PatternHistory::Time::clock::now());
    PublishBank();
}

// The engine with its knobs, the filter, decay, trim and file. LEVEL, PAN, the sends and PUMP belong to the mix.
bool App::SameSound(int a, int b) const {
    const auto relaxed = std::memory_order_relaxed;
    const TrackSource &x = sources_[a], &y = sources_[b];
    if (model_.engine[a].load(relaxed) != model_.engine[b].load(relaxed) ||
        model_.trim[a].load(relaxed) != model_.trim[b].load(relaxed))
        return false;
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend && model_.params[a][p].load(relaxed) != model_.params[b][p].load(relaxed)) return false;
    return std::strcmp(x.file, y.file) == 0 && x.downmix == y.downmix && x.hasPatch == y.hasPatch &&
           (!x.hasPatch || std::memcmp(x.patch.bytes, y.patch.bytes, sizeof x.patch.bytes) == 0) &&
           trackFile_[a] == trackFile_[b] && !loads_[b].wanted && loadingTrack_ != b;
}

// As an engine comes: nothing that would be lost.
bool App::PlainSound(int track) const {
    const auto relaxed = std::memory_order_relaxed;
    const TrackSource& source = sources_[track];
    if (source.file[0] || source.hasPatch || trackFile_[track] || loads_[track].wanted || loadingTrack_ == track ||
        model_.trim[track].load(relaxed) != 0.0f)
        return false;
    const EngineId engine = EngineId(model_.engine[track].load(relaxed));
    for (int p = 0; p < kNumParams; ++p)  // a project file rounds its numbers
        if (p != kFxSend && std::fabs(model_.params[track][p].load(relaxed) - DefaultParam(engine, track, p)) > 0.002f) return false;
    return true;
}

void App::CopyToTrack(int to) {
    const auto relaxed = std::memory_order_relaxed;
    const int from = model_.track.load(relaxed);
    if (to == from) return;
    const CopyWhat what = CopyWhat(model_.copyWhat.load(relaxed));
    const int slot = bank_.activePat[from] & 3;
    const bool sound = what != CopyWhat::Pattern && !SameSound(from, to);
    const bool pattern = what != CopyWhat::Sound && !SamePattern(PatternIn(from, slot), PatternIn(to, slot));
    if (!sound && !pattern) return;
    // Its UNDO is on that other track, where nobody may look for it. So one that somebody has worked on wants a
    // second press.
    const bool again = Action(model_.asked.load(relaxed)) == Action::CopySound && model_.copyAsks.load(relaxed) == to;
    if (sound && !PlainSound(to) && !again) {
        model_.copyAsks.store(int8_t(to), relaxed);
        model_.asked.store(uint8_t(Action::CopySound), relaxed);
        return;
    }
    model_.asked.store(uint8_t(Action::None), relaxed);
    if (sound) CopySoundTo(from, to);
    if (pattern) CopyPatternTo(from, to);
}

// The same slot of another track. Step locks stay as they are, also if that track has an engine with other knobs.
void App::CopyPatternTo(int from, int to) {
    const int slot = bank_.activePat[from] & 3;
    const SeqTrackPattern copy = PatternIn(from, slot);
    const SeqTrackPattern old = PatternIn(to, slot);
    if (recordingTrack_ == to) StopAutomation();
    const uint8_t bit = uint8_t(1u << slot);
    bank_.filledMask[to] = uint8_t(TrackPatternHasSteps(copy) ? bank_.filledMask[to] | bit : bank_.filledMask[to] & ~bit);
    if (slot == (bank_.activePat[to] & 3)) {
        pattern_.tracks[to] = copy;  // the same pattern changed, so KeepHistory takes care of UNDO
        patternBank_[to][slot] = copy;
    } else {
        patternBank_[to][slot] = copy;
        KeepOverwritten(to, slot, old);
    }
    PublishPattern();
    PublishBank();
}

void App::CopySoundTo(int from, int to) {
    const auto relaxed = std::memory_order_relaxed;
    const EngineId before = EngineId(model_.engine[to].load(relaxed));
    const EngineId engine = EngineId(model_.engine[from].load(relaxed));
    const TrackSource &a = sources_[from], &b = sources_[to];
    const bool swap = engine != before || !(trackFile_[from] == trackFile_[to]) || a.hasPatch != b.hasPatch ||
                      std::memcmp(a.patch.bytes, b.patch.bytes, sizeof a.patch.bytes) != 0;
    if (recordingTrack_ == to) StopAutomation();
    if (engine != before) {  // ENGINE brings the old one back, as it was
        for (int i = 0; i < kNumEngineKnobs; ++i)
            engineKnobs_[to][int(before)][i] = model_.params[to][EngineKnob(i)].load(relaxed);
        engineKept_[to][int(before)] = true;
    }

    // Samples are shared, never copied. The engine that plays holds its own until it is retired.
    const bool pending = loads_[from].wanted || loadingTrack_ == from;
    const uint32_t serial = loads_[to].serial + 1;  // what is still on its way to this track is not wanted
    loads_[to] = pending ? loads_[from] : TrackLoad{};
    loads_[to].serial = serial;
    loads_[to].wanted = pending;
    loads_[to].unloadFirst = false;
    sources_[to] = sources_[from];
    std::memcpy(soundName_[to], soundName_[from], sizeof soundName_[to]);
    trackFile_[to] = trackFile_[from];
    // A file that is missing comes along, and so does whether it was skipped.
    const auto like = [from, to](uint8_t tracks) {
        return uint8_t((tracks & ~(1u << to)) | (unsigned(tracks >> from & 1) << to));
    };
    skipped_ = like(skipped_);
    loadFailed_ = like(loadFailed_);
    if (sampler_.status == SamplerState::Status::Loading && sampler_.loadTrack == to)
        sampler_.status = SamplerState::Status::Idle;

    model_.engine[to].store(uint8_t(engine), relaxed);
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend) model_.params[to][p].store(model_.params[from][p].load(relaxed), relaxed);
    if (swap) RequestEngineSwap(to, engine);
    for (int p = 0; p < kNumParams; ++p)
        if (p != kFxSend) SendToAudio({AudioEvent::Type::Param, uint8_t(to), uint8_t(p), model_.params[to][p].load(relaxed)});
    SetTrim(to, model_.trim[from].load(relaxed));
    PublishMacros();
    PublishSampler();
}

// Which group buttons would do something, for the screen and the lights.
void App::ServiceCopy() {
    const auto relaxed = std::memory_order_relaxed;
    if (Overlay(model_.holding.load(relaxed)) != Overlay::Copy) return;
    const int from = model_.track.load(relaxed), slot = bank_.activePat[from] & 3;
    const CopyWhat what = CopyWhat(model_.copyWhat.load(relaxed));
    uint8_t changes = 0;
    for (int t = 0; t < kNumTracks; ++t) {
        if (t == from) continue;
        if ((what != CopyWhat::Pattern && !SameSound(from, t)) ||
            (what != CopyWhat::Sound && !SamePattern(PatternIn(from, slot), PatternIn(t, slot))))
            changes |= uint8_t(1u << t);
    }
    model_.copyTargets.store(changes, relaxed);
}

}  // namespace monad
