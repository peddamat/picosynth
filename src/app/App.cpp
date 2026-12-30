#include "app/App.h"

#include "app/DeviceSettings.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <type_traits>

#include "engine/SampleVoice.h"
#include "engine/SoundFont.h"
#include "ui/ArpView.h"
#include "ui/AutomationView.h"
#include "ui/ShiftButtons.h"
#include "ui/BrowserView.h"
#include "ui/EngineView.h"
#include "ui/MixView.h"
#include "ui/SamplingView.h"
#include "ui/SeqView.h"
#include "ui/ShiftPads.h"
#include "ui/SnapshotView.h"
#include "ui/StripView.h"
#include "ui/SongView.h"

namespace monad {

using Clock = std::chrono::steady_clock;
constexpr auto kFrameTime = std::chrono::milliseconds(33);  // 30 fps
constexpr auto kKnobTap = std::chrono::milliseconds(300);  // longer is a finger that rests on the knob
constexpr float kKnobTapTurn = 0.01f;  // a finger that taps a knob moves it a little
constexpr auto kPerformTap = std::chrono::milliseconds(400);   // longer is not a tap
constexpr auto kPerformShow = std::chrono::milliseconds(200);
constexpr auto kStepHold = std::chrono::milliseconds(250);  // a shorter hit only adds or removes the step
constexpr auto kArrowsNotice = std::chrono::milliseconds(1500);  // what < and > have done, or a knob has not
constexpr auto kTapShown = std::chrono::milliseconds(100);
constexpr float kListStep = 0.06f;  // of a knob for a short list. A whole turn on the MK3 is 2.5
constexpr float kBrowserStep = 0.025f;                      // knob movement per file or option
constexpr auto kTracksShown = std::chrono::milliseconds(2000);  // all tracks on the right screen of SOUND
constexpr auto kKnobReleased = std::chrono::milliseconds(300);  // for a knob that does not report touch
constexpr auto kCompareAgain = std::chrono::milliseconds(500);  // the VERSIONS page, while one goes on playing
constexpr auto kPreviewDelay = std::chrono::milliseconds(100);  // so that fast scrolling reads no files
constexpr int kFontPreviewNote = 60;
constexpr float kFontPreviewSeconds = 1.5f;

App::App(Mk3Backend& mk3, size_t samplePoolBytes) : mk3_(mk3), samplePool_(samplePoolBytes) {
    LoadFactorySounds();
    InitDefaultPatterns(pattern_);
    brain_ = {};
    bank_ = {};
    for (int t = 0; t < kNumTracks; ++t) {
        model_.engine[t] = uint8_t(EngineId::DaisyVa);
        model_.selectedStep[t] = 0;
        model_.newNote[t] = kNoNewNote;
        model_.level[t] = kDefaultLevel;
        model_.pan[t] = kDefaultPan;
        model_.sendB[t] = 0.0f;
        model_.pump[t] = 0.0f;
        model_.trim[t] = 0.0f;
        pendingEngine_[t] = -1;
        for (int s = 0; s < kPatternSlots; ++s) {
            patternBank_[t][s] = SeqTrackPattern{};
        }
        patternBank_[t][0] = pattern_.tracks[t];
        seen_[t] = pattern_.tracks[t];
        bank_.activePat[t] = 0;
        bank_.queuedPat[t] = -1;
        bank_.filledMask[t] = TrackPatternHasSteps(pattern_.tracks[t]) ? 0x01u : 0x00u;
        for (int p = 0; p < kNumParams; ++p) {
            const float def = DefaultParam(EngineId::DaisyVa, t, p);
            model_.params[t][p] = def;
        }
        for (int i = 0; i < 4; ++i) seqEnc_[t][i] = SeqEncoderValue(i, pattern_, t, 0);
        ForgetSounds(t);
    }
    for (int sc = 0; sc < kNumScenes; ++sc) {
        scenes_[sc] = SceneSlot{};
        scenes_[sc].bars = 4;
        scenes_[sc].inChain = sc < 4;
        if (sc == 1) scenes_[sc].mutedMask = 0x02u;
        else if (sc == 2) scenes_[sc].mutedMask = 0x08u;
        else if (sc == 3) scenes_[sc].mutedMask = 0x01u;
    }
    for (int i = 0; i < kNumFxParams; ++i) model_.fx[i] = DefaultFxParam(i);
    seqGlobalEnc_[0] = BpmEncoderValue(pattern_);
    seqGlobalEnc_[1] = SeqEncoderValue(5, pattern_, 0, 0);
    PublishPattern();
    PublishBrain();
    PublishBank();
    PublishMacros();
}

void App::PublishBrain() {
    shownBrain_ = brain_;
    uiBrain_.Back() = brain_;
    uiBrain_.Publish();
}

void App::PublishBank() {
    const int track = model_.track.load(std::memory_order_relaxed);
    const PatternHistory* const history = HistoryOf(track);
    bank_.undoCount = uint8_t(std::max(history ? history->UndoCount() : 0, int(ClearIsLast(track, false))));
    bank_.redoCount = uint8_t(std::max(history ? history->RedoCount() : 0, int(ClearIsLast(track, true))));
    bank_.noteUndoCount = uint8_t(history ? notes_[track].UndoCount() : 0);
    bank_.noteRedoCount = uint8_t(history ? notes_[track].RedoCount() : 0);
    bank_.soundUndoCount = uint8_t(soundHistory_[track].UndoCount());
    bank_.soundRedoCount = uint8_t(soundHistory_[track].RedoCount());
    bank_.canPaste = patternCopied_ && !SamePattern(patternClipboard_, pattern_.tracks[track]);
    bank_.sceneStartStep = sceneStartStep_;
    bank_.sceneFilledMask = bank_.sceneInSong = 0;
    for (int i = 0; i < kNumScenes; ++i) {
        const SceneSlot& scene = scenes_[i];
        if (SceneUsed(scene)) bank_.sceneFilledMask |= uint8_t(1u << i);
        if (scene.inChain) bank_.sceneInSong |= uint8_t(1u << i);
        bank_.sceneMuted[i] = scene.mutedMask;
        bank_.sceneBars[i] = scene.bars;
        std::copy(scene.patternIdx, scene.patternIdx + kNumTracks, bank_.scenePattern[i]);
    }
    for (int t = 0; t < kNumTracks; ++t)
        for (int slot = 0; slot < kPatternSlots; ++slot) {
            const SeqTrackPattern& pattern = slot == (bank_.activePat[t] & 3) ? pattern_.tracks[t] : patternBank_[t][slot];
            uint64_t mask = 0;
            for (int i = 0; i < kSeqSteps && i < pattern.length; ++i) mask |= uint64_t(pattern.steps[i].active) << i;
            bank_.stepMask[t][slot] = mask;
            bank_.pages[t][slot] = uint8_t(PageCount(pattern));
        }
    model_.activePat.store(bank_.activePat[track], std::memory_order_relaxed);
    model_.activeScene.store(bank_.activeScene, std::memory_order_relaxed);
    model_.songChain.store(bank_.songChain, std::memory_order_relaxed);
    uiBank_.Back() = bank_;
    uiBank_.Publish();
}

void App::SyncActiveTrackToBank(int track) {
    track &= 7;
    const uint8_t slot = bank_.activePat[track] & 3u;
    patternBank_[track][slot] = pattern_.tracks[track];
    const uint8_t bit = uint8_t(1u << slot);
    if (TrackPatternHasSteps(pattern_.tracks[track]))
        bank_.filledMask[track] |= bit;
    else
        bank_.filledMask[track] &= uint8_t(~bit);
}

PatternHistory* App::HistoryOf(int track) {
    return history_[track].slot == (bank_.activePat[track] & 3) ? &history_[track] : nullptr;
}

// After every event and every round of the input loop: finds what has changed in the patterns, whatever did it. So
// nothing that edits a pattern has to know about UNDO. event: the cause, null if it was recorded AUTO.
void App::KeepHistory(const InputEvent* event) {
    const auto relaxed = std::memory_order_relaxed;
    const bool automation = model_.automation.load(relaxed) && pattern_.playing;
    const bool recording = model_.rec.load(relaxed) && pattern_.playing;
    if (!automation && !recording)
        for (PatternHistory& history : history_) history.EndRecording();
    if (pattern_.revision == seenRevision_) return;
    seenRevision_ = pattern_.revision;

    uint32_t gesture = PatternHistory::kNoGesture;
    if (!event || (event->type == InputEvent::Type::EncoderTurn && automation &&
                   Overlay(model_.overlay.load(relaxed)) != Overlay::Automation)) {
        gesture = PatternHistory::kRecording;
    } else if (event->type == InputEvent::Type::EncoderTurn) {
        const int track = model_.track.load(relaxed);
        gesture = 1u << 31 | uint32_t(model_.selectedStep[track].load(relaxed)) << 16 |
                  uint32_t(model_.overlay.load(relaxed)) << 8 | uint32_t(model_.view.load(relaxed)) << 4 | event->index;
    } else if (event->type == InputEvent::Type::StripTouch && stripEditing_) {
        gesture = PatternHistory::kTouch | stripTouches_;
    } else if (event->type == InputEvent::Type::PadHit && recording && !shiftHeld_ && !eraseHeld_ && !dupHeld_ &&
               PadModeNow() != PadMode::Step) {
        gesture = PatternHistory::kRecording;
    }

    bool added = false;
    for (int t = 0; t < kNumTracks; ++t) {
        const bool other = pattern_.source[t] != seenSource_[t];  // another pattern, not a change to this one
        if (!other && SamePattern(seen_[t], pattern_.tracks[t])) continue;
        seenSource_[t] = pattern_.source[t];
        if (!other) {
            const uint8_t slot = bank_.activePat[t] & 3u;
            if (history_[t].slot != slot) history_[t].Clear(), notes_[t].Clear();
            history_[t].slot = slot;
            history_[t].Add(seen_[t], gesture, Clock::now());
            KeepNotes(t, recording && gesture == PatternHistory::kRecording);
            added = true;
        }
        seen_[t] = pattern_.tracks[t];
    }
    if (added) PublishBank();
}

// Every note of a recording can be taken back on its own, as long as the pattern is what the recording has made of it.
void App::KeepNotes(int track, bool recorded) {
    const SeqTrackPattern &before = seen_[track], &now = pattern_.tracks[track];
    bool notes = false, locks = false;
    for (int i = 0; i < kSeqSteps; ++i) {
        const SeqStep &a = before.steps[i], &b = now.steps[i];
        notes |= a.active != b.active || a.extra != b.extra;
        for (int n = 0; n < NoteCount(b); ++n)  // not the length, which comes when the pad is let go
            notes |= NoteAt(a, n).note != NoteAt(b, n).note || NoteAt(a, n).velocity != NoteAt(b, n).velocity;
        locks |= !SameLocks(a, b);
    }
    if (!recorded || locks)
        notes_[track].Clear();
    else if (notes)  // otherwise a pad was let go, which only gives the note its length
        notes_[track].Add(before, PatternHistory::kNoGesture, Clock::now());
}

void App::Undo(int track, bool redo) {
    if (UndoClear(track, redo)) return;
    PatternHistory* const history = HistoryOf(track);
    SeqTrackPattern& pattern = pattern_.tracks[track];
    // More than one, if all notes of a recording were taken back one by one: then it has nothing left to undo.
    do {
        if (!history || !(redo ? history->Redo(pattern) : history->Undo(pattern))) return;
    } while (SamePattern(pattern, seen_[track]) && (redo ? history->RedoCount() : history->UndoCount()) > 0);
    notes_[track].Clear();
    seen_[track] = pattern;
    PublishPattern();
}

void App::UndoNote(int track, bool redo) {
    if (!HistoryOf(track)) return;
    PatternHistory& notes = notes_[track];
    if (!(redo ? notes.Redo(pattern_.tracks[track]) : notes.Undo(pattern_.tracks[track]))) return;
    seen_[track] = pattern_.tracks[track];
    PublishPattern();
}

// The words printed on the pads. The lights of the pads come from WorkingShiftPads.
void App::ShiftPadHit(int pad) {
    const int track = model_.track.load(std::memory_order_relaxed);
    const PadEdits about = PadEditsOn(Overlay(model_.overlay.load(std::memory_order_relaxed)));
    const bool step = about == PadEdits::Step;
    const PadEdit edit = ShiftPadOf(pad).edit;
    SeqTrackPattern& pattern = pattern_.tracks[track];
    if (about == PadEdits::Nothing) return;
    if (about == PadEdits::Scene) {
        if (edit == PadEdit::Copy) RunAction(Action::CopyScene);
        if (edit == PadEdit::Clear) RunAction(Action::ClearScene);
        return;
    }
    switch (edit) {
        case PadEdit::None: break;
        case PadEdit::NoteUndo: UndoNote(track); break;
        case PadEdit::NoteRedo: UndoNote(track, true); break;
        case PadEdit::Undo: Undo(track); break;
        case PadEdit::Redo: Undo(track, true); break;
        case PadEdit::Copy:
            if (step) {
                RunAction(Action::CopyStep);
            } else if (TrackPatternHasSteps(pattern)) {
                patternClipboard_ = pattern;
                patternCopied_ = true;
                PublishBank();
            }
            break;
        case PadEdit::Paste:
            if (step) {
                RunAction(Action::PasteStep);
            } else if (patternCopied_) {
                pattern = patternClipboard_;
                PublishPattern();
            }
            break;
        case PadEdit::ClearAuto: StopAutomation(); [[fallthrough]];
        default: {
            const int selected = model_.selectedStep[track].load(std::memory_order_relaxed);
            const int by = edit == PadEdit::Earlier ? -1 : edit == PadEdit::Later ? 1 : 0;
            if (step && by != 0 && model_.stepHeld.load(std::memory_order_relaxed)) break;  // its pad is its place
            if (!(step ? EditStep(edit, pattern, selected) : EditPattern(edit, pattern))) break;
            model_.stepFull.store(false, std::memory_order_relaxed);
            const int length = std::max(1, int(pattern.length));
            if (step && by != 0) SelectStep(track, (selected + by + length) % length);
            PublishPattern();
            break;
        }
    }
}

// Another pattern was put into a slot. What was undoable there is gone. The active slot keeps its pattern.
void App::SlotOverwritten(int track, int slot) {
    if (slot == history_[track].slot && slot != (bank_.activePat[track] & 3)) history_[track].Clear(), notes_[track].Clear();
}

// Without PublishPattern, so that several tracks can change together.
void App::TakePatternSlot(int track, int slot) {
    track &= 7;
    slot &= 3;
    patternBank_[track][bank_.activePat[track] & 3u] = pattern_.tracks[track];
    if (slot != (bank_.activePat[track] & 3)) ++pattern_.source[track];
    bank_.activePat[track] = uint8_t(slot);
    bank_.queuedPat[track] = -1;
    pattern_.tracks[track] = patternBank_[track][slot];
}

void App::ApplyPatternSlot(int track, int slot) {
    TakePatternSlot(track, slot);
    PublishPattern();
}

void App::RequestPatternSlot(int track, int slot) {
    track &= 7;
    slot &= 3;
    if (!pattern_.playing || bank_.quantize == QuantizeMode::Off) {
        ApplyPatternSlot(track, slot);
    } else {
        bank_.queuedPat[track] = int8_t(slot);
        PublishBank();
    }
}

// This pattern and the next one in one, as MIX BY says.
void App::MixPatterns() {
    const int track = model_.track.load(std::memory_order_relaxed);
    const int active = bank_.activePat[track] & 3, to = bank_.dupTarget & 3;
    const SeqTrackPattern& notes = patternBank_[track][MixSource(active)];
    if (!TrackPatternHasSteps(pattern_.tracks[track]) || !TrackPatternHasSteps(notes)) return;
    SeqTrackPattern mixed;
    WeavePatterns(pattern_.tracks[track], notes, mixed, bank_.weave);
    if (to == active) {
        pattern_.tracks[track] = mixed;
        PublishPattern();
        return;
    }
    if (TrackPatternHasSteps(patternBank_[track][to]) && !Confirmed(Action::MixPatterns)) return;
    patternBank_[track][to] = mixed;
    SlotOverwritten(track, to);
    ApplyPatternSlot(track, to);
}

void App::ApplyScene(int sceneIdx, uint32_t startStep) {
    sceneIdx &= 7;
    const SceneSlot& sc = scenes_[sceneIdx];
    for (int t = 0; t < kNumTracks; ++t) TakePatternSlot(t, sc.patternIdx[t]);
    if (bank_.editScene == bank_.activeScene && bank_.editScene != sceneIdx) {
        bank_.editScene = uint8_t(sceneIdx);
        model_.asked.store(uint8_t(Action::None), std::memory_order_relaxed);  // it was about another scene
    }
    bank_.activeScene = uint8_t(sceneIdx);
    bank_.queuedScene = -1;
    sceneStartStep_ = startStep;
    model_.muted.store(sc.mutedMask, std::memory_order_relaxed);
    SyncTrackMutes();
    PublishPattern();
}

void App::RequestScene(int sceneIdx) {
    sceneIdx &= 7;
    if (!pattern_.playing || bank_.quantize == QuantizeMode::Off) {
        ApplyScene(sceneIdx, core_.SeqStep());
    } else {
        bank_.queuedScene = int8_t(sceneIdx);
        PublishBank();
    }
}

void App::SelectScene(int sceneIdx) {
    bank_.editScene = uint8_t(sceneIdx & 7);
    PublishBank();
}

// What plays now: the patterns and MUTE. Not SOLO, which is for listening, and not what still waits for its bar line.
void App::StoreScene(int sceneIdx) {
    sceneIdx &= 7;
    SceneSlot& scene = scenes_[sceneIdx];
    if (!SceneUsed(scene)) scene.inChain = true;
    for (int t = 0; t < kNumTracks; ++t) scene.patternIdx[t] = bank_.activePat[t] & 3u;
    scene.mutedMask = model_.muted.load(std::memory_order_relaxed);
    // It is what plays, so it is the active scene. But a running song must not lose its place.
    if (!(bank_.songChain && pattern_.playing)) bank_.activeScene = uint8_t(sceneIdx);
    bank_.editScene = uint8_t(sceneIdx);
    ScenesChanged();
}

// The patterns themselves stay, and so does what plays now.
void App::ClearScene(int sceneIdx) {
    sceneIdx &= 7;
    scenes_[sceneIdx] = EmptyScene();
    bank_.editScene = uint8_t(sceneIdx);
    ScenesChanged();
}

// What is about a scene stays with it, so the song goes on from the same one.
void App::MoveScene(int from, int to) {
    monad::MoveScene(scenes_, from, to);
    const auto follow = [from, to](auto& scene) {
        if (scene >= 0) scene = std::remove_reference_t<decltype(scene)>(MovedScene(scene, from, to));
    };
    follow(bank_.activeScene);
    follow(bank_.queuedScene);
    follow(bank_.editScene);
    follow(planned_.scene);  // the audio thread may have done it already
    ScenesChanged();
}

// Puts a copy right after the chosen scene, so that it can become the next part of the song.
void App::CopyScene() {
    const int from = bank_.editScene & 7, free = FreeSceneForCopy(bank_);
    if (!SceneUsed(scenes_[from]) || free < 0) return;
    const int to = free > from ? from + 1 : from;  // without room after it, the scene and those before it move forward
    MoveScene(free, to);
    scenes_[to] = scenes_[to - 1];
    bank_.editScene = uint8_t(to);
    ScenesChanged();
    model_.noticeScene.store(uint8_t(to - 1), std::memory_order_relaxed);
    ShowNotice(Notice::SamePatterns, std::chrono::seconds(6));
}

void App::ToggleSong() {
    bank_.songChain = !bank_.songChain;
    sceneStartStep_ = core_.SeqStep();
    PublishBank();
}

// The audio thread may have the old contents already, for the next switch.
void App::ScenesChanged() {
    ++scenesRevision_;
    PublishBank();
}

// What the next bar line, half or quarter will bring, if anything.
App::PlannedSwitch App::PlanSwitch() const {
    PlannedSwitch plan;
    const uint32_t every = QuantizeSteps(bank_.quantize);
    plan.atStep = (core_.SeqStep() / every + 1u) * every;
    plan.revision = pattern_.revision + scenesRevision_;
    plan.solo = model_.solo.load(std::memory_order_relaxed);
    if (bank_.queuedScene >= 0) {
        plan.scene = bank_.queuedScene;
        return plan;
    }
    bool anyQueued = false;
    for (int t = 0; t < kNumTracks; ++t) {
        plan.pattern[t] = bank_.queuedPat[t];
        anyQueued = anyQueued || bank_.queuedPat[t] >= 0;
    }
    // The song waits while REC is on, or the rest of what one plays would land in another pattern.
    if (anyQueued || !bank_.songChain || model_.rec.load(std::memory_order_relaxed)) return plan;
    const uint32_t length = uint32_t(std::max<uint8_t>(1u, scenes_[bank_.activeScene & 7u].bars)) * 16u;
    if (plan.atStep < sceneStartStep_ || plan.atStep - sceneStartStep_ < length) return plan;
    int next = bank_.activeScene & 7;
    for (int i = 0; i < kNumScenes; ++i) {
        next = (next + 1) % kNumScenes;
        if (scenes_[next].inChain) break;
    }
    plan.scene = int8_t(next);
    return plan;
}

// Hands a planned switch to the audio thread, or takes back the last one if there is nothing in the plan.
void App::SendSwitch(const PlannedSwitch& plan) {
    PatternSwitch& next = nextSwitch_;
    ++next.id;
    next.atStep = plan.Any() ? plan.atStep : UINT32_MAX;
    next.trackMask = 0;
    for (int t = 0; t < kNumTracks; ++t) {
        const int slot = plan.scene >= 0 ? scenes_[plan.scene].patternIdx[t] & 3 : plan.pattern[t];
        if (slot < 0 || slot == (bank_.activePat[t] & 3)) continue;  // it plays already, with the latest edits
        next.trackMask |= uint8_t(1u << t);
        next.tracks[t] = patternBank_[t][slot];
        next.source[t] = uint8_t(pattern_.source[t] + 1);  // what TakePatternSlot will make of it
    }
    next.setMutes = plan.scene >= 0;
    next.muted = plan.solo != 0 ? uint8_t(~plan.solo) : plan.scene >= 0 ? scenes_[plan.scene].mutedMask : uint8_t(0);
    // Only a change counts up, so that a switch that is sent again does not mute twice.
    if (plan.muteStep != planned_.muteStep || plan.silent != planned_.silent) ++next.muteId;
    next.muteAtStep = plan.mutes ? plan.muteStep : UINT32_MAX;
    next.silent = plan.silent;
    core_.SetPatternSwitch(next);
    planned_ = plan;
}

// The input thread sees a step only after it has started. So what belongs to the next one is handed over before,
// and once the audio thread has switched, it is made the current state here.
void App::ServicePatternQueue() {
    if (planned_.Any() && core_.SwitchedId() == nextSwitch_.id) {
        const PlannedSwitch done = planned_;
        planned_ = {};
        planned_.mutes = done.mutes, planned_.muteStep = done.muteStep, planned_.silent = done.silent;
        pattern_.switchId = nextSwitch_.id;
        if (done.scene >= 0) {
            const int8_t queued = bank_.queuedScene;
            ApplyScene(done.scene, done.atStep);
            if (queued >= 0 && queued != done.scene) {  // picked since then, for the next time
                bank_.queuedScene = queued;
                PublishBank();
            }
        } else {
            for (int t = 0; t < kNumTracks; ++t) {
                const int8_t queued = bank_.queuedPat[t];
                if (done.pattern[t] < 0) continue;
                TakePatternSlot(t, done.pattern[t]);
                if (queued != done.pattern[t]) bank_.queuedPat[t] = queued;
            }
            PublishPattern();
        }
    }

    if (!pattern_.playing || bank_.quantize == QuantizeMode::Off) {
        if (!pattern_.playing) sceneStartStep_ = 0;  // the steps start from 0 again
        bool queued = false;
        if (bank_.queuedScene >= 0) {
            ApplyScene(bank_.queuedScene, core_.SeqStep());
        } else {
            for (int t = 0; t < kNumTracks; ++t) {
                if (bank_.queuedPat[t] < 0) continue;
                TakePatternSlot(t, bank_.queuedPat[t]);
                queued = true;
            }
        }
        if (queued) PublishPattern();
    }
    ServiceMutes();
    PlannedSwitch plan = pattern_.playing ? PlanSwitch() : PlannedSwitch{};
    if (!plan.Any()) plan = {};  // the step and the revision only matter with patterns
    PlanMutes(plan);
    if (plan.Any() || plan.mutes ? plan != planned_ : planned_.Any() || planned_.mutes) SendSwitch(plan);
}

void App::FindNewestPad() {
    int newest = -1;
    for (int p = 0; p < 16; ++p)
        if (padHeldCount_[p] > 0 && (newest < 0 || padHeldSince_[p] > padHeldSince_[newest])) newest = p;
    model_.padNewest.store(int8_t(newest), std::memory_order_relaxed);
}

// UI thread. An engine with one voice plays the last pad, and goes back to one still held when that is let go. NOTE REPEAT
// plays all of them in turns, and pads that are steps are not notes.
uint16_t App::PadThatSounds(uint16_t held) const {
    const auto relaxed = std::memory_order_relaxed;
    const int newest = model_.padNewest.load(relaxed);
    if (newest < 0 || (held >> newest & 1) == 0 || model_.noteRepeat.load(relaxed)) return held;
    return uint16_t(1u << newest);
}

void App::HandlePadHit(int pad, float velocity) {
    const auto relaxed = std::memory_order_relaxed;
    pad &= 15;
    if (velocity <= 0.0f && (throwPads_ >> pad & 1)) {  // also when PERFORM was let go first
        EndThrow(pad);
        return;
    }
    if (velocity > 0.0f && PerformActive()) {
        if (eraseHeld_)
            EraseThrow(pad);
        else
            StartThrow(pad, model_.throwPage.load(relaxed) % kThrowPages * kThrowPads + pad);
        return;
    }
    const int track = model_.track.load(relaxed);
    const PadMode mode = PadModeNow();

    if (velocity <= 0.0f) {
        EndRecordedNote(pad);
        StepPadUp(pad);
        EventPadUp(pad);
        EndChord(pad);
        FindNewestPad();
        model_.padsHeld.store(uint16_t(model_.padsHeld.load(relaxed) & ~(1u << pad)), relaxed);
        RepeatPadUp(pad);
        return;
    }

    if (Overlay(model_.overlay.load(relaxed)) == Overlay::Name) {  // the pads are letters, and nothing else
        if (!shiftHeld_ && !eraseHeld_ && !dupHeld_) NamePad(pad);
        return;
    }

    if (shiftHeld_ && !eraseHeld_ && !dupHeld_) {
        ShiftPadHit(pad);
        return;
    }

    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    if (overlay == Overlay::Song && (eraseHeld_ || dupHeld_)) {
        if (pad >= kNumScenes) return;  // these pads are not scenes, and must not change steps or patterns from here
        if (eraseHeld_)
            ClearScene(pad);
        else
            StoreScene(pad);
        return;
    }

    if (eraseHeld_ && overlay == Overlay::Automation) {
        AutomationPadErase(pad);
        return;
    }

    if (eraseHeld_) {
        ClearStep(pattern_.tracks[track].steps[model_.seqPage.load(relaxed) * kPageSteps + pad]);
        PublishPattern();
        return;
    }

    if (dupHeld_) {
        if (pad >= kPatternSlots) return;
        const int targetSlot = pad;
        const SeqTrackPattern old = PatternIn(track, targetSlot);
        patternBank_[track][targetSlot] = pattern_.tracks[track];
        SlotOverwritten(track, targetSlot);
        if (TrackPatternHasSteps(patternBank_[track][targetSlot]))
            bank_.filledMask[track] |= uint8_t(1u << targetSlot);
        else
            bank_.filledMask[track] &= uint8_t(~(1u << targetSlot));
        bank_.dupTarget = uint8_t(targetSlot);
        ApplyPatternSlot(track, targetSlot);
        KeepOverwritten(track, targetSlot, old);
        return;
    }

    if (overlay == Overlay::Automation) {
        AutomationPadDown(pad);
        return;
    }

    if (overlay == Overlay::Pad && brain_.leading) {
        LeadTo(pad);
        return;
    }

    if (overlay == Overlay::Pattern || overlay == Overlay::Song) {
        if (overlay == Overlay::Pattern && pad < kPatternSlots) {
            RequestPatternSlot(track, pad);
            if (!PageHeld(Button::Pattern)) CloseChoice(Overlay::Pattern);
            return;
        }
        if (overlay == Overlay::Song && pad < kNumScenes) {
            SelectScene(pad);
            RequestScene(pad);
            return;
        }
        if (mode == PadMode::Step) return;  // the page does not show the steps
    }

    if (mode == PadMode::Step) {
        StepPadDown(pad);
        return;
    }

    // Release any stale notes on this pad before starting new ones.
    EndChord(pad);

    const int octave = model_.octave.load(relaxed);
    const float vel = model_.fixedVel.load(relaxed) ? model_.fixedVelocity.load(relaxed)
                                                     : PadVelocity(velocity, model_.padSensitivity.load(relaxed));
    uint8_t notes[4] = {};
    int count = PadNotes(mode, pad, octave, brain_, notes, EngineId(model_.engine[track].load(relaxed)));
    SetNewNote(track, notes[0]);

    if (model_.rec.load(relaxed)) {
        RecordHit(pad, track, notes, count, vel);
    } else if (PadsChoose()) {
        EventPadDown(pad, track, notes, count);
    }

    padHeldTrack_[pad] = uint8_t(track);
    padHeldCount_[pad] = uint8_t(count);
    padHeldSince_[pad] = ++padHits_;
    model_.padsHeld.store(uint16_t(model_.padsHeld.load(relaxed) | 1u << pad), relaxed);
    for (int i = 0; i < count; ++i) {
        padHeldNotes_[pad][i] = notes[i];
    }
    FindNewestPad();

    if (pattern_.repeat.enabled)
        RepeatPadDown(pad, vel);
    else
        StartChord(pad, vel);
}

// Hold for the pad effects, tap for the strip mode of the same name. SHIFT keeps the effects on the pads
// until the next tap, for one hand or a mouse.
void App::HandlePerform(bool down) {
    const auto relaxed = std::memory_order_relaxed;
    if (down == performHeld_) return;
    if (down) {
        if (!PerformActive()) {
            ReleaseStripState();  // the strip is about to do something else
            SetThrowAmount(kThrowAmount);
        }
        performHeld_ = true;
        performUsed_ = shiftHeld_ || performLatched_;
        performLatched_ = shiftHeld_ && !performLatched_;
        performDown_ = Clock::now();
    } else {
        performHeld_ = false;
        model_.stripPos.store(-1.0f, relaxed);
        if (!performUsed_ && Clock::now() - performDown_ < kPerformTap)
            TapPerform();
    }
    ServicePerform();
}

// The strip does effects from now on, and the page says which. Another tap closes it.
void App::TapPerform() {
    const auto relaxed = std::memory_order_relaxed;
    const Overlay page = Overlay(model_.overlay.load(relaxed));
    if (page == Overlay::Goodbye || page == Overlay::NoCard) return;
    model_.stripMode.store(uint8_t(StripMode::Perform), relaxed);
    // Not over a name that is being written, nor over what is only there while a button is held.
    if (page == Overlay::Name || page == Overlay::Mute || page == Overlay::Solo || page == Overlay::Copy ||
        page == Overlay::Erase || model_.stepHeld.load(relaxed))
        return;
    model_.overlay.store(uint8_t(page == Overlay::StripEffects ? Overlay::None : Overlay::StripEffects), relaxed);
}

void App::SelectStripEffect(int by) {
    const auto relaxed = std::memory_order_relaxed;
    const int now = model_.stripEffect.load(relaxed), next = std::min(kNumStripEffects - 1, std::max(0, now + by));
    if (next == now) return;
    ReleaseStripState();  // the next touch is the new one
    model_.stripEffect.store(uint8_t(next), relaxed);
}

// The screen waits a moment, so a tap does not make it flash.
void App::ServicePerform() {
    const bool shown = performLatched_ || (performHeld_ && (performUsed_ || Clock::now() - performDown_ > kPerformShow));
    model_.perform.store(shown, std::memory_order_relaxed);
    model_.performHeld.store(shown && performHeld_, std::memory_order_relaxed);
}

void App::SetThrowAmount(float amount) {
    model_.throwAmount.store(amount, std::memory_order_relaxed);
    SendToAudio({AudioEvent::Type::ThrowAmount, 0, 0, amount});
}

void App::StartThrow(int pad, int id) {
    const auto relaxed = std::memory_order_relaxed;
    uint8_t tracks = uint8_t(1u << model_.track.load(relaxed));
    if (id == kDrumBreak || id >= kDrumThrows) {
        tracks = uint8_t(id == kDrumBreak ? 1u << PumpSource(model_.fx[kPumpSource].load(relaxed)) : 0u);
        for (int t = 0; t < kNumTracks; ++t) {
            float params[kNumParams];
            for (int p = 0; p < kNumParams; ++p) params[p] = model_.params[t][p].load(relaxed);
            if (IsDrumSound(EngineId(model_.engine[t].load(relaxed)), params)) tracks |= uint8_t(1u << t);
        }
    }
    performUsed_ = true;
    if (throwPads_ >> pad & 1) EndThrow(pad);
    throwPads_ |= 1u << pad;
    throwId_[pad] = uint8_t(id);
    model_.throwHeld.store(model_.throwHeld.load(relaxed) | 1u << id, relaxed);
    SendToAudio({AudioEvent::Type::Throw, 0, uint8_t(id), float(tracks)});
    throwTracks_[pad] = tracks;
    if (!model_.rec.load(relaxed) || !pattern_.playing || CountingIn()) return;
    ThrowLane& lane = pattern_.lane;
    if (lane.length == 0)  // as long as the longest pattern that plays
        for (const SeqTrackPattern& track : pattern_.tracks) lane.length = std::max(lane.length, track.length);
    RecordThrow(pad, (core_.SeqPosition() + kGateUnits / 2) / kGateUnits);  // the nearest step
}

void App::RecordThrow(int pad, uint32_t step) {
    pattern_.lane.Record(step, throwId_[pad], throwTracks_[pad], model_.throwAmount.load(std::memory_order_relaxed));
    throwRecorded_[pad] = step + 1;
    PublishPattern();
}

// A pad that is still down in the middle of a step is recorded on that step too.
void App::ServiceThrowLane() {
    if (throwPads_ == 0 || pattern_.lane.length == 0 || !pattern_.playing ||
        !model_.rec.load(std::memory_order_relaxed))
        return;
    const uint32_t now = core_.SeqPosition();
    for (int pad = 0; pad <= kStripThrow; ++pad) {
        if (!(throwPads_ >> pad & 1)) continue;
        // REC was switched on, or PLAY pressed again, after the pad.
        if (throwRecorded_[pad] > now / kGateUnits + 2 || throwRecorded_[pad] + kLaneSteps < now / kGateUnits)
            throwRecorded_[pad] = now / kGateUnits;
        while (throwRecorded_[pad] * kGateUnits + kGateUnits / 2 <= now) RecordThrow(pad, throwRecorded_[pad]);
    }
}

void App::EraseThrow(int pad) {
    const int id = model_.throwPage.load(std::memory_order_relaxed) % kThrowPages * kThrowPads + pad;
    performUsed_ = true;
    if (pattern_.lane.Remove(id)) PublishPattern();
}

void App::EndThrow(int pad) {
    throwPads_ &= ~(1u << pad);
    const int id = throwId_[pad];
    for (int other = 0; other <= kStripThrow; ++other)
        if ((throwPads_ >> other & 1) && throwId_[other] == id) return;  // a pad and the strip can hold the same one
    model_.throwHeld.store(model_.throwHeld.load(std::memory_order_relaxed) & ~(1u << id), std::memory_order_relaxed);
    SendToAudio({AudioEvent::Type::Throw, 0, uint8_t(id), -1.0f});
}

void App::ReleaseStripState() {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    SendToAudio({AudioEvent::Type::PitchBend, uint8_t(track), 0, 0.0f});
    for (int t = 0; t < kNumTracks; ++t) SetMod(t, 0.0f, 0.0f);
    if (stripStrumNote_ >= 0) {
        SendToAudio({AudioEvent::Type::NoteOff, stripStrumTrack_, uint8_t(stripStrumNote_), 0.0f});
        stripStrumNote_ = -1;
    }
    if (throwPads_ >> kStripThrow & 1) EndThrow(kStripThrow);
    model_.stripPos.store(-1.0f, relaxed);
}

void App::SetMod(int track, float offset, float vibrato) {
    SendToAudio({AudioEvent::Type::ModOffset, uint8_t(track), 0, offset});
    SendToAudio({AudioEvent::Type::ModVibrato, uint8_t(track), 0, vibrato});
}

void App::HandleStripTouch(float pos) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    const StripMode mode = StripMode(model_.stripMode.load(relaxed));

    if (PerformActive()) {
        model_.stripPos.store(pos < 0.0f ? -1.0f : std::min(1.0f, pos), relaxed);
        if (pos < 0.0f) return;  // the amount stays
        performUsed_ = true;
        SetThrowAmount(std::min(1.0f, pos));
        return;
    }
    if (AutomationStrip(pos)) return;
    if (pos < 0.0f) {
        model_.stripPos.store(-1.0f, relaxed);
        if (mode == StripMode::Pitch) {
            SendToAudio({AudioEvent::Type::PitchBend, uint8_t(track), 0, 0.0f});
        } else if (mode == StripMode::Mod) {
            SetMod(track, 0.0f, 0.0f);
        } else if (mode == StripMode::Perform) {
            if (throwPads_ >> kStripThrow & 1) EndThrow(kStripThrow);
            for (int t = 0; t < kNumTracks; ++t) {
                SendToAudio({AudioEvent::Type::ModOffset, uint8_t(t), 0, 0.0f});
            }
        } else if (stripStrumNote_ >= 0) {
            SendToAudio({AudioEvent::Type::NoteOff, stripStrumTrack_, uint8_t(stripStrumNote_), 0.0f});
            stripStrumNote_ = -1;
        }
        return;
    }

    const float p = std::min(1.0f, std::max(0.0f, pos));
    model_.stripPos.store(p, relaxed);

    if (mode == StripMode::Pitch) {
        SendToAudio({AudioEvent::Type::PitchBend, uint8_t(track), 0, (p * 2.0f - 1.0f) * 2.0f});
    } else if (mode == StripMode::Mod) {
        // Many sounds have their filter open already, so the upper half also has to do something else.
        SetMod(track, p * 2.0f - 1.0f, std::max(0.0f, p * 2.0f - 1.0f));
    } else if (mode == StripMode::Perform && model_.stripEffect.load(relaxed) > 0) {
        SetThrowAmount(p);
        if (!(throwPads_ >> kStripThrow & 1))
            StartThrow(kStripThrow, kStripEffects[model_.stripEffect.load(relaxed) % kNumStripEffects]);
    } else if (mode == StripMode::Perform) {
        const float off = (p - 0.5f) * 0.6f;
        for (int t = 0; t < kNumTracks; ++t) {
            SendToAudio({AudioEvent::Type::ModOffset, uint8_t(t), 0, off});
        }
    } else {
        uint8_t notes[4] = {};
        const int oct = model_.octave.load(relaxed);
        const int count = PadChordNotes(0, oct, brain_.root, brain_.scale, brain_.chord, notes);
        const int note = notes[StripZone(p, count)];
        if (note != stripStrumNote_) {
            if (stripStrumNote_ >= 0) {
                SendToAudio({AudioEvent::Type::NoteOff, stripStrumTrack_, uint8_t(stripStrumNote_), 0.0f});
            }
            stripStrumNote_ = note;
            stripStrumTrack_ = uint8_t(track);
            const float vel = model_.fixedVel.load(relaxed) ? model_.fixedVelocity.load(relaxed) : 0.85f;
            SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), uint8_t(note), vel});
        }
    }
}

// A tap on the knob that chooses a project opens it, so the hand can stay there.
void App::WatchKnobTap(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    if (e.type == InputEvent::Type::EncoderTurn) {
        if (e.index == tap_.knob) tap_.turned += std::fabs(e.value);
        return;
    }
    if (e.type != InputEvent::Type::EncoderTouch) {
        tap_.knob = -1;
        return;
    }
    if (e.value > 0.5f) {
        tap_ = {};
        // While MUTE or SOLO is held, the knobs do nothing.
        if (e.value > kHoverTouch && !hold_.Any() && Overlay(model_.overlay.load(relaxed)) == Overlay::File)
            tap_ = {e.index, 0.0f, selectedProject_, Action(model_.asked.load(relaxed)), Clock::now()};
        return;
    }
    const KnobTap tap = tap_;
    tap_ = {};
    // The second knob leads back to the files that are missing.
    if (tap.knob == 1 && e.index == 1 && tap.turned <= kKnobTapTurn && Clock::now() - tap.since <= kKnobTap) {
        ShowMissing();
        return;
    }
    if (tap.knob != 0 || e.index != 0 || tap.turned > kKnobTapTurn || selectedProject_ != tap.project ||
        Clock::now() - tap.since > kKnobTap)
        return;
    // Moving the knob that little must not have answered the question about unsaved changes with no.
    model_.asked.store(uint8_t(tap.asked), relaxed);
    RunAction(Action::OpenProject);
}

void App::ReadKnobs(KnobState& knobs) const {
    const auto relaxed = std::memory_order_relaxed;
    for (int t = 0; t < kNumTracks; ++t) {
        knobs.engine[t] = EngineId(model_.engine[t].load(relaxed));
        for (int slot = 0; slot < kNumLockSlots; ++slot) knobs.knobs[t][slot] = Knob(t, slot);
        knobs.pump[t] = model_.pump[t].load(relaxed);
    }
    for (int i = 0; i < kNumFxParams; ++i) knobs.fx[i] = model_.fx[i].load(relaxed);
}

void App::LockKnobs() {
    ReadKnobs(lock_);
    for (int i = 0; i < kNumMacros; ++i) lock_.macros[i] = macros_.macros[i].value;
    uiLock_.Back() = lock_;
    uiLock_.Publish();
}

void App::FillSnapshot(UiState& s) const {
    ReadKnobs(s.knobs);
    for (int i = 0; i < kNumMacros; ++i) s.knobs.macros[i] = s.macros.macros[i].value;
    s.snapshotRow = model_.snapshotRowTrack.load(std::memory_order_relaxed) == s.track
                        ? model_.snapshotRow.load(std::memory_order_relaxed)
                        : 0;
}

UiState App::SnapshotNow() const {
    UiState s;
    s.track = model_.track.load(std::memory_order_relaxed);
    s.sampler = &sampler_;
    s.macros = macros_;
    s.stored = lock_;
    FillSnapshot(s);
    return s;
}

void App::SetLockActive(bool on) {
    const auto relaxed = std::memory_order_relaxed;
    lockActive_ = on;
    model_.lockActive.store(on, relaxed);
    // Without a snapshot the page has nothing to show.
    if (!on && Overlay(model_.overlay.load(relaxed)) == Overlay::Snapshot)
        model_.overlay.store(uint8_t(Overlay::None), relaxed);
}

// The first press keeps the knobs. The next ones open and close the page that shows what has moved since. With SHIFT
// they all go back at once.
void App::HandleLockButton() {
    const auto relaxed = std::memory_order_relaxed;
    if (shiftHeld_) {
        if (!lockActive_) return;
        RestoreKnobs();
        SetLockActive(false);
    } else if (!lockActive_) {
        LockKnobs();
        SetLockActive(true);
    } else {
        const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Snapshot;
        model_.snapshotRow.store(0, relaxed);
        model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Snapshot), relaxed);
    }
}

// A key that is dark does nothing, so this asks what the screen asks.
void App::RunSnapshotAction(Action action) {
    if (!lockActive_) return;
    const UiState s = SnapshotNow();
    switch (action) {
        case Action::RestoreSnapshot:
            if (snapshot::Moved(s) == 0) break;
            RestoreKnobs();
            SetLockActive(false);
            break;
        case Action::RestoreTrack:
            if (snapshot::MovedOnTrack(s, s.track) > 0) RestoreKnobs(s.track);
            break;
        case Action::NewSnapshot:
            if (snapshot::Differs(s)) LockKnobs();
            break;
        case Action::KeepKnobs: SetLockActive(false); break;
        default: break;
    }
}

// Moves the list on the right screen. It stops at both ends.
void App::ScrollSnapshot(int step) {
    const UiState s = SnapshotNow();
    const int total = snapshot::MovedOnTrack(s, s.track) + snapshot::MovedShared(s);
    const int row = std::max(0, std::min(snapshot::FirstRow(s) + step, total - snapshot::kRows));
    model_.snapshotRow.store(row, std::memory_order_relaxed);
    model_.snapshotRowTrack.store(s.track, std::memory_order_relaxed);
}

void App::RestoreKnobs(int only) {
    const auto relaxed = std::memory_order_relaxed;
    StopAutomation();  // or it would write the knob it was following into more steps
    for (int t = 0; t < kNumTracks; ++t) {
        if (only >= 0 && t != only) continue;
        const bool sameEngine = lock_.engine[t] == EngineId(model_.engine[t].load(relaxed));
        for (int slot = 0; slot < kNumLockSlots; ++slot) {
            if (GoesWithEngine(slot) && !sameEngine) {  // belongs to the other engine. ENGINE brings it back
                engineKnobs_[t][int(lock_.engine[t])][EngineKnobIndex(slot)] = lock_.knobs[t][slot];
                engineKept_[t][int(lock_.engine[t])] = true;
                continue;
            }
            SetKnob(t, slot, lock_.knobs[t][slot]);
        }
        model_.pump[t].store(lock_.pump[t], relaxed);
        SendToAudio({AudioEvent::Type::TrackPump, uint8_t(t), 0, lock_.pump[t]});
        for (float& put : macroPut_[t]) put = -1.0f;  // no knob is ever there, so the rests are worked out anew
    }
    for (int i = 0; only < 0 && i < kNumFxParams; ++i) {
        model_.fx[i].store(lock_.fx[i], relaxed);
        SendToAudio({AudioEvent::Type::Fx, 0, uint8_t(i), lock_.fx[i]});
    }
    for (int i = 0; only < 0 && i < kNumMacros; ++i) macros_.macros[i].value = lock_.macros[i];
    PublishMacros();
}

// The arrows turn the pages where the steps of a longer pattern can be seen, on the pads or on the screen.
bool App::ArrowsTurnPages() const {
    const auto relaxed = std::memory_order_relaxed;
    return monad::ArrowsTurnPages(View(model_.view.load(relaxed)), Overlay(model_.overlay.load(relaxed)), PadModeNow(),
                                  PageCount(pattern_.tracks[model_.track.load(relaxed)]));
}

// Returns false where the direction means a track or an octave.
bool App::MoveInList(Button direction) {
    const Overlay overlay = Overlay(model_.overlay.load(std::memory_order_relaxed));
    const bool sideways = direction == Button::PrevTrack || direction == Button::NextTrack;
    const int step = direction == Button::PrevTrack || direction == Button::OctaveUp ? -1 : 1;
    if (overlay == Overlay::Snapshot) {  // up and down only, the sides stay the tracks
        if (!sideways) ScrollSnapshot(step);
        return !sideways;
    }
    if (overlay == Overlay::Browser) {
        if (sideways)
            StepSoundTab(step);
        else
            SelectSound(step);
        return true;
    }
    if (overlay == Overlay::File) {
        SelectProject(sideways ? step * kBrowserRows : step);
        return true;
    }
    if (overlay == Overlay::Versions) {
        if (!sideways) SelectVersion(step);  // all of them are on the screen
        return true;
    }
    if (overlay == Overlay::Settings) {
        if (!sideways) SelectSettingsPage(step);  // all of them are on the screen
        return true;
    }
    if (overlay == Overlay::Missing) {
        if (sideways)
            SelectMissing(step);
        else
            SelectChoice(step);
        return true;
    }
    if (overlay == Overlay::Automation) {
        if (sideways) return false;  // left and right stay the track
        ChooseAutomationKnob(step);
        return true;
    }
    if (overlay == Overlay::StripEffects) {
        SelectStripEffect(sideways ? step * strip::kRows : step);
        return true;
    }
    if (overlay == Overlay::Name) {
        if (sideways) NameArrow(step);
        return true;
    }
    if (overlay != Overlay::None || model_.view.load(std::memory_order_relaxed) != int(View::Sampler) || sideways)
        return false;
    SelectFile(step);
    return true;
}

void App::HandleTapTempo() {
    const auto now = Clock::now();
    model_.taps.fetch_add(1, std::memory_order_relaxed);
    if (tapCount_ > 0) {
        const float gapMs = std::chrono::duration<float, std::milli>(now - tapTimes_[tapCount_ - 1]).count();
        if (gapMs > 2000.0f) tapCount_ = 0;
    }
    if (tapCount_ < 4) {
        tapTimes_[tapCount_++] = now;
    } else {
        for (int i = 0; i < 3; ++i) tapTimes_[i] = tapTimes_[i + 1];
        tapTimes_[3] = now;
    }
    if (tapCount_ >= 2) {
        const float totalMs = std::chrono::duration<float, std::milli>(tapTimes_[tapCount_ - 1] - tapTimes_[0]).count();
        const float avgMs = totalMs / float(tapCount_ - 1);
        if (avgMs > 1.0f) {
            pattern_.bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, 60000.0f / avgMs));
            seqGlobalEnc_[0] = BpmEncoderValue(pattern_);
            PublishPattern();
        }
    }
}

void App::PublishPattern() {
    for (int t = 0; t < kNumTracks; ++t) SyncActiveTrackToBank(t);
    ++pattern_.revision;
    core_.SetPattern(pattern_);
    uiPattern_.Back() = pattern_;
    uiPattern_.Publish();
    PublishBank();
}

void App::Start() {
    if (running_.exchange(true)) return;
    if (onCard_ && !onCard_(loader_.ProjectFolder())) {
        loader_.SetNoCard(true);
        continueLast_ = keepUnsaved_ = false;
        model_.overlay.store(uint8_t(Overlay::NoCard), std::memory_order_relaxed);
    }
    for (int t = 0; t < kNumTracks; ++t) ForgetSounds(t);
    loader_.Start();
    bool filesGiven = false;
    for (const LoadedFile& file : trackFile_) filesGiven = filesGiven || bool(file);
    if (filesGiven) keepUnsaved_ = false;  // there may be a copy from before
    if (continueLast_ && !filesGiven) {  // before the lists, which can take long
        projectBusy_ = opening_ = keepUnsaved_ ? loader_.RequestRecovered() : loader_.RequestLastProject();
        if (projectBusy_) sampler_.project.status = ProjectState::Status::Loading;
        PublishSampler();  // before the threads start, or SAVE looks ready for a moment
    }
    loader_.RequestList();
    loader_.RequestProjectList();
    savedProject_ = WriteProject(CollectProject());
    inputThread_ = std::thread([this] { InputLoop(); });
    uiThread_ = std::thread([this] { UiLoop(); });
}

void App::Stop() {
    const bool ran = running_.exchange(false);
    if (inputThread_.joinable()) inputThread_.join();
    if (uiThread_.joinable()) uiThread_.join();
    StopStems();
    if (inputOpen_) audioInput_->Stop();
    inputOpen_ = false;
    loader_.Stop();
    if (const auto lines = useLog_.TakeLines()) loader_.WriteLog(*lines);
    if (!mark_) mark_ = useLog_.TakeMark();
    if (mark_) loader_.WriteMark(UseLog::NumberOf(*mark_), *mark_);
    mark_.reset();
    // Not while the last project was still being read: what is here then is only the greeting.
    if (ran && !opening_) {
        // Without a card, or with a project that is not to be continued, unsaved work has nowhere to go.
        const SampleLoader::Kept kept = keepUnsaved_ ? loader_.StoreRecovery(*MakeRecovery())
                                        : SongUnsaved()
                                            ? SampleLoader::Kept::Failed
                                            : SampleLoader::Kept::NotNeeded;
        goodbye_ = kept == SampleLoader::Kept::NotNeeded ? Goodbye::Saved
                   : kept == SampleLoader::Kept::Yes     ? Goodbye::Kept
                                                         : Goodbye::Lost;
    }
    if (ran && keepSettings_ && SettingsNow() != settingsKept_) loader_.SaveSettings(WriteDeviceSettings(SettingsNow()));
}

void App::AudioCallback(void* user, float* stereo, size_t frames) {
    App& app = *static_cast<App*>(user);
    if (!app.audioThreadReady_) {
        EnableFlushToZero();
        app.audioThreadReady_ = true;
    }
    const auto start = Clock::now();
    app.core_.Process(stereo, frames);
    const float seconds = std::chrono::duration<float>(Clock::now() - start).count();
    const float load = seconds * float(kSampleRate) / float(frames);
    const float before = app.load_.load(std::memory_order_relaxed);
    app.load_.store(before + (load - before) * 0.02f, std::memory_order_relaxed);
}

void App::SendToAudio(const AudioEvent& event) {
    // A full queue means audio has stalled. Waiting is fine here, losing a note-off is not.
    while (!core_.Send(event) && running_) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

void App::ServiceEngineSwaps() {
    core_.DrainRetired();
    for (int t = 0; t < kNumTracks; ++t) {
        if (pendingEngine_[t] < 0 || core_.SwapInFlight(t)) continue;
        if (StartEngineSwap(t, EngineId(pendingEngine_[t]))) pendingEngine_[t] = -1;
    }
}

bool App::StartEngineSwap(int track, EngineId engine) {
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = model_.params[track][p].load(std::memory_order_relaxed);
    if (engine == EngineId::Sampler) return core_.BeginSwap<SampleVoice>(track, params, trackFile_[track].sample);
    if (engine == EngineId::SoundFont)
        return core_.BeginSwap<SoundFontVoice>(track, params, trackFile_[track].font);
    return core_.SwapEngine(track, engine, params, sources_[track].hasPatch ? &sources_[track].patch : nullptr);
}

EngineId App::NextEngine(int track, EngineId current) const {
    int place = 0;
    while (place + 1 < kNumEngines && kEngineOrder[place] != current) ++place;
    for (int step = 1; step <= kNumEngines; ++step) {
        const EngineId candidate = kEngineOrder[(engines::PlaceOf(current) + step) % kNumEngines];
        if (HasEngine(track, candidate)) return candidate;
    }
    return current;
}

bool App::LoadFile(int track, const std::string& path, bool downmix, std::string& error) {
    if (running_ || track < 0 || track >= kNumTracks) {
        error = "CANNOT LOAD NOW";
        return false;
    }
    LoadOptions options;
    options.downmix = downmix;
    LoadError result = LoadError::None;
    options.name = path.substr(path.find_last_of("/\\") + 1);
    std::ifstream in(path, std::ios::binary);
    LoadedFile file;
    FileCheck check;
    if (in)
        file = ReadSampleFile(in, samplePool_, options, result, check);
    else
        result = LoadError::CannotOpen;
    if (!file) {
        error = LoadErrorText(result);
        return false;
    }
    AssignFile(track, std::move(file), options.name.c_str(), downmix, check);
    ForgetSounds(track);  // it was there from the start
    return true;
}

// Loading a DX7 voice puts ALGO and FEEDBACK where the voice has them.
float App::EngineDefault(int track, EngineId engine, int slot) const {
    if (sources_[track].hasPatch && sources_[track].patch.engine == engine && slot < 4)
        return PatchParam(sources_[track].patch, slot);
    return DefaultParam(engine, track, slot);
}

void App::SetTrim(int track, float db) {
    model_.trim[track].store(db, std::memory_order_relaxed);
    SendToAudio({AudioEvent::Type::TrackTrim, uint8_t(track), 0, db});
}

void App::SetTrackEngine(int track, EngineId engine) {
    if (audition_.open && audition_.track == track) audition_.haveBase = audition_.pending = false;
    if (pick_.open && pick_.track == track) CloseEngines();
    model_.engine[track] = uint8_t(engine);
    soundName_[track][0] = 0;
    SetTrim(track, 0.0f);  // it belongs to the sound that goes
    for (int p = 0; p < kNumParams; ++p) model_.params[track][p] = EngineDefault(track, engine, p);
    RequestEngineSwap(track, engine);
    // A swap sets up the engine only. The filter after it belongs to the track.
    for (int p = 0; p < kNumParams; ++p)
        SendToAudio({AudioEvent::Type::Param, uint8_t(track), uint8_t(p), model_.params[track][p]});
    PublishMacros();
}

void App::AssignFile(int track, LoadedFile file, const char* name, bool downmix, const FileCheck& check) {
    sources_[track].check = check;
    sources_[track].changed = false;
    std::snprintf(sources_[track].file, sizeof sources_[track].file, "%s", name);
    sources_[track].downmix = downmix;
    const EngineId engine = file.font ? EngineId::SoundFont : EngineId::Sampler;
    trackFile_[track] = std::move(file);
    // A track that already plays this kind of file keeps its knobs, so files can be tried in the same slices.
    if (model_.engine[track] == uint8_t(engine)) {
        if (!loads_[track].keepEngine) soundName_[track][0] = 0;  // it is no longer that sound
        RequestEngineSwap(track, engine);
        return;
    }
    if (!loads_[track].keepEngine) SetTrackEngine(track, engine);
}

void App::SelectFile(int direction) {
    RefreshFileList();
    const FileList& list = loader_.Files();
    if (list.count == 0) return;
    selectedFile_ = std::min(list.count - 1, std::max(0, selectedFile_ + direction));
    std::memcpy(selectedName_, list.files[selectedFile_].name, sizeof selectedName_);
    if (sampler_.status == SamplerState::Status::Error) sampler_.status = SamplerState::Status::Idle;
    PublishSampler();
}

void App::LoadSelectedFile(const char* name, bool downmix) {
    LoadFileOnto(model_.track.load(std::memory_order_relaxed), name, downmix);
}

void App::LoadFileOnto(int track, const char* name, bool downmix) {
    TrackLoad& load = loads_[track];
    // Pushing again while this very file is on its way must not start it over.
    if ((load.wanted || loadingTrack_ == track) && load.downmix == downmix &&
        std::strcmp(load.name, name) == 0)
        return;
    ++load.serial;
    load.downmix = downmix;
    load.unloadFirst = load.keepEngine = load.chosen = false;
    load.check = {};
    std::snprintf(load.name, sizeof load.name, "%s", name);
    load.wanted = true;  // ServiceLoader sends it
}

const char* App::BrowserFile() const {
    const BrowserList& list = browserLists_[kFileList];
    return sampler_.browser.tab == BrowserState::Files && list.count > 0 ? list.name : nullptr;
}

void App::UpdateBrowserLists() {
    for (int type : {kFileList, kBankList}) {
        const FileList& all = type == kBankList ? loader_.Banks() : loader_.Files();
        BrowserList& list = browserLists_[type];
        list.count = 0;
        int found = -1;
        for (int i = 0; i < all.count; ++i) {
            if (std::strcmp(all.files[i].name, list.name) == 0) found = list.count;
            list.files[list.count++] = uint16_t(i);
        }
        // Stay on the same file when others have come or gone.
        list.selected = found >= 0 ? found : std::min(list.selected, std::max(0, list.count - 1));
        if (list.count > 0) std::memcpy(list.name, all.files[list.files[list.selected]].name, sizeof list.name);
    }
}

// Of the files.
void App::SelectBrowserFile(int direction) {
    RefreshFileList();
    BrowserList& list = browserLists_[kFileList];
    if (list.count == 0) return;
    const FileList& all = loader_.Files();
    if (all.revision != seenList_) return;  // a new list came in just now
    const int next = std::min(list.count - 1, std::max(0, list.selected + direction));
    if (next == list.selected) return;
    list.selected = next;
    fileCloses_ = {};  // still looking
    std::memcpy(list.name, all.files[list.files[next]].name, sizeof list.name);
    if (sampler_.status == SamplerState::Status::Error) sampler_.status = SamplerState::Status::Idle;
    if (sampler_.browser.autoPreview) RequestPreview(kPreviewDelay);
    PublishSampler();
}

bool App::BankReady() const {
    const char* name = browserLists_[kBankList].name;
    return dx7Bank_ && std::strcmp(bankName_, name) == 0;
}

void App::ServiceBank() {
    BankResult result{};
    const bool onBanks = sampler_.browser.tab == BrowserState::Banks;
    while (loader_.PopBank(result)) {
        bankPending_ = false;
        dx7Bank_.reset(result.bank);
        std::memcpy(bankName_, bankAsked_, sizeof bankName_);
        if (!dx7Bank_ && onBanks) {
            sampler_.browser.preview = BrowserState::Preview::Error;
            std::snprintf(sampler_.browser.message, sizeof sampler_.browser.message, "%s", LoadErrorText(result.error));
        }
        PublishSampler();
    }
    const BrowserList& list = browserLists_[kBankList];
    if (bankPending_ || !onBanks || list.count == 0 || std::strcmp(bankName_, list.name) == 0) return;
    std::memcpy(bankAsked_, list.name, sizeof bankAsked_);
    bankPending_ = loader_.RequestBank(bankAsked_);
}

// What the preview plays: the file of the browser, or the choice for a missing one.
const char* App::PreviewFile() const {
    if (Overlay(model_.overlay.load(std::memory_order_relaxed)) != Overlay::Missing) return BrowserFile();
    return missingChoice_ < missingCount_ ? missingChoices_[missingChoice_] : nullptr;
}

void App::RequestPreview(std::chrono::milliseconds delay) {
    if (!PreviewFile() && sampler_.listRead) return;  // a list that is still being read may bring one
    preview_.wanted = true;  // ServicePreview sends it
    preview_.due = Clock::now() + delay;
    DropPreview();
}

// Stops the sound and gives its RAM back, shortly after.
void App::DropPreview() {
    if (loadingTrack_ == kPreviewTrack && !preview_.cancelled) {
        loader_.CancelPreview();
        preview_.cancelled = true;
    }
    core_.StopPreview();
    preview_.current[0] = 0;
    sampler_.browser.preview = BrowserState::Preview::Idle;
}

// Files for the tracks come first. Only the very SoundFont that is about to be loaded may stay, because
// then the track gets the copy that is already in RAM.
bool App::PreviewInTheWay(const char* name) {
    if (IsSoundFontName(name) && std::strcmp(preview_.current, name) == 0) return false;
    DropPreview();
    return core_.PreviewBusy();
}

void App::ServicePreview() {
    const Overlay overlay = Overlay(model_.overlay.load(std::memory_order_relaxed));
    const bool missing = overlay == Overlay::Missing;
    if (overlay != Overlay::Browser && !missing) {
        preview_.wanted = false;
        DropPreview();
        return;
    }
    if (!preview_.wanted) return;
    core_.StopPreview();  // again, in case the queue was full
    if (Clock::now() < preview_.due || loadingTrack_ >= 0 || core_.PreviewBusy()) return;
    const char* name = PreviewFile();
    if (!name) {
        if (sampler_.listRead) preview_.wanted = false;
        return;
    }
    const bool mono = missing ? sources_[missingTrack_ & 7].downmix : sampler_.browser.mono;
    if (!loader_.RequestPreview(name, mono)) return;
    preview_.wanted = preview_.cancelled = false;
    std::snprintf(preview_.current, sizeof preview_.current, "%s", name);
    loadingTrack_ = kPreviewTrack;
}

void App::HandleLoadResult(const LoadResult& result) {
    LoadedFile file;
    if (result.file) {
        file = std::move(*result.file);
        delete result.file;
    }
    loadingTrack_ = -1;
    if (result.track == kPreviewTrack) {
        if (preview_.cancelled) return;
        BrowserState& b = sampler_.browser;
        b.preview = file ? BrowserState::Preview::Idle : BrowserState::Preview::Error;
        float params[kNumParams];
        const EngineId engine = file.font ? EngineId::SoundFont : EngineId::Sampler;
        for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(engine, 0, p);
        if (file.font)
            core_.StartPreview<SoundFontVoice>(params, kFontPreviewNote, kFontPreviewSeconds, file.font);
        else if (file.sample)
            core_.StartPreview<SampleVoice>(params, kSampleRootNote, float(kPreviewSeconds), file.sample);
        else
            std::snprintf(b.message, sizeof b.message, "%s", LoadErrorText(result.error));
        return;
    }
    const int track = result.track & 7;
    TrackLoad& load = loads_[track];
    if (result.serial != load.serial) return;  // another file was picked since

    if (file) {
        // The files of a project bring their checksums, and maybe a new path. That is not a change by the user,
        // so it must not lead to a question about unsaved changes.
        const bool unchanged = load.keepEngine && !load.chosen && WriteProject(CollectProject()) == savedProject_;
        // With another file in its place, the project goes on asking for the one it was made with.
        AssignFile(track, std::move(file), result.name, load.downmix, result.changed ? load.check : result.check);
        sources_[track].changed = result.changed;
        SliceTake(track, result.serial);
        if (audition_.haveBase && !audition_.pending && audition_.track == track) audition_.kept = CaptureSound(track);
        if (unchanged) savedProject_ = WriteProject(CollectProject());
        // It belongs to the project, or to what UNDO did. What is only tried is not there to stay.
        const bool tried = (audition_.open && audition_.pending && audition_.track == track) || (pick_.open && pick_.track == track);
        if (load.keepEngine && !tried) seenSound_[track] = SoundStepOf(track);
        loadFailed_ &= uint8_t(~(1u << track));
        sampler_.status = SamplerState::Status::Idle;
        if (fileCloses_.track == track && fileCloses_.serial == result.serial) CloseChoice(Overlay::Browser);
        return;
    }
    if (takeTrack_ == track && takeSerial_ == result.serial) takeTrack_ = -1;
    // If only the old file is in the way, it has to go first. The track is silent until then.
    const LoadedFile& old = trackFile_[track];
    if (result.error == LoadError::PoolFull && old && result.bytesNeeded > 0) {
        bool shared = false;
        for (int t = 0; t < kNumTracks; ++t) shared = shared || (t != track && trackFile_[t] == old);
        if (!shared && samplePool_.Used() - old.Bytes() + result.bytesNeeded <= samplePool_.Limit()) {
            load.wanted = load.unloadFirst = true;
            trackFile_[track] = {};
            const EngineId engine = EngineId(model_.engine[track].load(std::memory_order_relaxed));
            if (engine == EngineId::Sampler || engine == EngineId::SoundFont) RequestEngineSwap(track, engine);
            return;
        }
    }
    if (result.error != LoadError::CannotOpen) loadFailed_ |= uint8_t(1u << track);
    if (audition_.open && audition_.track == track)
        std::snprintf(sampler_.browser.message, sizeof sampler_.browser.message, "%s", LoadErrorText(result.error));
    if (load.chosen) std::snprintf(missingError_, sizeof missingError_, "%s", LoadErrorText(result.error));
    sampler_.status = SamplerState::Status::Error;
    std::snprintf(sampler_.message, sizeof sampler_.message, "%s", LoadErrorText(result.error));
}

// Files() can return a new list at any call, so this has to run before an index into the list is used.
bool App::RefreshFileList() {
    const FileList& list = loader_.Files();
    // The loader publishes the banks first, and both lists carry the same revision.
    if (list.revision == seenList_ || loader_.Banks().revision < list.revision) return false;
    seenList_ = list.revision;
    UpdateBrowserLists();
    // Stay on the same file when others have come or gone.
    int found = std::min(selectedFile_, std::max(0, list.count - 1));
    for (int i = 0; i < list.count; ++i)
        if (std::strcmp(list.files[i].name, selectedName_) == 0) found = i;
    selectedFile_ = found;
    if (list.count > 0) std::memcpy(selectedName_, list.files[found].name, sizeof selectedName_);
    return true;
}

// Input thread, every 20 ms or sooner.
void App::ServiceLoader() {
    const BrowserState::Preview shownPreview = sampler_.browser.preview;
    bool changed = false;
    LoadResult result{};
    while (loader_.PopResult(result)) {
        HandleLoadResult(result);
        changed = true;
    }
    int shown = -1;
    bool unloaded = true;  // for a project, the old files of all tracks have to go
    for (int t = 0; t < kNumTracks; ++t) unloaded = unloaded && pendingEngine_[t] < 0 && !core_.SwapInFlight(t);
    for (int t = 0; t < kNumTracks; ++t) {
        TrackLoad& load = loads_[t];
        if (!load.wanted) continue;
        if (!PreviewInTheWay(load.name) && loadingTrack_ < 0 && (!load.unloadFirst || unloaded) &&
            loader_.RequestLoad(t, load.serial, load.name, load.downmix, load.check)) {
            load.wanted = load.unloadFirst = false;
            loadingTrack_ = t;
        } else {
            shown = t;
        }
    }
    if (loadingTrack_ >= 0 && loadingTrack_ < kNumTracks) shown = loadingTrack_;
    if (shown >= 0) {
        const uint8_t percent = uint8_t(loader_.Percent());
        changed = changed || percent != sampler_.percent || shown != sampler_.loadTrack ||
                  sampler_.status != SamplerState::Status::Loading;
        sampler_.loadTrack = uint8_t(shown);
        sampler_.percent = percent;
        sampler_.status = SamplerState::Status::Loading;
    }
    changed = RefreshFileList() || changed;
    changed = ServiceMissing() || changed;
    ServiceBank();
    if (loadingTrack_ == kPreviewTrack && !preview_.cancelled)
        sampler_.browser.preview = BrowserState::Preview::Loading;
    ServicePreview();
    changed = changed || sampler_.browser.preview != shownPreview;
    const int track = model_.track.load(std::memory_order_relaxed);
    if (changed || track != samplerTrack_ || trackFile_[track].Id() != samplerShown_ ||
        sampler_.poolUsed != uint32_t(samplePool_.Used()))
        PublishSampler();
}

template <size_t Size>
static void ShowPath(char (&to)[Size], const std::string& folder) {
    // The end of a long path says more than its start.
    std::snprintf(to, Size, "%s", folder.c_str() + (folder.size() >= Size ? folder.size() - (Size - 1) : 0));
}

void App::PublishSampler() {
    RefreshFileList();
    const int track = model_.track.load(std::memory_order_relaxed);
    const LoadedFile& file = trackFile_[track];
    const Sample* sample = file.sample.get();
    SamplerState& s = sampler_;
    samplerTrack_ = track;
    samplerShown_ = file.Id();
    static const FontPresets none;
    s.font = file.font ? file.font->presets : none;
    std::memset(s.name, 0, sizeof s.name);
    s.frames = sample ? sample->frames : 0;
    s.sampleRate = sample ? sample->sampleRate : 0;
    s.channels = sample ? sample->channels : uint8_t(0);
    if (sample) {
        std::strncpy(s.name, sample->name.c_str(), sizeof s.name - 1);
        s.overview = sample->overview;
    } else {
        if (file.font) std::strncpy(s.name, file.font->name.c_str(), sizeof s.name - 1);
        s.overview = {};
    }

    if (sources_[track].hasPatch && sources_[track].patch.engine == EngineId::MsfaDx7)
        Dx7PatchName(sources_[track].patch, s.patch);
    else
        s.patch[0] = 0;

    const FileList& list = loader_.Files();
    ShowPath(s.folder, loader_.Folder());
    s.listRead = list.revision != 0;
    s.folderFound = list.folderFound;
    s.fileCount = list.count;
    s.selectedFile = selectedFile_;
    const int first = std::max(0, std::min(selectedFile_ - kFileRows / 2, list.count - kFileRows));
    s.rowCount = std::min(kFileRows, list.count - first);
    s.selectedRow = selectedFile_ - first;
    for (int i = 0; i < s.rowCount; ++i) {
        s.rows[i] = {};
        ShowPath(s.rows[i].name, list.files[first + i].name);
        s.rows[i].bytes = list.files[first + i].bytes;
    }
    FillSoundState(s);
    s.poolUsed = uint32_t(samplePool_.Used());
    s.poolLimit = uint32_t(samplePool_.Limit());
    PublishProject();
    uiSampler_.Back() = s;
    uiSampler_.Publish();
}

ProjectData App::CollectProject() const {
    const auto relaxed = std::memory_order_relaxed;
    ProjectData p;
    p.bpm = pattern_.bpm;
    p.swing = pattern_.swing;
    p.repeatRate = pattern_.repeat.rate;
    p.repeatGate = pattern_.repeat.gate;
    p.repeatVelocity = pattern_.repeat.velocity;
    p.arp = pattern_.repeat.arp;
    p.arp.on = false;
    p.brain = brain_;
    p.lane = pattern_.lane;
    p.muted = model_.muted.load(relaxed);
    p.activeScene = bank_.activeScene & 7u;
    p.quantize = bank_.quantize;
    p.songChain = bank_.songChain;
    std::copy(scenes_, scenes_ + kNumScenes, p.scenes);
    for (int i = 0; i < kNumFxParams; ++i) p.fx[i] = model_.fx[i].load(relaxed);
    std::copy(macros_.macros, macros_.macros + kNumMacros, p.macros);
    UpdateRests(p.macros);
    std::memcpy(p.title, projectTitle_, sizeof p.title);
    std::memcpy(p.author, projectAuthor_, sizeof p.author);
    for (int t = 0; t < kNumTracks; ++t) {
        ProjectTrack& track = p.tracks[t];
        const TrackSource& source = sources_[t];
        track.engine = EngineId(model_.engine[t].load(relaxed));
        for (int i = 0; i < kNumParams; ++i) track.params[i] = model_.params[t][i].load(relaxed);
        track.level = model_.level[t].load(relaxed);
        track.pan = model_.pan[t].load(relaxed);
        track.sendB = model_.sendB[t].load(relaxed);
        track.pump = model_.pump[t].load(relaxed);
        track.trim = model_.trim[t].load(relaxed);
        std::memcpy(track.sound, soundName_[t], sizeof soundName_[t]);
        std::memcpy(track.file, source.file, sizeof track.file);
        track.check = source.check;
        track.downmix = source.downmix;
        track.hasPatch = source.hasPatch;
        track.patch = source.patch;
        track.activePattern = bank_.activePat[t] & 3u;
        std::copy(patternBank_[t], patternBank_[t] + kPatternSlots, track.patterns);
        track.patterns[track.activePattern] = pattern_.tracks[t];
    }
    // A sound or an engine that is only tried out is not part of the project.
    const bool sound = audition_.open && audition_.haveBase && audition_.pending, engine = pick_.open && pick_.changed;
    if (sound || engine) {
        ProjectTrack& track = p.tracks[sound ? audition_.track : pick_.track];
        const TrackSound& kept = sound ? audition_.kept : pick_.before;
        track.engine = kept.engine;
        for (int i = 0; i < kNumParams; ++i)
            if (i != kFxSend) track.params[i] = kept.params[i];
        track.trim = kept.trim;
        track.hasPatch = kept.hasPatch;
        track.patch = kept.patch;
        std::snprintf(track.sound, sizeof track.sound, "%s", kept.name);
        std::memcpy(track.file, kept.file, sizeof track.file);
        track.check = kept.check;
        track.downmix = kept.downmix;
    }
    return p;
}

// Stops the music, replaces everything a project holds, and leaves the files to the loader.
void App::ApplyProject(const ProjectData& p) {
    audition_.haveBase = audition_.pending = audition_.wanted = false;  // nothing to go back to
    if (pick_.open) CloseEngines();
    encoderDown_ = false;
    const auto relaxed = std::memory_order_relaxed;
    DropPreview();
    preview_.wanted = false;
    ReleaseStripState();
    std::fill(padHeldCount_, padHeldCount_ + 16, uint8_t(0));
    throwPads_ = 0;
    model_.throwHeld.store(0, relaxed);
    SendToAudio({AudioEvent::Type::Panic, 0, 0, 0.0f});

    pattern_.playing = listen_.plays = false;
    pattern_.bpm = p.bpm;
    pattern_.swing = p.swing;
    pattern_.repeat = {};
    pattern_.repeat.rate = p.repeatRate;
    pattern_.repeat.gate = p.repeatGate;
    pattern_.repeat.velocity = p.repeatVelocity;
    pattern_.repeat.arp = p.arp;
    pattern_.repeat.arp.on = false;
    strumCount_ = 0;
    model_.arp.store(pattern_.repeat.arp, relaxed);
    model_.noteRepeat.store(false, relaxed);
    model_.repeatRate.store(uint8_t(p.repeatRate), relaxed);
    model_.repeatGate.store(p.repeatGate, relaxed);
    model_.repeatVel.store(p.repeatVelocity, relaxed);
    model_.rec.store(false, relaxed);
    SetLockActive(false);  // the knobs of another project are no snapshot of this one
    brain_ = p.brain;
    pattern_.lane = p.lane;
    pattern_.brain = {};  // ServiceBrain fills it in
    PublishBrain();
    std::memcpy(projectTitle_, p.title, sizeof projectTitle_);
    std::memcpy(projectAuthor_, p.author, sizeof projectAuthor_);
    projectFromNewer_ = p.fromNewer;

    for (int i = 0; i < kNumFxParams; ++i) {
        model_.fx[i].store(p.fx[i], relaxed);
        SendToAudio({AudioEvent::Type::Fx, 0, uint8_t(i), p.fx[i]});
    }

    bank_.activeScene = bank_.editScene = p.activeScene;
    bank_.queuedScene = -1;
    bank_.quantize = p.quantize;
    bank_.songChain = p.songChain;
    sceneStartStep_ = 0;
    model_.waiting.store({}, relaxed);
    SendSwitch({});  // a switch that is on its way belongs to the old project
    pattern_.switchId = nextSwitch_.id;
    std::copy(p.scenes, p.scenes + kNumScenes, scenes_);
    model_.muted.store(p.muted, relaxed);
    model_.solo.store(0, relaxed);
    SyncTrackMutes();

    cleared_.reset();
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectTrack& track = p.tracks[t];
        std::copy(track.patterns, track.patterns + kPatternSlots, patternBank_[t]);
        bank_.activePat[t] = track.activePattern;
        bank_.queuedPat[t] = -1;
        bank_.filledMask[t] = 0;
        for (int slot = 0; slot < kPatternSlots; ++slot)
            if (TrackPatternHasSteps(patternBank_[t][slot])) bank_.filledMask[t] |= uint8_t(1u << slot);
        pattern_.tracks[t] = patternBank_[t][track.activePattern];
        ++pattern_.source[t];
        history_[t].Clear();
        notes_[t].Clear();
        model_.selectedStep[t].store(0, relaxed);
        model_.newNote[t].store(kNoNewNote, relaxed);

        TrackSource& source = sources_[t];
        std::memcpy(source.file, track.file, sizeof source.file);
        source.check = track.check;
        source.changed = false;
        source.downmix = track.downmix;
        source.hasPatch = track.hasPatch;
        source.patch = track.patch;
        trackFile_[t] = {};
        TrackLoad& load = loads_[t];
        ++load.serial;  // whatever is still on its way belongs to the old project
        load.wanted = load.unloadFirst = load.keepEngine = track.file[0] != 0;
        load.downmix = track.downmix;
        load.chosen = false;
        load.check = track.check;
        std::memcpy(load.name, track.file, sizeof load.name);

        // SAMPLER and SOUNDFONT are silent until their file has arrived.
        model_.engine[t].store(uint8_t(track.engine), relaxed);
        for (int i = 0; i < kNumParams; ++i) model_.params[t][i].store(track.params[i], relaxed);
        RequestEngineSwap(t, track.engine);
        for (int i = 0; i < kNumParams; ++i)
            SendToAudio({AudioEvent::Type::Param, uint8_t(t), uint8_t(i), track.params[i]});
        model_.level[t].store(track.level, relaxed);
        model_.pan[t].store(track.pan, relaxed);
        SendToAudio({AudioEvent::Type::TrackLevel, uint8_t(t), 0, track.level});
        SendToAudio({AudioEvent::Type::TrackPan, uint8_t(t), 0, track.pan});
        model_.sendB[t].store(track.sendB, relaxed);
        SendToAudio({AudioEvent::Type::TrackSendB, uint8_t(t), 0, track.sendB});
        model_.pump[t].store(track.pump, relaxed);
        SendToAudio({AudioEvent::Type::TrackPump, uint8_t(t), 0, track.pump});
        SetTrim(t, track.trim);
        std::snprintf(soundName_[t], sizeof soundName_[t], "%s", track.sound);
        ForgetSounds(t);
    }
    loadFailed_ = 0;
    ForgetMissing();
    macros_ = {};
    std::copy(p.macros, p.macros + kNumMacros, macros_.macros);
    for (int t = 0; t < kNumTracks; ++t)
        for (int i = 0; i < kNumLockSlots; ++i) macroPut_[t][i] = Knob(t, i);  // the rests are in the file
    PublishMacros();
    PublishPattern();
    for (int t = 0; t < kNumTracks; ++t)
        for (int i = 0; i < 4; ++i) seqEnc_[t][i] = SeqEncoderValue(i, pattern_, t, 0);
    seqGlobalEnc_[0] = BpmEncoderValue(pattern_);
    seqGlobalEnc_[1] = SeqEncoderValue(5, pattern_, 0, 0);
    if (sampler_.status == SamplerState::Status::Error) sampler_.status = SamplerState::Status::Idle;
}

void App::SelectProject(int direction) {
    ServiceProjects();  // an index into an old list would pick another file
    const FileList& list = loader_.Projects();
    if (list.revision != seenProjects_ || list.count == 0) return;
    selectedProject_ = std::min(list.count - 1, std::max(0, selectedProject_ + direction));
    std::memcpy(selectedProjectName_, list.files[selectedProject_].name, sizeof selectedProjectName_);
    if (!projectBusy_) sampler_.project.status = ProjectState::Status::Idle;
    listen_.closes = false;  // still looking
    ListenSoon();
    PublishSampler();
}

void App::SaveProject(bool asNew) {
    if (projectBusy_) return;
    savingProject_ = WriteProject(CollectProject());
    // A bundle stays as it was made. Changes to it go into a project of their own. So does what a lesson leaves, also while
    // the list of lessons shows, because lesson 1 can have opened a song of the user.
    const bool newFile = asNew || projectFromNewer_ || IsBundleName(projectName_) || (learn_.kept && !learn_.ownFile);
    projectBusy_ = loader_.RequestSaveProject(newFile ? "" : projectName_, savingProject_);
    if (projectBusy_) sampler_.project.status = ProjectState::Status::Saving;
    PublishSampler();
}

// Only of a saved project, so that a bundle never differs from the project it is named after.
void App::MakeBundle() {
    if (projectBusy_) return;
    ProjectState& state = sampler_.project;
    const std::string text = WriteProject(CollectProject());
    if (projectName_[0] == 0 || IsBundleName(projectName_) || projectFromNewer_ || text != savedProject_) {
        state.status = ProjectState::Status::Error;
        std::snprintf(state.message, sizeof state.message, "SAVE THE PROJECT FIRST");
    } else {
        projectBusy_ = loader_.RequestBundle(projectName_, text);
        if (projectBusy_) state.status = ProjectState::Status::Bundling;
    }
    PublishSampler();
}

void App::LoadSelectedProject() {
    if (projectBusy_ || selectedProjectName_[0] == 0 || !LessonAllows(Action::OpenProject)) return;
    listen_.wanted = false;
    const bool unsaved = MayLose();
    if (!unsaved && MusicOn() && HighlightedIsOpen()) {  // turning has opened it already, and it must not start again
        sampler_.project.status = projectFromNewer_ ? ProjectState::Status::LoadedPart : ProjectState::Status::Loaded;
        listen_.closes = true;
        PublishSampler();
        return;
    }
    if (unsaved && !Confirmed(Action::OpenProject)) return;
    projectBusy_ = loader_.RequestLoadProject(selectedProjectName_);
    if (projectBusy_) {
        listen_.next = MusicOn();
        listen_.closes = true;
        sampler_.project.status = ProjectState::Status::Loading;
    }
    PublishSampler();
}

// Opens something that has no file of its own yet, so that SAVE makes one.
void App::StartUnnamed(const ProjectData& project, ProjectState::Status status) {
    StopListening();
    ApplyProject(project);
    projectName_[0] = 0;
    savedProject_ = WriteProject(CollectProject());
    sampler_.project.status = status;
    PublishSampler();
}

// Every track with the first engine, and no notes and scenes. What plays after the start is only a greeting.
void App::NewProject() {
    if (projectBusy_ || (Unsaved() && !Confirmed(Action::NewProject))) return;
    const auto project = std::make_unique<ProjectData>();
    for (int t = 0; t < kNumTracks; ++t)
        for (int i = 0; i < kNumParams; ++i) project->tracks[t].params[i] = DefaultParam(project->tracks[t].engine, t, i);
    std::fill(project->scenes, project->scenes + kNumScenes, EmptyScene());
    StartUnnamed(*project, ProjectState::Status::New);
    SelectTrack(0);
    CloseChoice(Overlay::File);
}

// A page that is there for one choice goes when it is made, if nobody has gone on to another one since.
void App::CloseChoice(Overlay page) {
    const auto relaxed = std::memory_order_relaxed;
    if (Overlay(model_.overlay.load(relaxed)) != page) return;
    model_.overlay.store(uint8_t(Overlay::None), relaxed);
    if (missingOver_ == page) missingOver_ = Overlay::None;  // the page for missing files may still open
    if (page == Overlay::Browser) SyncSoundPage();
}

void App::SelectTrack(int track) {
    model_.track.store(track, std::memory_order_relaxed);
    SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(track), 0, 0.0f});
}

// The open project, or the chosen one of the list if the open one has no file. That also helps with a project whose
// file is damaged. Bundles have no older versions.
const char* App::VersionsName() const {
    const char* name = projectName_[0] ? projectName_ : selectedProjectName_;
    return IsBundleName(name) ? "" : name;
}

void App::ShowVersions() {
    const char* name = VersionsName();
    if (projectBusy_ || name[0] == 0 || !loader_.RequestVersions(name)) return;
    std::memcpy(versionsAsked_, name, sizeof versionsAsked_);
    versions_.reset();
    sampler_.versions = {};
    sampler_.versions.selected = 1;  // the last save
    std::snprintf(sampler_.versions.name, sizeof sampler_.versions.name, "%.39s", name);
    model_.overlay.store(uint8_t(Overlay::Versions), std::memory_order_relaxed);
    PublishSampler();
}

void App::SelectVersion(int direction) {
    VersionState& v = sampler_.versions;
    if (!versions_ || v.count == 0) return;
    v.selected = std::min(v.count - 1, std::max(0, v.selected + direction));
    CompareVersion();
}

void App::OpenVersion() {
    const VersionState& v = sampler_.versions;
    if (!versions_ || projectBusy_ || v.selected >= v.count || v.rows[v.selected].ago == 0) return;
    const ProjectData* project = versions_->saves[v.rows[v.selected].ago - 1].project.get();
    if (!project || (Unsaved() && !Confirmed(Action::OpenVersion))) return;
    StartUnnamed(*project, ProjectState::Status::OpenedCopy);
    CloseChoice(Overlay::Versions);
}

void App::CompareVersion() {
    VersionState& v = sampler_.versions;
    versionsCompared_ = Clock::now();
    const std::string text = WriteProject(CollectProject());
    v.unsaved = text != savedProject_ || projectName_[0] == 0;
    v.count = 0;
    v.rows[v.count++] = {0, false, pattern_.bpm};
    for (int n = 0; n <= kProjectVersions; ++n) {
        const ProjectVersions::Save& save = versions_->saves[n];
        if (save.error == LoadError::CannotOpen) continue;
        v.rows[v.count++] = {uint8_t(n + 1), save.project != nullptr, save.project ? save.project->bpm : 0.0f};
    }
    v.selected = std::min(v.selected, v.count - 1);
    std::memset(v.tracks, 0, sizeof v.tracks);
    std::memset(v.song, 0, sizeof v.song);
    const int ago = v.rows[v.selected].ago;
    const auto now = std::make_unique<ProjectData>();
    if (ago > 0 && versions_->saves[ago - 1].project && ReadProject(text, *now) == LoadError::None)
        DescribeChanges(*versions_->saves[ago - 1].project, *now, v);
    PublishSampler();
}

void App::ServiceVersions() {
    const bool open = Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Versions;
    if (!open) versions_.reset();
    bool compare = open && versions_ && Clock::now() - versionsCompared_ >= kCompareAgain;
    while (std::unique_ptr<ProjectVersions> read = loader_.PopVersions()) {
        if (!open || std::strcmp(read->name, versionsAsked_) != 0) continue;  // the page was left since
        versions_ = std::move(read);
        compare = true;
    }
    if (compare) CompareVersion();
}

void App::ServiceProjects() {
    ProjectState& state = sampler_.project;
    bool changed = false;
    ProjectResult result{};
    while (loader_.PopProject(result)) {
        const std::unique_ptr<ProjectData> project(result.project);
        const bool plays = listen_.next;
        projectBusy_ = listen_.next = false;
        state.stays = false;
        changed = true;
        const bool quiet = quietSave_;
        quietSave_ = false;
        if (quiet) ShowNotice(Notice::None, {});
        if (result.change != ProjectResult::Change::None) {
            HandleNameResult(result);
            continue;
        }
        opening_ = false;
        if (result.recovered) {
            ApplyProject(*project);
            savedProject_.clear();  // it is in no project file
            std::memcpy(projectName_, result.name, sizeof projectName_);
            if (result.name[0]) std::memcpy(selectedProjectName_, result.name, sizeof selectedProjectName_);
            seenProjects_ = 0;
            state.status = ProjectState::Status::Recovered;
            continue;
        }
        if (result.atStart && result.name[0] == 0) {
            state.status = ProjectState::Status::Idle;
            // Nothing was ever saved here, so somebody may be holding this for the first time.
            if (welcome_ && keepSettings_ && !model_.learnShown.load(std::memory_order_relaxed) && !pattern_.playing &&
                Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::None)
                OpenLearn();
            continue;
        }
        if (result.atStart && result.error != LoadError::None) {
            // The list says why nothing was opened, and stands on the project, whose older versions may be good.
            state.status = ProjectState::Status::Error;
            std::snprintf(state.message, sizeof state.message, "%.30s: %s", result.name, LoadErrorText(result.error));
            std::memcpy(selectedProjectName_, result.name, sizeof selectedProjectName_);
            seenProjects_ = 0;
            if (Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::None)
                model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed);
            continue;
        }
        if (result.error != LoadError::None) {
            listen_.down = listen_.closes = false;
            state.status = ProjectState::Status::Error;
            std::snprintf(state.message, sizeof state.message, "%s", LoadErrorText(result.error));
            if (quiet) model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed);  // says why
            continue;
        }
        if (result.bundled) {
            state.status = ProjectState::Status::Bundled;
            continue;
        }
        if (result.saved) {
            savedProject_ = savingProject_;
            projectFromNewer_ = false;  // that went into a file of its own
            learn_.ownFile = learn_.kept != nullptr;
            if (quiet) ShowNotice(Notice::Saved, std::chrono::milliseconds(2500));
        } else {
            ApplyProject(*project);
            savedProject_ = WriteProject(CollectProject());
            listen_.plays = plays;
            learn_.ownFile = false;
        }
        state.status = result.saved        ? ProjectState::Status::Saved
                       : projectFromNewer_ ? ProjectState::Status::LoadedPart
                                           : ProjectState::Status::Loaded;
        std::memcpy(projectName_, result.name, sizeof projectName_);
        // Who has turned on while it was read stays there.
        if (result.saved || result.atStart) std::memcpy(selectedProjectName_, result.name, sizeof selectedProjectName_);
        else if (!HighlightedIsOpen()) ListenSoon();
        seenProjects_ = 0;  // find the new selection in the list
    }
    const FileList& list = loader_.Projects();
    if (list.revision != seenProjects_) {
        seenProjects_ = list.revision;
        int found = std::min(selectedProject_, std::max(0, list.count - 1));
        for (int i = 0; i < list.count; ++i)
            if (std::strcmp(list.files[i].name, selectedProjectName_) == 0) found = i;
        selectedProject_ = found;
        if (list.count > 0)
            std::memcpy(selectedProjectName_, list.files[found].name, sizeof selectedProjectName_);
        else
            selectedProjectName_[0] = 0;
        changed = true;
    }
    if (changed) PublishSampler();
}

template <size_t Size>
static void ShowProjectName(char (&to)[Size], const char* name) {
    const int length = int(std::strlen(name));
    if (IsBundleName(name))
        std::snprintf(to, Size, "BUNDLE " MONAD_BULLET " %.*s", std::min(length - 1, int(Size) - 12), name);
    else
        std::snprintf(to, Size, "%.*s", int(Size) - 1, name);
}

void App::PublishProject() {
    ProjectState& p = sampler_.project;
    const FileList& list = loader_.Projects();
    ShowProjectName(p.name, projectName_);
    ShowPath(p.folder, loader_.ProjectFolder());
    p.hasVersions = VersionsName()[0] != 0;
    p.listRead = list.revision != 0;
    p.count = list.count;
    p.selected = std::min(selectedProject_, std::max(0, list.count - 1));
    const int top = std::max(0, std::min(p.selected - kBrowserRows / 2, list.count - kBrowserRows));
    p.rowCount = std::min(kBrowserRows, list.count - top);
    p.selectedRow = p.selected - top;
    for (int i = 0; i < p.rowCount; ++i) {
        p.rows[i] = {};
        ShowProjectName(p.rows[i].name, list.files[top + i].name);
        p.rows[i].bytes = list.files[top + i].bytes;
    }
    for (int t = 0; t < kNumTracks; ++t) {
        ProjectState::Track& track = p.tracks[t];
        track = {};
        track.engine = EngineId(model_.engine[t].load(std::memory_order_relaxed));
        if (track.engine == EngineId::MsfaDx7 && sources_[t].hasPatch && sources_[t].patch.engine == track.engine) {
            char voice[11];
            Dx7PatchName(sources_[t].patch, voice);
            std::snprintf(track.file, sizeof track.file, "%s", voice);
        } else if (sources_[t].file[0]) {
            std::snprintf(track.file, sizeof track.file, "%.31s", FileNameOf(sources_[t].file));
            track.load = loads_[t].wanted || loadingTrack_ == t ? ProjectState::Load::Waiting
                         : trackFile_[t] && sources_[t].changed ? ProjectState::Load::Changed
                         : trackFile_[t]                        ? ProjectState::Load::Done
                                                                : ProjectState::Load::Missing;
        }
    }
}

void App::RequestEngineSwap(int track, EngineId engine) {
    core_.DrainRetired();
    if (core_.SwapInFlight(track)) {
        pendingEngine_[track] = int(engine);
        return;
    }
    if (!StartEngineSwap(track, engine)) pendingEngine_[track] = int(engine);
}

void App::ReadStepKnobs(int track, int step) {
    for (int i = 0; i < 3; ++i) seqEnc_[track][i] = SeqEncoderValue(i, pattern_, track, step);
}

// Its page is shown too, so that what the knobs change is always in sight.
void App::SelectStep(int track, int step) {
    const auto relaxed = std::memory_order_relaxed;
    step = std::max(0, std::min(SelectableSteps(pattern_.tracks[track]) - 1, step));
    model_.selectedStep[track].store(step, relaxed);
    model_.pickedNote.store(-1, relaxed);
    ReadStepKnobs(track, step);
    const int page = step / kPageSteps;
    if (page == model_.seqPage.load(relaxed)) return;
    model_.seqPage.store(page, relaxed);
    if (pattern_.playing) model_.follow.store(false, relaxed);  // it would turn the page back at once
}

bool App::AfterEnd(int track, int step) {
    if (step < SelectableSteps(pattern_.tracks[track])) return false;
    ShowNotice(Notice::AfterEnd, std::chrono::milliseconds(2500));
    return true;
}

void App::ToggleStep(int track, int step) {
    SeqStep& st = pattern_.tracks[track].steps[step];
    if (!st.active) GiveNote(st, EngineId(model_.engine[track].load(std::memory_order_relaxed)), NewNote(track));
    st.active = !st.active;
    SelectStep(track, step);
    PublishPattern();
}

// A note says nothing about drums, and a drum nothing about notes. So one from before the engine changed may not count.
int App::NewNote(int track) const {
    const uint16_t note = model_.newNote[track].load(std::memory_order_relaxed);
    if (note == kNoNewNote) return -1;
    const bool drums = IsKit(EngineId(model_.engine[track].load(std::memory_order_relaxed)));
    return ((note & kOnDrums) != 0) == drums ? note & 127 : -1;
}

void App::SetNewNote(int track, int note) {
    const bool drums = IsKit(EngineId(model_.engine[track].load(std::memory_order_relaxed)));
    model_.newNote[track].store(uint16_t((note & 127) | (drums ? kOnDrums : 0)), std::memory_order_relaxed);
    euclidTrack_ = -1;  // the steps that EUCLID has made keep the note from before
}

// See seq::ChoosesDrum.
bool App::ChoosesDrum(int track) const {
    const auto relaxed = std::memory_order_relaxed;
    return PadMode(model_.padMode.load(relaxed)) == PadMode::Step && IsKit(EngineId(model_.engine[track].load(relaxed)));
}

// While nothing plays, one hears the step one comes to, as it is in the pattern.
void App::TurnToStep(int track, int direction) {
    const int steps = SelectableSteps(pattern_.tracks[track]);
    SelectStep(track, (model_.selectedStep[track].load(std::memory_order_relaxed) + direction + steps) % steps);
    EndDrum();
    const SeqStep& step = SelectedStep(track);
    if (pattern_.playing || !step.active) return;
    // The locks go first. They last until the next note that is played by hand.
    SendToAudio({AudioEvent::Type::HearStep, uint8_t(track), 0, 0.0f});
    for (const StepLock& lock : step.locks)
        if (lock.slot >= 0) SendToAudio({AudioEvent::Type::HearLock, uint8_t(track), uint8_t(lock.slot), lock.Value01()});
    int gate = 0;  // the longest one: they are let go together
    drum_ = {true, uint8_t(track), uint8_t(NoteCount(step)), {}, {}};
    // In their order, so an engine with one voice plays the last one, as in the pattern.
    for (int i = 0; i < drum_.count; ++i) {
        const StepNote& note = NoteAt(step, i);
        drum_.notes[i] = note.note;
        gate = std::max(gate, int(note.gate));
        SendToAudio({AudioEvent::Type::NoteOn, drum_.track, note.note, float(note.velocity) / 127.0f});
    }
    const float ms = float(gate) / float(kGateUnits) * 15000.0f / std::max(kSeqMinBpm, pattern_.bpm);
    drum_.off = Clock::now() + std::chrono::milliseconds(int(std::min(1000.0f, std::max(60.0f, ms))));
}

void App::EndDrum() {
    for (int i = 0; drum_.on && i < drum_.count; ++i)
        SendToAudio({AudioEvent::Type::NoteOff, drum_.track, drum_.notes[i], 0.0f});
    drum_.on = false;
}

// After EUCLID or VARIATION. Steps that were there keep their notes.
void App::NewStepsTakeNote(int track, const SeqTrackPattern& before) {
    const EngineId engine = EngineId(model_.engine[track].load(std::memory_order_relaxed));
    const int note = NewNote(track);
    for (int i = 0; i < kSeqSteps; ++i) {
        SeqStep& st = pattern_.tracks[track].steps[i];
        const SeqStep& old = before.steps[i];
        if (st.active && !old.active) {
            GiveNote(st, engine, note);
        } else {
            for (int n = 0; n < kStepNotes; ++n) NoteAt(st, n).note = NoteAt(old, n).note;
            st.extra = old.extra;
        }
    }
}

SeqStep& App::SelectedStep(int track) {
    return pattern_.tracks[track].steps[model_.selectedStep[track].load(std::memory_order_relaxed) & (kSeqSteps - 1)];
}

PadMode App::PadModeNow() const {
    // The pads of the Automation page are steps, whatever they were before.
    if (Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Automation) return PadMode::Step;
    const PadMode mode = PadMode(model_.padMode.load(std::memory_order_relaxed));
    // An engine is heard on the pads, also while they are steps.
    const bool notes = PadsChoose() || Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Engines;
    return mode == PadMode::Step && notes ? PadMode(model_.noteMode.load(std::memory_order_relaxed)) : mode;
}

// An empty step is added at once, so that it is heard in time. Whether an existing one is removed is only known when
// the pad is let go.
void App::StepPadDown(int pad) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed), step = model_.seqPage.load(relaxed) * kPageSteps + pad;
    if (AfterEnd(track, step)) return;
    const bool existed = pattern_.tracks[track].steps[step].active;
    stepPads_[pad] = {true, existed, false, uint8_t(track), uint8_t(step), pattern_.source[track], Clock::now()};
    stepOwner_ = pad;
    model_.padsHeld.store(uint16_t(model_.padsHeld.load(relaxed) | 1u << pad), relaxed);
    if (existed)
        SelectStep(track, step);
    else
        ToggleStep(track, step);
}

void App::StepPadUp(int pad) {
    StepPad& p = stepPads_[pad];
    if (!p.on) return;
    p.on = false;
    SeqStep& st = pattern_.tracks[p.track].steps[p.step];
    if (p.remove && !p.opened && st.active && Clock::now() - p.since < kStepHold) {
        st.active = false;
        PublishPattern();
    }
    if (pad != stepOwner_) return;
    stepOwner_ = -1;
    for (int i = 0; i < 16; ++i)
        if (stepPads_[i].on && (stepOwner_ < 0 || stepPads_[i].since > stepPads_[stepOwner_].since)) stepOwner_ = i;
    if (stepOwner_ < 0) {
        EndStepHold();
        return;
    }
    SelectStep(stepPads_[stepOwner_].track, stepPads_[stepOwner_].step);
}

// The pad has been down for a while, or a knob is touched: from now on the knobs are about this step. In SOUND and
// MIX / FX the page stays, because its knobs can be locked.
void App::OpenHeldStep() {
    const auto relaxed = std::memory_order_relaxed;
    if (stepOwner_ < 0) return;
    stepPads_[stepOwner_].opened = true;
    if (model_.stepHeld.load(relaxed)) return;
    model_.stepHeld.store(true, relaxed);
    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    // STEP is held to reach a step from another view: the knobs of that view are what can be locked.
    if (PageHeld(Button::StepMode) && pageHold_.view != int(View::Seq) && overlay == Overlay::None &&
        model_.view.load(relaxed) == int(View::Seq)) {
        stepView_ = pageHold_.view;
        model_.view.store(stepView_, relaxed);
        return;
    }
    if (overlay == Overlay::Automation) return;
    if (overlay == Overlay::Step || (overlay == Overlay::None && model_.view.load(relaxed) != int(View::Seq))) return;
    stepBefore_ = overlay == Overlay::None && model_.eventsMode.load(relaxed) ? Overlay::Step : overlay;
    stepPageOpened_ = true;
    model_.overlay.store(uint8_t(Overlay::Step), relaxed);
}

void App::EndStepHold() {
    const auto relaxed = std::memory_order_relaxed;
    for (StepPad& p : stepPads_) p.on = false;
    stepOwner_ = -1;
    if (model_.stepHeld.load(relaxed)) model_.stepFull.store(false, relaxed);
    model_.stepHeld.store(false, relaxed);
    model_.pickedNote.store(-1, relaxed);
    if (stepPageOpened_ && Overlay(model_.overlay.load(relaxed)) == Overlay::Step)
        model_.overlay.store(uint8_t(stepBefore_), relaxed);
    stepPageOpened_ = false;
    if (stepView_ >= 0 && stepView_ == model_.view.load(relaxed) && PageHeld(Button::StepMode))
        model_.view.store(int(View::Seq), relaxed);  // for the next step
    stepView_ = -1;
}

void App::ServiceStepHold() {
    if (stepOwner_ < 0) return;
    const auto relaxed = std::memory_order_relaxed;
    const StepPad& p = stepPads_[stepOwner_];
    // Another track, pattern or project, or a step that does not exist any more.
    if (model_.track.load(relaxed) != p.track || pattern_.source[p.track] != p.source ||
        model_.selectedStep[p.track].load(relaxed) != p.step)
        EndStepHold();
    else if (!p.opened && Clock::now() - p.since >= kStepHold)
        OpenHeldStep();
}

// Knobs lock to the selected step until it is turned off, or the view changes. A held step pad does it in every view.
void App::SetEventsMode(bool on) {
    const auto relaxed = std::memory_order_relaxed;
    if (on) SetRec(false);
    model_.eventsMode.store(on, relaxed);
    model_.stepFull.store(false, relaxed);
    for (EventPad& p : eventPads_) p.on = false;
    if (eventOwner_ >= 0) model_.pickedNote.store(-1, relaxed);
    eventOwner_ = -1;
    const bool shown = Overlay(model_.overlay.load(relaxed)) == Overlay::Step;
    if (model_.stepHeld.load(relaxed) && (on || shown)) {  // it is decided now what remains when the pad is let go
        stepPageOpened_ = true;
        stepBefore_ = on ? Overlay::Step : Overlay::None;
    } else if (!on && shown) {
        model_.overlay.store(uint8_t(Overlay::None), relaxed);
    }
    if (on) model_.overlay.store(uint8_t(Overlay::Step), relaxed);
}

// The selected step moves along, to the same place on the other page.
void App::TurnPage(int direction) {
    const auto relaxed = std::memory_order_relaxed;
    if (model_.stepHeld.load(relaxed)) return;
    const int track = model_.track.load(relaxed);
    const int page = model_.seqPage.load(relaxed) + direction;
    if (page < 0 || page >= PageCount(pattern_.tracks[track])) return;
    model_.follow.store(false, relaxed);
    SelectStep(track, page * kPageSteps + model_.selectedStep[track].load(relaxed) % kPageSteps);
}

// FOLLOW turns the page with the playhead. Without it, the page stays unless the track or its length change.
void App::ServicePage() {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    const SeqTrackPattern& trk = pattern_.tracks[track];
    int page = std::min(model_.seqPage.load(relaxed), PageCount(trk) - 1);
    // A held step of the Automation page stays in sight.
    const bool held = stepOwner_ >= 0 && Overlay(model_.overlay.load(relaxed)) == Overlay::Automation;
    const bool following = model_.follow.load(relaxed) && pattern_.playing && !held;
    if (following)
        page = int(core_.SeqStep() % uint32_t(std::max(1, std::min(kSeqSteps, int(trk.length))))) / kPageSteps;
    model_.seqPage.store(page, relaxed);
    const int selected = model_.selectedStep[track].load(relaxed);
    int step = std::min(selected, SelectableSteps(trk) - 1);
    // Another track shows the same page, and its selected step comes to it.
    if (track != pageTrack_ && !following) step = std::min(page * kPageSteps + step % kPageSteps, SelectableSteps(trk) - 1);
    if (track != pageTrack_) PublishBank();  // UNDO is about this track
    pageTrack_ = track;
    if (step == selected) return;
    model_.selectedStep[track].store(step, relaxed);
    model_.pickedNote.store(-1, relaxed);
    ReadStepKnobs(track, step);
}

void App::InputLoop() {
    InputEvent event;
    while (running_) {
        const bool any = mk3_.ReadInput(event, strumCount_ > 0 || audition_.slices > 0 ? 1 : 20);
        eventAt_ = Clock::now();
        if (any) {
            useLog_.Input(event);
            if (!HandleLearn(event)) Pretend(event);
        }
        Service();
    }
}

// Everything that waits for something else than the controller.
void App::Service() {
    ServiceStrum();
    ServicePerform();
    ServiceThrowLane();
    ServiceRecording();
    ServicePatternQueue();
    ServiceBrain();
    ServiceAutomation();  // after the queue, because the step belongs to the pattern that starts with it
    KeepHistory(nullptr);
    ServicePage();
    ServiceStepHold();
    ServiceHold();
    ServicePageHold();
    ServiceClearKey();
    if (drum_.on && Clock::now() >= drum_.off) EndDrum();
    ServiceEngineSwaps();
    ServiceLoader();
    ServiceSampling();
    ServiceProjects();
    ServiceListening();
    ServiceVersions();
    ServiceSounds();
    KeepSounds(nullptr);  // a file that has arrived
    ServiceFiles();
    ServiceRecovery();
    ServiceSettings();
    ServiceNotice();
    ServiceLearn();
    ServiceUseLog();
}

// Not std::min and std::max: MSVC 14.52 compiled them here into a read from address 1.0f.
static float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

// Turns a knob for a value that has steps. It remembers movements smaller than one of them, unless the value is now
// another one, because of another step, track, length or project.
float TurnStepped(float& knob, float value, int steps, float change) {
    const auto at = [steps](float v) { return int(v * float(steps) + 0.5f); };
    if (at(knob) != at(value)) knob = value;
    return knob = Clamp01(knob + change);
}

// A knob that goes through a short list. The MK3 reports even the smallest movement, so they are added up, and what comes
// back is how many entries to go: one at a time, whatever the speed.
int App::TurnInList(int slot, float change) {
    const int knob = int(model_.overlay.load(std::memory_order_relaxed)) * kNumEncoders + slot;
    if (knob != listKnob_ || (listTurn_ < 0.0f) != (change < 0.0f)) listTurn_ = 0.0f;  // back answers at once
    listKnob_ = knob;
    listTurn_ += change;
    if (std::fabs(listTurn_) < kListStep) return 0;
    listTurn_ = std::fmod(listTurn_, kListStep);
    return change > 0.0f ? 1 : -1;
}

// The next drum for new steps, heard once. The pads stay steps.
void App::TurnDrum(int track, float turn) {
    const auto relaxed = std::memory_order_relaxed;
    const EngineId engine = EngineId(model_.engine[track].load(relaxed));
    const int octave = model_.octave.load(relaxed), from = NoteForNewStep(engine, NewNote(track), SelectedStep(track).note);
    const int now = std::max(0, DrumPadOf(engine, octave, from, NewNote(track) >= 0));
    const int pad = int(TurnStepped(noteKnobs_[0], float(now) / 15.0f, 15, turn) * 15.0f + 0.5f);
    if (pad == now) return;
    uint8_t notes[4] = {};
    PadNotes(PadMode::Pad, pad, octave, brain_, notes, engine);
    SetNewNote(track, notes[0]);
    EndDrum();
    drum_ = {true, uint8_t(track), 1, {notes[0]}, Clock::now() + std::chrono::milliseconds(200)};
    SendToAudio({AudioEvent::Type::NoteOn, drum_.track, notes[0], 0.8f});
}

void App::TurnSnapshotKnob(int slot, float change) {
    if (slot == 0) {
        const int track = model_.track.load(std::memory_order_relaxed);
        const float knob = TurnStepped(snapshotKnobs_[0], float(track) / float(kNumTracks - 1), kNumTracks - 1, change);
        const int next = int(knob * float(kNumTracks - 1) + 0.5f);
        if (next == track) return;
        model_.track.store(next, std::memory_order_relaxed);
        SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(next), 0, 0.0f});
    } else if (slot == 4) {
        snapshotKnobs_[1] += change;
        const int steps = int(snapshotKnobs_[1] / kBrowserStep);
        snapshotKnobs_[1] -= float(steps) * kBrowserStep;
        if (steps != 0) ScrollSnapshot(steps);
    }
}

void App::TurnArpKnob(int slot, float change) {
    if (change == 0.0f || slot < 0 || slot >= kNumEncoders) return;
    NoteRepeatState& r = pattern_.repeat;
    const auto turned = [&](int value, int steps) {
        return int(TurnStepped(arpKnobs_[slot], float(value) / float(steps), steps, change) * float(steps) + 0.5f);
    };
    switch (slot) {
        case arp::kOrder: r.arp.order = ArpOrder(turned(int(r.arp.order), int(ArpOrder::Count) - 1)); break;
        case arp::kOctaves: r.arp.octaves = uint8_t(1 + turned(r.arp.octaves - 1, kMaxArpOctaves - 1)); break;
        case arp::kHold:
            r.arp.hold = change > 0.0f;
            if (!r.arp.hold) CollectRepeatNotes();
            break;
        case arp::kRate:
            r.rate = RepeatRate(turned(int(r.rate), int(RepeatRate::Count) - 1));
            model_.repeatRate.store(uint8_t(r.rate), std::memory_order_relaxed);
            break;
        case arp::kGate:
            r.gate = std::min(0.95f, std::max(0.1f, r.gate + change));
            model_.repeatGate.store(r.gate, std::memory_order_relaxed);
            break;
        case arp::kStrumTime: r.arp.strumMs = uint8_t(turned(r.arp.strumMs, kMaxStrumMs)); break;
        case arp::kStrumOrder: r.arp.strumDown = change > 0.0f; break;
        default: return;
    }
    PublishArp();
}

// The knobs of the Song page. They change the chosen scene, which is often not the one that plays.
void App::TurnSceneKnob(int slot, float change) {
    const auto relaxed = std::memory_order_relaxed;
    if (slot < 0 || slot > kSceneMove || change == 0.0f) return;
    const int track = model_.track.load(relaxed);
    const int index = bank_.editScene & 7;
    SceneSlot& scene = scenes_[index];
    const bool live = index == (bank_.activeScene & 7);  // then it must also be heard
    const float before = SceneEncoderValue(slot, bank_, track);
    static constexpr int kSteps[kNumEncoders] = {
        kNumScenes - 1, kMaxSceneBars - 1, 1, int(QuantizeMode::Count) - 1, kNumTracks - 1, kPatternSlots - 1, 1, kNumScenes - 1};
    const int steps = kSteps[slot];
    const auto at = [steps](float v) { return int(v * float(steps) + 0.5f); };
    // A switch follows the direction at once. Halfway round the knob would be a long way.
    const int value = steps == 1 ? int(change > 0.0f) : at(TurnStepped(sceneKnobs_[slot], before, steps, change));
    if (value == at(before)) return;
    switch (slot) {
        case kSceneSelect:
            SelectScene(value);
            return;
        case kSceneBars:
            scene.bars = uint8_t(value + 1);
            break;
        case kSceneInSong:
            scene.inChain = value != 0;
            break;
        case kSceneQuantize:
            bank_.quantize = QuantizeMode(value);
            break;
        case kSceneTrack:
            model_.track.store(value, relaxed);
            SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(value), 0, 0.0f});
            break;
        case kScenePattern:
            scene.patternIdx[track] = uint8_t(value);
            if (live) RequestPatternSlot(track, value);
            break;
        case kSceneMuted: {
            const uint8_t bit = uint8_t(1u << track);
            scene.mutedMask = uint8_t(value ? scene.mutedMask | bit : scene.mutedMask & ~bit);
            if (live) {
                const uint8_t muted = model_.muted.load(relaxed);
                model_.muted.store(uint8_t(value ? muted | bit : muted & ~bit), relaxed);
                SyncTrackMutes();
            }
            break;
        }
        case kSceneMove:
            MoveScene(index, value);
            return;
    }
    ScenesChanged();
}

void App::SetKnob(int track, int slot, float value) {
    KnobOf(model_, track, slot).store(value, std::memory_order_relaxed);
    if (slot < kNumParams)
        SendToAudio({AudioEvent::Type::Param, uint8_t(track), uint8_t(slot), value});
    else
        SendToAudio({slot == kLockLevel ? AudioEvent::Type::TrackLevel
                     : slot == kLockPan ? AudioEvent::Type::TrackPan
                                        : AudioEvent::Type::TrackSendB,
                     uint8_t(track), 0, value});
}

int App::SoundKnob(int encoder) const {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    return SoundSlot(View(model_.view.load(relaxed)), EngineId(model_.engine[track].load(relaxed)),
                     model_.soundPage.load(relaxed), encoder);
}

void App::TurnTrackKnob(int slot, int encoder, float change) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    if (eraseHeld_ && !LocksKnobs()) {
        EraseAutomation(track, slot);
        return;
    }
    if (LocksKnobs()) {
        SeqStep& st = SelectedStep(track);
        if (eraseHeld_) {  // here it is about this step only
            recording_[slot].on = false;
            if (!ClearLock(st, slot)) return;
            model_.stepFull.store(false, relaxed);
            PublishPattern();
            return;
        }
        const StepLock* lock = FindLock(st, slot);
        const float value = Clamp01((lock ? lock->Value01() : Knob(track, slot)) + change);
        model_.stepFull.store(!SetLock(st, slot, value), relaxed);
        PublishPattern();
        return;
    }

    const float value = Clamp01(Knob(track, slot) + change);
    SetKnob(track, slot, value);

    if (!model_.automation.load(relaxed) || !pattern_.playing || CountingIn()) return;
    ServiceAutomation();  // steps that have already passed keep the value from before this turn
    if (track != recordingTrack_) StopAutomation();
    recordingTrack_ = track;
    recordedStep_ = core_.SeqStep();
    recording_[slot] = {true, encoder, value, Clock::now()};
    SeqTrackPattern& trk = pattern_.tracks[track];
    const uint32_t length = uint32_t(std::max(1, std::min(kSeqSteps, int(trk.length))));
    model_.stepFull.store(!SetLock(trk.steps[recordedStep_ % length], slot, value), relaxed);
    PublishPattern();
}

// While a step pad is held, the 4D encoder goes through its notes from low to high. Before the lowest are all of them.
void App::PickNote(int direction) {
    const auto relaxed = std::memory_order_relaxed;
    const SeqStep& st = SelectedStep(model_.track.load(relaxed));
    const int count = st.active ? NoteCount(st) : 1;
    if (count == 1) return;
    int order[kStepNotes];
    for (int i = 0; i < count; ++i) order[i] = i;
    std::sort(order, order + count, [&st](int a, int b) { return NoteAt(st, a).note < NoteAt(st, b).note; });
    int at = -1;
    for (int i = 0; i < count; ++i)
        if (order[i] == model_.pickedNote.load(relaxed)) at = i;
    at = std::max(-1, std::min(count - 1, at + direction));
    model_.pickedNote.store(int8_t(at < 0 ? -1 : order[at]), relaxed);
}

void App::TurnStepKnob(int slot, float change) {
    if (eraseHeld_) return;
    const auto relaxed = std::memory_order_relaxed;
    for (EventPad& p : eventPads_) p.remove = false;  // it was held for this
    const int track = model_.track.load(relaxed), picked = model_.pickedNote.load(relaxed);
    SeqStep& st = SelectedStep(track);
    // As the page shows it
    const ShownNote shown = Shown(st, picked);
    const int note = st.active ? shown.note
                               : NoteForNewStep(EngineId(model_.engine[track].load(relaxed)), NewNote(track), st.note);
    constexpr int kOffsetStep = 4;  // of TIMING. Finer than this, ON GRID would be hard to find
    static constexpr int kPositions[8] = {127, 127, kGatePositions - 1, 100, kNumConditions - 1, kMaxRatchet - 1,
                                         int(StepTrick::Count) - 1, 2 * kMaxOffset / kOffsetStep};
    const int now[8] = {note & 127, shown.velocity, GatePosition(shown.gate), st.prob, ConditionOf(st), st.ratchet - 1,
                        int(st.trick), (int(shown.offset) + kMaxOffset + kOffsetStep / 2) / kOffsetStep};
    const float steps = float(kPositions[slot]);
    const float knob = TurnStepped(stepKnobs_[slot], float(now[slot]) / steps, kPositions[slot], change);
    const int next = int(knob * steps + 0.5f);
    if (next == now[slot]) return;
    if (slot == 7 && !st.active) return;  // there is no note yet
    const bool one = IsPicked(st, picked);
    SeqStep alone;  // the picked note as a step of its own, so that the others stay
    if (one) static_cast<StepNote&>(alone) = NoteAt(st, picked);
    SeqStep& changed = one ? alone : st;
    switch (slot) {
        case 0:
            if (!st.active) {
                SetNote(st, next);
                SetNewNote(track, next);  // chosen for the step that a push now adds
            } else if (one) {  // over the other notes of the step, which cannot have the same one twice
                const auto taken = [&](int n) {
                    for (int i = 0; i < NoteCount(st); ++i)
                        if (i != picked && NoteAt(st, i).note == n) return true;
                    return false;
                };
                int to = next;
                while (to >= 0 && to <= 127 && taken(to)) to += next > note ? 1 : -1;
                if (to >= 0 && to <= 127) alone.note = uint8_t(to);
            } else {
                TransposeNotes(st, next - note);
            }
            break;
        case 1: ChangeVelocity(changed, std::max(1, next) - int(shown.velocity)); break;
        case 2:
            ChangeGate(changed, next - GatePosition(shown.gate));
            if (!st.active) ShowNotice(Notice::NoNote, kArrowsNotice);
            break;
        case 3: st.prob = uint8_t(next); break;
        case 4: SetCondition(st, next); break;
        case 5: st.ratchet = uint8_t(next + 1); break;
        case 6: st.trick = StepTrick(next); break;
        default: ChangeOffset(changed, next * kOffsetStep - kMaxOffset - int(shown.offset)); break;
    }
    if (one) NoteAt(st, picked) = alone;
    PublishPattern();
}

// With EVENTS on, the pads are the notes of the selected step: a dark one adds its note or chord, and a short hit on a
// lit one takes it out, as with step pads.
void App::EventPadDown(int pad, int track, const uint8_t notes[4], int count) {
    const auto relaxed = std::memory_order_relaxed;
    SeqStep& st = SelectedStep(track);
    const auto find = [&st](int note) {
        for (int i = 0; st.active && i < NoteCount(st); ++i)
            if (NoteAt(st, i).note == note) return i;
        return -1;
    };
    EventPad p;
    p.on = p.remove = true;
    p.track = uint8_t(track), p.step = uint8_t(model_.selectedStep[track].load(relaxed)), p.source = pattern_.source[track];
    p.count = uint8_t(count);
    p.since = Clock::now();
    std::copy(notes, notes + 4, p.notes);
    bool full = false;
    for (int i = 0; i < count; ++i) {
        if (find(notes[i]) >= 0) continue;
        p.remove = false;
        if (!st.active) {
            SetNote(st, notes[i]);
            st.active = true;
            continue;
        }
        StepNote added = NoteAt(st, 0);  // as loud, as long and as late as what it comes to
        added.note = notes[i];
        if (!AddNote(st, added)) full = true;
    }
    eventPads_[pad] = p;
    eventOwner_ = pad;
    model_.stepFull.store(full, relaxed);
    model_.pickedNote.store(int8_t(count == 1 ? find(notes[0]) : -1), relaxed);
    if (!p.remove) PublishPattern();
}

void App::EventPadUp(int pad) {
    const auto relaxed = std::memory_order_relaxed;
    EventPad& p = eventPads_[pad];
    if (!p.on) return;
    p.on = false;
    if (pad == eventOwner_) {
        eventOwner_ = -1;
        model_.pickedNote.store(-1, relaxed);
    }
    const bool same = model_.track.load(relaxed) == p.track && pattern_.source[p.track] == p.source &&
                      model_.selectedStep[p.track].load(relaxed) == p.step;
    if (!p.remove || !same || !PadsChoose() || Clock::now() - p.since >= kStepHold) return;
    SeqStep& st = pattern_.tracks[p.track].steps[p.step];
    if (!st.active) return;
    for (int i = 0; i < p.count; ++i) {
        if (st.extra == 0 && st.note == p.notes[i]) {
            st.active = false;  // that was the last one
            break;
        }
        RemoveNote(st, p.notes[i]);
    }
    model_.pickedNote.store(-1, relaxed);  // the notes have moved up
    model_.stepFull.store(false, relaxed);
    PublishPattern();
}

void App::EraseAutomation(int track, int slot) {
    recording_[slot].on = false;
    bool changed = false;
    for (SeqStep& step : pattern_.tracks[track].steps) changed |= ClearLock(step, slot);
    if (!changed) return;
    model_.stepFull.store(false, std::memory_order_relaxed);
    PublishPattern();
}

void App::StopAutomation() {
    for (KnobRecording& knob : recording_) knob.on = false;
}

// Writes the knobs in use into every step that has started since the last call. A knob counts as in use
// from its first movement until it is let go, so holding it still replaces what was recorded before.
void App::ServiceAutomation() {
    const auto relaxed = std::memory_order_relaxed;
    if (!model_.automation.load(relaxed) || !pattern_.playing) {
        StopAutomation();
        return;
    }
    const uint32_t now = core_.SeqStep();
    if (now == recordedStep_) return;
    SeqTrackPattern& trk = pattern_.tracks[recordingTrack_];
    const uint32_t length = uint32_t(std::max(1, std::min(kSeqSteps, int(trk.length))));
    // Going back means the sequencer has started again.
    const uint32_t passed = now > recordedStep_ ? std::min(now - recordedStep_, length) : 1u;
    recordedStep_ = now;
    bool changed = false, full = false;
    for (int slot = 0; slot < kNumLockSlots; ++slot) {
        KnobRecording& knob = recording_[slot];
        if (!knob.on) continue;
        if (model_.touched.load(relaxed) != knob.encoder && Clock::now() - knob.lastTurn > kKnobReleased) {
            knob.on = false;
            continue;
        }
        for (uint32_t i = 0; i < passed; ++i) full |= !SetLock(trk.steps[(now - i) % length], slot, knob.value);
        changed = true;
    }
    if (!changed) return;
    model_.stepFull.store(full, relaxed);
    PublishPattern();
}

// A knob that was turned by hand, or got a new engine's default, has a new rest position. Looking for the
// difference here means that nothing else that moves knobs has to know about macros.
void App::UpdateRests(Macro (&macros)[kNumMacros]) const {
    for (Macro& macro : macros)
        for (int i = 0; i < macro.count; ++i) {
            MacroTarget& t = macro.targets[i];
            const float knob = Knob(t.track, t.slot);
            if (knob != macroPut_[t.track][t.slot]) t.rest = knob - MacroOffset(macros, t.track, t.slot);
        }
}

// To be called before anything about the macros changes.
void App::HoldMacros() {
    UpdateRests(macros_.macros);
    for (const Macro& macro : macros_.macros)
        for (int i = 0; i < macro.count; ++i) {
            const MacroTarget& t = macro.targets[i];
            macroPut_[t.track][t.slot] = Knob(t.track, t.slot);
        }
}

void App::MoveTargets(const Macro& macro) {
    for (int i = 0; i < macro.count; ++i) {
        const MacroTarget& t = macro.targets[i];
        const float value = Clamp01(t.rest + MacroOffset(macros_.macros, t.track, t.slot));
        macroPut_[t.track][t.slot] = value;
        SetKnob(t.track, t.slot, value);
    }
}

// slot: a ParamSlot or LockSlot of the selected track, or -1 for a knob that belongs to no track. The knob stays
// where it is, also if the macro is up already.
void App::AssignMacro(int slot) {
    using Note = MacroState::Note;
    const int track = model_.track.load(std::memory_order_relaxed);
    Macro& macro = macros_.macros[macros_.selected];
    HoldMacros();
    if (slot < 0) {
        macros_.note = Note::NoTrackKnob;
    } else if (FindTarget(macro, track, slot) >= 0) {
        macros_.note = Note::Added;
    } else if (AddTarget(macro, {uint8_t(track), uint8_t(slot), kNewMacroDepth, 0.0f})) {
        macros_.note = Note::Added;
        macroPut_[track][slot] = -1.0f;  // no knob is ever there, so the rest is worked out anew
    } else {
        macros_.note = Note::Full;
    }
    PublishMacros();
}

void App::RemoveMacroTarget(Macro& macro, int index) {
    const MacroTarget target = macro.targets[index];
    RemoveTarget(macro, index);
    macroPut_[target.track][target.slot] = -1.0f;  // the same for another macro that moves this knob
    HoldMacros();
}

// Knobs 1-4 are the macros, 5-8 the depths of the selected one. ERASE + a knob removes instead.
void App::TurnMacroKnob(int slot, float change) {
    HoldMacros();
    if (slot < kNumMacros) macros_.selected = uint8_t(slot);
    Macro& macro = macros_.macros[macros_.selected];
    const int target = slot - kNumMacros;
    if (eraseHeld_) {
        if (target >= 0 && target < macro.count) RemoveMacroTarget(macro, target);
        if (target < 0) {
            while (macro.count > 0) RemoveMacroTarget(macro, macro.count - 1);
            macro.value = 0.0f;
        }
    } else if (target < 0) {
        macro.value = Clamp01(macro.value + change);
        MoveTargets(macro);
    } else if (target < macro.count) {
        float& depth = macro.targets[target].depth;
        depth = Clamp01(0.5f + 0.5f * depth + change) * 2.0f - 1.0f;
        MoveTargets(macro);
    }
    PublishMacros();
}

void App::HandleMacroButton() {
    const auto relaxed = std::memory_order_relaxed;
    if (shiftHeld_) {
        if (macros_.assigning) macros_.selected = uint8_t((macros_.selected + 1) % kNumMacros);
        macros_.assigning = true;
        macros_.note = MacroState::Note::None;
        model_.overlay.store(uint8_t(Overlay::None), relaxed);
        // The knobs of SEQ belong to steps and not to a track.
        if (model_.view.load(relaxed) == int(View::Seq)) {
            SetEventsMode(false);
            model_.view.store(int(View::Sound), relaxed);
        }
        return;
    }
    const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Macro;
    model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Macro), relaxed);
}

void App::PublishMacros() {
    HoldMacros();
    uiMacros_.Back() = macros_;
    uiMacros_.Publish();
}

// For what cannot be undone: false the first time, and then the screen and the key ask for a second press.
void App::ShowNotice(Notice notice, std::chrono::milliseconds time) {
    model_.notice.store(uint8_t(notice), std::memory_order_relaxed);
    noticeEnds_ = Clock::now() + time;
}

void App::SetUseLog(const std::string& file, const std::string& marks, const std::string& version) {
    loader_.SetLog(file, marks);
    useLog_.Enable(version);
}

void App::MarkMoment() {
    marks_ = std::max(marks_, loader_.LastMark()) + 1;
    useLog_.WantMark(marks_);
    model_.noticeMark.store(marks_, std::memory_order_relaxed);
    ShowNotice(Notice::Marked, std::chrono::seconds(3));
}

void App::ServiceUseLog() {
    if (!useLog_.On()) return;
    if (!loader_.LogBusy())
        if (auto lines = useLog_.TakeLines()) loader_.RequestLog(std::move(*lines));
    if (!mark_) mark_ = useLog_.TakeMark();
    if (mark_ && loader_.RequestMark(UseLog::NumberOf(*mark_), *mark_)) mark_.reset();
}

void App::ServiceNotice() {
    if (Notice(model_.notice.load(std::memory_order_relaxed)) != Notice::None && Clock::now() >= noticeEnds_)
        model_.notice.store(uint8_t(Notice::None), std::memory_order_relaxed);
    if (model_.tracksShown.load(std::memory_order_relaxed) && Clock::now() >= tracksEnd_)
        model_.tracksShown.store(false, std::memory_order_relaxed);
}

// The 4D encoder pushed to a side. SOUND looks much the same for every track, so there the right screen shows for a moment
// where one has come to.
void App::StepTrack(int direction) {
    const auto relaxed = std::memory_order_relaxed;
    const int next = (model_.track.load(relaxed) + direction + kNumTracks) % kNumTracks;
    model_.track.store(next, relaxed);
    SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(next), 0, 0.0f});
    const bool shows = View(model_.view.load(relaxed)) == View::Sound && Overlay(model_.overlay.load(relaxed)) == Overlay::None;
    tracksEnd_ = Clock::now() + kTracksShown;
    model_.tracksShown.store(shows, relaxed);
}

// SHIFT + FILE. The page only opens if something is wrong, or if one is among the projects anyway.
void App::SaveFromAnywhere() {
    const auto relaxed = std::memory_order_relaxed;
    const bool busy = projectBusy_;
    SaveProject(false);
    if (busy || !projectBusy_ || theme::AboutProjects(Overlay(model_.overlay.load(relaxed)))) {
        model_.overlay.store(uint8_t(Overlay::File), relaxed);
        return;
    }
    quietSave_ = true;
    ShowNotice(Notice::Saving, std::chrono::seconds(60));  // until it is done
}

bool App::Confirmed(Action action) {
    const bool again = Action(model_.asked.load(std::memory_order_relaxed)) == action;
    model_.asked.store(uint8_t(again ? Action::None : action), std::memory_order_relaxed);
    return again;
}

void App::RunAction(Action action) {
    if (!LessonAllows(action)) return;
    if (Action(model_.asked.load(std::memory_order_relaxed)) != action)
        model_.asked.store(uint8_t(Action::None), std::memory_order_relaxed);
    const auto press = [this](Button b) { Handle({InputEvent::Type::Button, uint8_t(b), 1.0f}); };
    switch (action) {
        case Action::None: break;
        case Action::Play: press(Button::Play); break;
        case Action::Engine: ToggleEngines(); break;
        case Action::CancelEngine: CancelEngines(); break;
        case Action::Mute: ToggleNow(model_.track.load(std::memory_order_relaxed), false); break;
        case Action::OpenSounds: ToggleSoundPage(); break;
        case Action::MoreKnobs: {
            const int track = model_.track.load(std::memory_order_relaxed);
            if (HasSecondPage(EngineId(model_.engine[track].load(std::memory_order_relaxed))))
                model_.soundPage.store(model_.soundPage.load(std::memory_order_relaxed) ^ 1, std::memory_order_relaxed);
            break;
        }
        case Action::UndoTrackSound: UndoTrackSound(false); break;
        case Action::RedoTrackSound: UndoTrackSound(true); break;
        case Action::DoubleSteps:
            if (DoublePattern(pattern_.tracks[model_.track.load(std::memory_order_relaxed)])) PublishPattern();
            break;
        case Action::ClearNotes:
            if (!EditPattern(PadEdit::Clear, pattern_.tracks[model_.track.load(std::memory_order_relaxed)])) break;
            model_.stepFull.store(false, std::memory_order_relaxed);
            PublishPattern();
            break;
        case Action::AskClear: AskClear(); break;
        case Action::ClearTrack: ClearPatterns(uint8_t(1u << model_.track.load(std::memory_order_relaxed))); break;
        case Action::ClearTracks: ClearPatterns(0xFF); break;
        case Action::KeepNotes: break;
        case Action::RedoChange: Undo(model_.track.load(std::memory_order_relaxed), true); break;
        case Action::RecordSample: ToggleSamplingPage(); break;
        case Action::FxClouds:
            model_.fxPage.store(model_.fxPage.load(std::memory_order_relaxed) == 0 ? 1 : 0, std::memory_order_relaxed);
            break;
        case Action::FxDelay: model_.fxPage.store(mix::kDelayPage, std::memory_order_relaxed); break;
        case Action::FxMaster: model_.fxPage.store(mix::kReturnsPage, std::memory_order_relaxed); break;
        case Action::FxPump: model_.fxPage.store(mix::kPumpPage, std::memory_order_relaxed); break;
        case Action::AllOn: AllOn(); break;
        case Action::ChangeNow: model_.mixAtBar.store(false, std::memory_order_relaxed); break;
        case Action::ChangeNextBar: model_.mixAtBar.store(true, std::memory_order_relaxed); break;
        case Action::OpenProject: LoadSelectedProject(); break;
        case Action::SaveProject: SaveProject(false); break;
        case Action::MakeBundle:
            model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed);  // shows how it went
            MakeBundle();
            break;
        case Action::ShowExport: model_.overlay.store(uint8_t(Overlay::Export), std::memory_order_relaxed); break;
        case Action::ExportMidi: ExportMidi(); break;
        case Action::ExportStems: ExportStems(); break;
        case Action::CloseExport: model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed); break;
        case Action::SavePattern: SavePatternFile(); break;
        case Action::LoadPattern: LoadPatternFile(); break;
        case Action::SaveAsNew: SaveProject(true); break;
        case Action::NewProject: NewProject(); break;
        case Action::ShowVersions: ShowVersions(); break;
        case Action::OpenVersion: OpenVersion(); break;
        case Action::BackToFiles: model_.overlay.store(uint8_t(Overlay::File), std::memory_order_relaxed); break;
        case Action::MixPatterns: MixPatterns(); break;
        case Action::KeepTake: KeepTake(); break;
        case Action::DiscardTake: DiscardTake(); break;
        case Action::CloseSampling: CloseSampling(); break;
        case Action::RecAdds:
        case Action::RecReplaces: SetRecReplaces(action == Action::RecReplaces); break;
        case Action::CloseRecording: ToggleRecordingPage(); break;
        case Action::UseFile:
        case Action::SkipFile:
        case Action::SkipAllFiles: MissingAction(action); break;
        case Action::RenameProject: ShowNamePage(); break;
        case Action::DeleteProject: DeleteProject(); break;
        case Action::NameOk:
        case Action::NameSpace:
        case Action::NameDelete:
        case Action::NameCancel: NameAction(action); break;
        case Action::CopyStep:
        case Action::PasteStep:
        case Action::ClearStep: {
            const int track = model_.track.load(std::memory_order_relaxed);
            SeqStep& st = SelectedStep(track);
            if (action == Action::PasteStep ? !model_.stepCopied.load(std::memory_order_relaxed) : !StepUsed(st)) break;
            if (action == Action::CopyStep) {
                stepClipboard_ = st;
                model_.stepCopied.store(true, std::memory_order_relaxed);
                break;
            }
            if (action == Action::PasteStep)
                st = stepClipboard_;
            else
                ClearStep(st);
            PublishPattern();
            break;
        }
        case Action::CloseStep:
            if (!model_.stepHeld.load(std::memory_order_relaxed)) SetEventsMode(false);
            break;
        case Action::StoreScene:
        case Action::ClearScene: {
            const int scene = bank_.editScene & 7;
            const bool store = action == Action::StoreScene, used = SceneUsed(scenes_[scene]);
            const uint8_t muted = model_.muted.load(std::memory_order_relaxed);
            if (store ? SceneIsWhatPlays(bank_, scene, muted) : !used) break;
            if (used && !Confirmed(action)) break;
            if (store)
                StoreScene(scene);
            else
                ClearScene(scene);
            break;
        }
        case Action::CopyScene: CopyScene(); break;
        case Action::PlaySong: ToggleSong(); break;
        case Action::CopyPatternOnly:
        case Action::CopySoundOnly:
        case Action::CopyBoth:
            model_.copyWhat.store(uint8_t(int(action) - int(Action::CopyPatternOnly)), std::memory_order_relaxed);
            break;
        case Action::CopySound: break;
        case Action::UseSound: UseSound(); break;
        case Action::UndoSound: UndoSound(); break;
        case Action::CloseSounds: model_.overlay.store(uint8_t(Overlay::None), std::memory_order_relaxed); break;
        case Action::SaveSound: SaveSound(); break;
        case Action::FavouriteSound: FavouriteSound(); break;
        case Action::DeleteSound: DeleteSound(); break;
        case Action::RestoreSnapshot:
        case Action::RestoreTrack:
        case Action::NewSnapshot:
        case Action::KeepKnobs: RunSnapshotAction(action); break;
        // Nothing here asks first, because UNDO brings it back.
        case Action::ClearKnob:
            if (ShownAutomation() >= 0)
                EraseAutomation(model_.track.load(std::memory_order_relaxed), ShownAutomation());
            break;
        case Action::ClearKnobs:
            StopAutomation();
            if (ClearAllLocks(pattern_.tracks[model_.track.load(std::memory_order_relaxed)])) {
                model_.stepFull.store(false, std::memory_order_relaxed);
                PublishPattern();
            }
            break;
        case Action::UndoChange: Undo(model_.track.load(std::memory_order_relaxed)); break;
        case Action::CloseAutomation: ToggleAutomationPage(); break;
        case Action::CloseStrip: model_.overlay.store(uint8_t(Overlay::None), std::memory_order_relaxed); break;
        case Action::TestTone:
        case Action::DefaultSettings:
        case Action::ShutDown:
        case Action::CloseSettings: SettingsAction(action); break;
        case Action::StartLesson:
        case Action::CloseLearn:
        case Action::ShowStep:
        case Action::SkipStep:
        case Action::RestartLesson:
        case Action::EndLesson: LearnAction(action); break;
        case Action::Lead: SetLeading(!brain_.leading); break;
        case Action::Count: break;
    }
}

// Anything else that is done on the controller answers a question with no. Notes from outside do not.
static bool Declines(const InputEvent& e) {
    switch (e.type) {
        case InputEvent::Type::EncoderTurn:
        case InputEvent::Type::NavTurn:
        case InputEvent::Type::StepToggle: return true;
        case InputEvent::Type::PadHit: return e.value > 0.0f;
        case InputEvent::Type::Button:
            return e.value >= 0.5f && e.index != uint8_t(Button::Shift) && e.index != uint8_t(Button::NavPush) &&
                   (e.index < uint8_t(Button::Action1) || e.index > uint8_t(Button::Action4));
        default: return false;
    }
}

void App::Handle(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    if (Overlay(model_.overlay.load(relaxed)) == Overlay::NoCard) {  // a message, and one way on
        if (e.type == InputEvent::Type::Button && e.index == uint8_t(Button::Play) && e.value >= 0.5f)
            model_.overlay.store(uint8_t(Overlay::None), relaxed);
        return;
    }
    if (Overlay(model_.overlay.load(relaxed)) == Overlay::Goodbye) return;
    const int track = model_.track.load(relaxed);
    if (e.type == InputEvent::Type::Button && e.index == uint8_t(Button::Settings) && shiftHeld_ && useLog_.On()) {
        WatchShift(e);  // which only puts its page away. Nothing else changes, not even what was asked
        if (e.value >= 0.5f) MarkMoment();
        return;
    }
    // Knobs 5 to 8 and the keys above them belong to the picture of the sound, so it comes back for them.
    if ((e.type == InputEvent::Type::EncoderTurn && e.index >= 4) ||
        (e.type == InputEvent::Type::EncoderTouch && e.index >= 4 && e.value > kHoverTouch) ||
        (e.type == InputEvent::Type::Button && e.value >= 0.5f && e.index >= uint8_t(Button::Action1) && e.index <= uint8_t(Button::Action4)))
        model_.tracksShown.store(false, relaxed);
    WatchKnobTap(e);  // first, it looks at what was asked
    if (e.type == InputEvent::Type::Button ? e.value >= 0.5f && e.index != uint8_t(Button::Shift) : e.value != 0.0f)
        eraseTap_ = false;  // something else is meant. For ERASE itself it is decided further down
    // SHIFT + the pad for clearing asks about a scene, so it is also the answer.
    const bool clears = e.type == InputEvent::Type::PadHit && shiftHeld_ && ShiftPadOf(e.index).edit == PadEdit::Clear;
    if (Declines(e) && !AnswersCopy(e) && !clears) model_.asked.store(uint8_t(Action::None), relaxed);
    WatchShift(e);  // only looks, SHIFT combines with everything
    if (HandleEngines(e) || HandleHold(e) || HandlePageHold(e) || HandleClearKey(e)) return;
    switch (e.type) {
        case InputEvent::Type::EncoderTurn: {
            OpenHeldStep();
            const int view = model_.view.load(relaxed);
            const Overlay overlay = Overlay(model_.overlay.load(relaxed));
            const int slot = e.index & 7;
            if (slot >= 4 && model_.perform.load(relaxed)) break;  // their screen shows the pads
            if (overlay == Overlay::Step) {
                TurnStepKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Recording) {
                TurnRecordingKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Snapshot) {
                TurnSnapshotKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Automation) {
                TurnAutomationKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Macro) {
                TurnMacroKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Settings) {
                TurnSettingsKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Name) {
                NameKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Missing) {
                MissingKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Browser) {
                SoundPageKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::File || overlay == Overlay::Versions) {
                if (slot != 0) break;
                browserTurn_ = browserTurnSlot_ == kNumEncoders ? browserTurn_ + e.value : e.value;
                browserTurnSlot_ = kNumEncoders;  // not one of the browser's knobs
                const int steps = int(browserTurn_ / kBrowserStep);
                browserTurn_ -= float(steps) * kBrowserStep;
                if (steps == 0) break;
                if (overlay == Overlay::File)
                    SelectProject(steps);
                else
                    SelectVersion(steps);
                break;
            }
            if (overlay == Overlay::Pad) {
                const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
                if (dir == 0) break;
                const bool list = slot < 3 || slot == 4 || slot == 7;
                const int by = list ? TurnInList(slot, e.value) : 0;
                if (list && by == 0) break;
                if (slot == 0) {
                    brain_.root = uint8_t((int(brain_.root) + by + 12) % 12);
                    PublishBrain();
                } else if (slot == 1) {
                    const int n = int(ScaleId::Count);
                    brain_.scale = ScaleId((int(brain_.scale) + by + n) % n);
                    PublishBrain();
                } else if (slot == 2) {
                    const int n = int(ChordType::Count);
                    brain_.chord = ChordType((int(brain_.chord) + by + n) % n);
                    PublishBrain();
                } else if (slot == 3 && !model_.fixedVel.load(relaxed)) {
                    const float sens = model_.padSensitivity.load(relaxed) + e.value;
                    model_.padSensitivity.store(std::min(1.0f, std::max(0.0f, sens)), relaxed);
                } else if (slot == 3) {
                    const float fv = std::min(1.0f, std::max(0.1f, model_.fixedVelocity.load(relaxed) + e.value));
                    model_.fixedVelocity.store(fv, relaxed);
                } else if (slot == 4) {
                    const int oct = std::min(7, std::max(0, model_.octave.load(relaxed) + by));
                    model_.octave.store(oct, relaxed);
                } else if (slot == 5) {
                    brain_.on = dir > 0;
                    if (!brain_.on) SetLeading(false);
                    PublishBrain();
                } else if (slot == 6) {
                    const uint8_t bit = uint8_t(1u << track);
                    brain_.followMask = dir > 0 ? uint8_t(brain_.followMask | bit) : uint8_t(brain_.followMask & ~bit);
                    PublishBrain();
                } else if (slot == 7) {
                    CycleEngine(by);
                }
                break;
            }
            if (overlay == Overlay::Transport) {
                const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
                if (slot == 0) {
                    seqGlobalEnc_[0] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[0] + e.value));
                    pattern_.bpm = kSeqMinBpm + seqGlobalEnc_[0] * (kSeqMaxBpm - kSeqMinBpm);
                    PublishPattern();
                } else if (slot == 1) {
                    seqGlobalEnc_[1] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[1] + e.value));
                    pattern_.swing = seqGlobalEnc_[1] * kSeqMaxSwing;
                    PublishPattern();
                } else if (slot == 2) {
                    const float vol = std::min(1.0f, std::max(0.0f, model_.masterVolume.load(relaxed) + e.value));
                    model_.masterVolume.store(vol, relaxed);
                    SendToAudio({AudioEvent::Type::MasterVolume, 0, 0, vol});
                } else if (slot == 3 && dir != 0) {
                    model_.follow.store(dir > 0, relaxed);
                } else if (slot == 4) {
                    const int n = int(RepeatRate::Count), by = TurnInList(slot, e.value);
                    if (by == 0) break;
                    const int next = std::min(n - 1, std::max(0, int(pattern_.repeat.rate) + by));
                    pattern_.repeat.rate = RepeatRate(next);
                    model_.repeatRate.store(uint8_t(next), relaxed);
                    PublishPattern();
                } else if (slot == 5) {
                    const float gate = std::min(0.95f, std::max(0.1f, pattern_.repeat.gate + e.value));
                    pattern_.repeat.gate = gate;
                    model_.repeatGate.store(gate, relaxed);
                    PublishPattern();
                } else if (slot == 6) {
                    const float vel = std::min(1.0f, std::max(0.1f, pattern_.repeat.velocity + e.value));
                    pattern_.repeat.velocity = vel;
                    model_.repeatVel.store(vel, relaxed);
                    PublishPattern();
                } else if (slot == 7) {
                    const int n = int(StripMode::Count), by = TurnInList(slot, e.value);
                    if (by == 0) break;
                    const int next = (int(model_.stripMode.load(relaxed)) + by + n) % n;
                    ReleaseStripState();
                    model_.stripMode.store(uint8_t(next), relaxed);
                }
                break;
            }
            if (overlay == Overlay::StripEffects) {
                if (slot == 0) SelectStripEffect(TurnInList(slot, e.value));
                break;
            }
            if (overlay == Overlay::Arpeggio) {
                TurnArpKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Sampling) {
                TurnSamplingKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Song) {
                TurnSceneKnob(slot, e.value);
                break;
            }
            if (overlay == Overlay::Pattern) {
                const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
                if (slot == 0 && dir != 0) {
                    const int next = (int(bank_.activePat[track]) + dir + kPatternSlots) % kPatternSlots;
                    RequestPatternSlot(track, next);
                } else if (slot == 1 && dir != 0) {
                    SeqTrackPattern& trk = pattern_.tracks[track];
                    trk.length = uint8_t(std::min(kSeqSteps, std::max(1, int(trk.length) + dir)));
                    if (trk.euclidK > trk.length) trk.euclidK = trk.length;
                    PublishPattern();
                } else if (slot == 2) {
                    bank_.mutateAmount = std::min(1.0f, std::max(0.0f, bank_.mutateAmount + e.value));
                    PublishBank();
                } else if (slot == 3) {  // back to the left, forward to the right
                    const int undo = bank_.undoCount, total = undo + bank_.redoCount;
                    if (total == 0) break;
                    const float v = TurnStepped(historyKnob_, float(undo) / float(total), total, e.value);
                    const int moves = int(v * float(total) + 0.5f) - undo;
                    for (int i = 0; i < std::abs(moves); ++i) Undo(track, moves > 0);
                } else if (slot == 4 && dir != 0) {
                    const int next = (int(bank_.activeScene) + dir + kNumScenes) % kNumScenes;
                    RequestScene(next);
                } else if (slot == 5 && dir != 0) {
                    const int n = int(QuantizeMode::Count);
                    bank_.quantize = QuantizeMode((int(bank_.quantize) + dir + n) % n);
                    PublishBank();
                } else if (slot == 6 && dir != 0) {
                    bank_.dupTarget = uint8_t((int(bank_.dupTarget) + dir + kPatternSlots) % kPatternSlots);
                    PublishBank();
                } else if (slot == 7) {
                    const int steps = int(WeaveMode::Count) - 1;
                    const float v = TurnStepped(weaveKnob_, float(int(bank_.weave)) / float(steps), steps, e.value);
                    bank_.weave = WeaveMode(int(v * float(steps) + 0.5f));
                    model_.asked.store(uint8_t(Action::None), relaxed);
                    PublishBank();
                }
                break;
            }
            // SEND A is the same knob as on the SOUND page.
            static constexpr int kMixSlots[4] = {kLockLevel, kLockPan, kFxSend, kLockSendB};
            if (macros_.assigning) {
                AssignMacro(view != int(View::Mix) ? SoundKnob(slot) : slot < 4 ? kMixSlots[slot] : -1);
                break;
            }
            if (view == int(View::Mix) && slot >= 4) {
                const int fx = FxSlotAt(model_.fxPage.load(relaxed), slot - 4);
                if (fx == kNoKnob) break;
                std::atomic<float>& value = fx == kPumpDepthKnob ? model_.pump[track] : model_.fx[fx];
                float next = std::min(1.0f, std::max(0.0f, value.load(relaxed) + e.value));
                if (fx == kFxFreeze) next = e.value > 0.0f ? 1.0f : 0.0f;  // a switch
                value.store(next, relaxed);
                if (fx >= 0)
                    SendToAudio({AudioEvent::Type::Fx, 0, uint8_t(fx), next});
                else
                    SendToAudio({AudioEvent::Type::TrackPump, uint8_t(track), 0, next});
                break;
            }
            // SAMPLER shows no knobs until the track plays a file, so they must not move the synth underneath.
            const EngineId shown = EngineId(model_.engine[track].load(relaxed));
            if (view == int(View::Sampler) && shown != EngineId::Sampler && shown != EngineId::SoundFont) break;
            if (view != int(View::Seq)) {
                TurnTrackKnob(view == int(View::Mix) ? kMixSlots[slot] : SoundKnob(slot), slot, e.value);
            } else {
                SeqTrackPattern& trk = pattern_.tracks[track];
                int sel = model_.selectedStep[track].load(relaxed);
                if (slot < 4) {
                    const int positions[4] = {SelectableSteps(trk) - 1, 127, 100, kSeqSteps - 1};
                    const float v = TurnStepped(seqEnc_[track][slot], SeqEncoderValue(slot, pattern_, track, sel),
                                                positions[slot], e.value);
                    if (slot == 0) {
                        sel = int(v * float(SelectableSteps(trk) - 1) + 0.5f);
                        SelectStep(track, sel);
                        seqEnc_[track][0] = v;  // also movements that are smaller than one step
                    } else if (slot == 1) {
                        ChangeVelocity(trk.steps[sel], std::min(127, std::max(1, int(v * 127.0f + 0.5f))) - int(trk.steps[sel].velocity));
                    } else if (slot == 2) {
                        if (shiftHeld_) {
                            const int dir = TurnInList(slot, e.value);
                            if (dir != 0) SetCondition(trk.steps[sel], ConditionOf(trk.steps[sel]) + dir);
                        } else {
                            trk.steps[sel].prob = uint8_t(std::min(100, std::max(0, int(v * 100.0f + 0.5f))));
                        }
                    } else {
                        if (shiftHeld_) {
                            const int dir = TurnInList(slot, e.value);
                            if (dir != 0) {
                                const int next = std::min(4, std::max(1, int(trk.steps[sel].ratchet) + dir));
                                trk.steps[sel].ratchet = uint8_t(next);
                            }
                        } else {
                            trk.length = uint8_t(std::min(kSeqSteps, std::max(1, int(v * float(kSeqSteps - 1) + 1.5f))));
                            if (trk.euclidK > trk.length) trk.euclidK = trk.length;
                        }
                    }
                } else {
                    const int g = slot - 4;
                    if (g >= 2 && (euclidTrack_ != track || euclidRevision_ != pattern_.revision)) {
                        beforeEuclid_ = trk;
                        euclidTrack_ = track;
                    }
                    if (g == 0 && ChoosesDrum(track)) {
                        TurnDrum(track, e.value);
                        break;  // the pattern is the same
                    }
                    if (g == 0) {
                        const float v = TurnStepped(noteKnobs_[0], SeqEncoderValue(4, pattern_, track, sel),
                                                    kGatePositions - 1, e.value);
                        ChangeGate(trk.steps[sel], int(v * float(kGatePositions - 1) + 0.5f) - GatePosition(trk.steps[sel].gate));
                        if (!trk.steps[sel].active) ShowNotice(Notice::NoNote, kArrowsNotice);
                    } else if (g == 1) {
                        seqGlobalEnc_[1] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[1] + e.value));
                        pattern_.swing = seqGlobalEnc_[1] * kSeqMaxSwing;
                    } else if (g == 2) {
                        // A pattern made by hand starts from the number of its steps, and can be brought back.
                        int hits = 0;
                        for (int i = 0; i < trk.length; ++i) hits += trk.steps[i].active;
                        const bool byHand = trk.euclidK == 0 && hits > 0;
                        const float now = byHand ? float(hits) / float(trk.length) : SeqEncoderValue(6, pattern_, track, sel);
                        const float v = TurnStepped(noteKnobs_[1], now, trk.length, e.value * 1.5f);
                        trk.euclidK = uint8_t(v * float(trk.length) + 0.5f);
                        ApplyEuclidean(trk);
                        NewStepsTakeNote(track, beforeEuclid_);
                    } else {
                        const int most = std::max(1, int(trk.length) - 1);
                        const float v = TurnStepped(noteKnobs_[2], SeqEncoderValue(7, pattern_, track, sel), most,
                                                    e.value * 1.5f);
                        trk.euclidRotate = uint8_t(v * float(most) + 0.5f);
                        if (trk.euclidK > 0) {
                            ApplyEuclidean(trk);
                            NewStepsTakeNote(track, beforeEuclid_);
                        }
                    }
                }
                PublishPattern();
                if (slot >= 6) euclidRevision_ = pattern_.revision;
            }
            break;
        }
        case InputEvent::Type::EncoderTouch:
            model_.touched.store(e.value > 0.5f ? e.index : -1, relaxed);
            if (e.value <= 0.5f) model_.stepFull.store(false, relaxed);
            if (e.value > 0.5f) OpenHeldStep();
            if (e.value > kHoverTouch && eraseHeld_) EraseTouched(e.index & 7);  // not a mouse that passes
            if (e.value > 0.5f && e.index < kNumMacros && Overlay(model_.overlay.load(relaxed)) == Overlay::Macro) {
                macros_.selected = e.index;
                PublishMacros();
            }
            break;
        case InputEvent::Type::NoteOn:
            // From the keys of the simulator or the web page. Playing along must not change the pattern, and REC is for
            // the pads.
            if (PadsChoose() || model_.stepHeld.load(relaxed)) {
                SeqStep& st = SelectedStep(track);
                SetNote(st, e.index);
                st.active = true;
                PublishPattern();
            }
            SetNewNote(track, e.index);
            noteTrack_[e.index & 127] = uint8_t(track);
            SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), uint8_t(e.index & 127), e.value});
            break;
        case InputEvent::Type::NoteOff:
            SendToAudio({AudioEvent::Type::NoteOff, noteTrack_[e.index & 127], uint8_t(e.index & 127), 0.0f});
            break;
        case InputEvent::Type::StepToggle:  // a step of the page that is shown
            if (const int step = model_.seqPage.load(relaxed) * kPageSteps + (e.index & (kPageSteps - 1)); !AfterEnd(track, step))
                ToggleStep(track, step);
            break;
        case InputEvent::Type::PadHit:
            HandlePadHit(e.index, e.value);
            break;
        case InputEvent::Type::StripTouch:
            HandleStripTouch(e.value);
            break;
        case InputEvent::Type::NavTurn: {
            const int dir = e.value > 0.0f ? 1 : (e.value < 0.0f ? -1 : 0);
            if (dir == 0) break;
            const Overlay overlay = Overlay(model_.overlay.load(relaxed));
            if (overlay == Overlay::Step) {
                if (model_.stepHeld.load(relaxed)) {  // the held step stays
                    PickNote(dir);
                    break;
                }
                TurnToStep(track, dir);
            } else if (overlay == Overlay::Name) {
                NameKnob(0, float(dir) * kBrowserStep);
            } else if (overlay == Overlay::Automation) {
                ChooseAutomationKnob(dir);
            } else if (overlay == Overlay::Song) {
                SelectScene(std::min(kNumScenes - 1, std::max(0, int(bank_.editScene) + dir)));
            } else if (overlay == Overlay::Pad) {
                const int n = int(ScaleId::Count);
                brain_.scale = ScaleId((int(brain_.scale) + dir + n) % n);
                PublishBrain();
            } else if (overlay == Overlay::Transport) {
                const int focus = model_.transportFocus.load(relaxed) & 3;
                if (focus == 0) {
                    pattern_.bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pattern_.bpm + float(dir)));
                    seqGlobalEnc_[0] = BpmEncoderValue(pattern_);
                    PublishPattern();
                } else if (focus == 1) {
                    pattern_.swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern_.swing + float(dir) * 0.02f));
                    seqGlobalEnc_[1] = SeqEncoderValue(5, pattern_, 0, 0);
                    PublishPattern();
                } else if (focus == 2) {
                    const float vol = std::min(1.0f, std::max(0.0f, model_.masterVolume.load(relaxed) + float(dir) * 0.03f));
                    model_.masterVolume.store(vol, relaxed);
                    SendToAudio({AudioEvent::Type::MasterVolume, 0, 0, vol});
                } else {
                    const int n = int(RepeatRate::Count);
                    const int next = std::min(n - 1, std::max(0, int(pattern_.repeat.rate) + dir));
                    pattern_.repeat.rate = RepeatRate(next);
                    model_.repeatRate.store(uint8_t(next), relaxed);
                    PublishPattern();
                }
            } else if (overlay == Overlay::Sampling) {
                TurnSamplingKnob(sampling::kFrom, float(dir) * 0.5f);
            } else if (overlay == Overlay::Arpeggio) {
                ArpSettings& arp = pattern_.repeat.arp;
                arp.order = ArpOrder(std::min(int(ArpOrder::Count) - 1, std::max(0, int(arp.order) + dir)));
                PublishArp();
            } else if (overlay == Overlay::Missing) {
                SelectChoice(dir);
            } else if (overlay == Overlay::Browser) {
                SelectSound(dir);
            } else if (overlay == Overlay::File) {
                SelectProject(dir);
            } else if (overlay == Overlay::Versions) {
                SelectVersion(dir);
            } else if (overlay == Overlay::Snapshot) {
                ScrollSnapshot(dir);
            } else if (overlay == Overlay::Settings) {
                TurnSettings(dir);
            } else if (overlay == Overlay::StripEffects) {
                SelectStripEffect(dir);
            } else if (overlay == Overlay::Macro) {
                macros_.selected = uint8_t(std::min(kNumMacros - 1, std::max(0, int(macros_.selected) + dir)));
                PublishMacros();
            } else if (overlay != Overlay::None) {
                // This page has nothing to turn, and what is under it must not change unseen.
            } else if (model_.view.load(relaxed) == int(View::Sound)) {
                TurnToSounds(dir);
            } else if (model_.view.load(relaxed) == int(View::Sampler)) {
                SelectFile(dir);
            } else if (model_.view.load(relaxed) == int(View::Seq)) {
                TurnToStep(track, dir);
            } else {
                StepTrack(dir);
            }
            break;
        }
        case InputEvent::Type::Button:
            if (e.index == uint8_t(Button::Shift)) {
                shiftHeld_ = e.value >= 0.5f;
                model_.shiftHeld.store(shiftHeld_, relaxed);
                break;
            }
            if (e.index == uint8_t(Button::Duplicate)) {
                const bool down = e.value >= 0.5f;
                if (down && shiftHeld_) {
                    if (DoublePattern(pattern_.tracks[track])) PublishPattern();
                    break;
                }
                dupHeld_ = down;
                model_.dupHeld.store(down, relaxed);
                break;
            }
            if (e.index == uint8_t(Button::Erase)) {
                const bool down = e.value >= 0.5f;
                // With SHIFT it says what REC does. But a pad or a knob while both are down is erased as ever.
                if (!down && eraseTap_ && Clock::now() - eraseSince_ < kPerformTap) {
                    SetRecReplaces(!model_.recReplaces.load(relaxed));
                    ShowNotice(Notice::RecMode, std::chrono::seconds(2));
                }
                eraseTap_ = down && shiftHeld_;
                eraseSince_ = Clock::now();
                eraseHeld_ = down;
                model_.eraseHeld.store(down, relaxed);
                break;
            }
            if (e.index == uint8_t(Button::StripPerform)) {
                HandlePerform(e.value >= 0.5f);
                break;
            }
            if (e.value < 0.5f) break;
            if (e.index <= uint8_t(Button::ViewMix)) {
                SetEventsMode(false);  // or its locks would go on where its page is not seen
                model_.view.store(e.index, relaxed);
                stepView_ = -1;
                const bool stepPage = e.index == uint8_t(Button::ViewSeq) && model_.stepHeld.load(relaxed);
                model_.overlay.store(uint8_t(stepPage ? Overlay::Step : Overlay::None), relaxed);
                if (stepPage) {
                    stepPageOpened_ = true;
                    stepBefore_ = Overlay::None;
                }
                if (e.index == uint8_t(Button::ViewSampler)) loader_.RequestList();  // files may have changed
            } else if (e.index == uint8_t(Button::Play)) {
                StopListening();
                pattern_.playing = !pattern_.playing;
                if (pattern_.playing) StepsStartNow(model_.rec.load(relaxed) ? model_.countIn.load(relaxed) * 16 : 0);
                PublishPattern();
            } else if (e.index == uint8_t(Button::Restart)) {
                StopListening();
                PlayFromTop();
            } else if (e.index == uint8_t(Button::Stop)) {
                StopListening();
                const auto now = Clock::now();
                const bool doubleTap =
                    hasLastStop_ &&
                    std::chrono::duration<float, std::milli>(now - lastStopTime_).count() <= 400.0f;
                lastStopTime_ = now;
                hasLastStop_ = true;
                pattern_.playing = false;
                SetRec(false);
                if (pattern_.repeat.arp.on && pattern_.repeat.arp.hold) CollectRepeatNotes();  // the held pads go on
                if (doubleTap) {
                    strumCount_ = 0;
                    for (int p = 0; p < 16; ++p) padHeldCount_[p] = 0;
                    model_.padsHeld.store(0, relaxed);
                    FindNewestPad();
                    EndStepHold();
                    throwPads_ = 0;
                    model_.throwHeld.store(0, relaxed);
                    pattern_.repeat.noteCount = 0;
                    ReleaseStripState();
                    SendToAudio({AudioEvent::Type::Panic, 0, 0, 0.0f});
                }
                PublishPattern();
            } else if (e.index == uint8_t(Button::Rec) && shiftHeld_) {
                ToggleRecordingPage();
            } else if (e.index == uint8_t(Button::Tap) && shiftHeld_) {
                ToggleClick();
            } else if (e.index == uint8_t(Button::Rec)) {
                if (Overlay(model_.overlay.load(relaxed)) == Overlay::Sampling)
                    RecordTake();
                else
                    SetRec(!model_.rec.load(relaxed));
            } else if (e.index == uint8_t(Button::Sampling)) {
                ToggleSamplingPage();
            } else if (e.index == uint8_t(Button::Follow)) {
                model_.follow.store(!model_.follow.load(relaxed), relaxed);
            } else if (e.index == uint8_t(Button::Browser)) {
                if (shiftHeld_ && Overlay(model_.overlay.load(relaxed)) == Overlay::Browser)
                    HearAgain();
                else
                    ToggleSoundPage();
            } else if (e.index == uint8_t(Button::File)) {
                const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::File;
                if (shiftHeld_) {
                    SaveFromAnywhere();
                } else {
                    model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::File), relaxed);
                    if (!open) {
                        loader_.RequestProjectList();
                        if (!projectBusy_) sampler_.project.status = ProjectState::Status::Idle;
                        PublishSampler();
                    }
                }
            } else if (e.index == uint8_t(Button::Settings)) {
                const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Settings;
                model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Settings), relaxed);
                model_.settingsTurning.store(-1, relaxed);
            } else if (e.index == uint8_t(Button::Events)) {
                OpenHeldStep();
                SetEventsMode(!PadsChoose());  // from another page it comes back first
            } else if (e.index == uint8_t(Button::Macro)) {
                HandleMacroButton();
            } else if (e.index == uint8_t(Button::Auto) && shiftHeld_) {
                ToggleAutomationPage();
            } else if (e.index == uint8_t(Button::Auto)) {
                model_.automation.store(!model_.automation.load(relaxed), relaxed);
                model_.stepFull.store(false, relaxed);
                StopAutomation();
            } else if (e.index == uint8_t(Button::Lock)) {
                HandleLockButton();
            } else if (e.index == uint8_t(Button::Variation)) {
                if (dupHeld_) {
                    const int dst = int(bank_.dupTarget) & 3;
                    WeavePatterns(pattern_.tracks[track], patternBank_[track][dst], patternBank_[track][dst],
                                  bank_.weave);
                    SlotOverwritten(track, dst);
                    if (TrackPatternHasSteps(patternBank_[track][dst]))
                        bank_.filledMask[track] |= uint8_t(1u << dst);
                    ApplyPatternSlot(track, dst);
                } else if (!shiftHeld_) {  // with SHIFT it is Navigate, which does not exist yet
                    const SeqTrackPattern before = pattern_.tracks[track];
                    MutatePattern(pattern_.tracks[track], bank_.mutateAmount, rngState_);
                    NewStepsTakeNote(track, before);
                    PublishPattern();
                }
            } else if (e.index == uint8_t(Button::Select)) {
                const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Song;
                model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Song), relaxed);
            } else if (e.index == uint8_t(Button::Tap)) {
                HandleTapTempo();
            } else if (e.index == uint8_t(Button::NoteRepeat)) {
                ToggleRepeat(shiftHeld_);
            } else if (e.index == uint8_t(Button::StripPitch) || e.index == uint8_t(Button::StripMod) ||
                       e.index == uint8_t(Button::StripNotes)) {
                const uint8_t next = uint8_t(e.index - uint8_t(Button::StripPitch));
                ReleaseStripState();
                model_.stripMode.store(next, relaxed);
                if (Overlay(model_.overlay.load(relaxed)) == Overlay::StripEffects)
                    model_.overlay.store(uint8_t(Overlay::None), relaxed);
            } else if (e.index == uint8_t(Button::FixedVel)) {
                model_.fixedVel.store(!model_.fixedVel.load(relaxed), relaxed);
            } else if (e.index >= uint8_t(Button::PrevTrack) && e.index <= uint8_t(Button::OctaveUp) &&
                       MoveInList(Button(e.index))) {
                // The 4D encoder pushed to a side, on a page with a list.
            } else if ((e.index == uint8_t(Button::PrevTrack) || e.index == uint8_t(Button::NextTrack)) &&
                       SidesAreEffects(View(model_.view.load(relaxed)), Overlay(model_.overlay.load(relaxed)))) {
                const int by = e.index == uint8_t(Button::NextTrack) ? 1 : -1;
                model_.fxPage.store((model_.fxPage.load(relaxed) + by + kNumFxPages) % kNumFxPages, relaxed);
            } else if (e.index == uint8_t(Button::PrevTrack)) {
                StepTrack(-1);
            } else if (e.index == uint8_t(Button::NextTrack)) {
                StepTrack(1);
            } else if (e.index == uint8_t(Button::PagePrev) || e.index == uint8_t(Button::PageNext)) {
                // ERASE + pad empties steps whatever the pads play, so there the arrows choose which.
                if (PerformActive() && !eraseHeld_ && !dupHeld_ && (performHeld_ || !shiftHeld_)) {
                    performUsed_ = true;
                    model_.throwPage.store(e.index == uint8_t(Button::PageNext) ? 1 : 0, relaxed);
                } else if (!eraseHeld_ && (!ArrowsTurnPages() || (shiftHeld_ && !dupHeld_))) {
                    const bool up = e.index == uint8_t(Button::PageNext);
                    model_.octave.store(std::min(7, std::max(0, model_.octave.load(relaxed) + (up ? 1 : -1))), relaxed);
                    ShowNotice(Notice::Octave, kArrowsNotice);
                } else {
                    TurnPage(e.index == uint8_t(Button::PageNext) ? 1 : -1);
                    ShowNotice(Notice::Steps, kArrowsNotice);
                }
            } else if ((e.index == uint8_t(Button::OctaveDown) || e.index == uint8_t(Button::OctaveUp)) &&
                       UpAndDownAreTracks(View(model_.view.load(relaxed)), Overlay(model_.overlay.load(relaxed)))) {
                StepTrack(e.index == uint8_t(Button::OctaveUp) ? -1 : 1);
            } else if (e.index == uint8_t(Button::OctaveDown)) {
                model_.octave.store(std::max(0, model_.octave.load(relaxed) - 1), relaxed);
            } else if (e.index == uint8_t(Button::OctaveUp)) {
                model_.octave.store(std::min(7, model_.octave.load(relaxed) + 1), relaxed);
            } else if (e.index >= uint8_t(Button::Action1) && e.index <= uint8_t(Button::Action4)) {
                RunAction(ActionOf(Overlay(model_.overlay.load(relaxed)), View(model_.view.load(relaxed)),
                                   e.index - int(Button::Action1), shiftHeld_));
            } else if (e.index == uint8_t(Button::NavPush)) {
                PushEncoder();
            } else if (e.index == uint8_t(Button::Engine)) {
                ToggleEngines();
            } else if (e.index >= uint8_t(Button::Track1) && e.index < uint8_t(Button::Track1) + kNumTracks) {
                SelectTrack(e.index - int(Button::Track1));
            }
            // Anything else on the screens ends the assigning, and buttons such as ENGINE move knobs.
            if (Overlay(model_.overlay.load(relaxed)) != Overlay::None || model_.view.load(relaxed) == int(View::Seq))
                macros_.assigning = false;
            PublishMacros();
            break;
    }
    SyncSoundPage();  // that may have left the page
    SyncEngines();
}

// A push of the 4D encoder. Over a view it comes when the encoder is let go, see HandleEngines.
void App::PushEncoder() {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    const Overlay overlay = Overlay(model_.overlay.load(relaxed));
    if (overlay == Overlay::Name) {
        NameAction(Action::NameOk);
    } else if (overlay == Overlay::Settings) {
        PushSettings();
    } else if (overlay == Overlay::StripEffects) {
        RunAction(Action::CloseStrip);
    } else if (overlay == Overlay::Macro || overlay == Overlay::Automation || overlay == Overlay::Recording) {
        // Nothing. What is under this page must not change unseen.
    } else if (overlay == Overlay::Song) {
        model_.asked.store(uint8_t(Action::None), relaxed);
        RequestScene(bank_.editScene & 7);
    } else if (overlay == Overlay::Step) {
        if (!model_.stepHeld.load(relaxed)) ToggleStep(track, model_.selectedStep[track].load(relaxed));
    } else if (overlay == Overlay::Pad) {
        model_.fixedVel.store(!model_.fixedVel.load(relaxed), relaxed);
    } else if (overlay == Overlay::Transport) {
        Handle({InputEvent::Type::Button, uint8_t(Button::Tap), 1.0f});
    } else if (overlay == Overlay::Sampling) {
        RunAction(Action::KeepTake);
    } else if (overlay == Overlay::Arpeggio) {
        TurnArpKnob(arp::kHold, pattern_.repeat.arp.hold ? -1.0f : 1.0f);
    } else if (overlay == Overlay::File) {
        RunAction(shiftHeld_ ? Action::SaveAsNew : Action::OpenProject);
        listen_.down = ReadingProject();
        listen_.since = Clock::now();
    } else if (overlay == Overlay::Versions) {
        RunAction(Action::OpenVersion);
    } else if (overlay == Overlay::Missing) {
        RunAction(Action::UseFile);
    } else if (overlay == Overlay::Browser) {
        UseSound();
    } else if (model_.view.load(relaxed) == int(View::Seq)) {
        ToggleStep(track, model_.selectedStep[track].load(relaxed));
    } else if (model_.view.load(relaxed) == int(View::Sampler)) {
        if (loader_.Files().count > 0) LoadSelectedFile(selectedName_, shiftHeld_);
    } else if (model_.view.load(relaxed) == int(View::Mix)) {
        // Nothing. Turning it only looks through the effects, so a push must not mute.
    } else {
        ToggleSoundPage();
    }
    SyncSoundPage();
}

void App::CycleEngine(int direction) {
    const int track = model_.track.load(std::memory_order_relaxed);
    const EngineId now = EngineId(model_.engine[track].load(std::memory_order_relaxed));
    EngineId next = NextEngine(track, now);
    // Back is all the way round, up to the one before.
    for (int i = 0; direction < 0 && i < kNumEngines && NextEngine(track, next) != now; ++i) next = NextEngine(track, next);
    SetEngine(track, next);
}

// Each engine comes with the knobs and the filter it had before, or with its own at the first time.
void App::SetEngine(int track, EngineId next) {
    const auto relaxed = std::memory_order_relaxed;
    const EngineId current = EngineId(model_.engine[track].load(relaxed));
    if (next != current) {
        model_.engine[track].store(uint8_t(next), relaxed);
        soundName_[track][0] = 0;
        SetTrim(track, 0.0f);
        for (int i = 0; i < kNumEngineKnobs; ++i)
            engineKnobs_[track][int(current)][i] = model_.params[track][EngineKnob(i)].load(relaxed);
        engineKept_[track][int(current)] = true;
        for (int i = 0; i < kNumEngineKnobs; ++i) {
            const int p = EngineKnob(i);
            model_.params[track][p].store(engineKept_[track][int(next)] ? engineKnobs_[track][int(next)][i]
                                                                        : EngineDefault(track, next, p),
                                          relaxed);
        }
        RequestEngineSwap(track, next);
        for (int i = 0; i < kNumEngineKnobs; ++i) {  // what a step lock goes back to when it ends
            const int p = EngineKnob(i);
            SendToAudio({AudioEvent::Type::Param, uint8_t(track), uint8_t(p), model_.params[track][p]});
        }
        PublishSampler();
    }
}

void App::ReadUi(UiState& s) {
    const auto relaxed = std::memory_order_relaxed;
    s.view = View(model_.view.load(relaxed));
    s.track = model_.track.load(relaxed);
    s.engine = EngineId(model_.engine[s.track].load(relaxed));
    s.touchedEncoder = model_.touched.load(relaxed);
    s.padsHeld = model_.padsHeld.load(relaxed);
    const uint8_t muted = model_.muted.load(relaxed);
    const uint8_t solo = model_.solo.load(relaxed);
    s.muted = muted >> s.track & 1;
    s.mutedTracks = muted;
    s.soloTracks = solo;
    s.missingTracks = model_.missing.load(relaxed);
    for (int t = 0; t < kNumTracks; ++t) {
        s.level[t] = model_.level[t].load(relaxed);
        s.pan[t] = model_.pan[t].load(relaxed);
        s.sendB[t] = model_.sendB[t].load(relaxed);
        s.pump[t] = model_.pump[t].load(relaxed);
    }
    for (int i = 0; i < kNumFxParams; ++i) s.fx[i] = model_.fx[i].load(relaxed);
    s.fxPage = model_.fxPage.load(relaxed);
    s.soundPage = model_.soundPage.load(relaxed);
    s.perform = model_.perform.load(relaxed);
    s.throwHeld = model_.throwHeld.load(relaxed);
    s.throwPage = model_.throwPage.load(relaxed);
    s.throwAmount = model_.throwAmount.load(relaxed);
    s.padMode = PadMode(model_.padMode.load(relaxed));
    s.holding = Overlay(model_.holding.load(relaxed));
    const bool heldPage = s.holding != Overlay::None && model_.holdShown.load(relaxed);
    s.under = Overlay(model_.overlay.load(relaxed));
    s.overlay = heldPage ? s.holding : s.under;
    s.copy = {CopyWhat(model_.copyWhat.load(relaxed)), model_.copyTargets.load(relaxed),
              model_.copyAsks.load(relaxed)};
    s.waiting = model_.waiting.load(relaxed);
    s.mixAtBar = model_.mixAtBar.load(relaxed);
    s.fixedVel = model_.fixedVel.load(relaxed);
    s.fixedVelocity = model_.fixedVelocity.load(relaxed);
    s.padSensitivity = model_.padSensitivity.load(relaxed);
    s.octave = model_.octave.load(relaxed);
    s.rec = model_.rec.load(relaxed);
    s.follow = model_.follow.load(relaxed);
    s.shiftHeld = model_.shiftHeld.load(relaxed);
    s.shiftPage = model_.shiftShown.load(relaxed);
    s.eraseHeld = model_.eraseHeld.load(relaxed);
    s.noteRepeat = model_.noteRepeat.load(relaxed);
    s.repeatRate = RepeatRate(model_.repeatRate.load(relaxed));
    s.repeatGate = model_.repeatGate.load(relaxed);
    s.repeatVel = model_.repeatVel.load(relaxed);
    s.arp = model_.arp.load(relaxed);
    s.stripMode = StripMode(model_.stripMode.load(relaxed));
    s.stripEffect = model_.stripEffect.load(relaxed);
    s.stripPos = model_.stripPos.load(relaxed);
    s.masterVolume = model_.masterVolume.load(relaxed);
    s.transportFocus = model_.transportFocus.load(relaxed);
    s.lockActive = model_.lockActive.load(relaxed);
    s.stored = uiLock_.Read();
    s.eventsMode = model_.eventsMode.load(relaxed);
    s.stepHeld = model_.stepHeld.load(relaxed);
    s.stepCopied = model_.stepCopied.load(relaxed);
    s.pickHeld = model_.pickHeld.load(relaxed);
    s.pickChoice = EngineId(model_.pickChoice.load(relaxed));
    s.pickBefore = EngineId(model_.pickBefore.load(relaxed));
    if ((monad::PadsChoose(s) || s.overlay == Overlay::Engines) && s.padMode == PadMode::Step)
        s.padMode = PadMode(model_.noteMode.load(relaxed));
    s.automation = model_.automation.load(relaxed);
    s.autoSlot = model_.autoSlot.load(relaxed);
    s.stepFull = model_.stepFull.load(relaxed);
    s.pickedNote = model_.pickedNote.load(relaxed);
    s.dupHeld = model_.dupHeld.load(relaxed);
    s.asked = Action(model_.asked.load(relaxed));
    s.notice = Notice(model_.notice.load(relaxed));
    s.tracksShown = model_.tracksShown.load(relaxed);
    s.noticeScene = model_.noticeScene.load(relaxed);
    s.noticeMark = model_.noticeMark.load(relaxed);
    s.canMark = useLog_.On();
    s.macros = uiMacros_.Read();
    if (s.lockActive) FillSnapshot(s);
    for (int t = 0; t < kNumTracks; ++t) s.engines[t] = EngineId(model_.engine[t].load(relaxed));
    const Macro& macro = s.macros.macros[s.macros.selected];
    for (int i = 0; i < macro.count; ++i)
        s.macroKnobs[i] = Knob(macro.targets[i].track, macro.targets[i].slot);
    if (s.overlay == Overlay::Settings) {
        s.device.page = DevicePage(model_.settingsPage.load(relaxed));
        s.device.turning = model_.settingsTurning.load(relaxed);
        if (s.device.turning >= 0 && s.touchedEncoder < 0) s.touchedEncoder = s.device.turning;  // looks as if touched
        s.device.settings = SettingsNow();
        s.device.status = uiDevice_.Read();
        s.device.load = int(AudioLoad() * 100.0f + 0.5f);
    }
    if (s.overlay == Overlay::Recording) s.device.settings = SettingsNow();
    s.click = uint8_t(model_.click.load(relaxed));
    s.recReplaces = model_.recReplaces.load(relaxed);
    s.bank = uiBank_.Read();
    s.brain = uiBrain_.Read();
    for (int p = 0; p < kNumParams; ++p) s.params[p] = model_.params[s.track][p].load(relaxed);
    const PatternState& pat = uiPattern_.Read();
    s.pattern = &pat;
    s.selectedStep = model_.selectedStep[s.track].load(relaxed);
    s.newNote = NewNote(s.track);
    s.seqPage = model_.seqPage.load(relaxed);
    s.sampler = &uiSampler_.Read();
    s.sampling = &uiSampling_.Read();
    s.audio = &core_.ReadSnapshot();
    // Each drum of the old engine has a voice of its own.
    if ((s.audio->oneVoice >> s.track & 1) != 0 && s.engine != EngineId::DaisyDrum) s.padsHeld = PadThatSounds(s.padsHeld);
    s.learn = uiLearn_.Read();
    if (s.notice == Notice::None && s.overlay != Overlay::Song) {
        uint8_t scene = 0;
        s.notice = song::NoticeOf(s, scene);
        if (s.notice != Notice::None) s.noticeScene = scene;
    }
    // Faster than anything that blinks with the beat, and lit for longer than it is dark.
    s.learnBlink = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count() % 420 < 270;
    if (pat.playing) s.throwHeld |= pat.lane.At(s.audio->seqStep);
    // The knobs of the page show what they change. The Step page shows both values.
    if (monad::LocksKnobs(s) && s.view != View::Seq && s.overlay == Overlay::None)
        for (const StepLock& lock : pat.tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)].locks) {
            if (lock.slot < 0) continue;
            float& knob = lock.slot < kNumParams    ? s.params[lock.slot]
                          : lock.slot == kLockLevel ? s.level[s.track]
                          : lock.slot == kLockPan   ? s.pan[s.track]
                                                    : s.sendB[s.track];
            knob = lock.Value01();
        }
}

// What pushing the 4D encoder to a side can do on a page with a list, see App::MoveInList.
static void ListLights(const UiState& s, PanelState& panel) {
    const SamplerState& files = *s.sampler;
    if (s.overlay == Overlay::Browser) {
        const BrowserState& b = files.browser;
        panel.listOpen = panel.listSideways = true;
        panel.listUp = b.selected > 0;
        panel.listDown = b.selected + 1 < b.count;
        panel.listLeft = (b.filled & ((1u << b.tab) - 1)) != 0;
        panel.listRight = b.filled >> b.tab >> 1 != 0;
    } else if (s.overlay == Overlay::Engines) {
        const int place = engines::PlaceOf(s.pickChoice), count = engines::Offered(s.pickBefore);
        panel.listOpen = panel.listSideways = true;
        panel.listLeft = place > 0;
        panel.listRight = place + 1 < count;
        panel.listUp = place >= engines::kColumns;
        panel.listDown = place + engines::kColumns < count;
    } else if (s.overlay == Overlay::Snapshot) {
        const int first = snapshot::FirstRow(s);
        panel.listOpen = true;
        panel.listUp = first > 0;
        panel.listDown = first + snapshot::kRows < snapshot::MovedOnTrack(s, s.track) + snapshot::MovedShared(s);
    } else if (s.overlay == Overlay::File) {
        panel.listOpen = panel.listSideways = true;
        panel.listUp = panel.listLeft = files.project.selected > 0;
        panel.listDown = panel.listRight = files.project.selected + 1 < files.project.count;
    } else if (s.overlay == Overlay::Versions) {
        panel.listOpen = panel.listSideways = true;
        panel.listUp = files.versions.selected > 0;
        panel.listDown = files.versions.selected + 1 < files.versions.count;
    } else if (s.overlay == Overlay::Settings) {
        panel.listOpen = panel.listSideways = true;
        panel.listUp = int(s.device.page) > 0;
        panel.listDown = int(s.device.page) + 1 < int(DevicePage::Count);
    } else if (s.overlay == Overlay::Missing) {  // up and down the choices, sideways the files
        const MissingState& m = files.missing;
        panel.listOpen = panel.listSideways = true;
        panel.listUp = m.count > 0 && m.choice > 0;
        panel.listDown = m.count > 0 && m.choice < m.choiceCount;
        panel.listLeft = m.selected > 0;
        panel.listRight = m.selected + 1 < m.count;
    } else if (s.overlay == Overlay::Automation) {
        const SeqTrackPattern& track = s.pattern->tracks[s.track];
        int slots[kNumLockSlots];
        const int count = automation::RecordedSlots(track, slots);
        const int shown = automation::ShownSlot(track, s.autoSlot);
        panel.listOpen = true;  // left and right are the track
        panel.listUp = count > 0 && shown != slots[0];
        panel.listDown = count > 0 && shown != slots[count - 1];
    } else if (s.overlay == Overlay::StripEffects) {
        panel.listOpen = panel.listSideways = true;
        panel.listUp = panel.listLeft = s.stripEffect > 0;
        panel.listDown = panel.listRight = s.stripEffect + 1 < kNumStripEffects;
    } else if (s.overlay == Overlay::Learn) {
        panel.listOpen = panel.listSideways = true;
        panel.listUp = s.learn.lesson > 0;
        panel.listDown = s.learn.lesson + 1 < kNumLessons;
    } else if (s.overlay == Overlay::Name) {  // the cursor
        panel.listOpen = panel.listSideways = true;
        panel.listLeft = !files.naming.busy && files.naming.place > 0;
        panel.listRight = !files.naming.busy && files.naming.place < NameLength(files.naming);
    } else if (s.overlay == Overlay::None && s.view == View::Sampler) {
        panel.listOpen = true;
        panel.listUp = files.selectedFile > 0;
        panel.listDown = files.selectedFile + 1 < files.fileCount;
    }
}

PanelState App::PanelFor(const UiState& s) {
    const auto relaxed = std::memory_order_relaxed;
    const PatternState& pat = *s.pattern;
    PanelState panel;
    panel.view = int(s.view);
    panel.track = s.track;
    panel.engine = s.engine;
    panel.touchedEncoder = s.touchedEncoder;
    panel.mutedTracks = s.mutedTracks;
    panel.soloTracks = s.soloTracks;
    panel.padMode = s.padMode;
    panel.overlay = s.overlay;
    panel.fixedVel = s.fixedVel;
    panel.octave = uint8_t(s.octave);
    panel.rec = s.rec;
    if (s.sampling) {
        const SamplingState& r = *s.sampling;
        panel.take = r.take;
        panel.canRecord = r.take == SamplingState::Take::Waiting || r.take == SamplingState::Take::Recording ||
                          (r.take == SamplingState::Take::None && r.room > 0 &&
                           (r.source != RecordSource::LineIn || !r.inputFailed));
    }
    panel.follow = s.follow;
    panel.eraseHeld = s.eraseHeld;
    panel.noteRepeat = s.noteRepeat;
    panel.repeatRate = s.repeatRate;
    panel.repeatGate = s.repeatGate;
    panel.repeatVel = s.repeatVel;
    panel.stripMode = s.stripMode;
    panel.stripFromLeft = s.stripEffect > 0;
    panel.stripPos = s.stripPos;
    panel.perform = s.perform;
    panel.throwHeld = s.throwHeld;
    panel.throwPage = s.throwPage;
    panel.throwLane = s.pattern->lane.Any();
    panel.throwAmount = s.throwAmount;
    panel.masterVolume = s.masterVolume;
    panel.transportFocus = s.transportFocus;
    panel.lockActive = s.lockActive;
    panel.eventsMode = s.eventsMode;
    panel.padsChoose = monad::PadsChoose(s);
    panel.stepHeld = s.stepHeld;
    panel.automation = s.automation;
    panel.macroAssign = s.macros.assigning;
    panel.dupHeld = s.dupHeld;
    panel.shiftHeld = s.shiftHeld;
    panel.shiftKeys = s.shiftHeld && HasShiftActions(s.overlay, s.view);
    panel.holding = s.holding;
    panel.missingTracks = s.missingTracks;
    panel.copyTargets = s.copy.changes;
    panel.copyAsks = s.asked == Action::CopySound ? s.copy.asks : int8_t(-1);
    panel.waitingTracks = uint8_t(s.waiting.muteMask | s.waiting.soloMask);
    panel.waitingMute = s.waiting.muteMask != 0;
    panel.waitingSolo = s.waiting.soloMask != 0;
    if (s.holding != Overlay::None && s.overlay != s.holding) {  // the keys work before the page shows
        UiState held = s;
        held.overlay = s.holding;
        for (int i = 0; i < kActionKeys; ++i) panel.keys[i] = ActionKeyOf(held, i);
    } else {
        for (int i = 0; i < kActionKeys; ++i) panel.keys[i] = ActionKeyOf(s, i);
    }
    panel.performHeld = model_.performHeld.load(relaxed);
    panel.padsHeld = s.padsHeld;
    if (s.overlay == Overlay::Name) panel.namePad = int8_t(NamePadOf(s.sampler->naming));
    if (s.shiftHeld) {
        panel.shiftPads = WorkingShiftPads(s);
        panel.shiftOffered = OfferedShiftPads(s);
        panel.shiftButtons = WorkingShiftButtons(s);
    }
    ListLights(s, panel);
    panel.learning = s.learn.On();
    panel.learnKeys = panel.learning && s.learn.keys;
    if (s.learn.phase == LearnState::Phase::Do) panel.learnTarget = s.learn.target;
    panel.learnBlink = s.learnBlink;
    panel.canPreview = s.overlay == Overlay::Browser && s.sampler->browser.count > 0;
    panel.activePat = s.bank.activePat[s.track];
    panel.queuedPat = s.bank.queuedPat[s.track];
    panel.filledPats = s.bank.filledMask[s.track];
    panel.activeScene = s.bank.activeScene;
    panel.queuedScene = s.bank.queuedScene;
    panel.filledScenes = s.bank.sceneFilledMask;
    panel.songChain = s.bank.songChain;
    panel.brain = s.brain;
    panel.playing = pat.playing;
    panel.seqStep = s.audio->seqStep;
    panel.seqShift = s.audio->trackShift[s.track];
    panel.seqLength = pat.tracks[s.track].length;
    panel.seqSelectedStep = uint8_t(s.selectedStep);
    panel.seqStepNote = uint8_t(seq::NoteOf(s, pat.tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)]));
    const SeqStep& chosen = pat.tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)];
    panel.stepNoteCount = uint8_t(chosen.active ? NoteCount(chosen) : 0);
    for (int i = 0; i < panel.stepNoteCount; ++i) panel.stepNotes[i] = NoteAt(chosen, i).note;
    panel.seqPage = uint8_t(s.seqPage);
    panel.seqPages = uint8_t(PageCount(pat.tracks[s.track]));
    for (int i = 0; i < kPageSteps; ++i) {
        const SeqStep& step = pat.tracks[s.track].steps[s.seqPage * kPageSteps + i];
        if (step.active) panel.seqActiveMask |= uint16_t(1u << i);
        if (LockCount(step) > 0) panel.seqLockMask |= uint16_t(1u << i);
    }
    const int shown = s.overlay == Overlay::Automation ? automation::ShownSlot(pat.tracks[s.track], s.autoSlot) : -1;
    if (shown >= 0) {
        for (int i = 0; i < kPageSteps; ++i)
            if (FindLock(pat.tracks[s.track].steps[s.seqPage * kPageSteps + i], shown))
                panel.autoMask |= uint16_t(1u << i);
        const StepLock* lock = FindLock(pat.tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)], shown);
        if (s.stepHeld && lock) panel.autoStrip = lock->Value01();
    }
    for (int i = 0; i < kNumEncoders; ++i) {
        const theme::Knob knob = Ui::KnobOf(s, i);
        panel.encoders[i] = knob.value;
        std::snprintf(panel.knobNames[i], sizeof panel.knobNames[i], "%s", knob.name);
    }

    const auto now = Clock::now();
    const uint32_t taps = model_.taps.load(relaxed);
    if (taps != shownTaps_) tapShownUntil_ = now + kTapShown;
    shownTaps_ = taps;
    panel.tapped = now < tapShownUntil_;
    // Without the sequencer the lights blink at its tempo too.
    const double beats = std::chrono::duration<double>(now.time_since_epoch()).count() * double(pat.bpm) / 60.0;
    panel.beat = pat.playing ? panel.seqStep % 4 < 2 : beats - std::floor(beats) < 0.5;
    return panel;
}

void App::UiLoop() {
    auto next = Clock::now();
    int connection = 0;
    while (running_) {
        const int now = mk3_.Connection();
        if (now != connection) ui_.Invalidate();
        connection = now;

        UiState s;
        ReadUi(s);
        useLog_.Frame(s);
        // Without a controller every transfer would fail, and every frame would be drawn in full.
        if (connection != 0) ui_.Render(s, mk3_);
        mk3_.ShowPanel(PanelFor(s));

        next = std::max(next + kFrameTime, Clock::now());
        std::this_thread::sleep_until(next);
    }
}

}  // namespace monad
