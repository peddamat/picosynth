// LEARN: plays the lessons of Lessons.cpp on the instrument itself. Everything keeps working as always; this only
// watches, says which control comes next, and lets it blink. All on the input thread.
//
// The song of the user is put aside when the first lesson starts and comes back when the page is left. Until then the
// copy of unsaved work, and what the next start opens, are about that song and not about the lesson.
#include "app/App.h"

#include <cstring>

#include "ui/BrowserView.h"
#include "ui/SnapshotView.h"

namespace monad {

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kPraise = std::chrono::milliseconds(900), kPraiseLong = std::chrono::milliseconds(1700);
constexpr auto kTurned = std::chrono::milliseconds(450);  // a knob is where the user wants it
constexpr auto kLetGo = std::chrono::milliseconds(130);   // SHOW ME: how long a button is down

// What the user does, and not what a resting hand or a passing mouse does.
bool IsUse(const InputEvent& e) {
    switch (e.type) {
        case InputEvent::Type::Button: return e.value >= 0.5f;
        case InputEvent::Type::PadHit:
        case InputEvent::Type::StripTouch: return e.value > 0.0f;
        case InputEvent::Type::EncoderTurn:
        case InputEvent::Type::NavTurn: return e.value != 0.0f;
        default: return false;
    }
}

bool IsPress(const InputEvent& e, Button b) {
    return e.type == InputEvent::Type::Button && e.index == uint8_t(b) && e.value >= 0.5f;
}

}  // namespace

// --- What is there ---

LearnFacts App::LearnNow() {
    const auto relaxed = std::memory_order_relaxed;
    LearnFacts f;
    f.view = View(model_.view.load(relaxed));
    f.page = Overlay(model_.overlay.load(relaxed));
    // The page of a held step belongs to SEQ, and closes with the pad.
    if (f.page == Overlay::Step && model_.stepHeld.load(relaxed) && !model_.eventsMode.load(relaxed)) f.page = Overlay::None;
    f.track = model_.track.load(relaxed);
    f.held = hold_.Any() ? int(hold_.Top()) : performHeld_ ? int(Button::StripPerform) : HeldPageButton() >= 0 ? HeldPageButton()
             : shiftHeld_ ? int(Button::Shift) : -1;
    f.mode = PadMode(model_.padMode.load(relaxed));
    f.playing = pattern_.playing;
    f.rec = model_.rec.load(relaxed);
    f.automation = model_.automation.load(relaxed);
    f.lock = lockActive_;
    f.events = PadsChoose();
    f.chain = bank_.songChain;
    f.bpm = pattern_.bpm;
    f.muted = model_.muted.load(relaxed);
    f.newNote = NewNote(f.track);
    f.octave = model_.octave.load(relaxed);
    f.scale = brain_.scale;
    f.kit = IsKit(EngineId(model_.engine[0].load(relaxed)));
    f.oneBar = pattern_.tracks[0].length == 16 && pattern_.tracks[1].length == 16;
    f.moreKnobs = model_.soundPage.load(relaxed) == 1;
    f.assigning = macros_.assigning;
    f.single = model_.eventsMode.load(relaxed);
    f.atBar = model_.mixAtBar.load(relaxed);
    f.copyPattern = CopyWhat(model_.copyWhat.load(relaxed)) == CopyWhat::Pattern;
    f.leading = brain_.leading;
    f.moved = f.page == Overlay::Snapshot && snapshot::Moved(SnapshotNow()) > 0;
    f.step = model_.selectedStep[f.track].load(relaxed);
    f.stepDown = stepOwner_ >= 0 ? stepPads_[stepOwner_].step : -1;
    for (int t = 0; t < kNumTracks; ++t) {
        for (int i = 0; i < 16; ++i)
            if (pattern_.tracks[t].steps[i].active) f.on[t] |= uint16_t(1u << i);
        f.pattern[t] = bank_.activePat[t];
        f.next[t] = bank_.queuedPat[t] >= 0 ? uint8_t(bank_.queuedPat[t]) : bank_.activePat[t];
        f.filled[t] = bank_.filledMask[t];
    }
    f.scene = bank_.activeScene;
    f.editScene = bank_.editScene;
    f.scenes = bank_.sceneFilledMask;
    f.inSong = bank_.sceneInSong;
    f.sceneBars = bank_.sceneBars[f.scene & (kNumScenes - 1)];
    const SeqTrackPattern &beat = pattern_.tracks[0], &bass = pattern_.tracks[1];
    for (const SeqStep& step : bass.steps)
        if (const StepLock* const lock = FindLock(step, kCutoff)) {
            f.bassLow = std::min(f.bassLow, lock->Value01());
            f.bassHigh = std::max(f.bassHigh, lock->Value01());
            ++f.bassMoves;
        }
    f.bassNote11 = bass.steps[10].note;
    f.rollRepeats = beat.steps[14].active ? beat.steps[14].ratchet : 0;
    f.bassCutoff = Knob(1, kCutoff);
    f.bassReso = Knob(1, kReso);
    f.bassLevel = Knob(1, kLockLevel);
    f.bassNamed = soundName_[1][0] != 0;
    f.chordEcho = Knob(2, kLockSendB);
    f.chordPump = model_.pump[2].load(relaxed);
    f.fxPage = model_.fxPage.load(relaxed);
    f.tab = sampler_.browser.tab;
    f.bassSounds = (FilledTabs() >> BrowserState::Bass & 1) != 0;
    f.filters = browser::HasFilter(sampler_.browser.tab);
    f.trying = audition_.open && (audition_.pending || audition_.wanted);
    const FileList& list = loader_.Projects();
    for (int i = 0; i < list.count && f.demo < 0; ++i)
        if (std::strcmp(list.files[i].name, kLessonDemo) == 0) f.demo = i;
    f.project = selectedProject_;
    f.demoOpen = std::strcmp(projectName_, kLessonDemo) == 0 && !projectBusy_;
    f.saved = learn_.ownFile && !projectBusy_;
    f.hits = learn_.hits;
    f.moves = learn_.moves;
    f.wrote = learn_.wrote;
    const PatternHistory* const bassHistory = HistoryOf(1);  // none if it is about another pattern than the one that plays
    f.bassUndo = bassHistory && bassHistory->UndoCount() > 0;
    f.throwsDone = learn_.throwsDone;
    f.throwing = (throwPads_ & 0xFFFFu) != 0;
    f.heard = learn_.heard;
    return f;
}

// What the step needs next: the control, the words, and the button that has to be held with it.
App::LearnHint App::HintNow(const LearnFacts& now) const {
    const LearnStep& step = LessonAt(learn_.lesson).steps[size_t(learn_.step)];
    const char* const why = step.tells ? step.tells(now) : step.why;
    LearnHint hint{step.target, step.say, why, step.held};
    if (step.done(now, learn_.start)) {  // it only waits for the hand to rest, so nothing asks to go on
        hint.target = {};
        return hint;
    }
    const char* const lost = WhatIsLost(learn_.lesson, learn_.step, now);
    LearnAim aim = step.aim;
    if (lost) {
        const Button key = learn_.keys ? Button(int(Button::Action1) + 2) : Button::Select;
        hint = {{LearnTarget::Kind::Press, key, 0, 0, 0},
                learn_.keys ? "Press the key START OVER" : "Press SELECT, and then START OVER", lost, -1};
        aim = nullptr;
    }
    for (const LearnNeed& need : step.needs) {
        if (lost || need.ok(now, learn_.start)) continue;
        // What is missing is explained by the step itself, so its reason stays.
        hint = {need.target, need.say, why, need.held};
        aim = need.aim;
        break;
    }
    // Something gives knobs or pads another meaning than the step says.
    const auto instead = [&hint, &aim](Button b, const char* say) {
        hint = {{LearnTarget::Kind::Press, b, 0, 0, 0}, say, hint.why, -1};
        aim = nullptr;
    };
    const bool turns = hint.target.kind == LearnTarget::Kind::Turn && now.page == Overlay::None;
    // EVENTS comes back to its page first, and the next press leaves it.
    if (now.single && (turns || (now.events && step.target.kind == LearnTarget::Kind::Turn))) {
        instead(Button::Events, "Press EVENTS, to leave the single notes");
    } else if (turns && now.assigning) {
        instead(Button::Macro, "Press MACRO to put it away");
    } else if (turns && now.moreKnobs && now.view == View::Sound) {
        instead(Button(int(Button::Action1) + 2), "Press the key MORE KNOBS");
    } else if (hint.target.kind == LearnTarget::Kind::Hit && hint.held < 0 && now.leading && now.page == Overlay::Pad) {
        instead(Button(int(Button::Action1) + 3), "Press the key LEAD, to play notes again");
    } else if (hint.held == int(Button::Mute) && now.held == hint.held && now.atBar) {
        instead(Button(int(Button::Action1) + 1), "Press the key NOW, so that nothing waits");
        hint.held = int(Button::Mute);
    }
    if (performLatched_ && hint.held != int(Button::StripPerform)) {
        hint = {{LearnTarget::Kind::Press, Button::StripPerform, 0, 0, 0}, "Press PERFORM to put it away", hint.why, -1};
    } else if (now.held >= 0 && now.held != hint.held) {
        hint = {{LearnTarget::Kind::LetGo, Button(now.held), 0, 0, 0}, LetGoText(now.held), hint.why, -1};
    } else if (hint.held >= 0 && now.held != hint.held) {
        // The whole sentence stays. It begins with this button.
        hint.target = {LearnTarget::Kind::Hold, Button(hint.held), 0, 0, 0};
    } else if (aim) {
        hint.target = aim(now, learn_.start);
    }
    // Those keys are covered by the ones of the lesson.
    if (!lost && learn_.keys && hint.target.kind == LearnTarget::Kind::Press && hint.target.button >= Button::Action1 &&
        hint.target.button <= Button::Action4)
        hint = {{LearnTarget::Kind::Press, Button::Select, 0, 0, 0}, "Press SELECT, to put these keys away", hint.why, -1};
    // A step that is about such a key says it itself, with what the view is for.
    const char* const twin = TwinText(hint.target);
    if (twin && !TwinText(step.target)) hint.why = twin;
    return hint;
}

void App::PublishLearn(const LearnFacts* now) {
    const Learning& l = learn_;
    LearnState s;
    s.phase = l.phase;
    s.lessons = kLessonInfo;
    s.lesson = uint8_t(l.lesson);
    s.finished = uint16_t(model_.lessonsDone.load(std::memory_order_relaxed));
    s.after = l.after;
    s.songKept = l.kept != nullptr;
    s.keys = l.keys;
    s.showing = l.show.on;
    if (InLesson()) {
        const std::vector<LearnStep>& steps = LessonAt(l.lesson).steps;
        const LearnStep& step = steps[size_t(l.step)];
        s.step = uint8_t(l.step);
        s.steps = uint8_t(steps.size());
        s.left = step.target.kind == LearnTarget::Kind::Turn && step.target.knob >= kNumEncoders / 2;
        if (l.phase == LearnState::Phase::Done) {
            s.say = step.got ? step.got : "Good";
        } else if (now) {
            const LearnHint hint = HintNow(*now);
            s.say = hint.say;
            s.why = hint.why;
            s.target = hint.target;
            s.held = int8_t(hint.held);
        }
    }
    uiLearn_.Back() = s;
    uiLearn_.Publish();
}

// --- The song of a lesson, and that of the user ---

std::unique_ptr<ProjectData> App::LessonSong(int lesson) const {
    auto p = std::make_unique<ProjectData>();
    for (int t = 0; t < kNumTracks; ++t)
        for (int i = 0; i < kNumParams; ++i) p->tracks[t].params[i] = DefaultParam(p->tracks[t].engine, t, i);
    std::fill(p->scenes, p->scenes + kNumScenes, EmptyScene());
    struct Part {
        EngineId engine;
        const char* name;
    };
    static constexpr Part kParts[4] = {{EngineId::Kit, "909 Classic"},
                                       {EngineId::DaisyVa, "Rubber Line"},
                                       {EngineId::Plaits, "Wide Chord"},
                                       {EngineId::MsfaDx7, "Soft Tines"}};
    for (int t = 0; t < 4; ++t) {
        if (t == 1 && !LessonAt(lesson).bassSound) continue;  // the lesson is about choosing one
        const Sound* sound = nullptr;
        for (const Sound& s : factory_.sounds)
            if (s.engine == kParts[t].engine && s.name == kParts[t].name) sound = &s;
        if (!sound) continue;
        ProjectTrack& track = p->tracks[t];
        track.engine = sound->engine;
        for (int i = 0; i < kNumParams; ++i)
            if (i != kFxSend) track.params[i] = sound->params[i];
        track.trim = sound->trim;
        track.hasPatch = sound->hasPatch;
        track.patch = sound->patch;
        std::snprintf(track.sound, sizeof track.sound, "%s", sound->name.c_str());
    }
    WriteLessonNotes(LessonAt(lesson), *p);
    return p;
}

void App::KeepSong() {
    if (learn_.kept) return;
    const auto relaxed = std::memory_order_relaxed;
    auto kept = std::make_unique<Learning::Kept>();
    kept->project = CollectProject();
    kept->project.fromNewer = projectFromNewer_;
    std::memcpy(kept->name, projectName_, sizeof kept->name);
    kept->saved = savedProject_;
    kept->fromNewer = projectFromNewer_;
    kept->skipped = skipped_;
    kept->view = model_.view.load(relaxed);
    kept->track = model_.track.load(relaxed);
    kept->fxPage = model_.fxPage.load(relaxed);
    kept->soundPage = model_.soundPage.load(relaxed);
    kept->octave = model_.octave.load(relaxed);
    kept->padMode = model_.padMode.load(relaxed);
    kept->noteMode = model_.noteMode.load(relaxed);
    kept->stripMode = model_.stripMode.load(relaxed);
    kept->solo = model_.solo.load(relaxed);
    kept->copyWhat = model_.copyWhat.load(relaxed);
    kept->follow = model_.follow.load(relaxed);
    kept->mixAtBar = model_.mixAtBar.load(relaxed);
    kept->lockActive = lockActive_;
    kept->lock = lock_;
    learn_.kept = std::move(kept);
    loader_.SetAside(true);
    recovery_.pending = true;  // the last changes too, see ServiceRecovery
}

void App::RestoreSong() {
    const auto relaxed = std::memory_order_relaxed;
    const std::unique_ptr<Learning::Kept> kept = std::move(learn_.kept);
    QuietModes();
    StopListening();
    ApplyProject(kept->project);
    std::memcpy(projectName_, kept->name, sizeof projectName_);
    if (kept->name[0]) std::memcpy(selectedProjectName_, kept->name, sizeof selectedProjectName_);
    savedProject_ = kept->saved;
    projectFromNewer_ = kept->fromNewer;
    skipped_ = kept->skipped;
    model_.view.store(kept->view, relaxed);
    model_.fxPage.store(kept->fxPage, relaxed);
    model_.soundPage.store(kept->soundPage, relaxed);
    model_.octave.store(kept->octave, relaxed);
    model_.padMode.store(kept->padMode, relaxed);
    model_.noteMode.store(kept->noteMode, relaxed);
    model_.stripMode.store(kept->stripMode, relaxed);
    model_.copyWhat.store(kept->copyWhat, relaxed);
    model_.follow.store(kept->follow, relaxed);
    model_.mixAtBar.store(kept->mixAtBar, relaxed);
    model_.solo.store(kept->solo, relaxed);
    SyncTrackMutes();
    lock_ = kept->lock;
    uiLock_.Back() = lock_;
    uiLock_.Publish();
    SetLockActive(kept->lockActive);
    SelectTrack(kept->track);
    seenProjects_ = 0;  // the list stands on it again
    sampler_.project.status = ProjectState::Status::Idle;
    loader_.SetAside(false);
    PublishBank();
    PublishSampler();
}

// Everything that changes what pads and knobs do. Buttons that are held stay held.
void App::QuietModes() {
    const auto relaxed = std::memory_order_relaxed;
    pageHold_ = {};  // letting go must not bring back what was there before
    EndStepHold();
    SetEventsMode(false);
    StopAutomation();
    model_.automation.store(false, relaxed);
    model_.rec.store(false, relaxed);
    performLatched_ = false;
    ServicePerform();
    macros_.assigning = false;
    bank_.queuedScene = -1;
    if (Overlay(model_.overlay.load(relaxed)) != Overlay::None) {
        model_.overlay.store(uint8_t(Overlay::None), relaxed);
        SyncSoundPage();
        SyncEngines();
    }
}

void App::StartLesson(int lesson) {
    if (projectBusy_ || lesson < 0 || lesson >= kNumLessons) return;
    const auto relaxed = std::memory_order_relaxed;
    StopShow();
    QuietModes();
    KeepSong();
    const Lesson& data = LessonAt(lesson);
    sampler_.browser.loadKnobs = sampler_.browser.autoPreview = true;
    sampler_.browser.tab = BrowserState::All;
    sampler_.browser.filter = 0;
    StartUnnamed(*LessonSong(lesson), ProjectState::Status::New);
    model_.view.store(int(data.view), relaxed);
    model_.padMode.store(uint8_t(data.pads), relaxed);
    model_.noteMode.store(uint8_t(data.pads), relaxed);
    model_.octave.store(2, relaxed);
    model_.fxPage.store(0, relaxed);
    model_.soundPage.store(0, relaxed);
    model_.throwPage.store(0, relaxed);
    model_.copyWhat.store(uint8_t(CopyWhat::Pattern), relaxed);
    model_.mixAtBar.store(false, relaxed);
    model_.follow.store(true, relaxed);
    for (int t = 0; t < kNumTracks; ++t) model_.selectedStep[t].store(7, relaxed);
    SelectTrack(data.track);
    PublishBank();
    learn_.lesson = lesson;
    learn_.ownFile = learn_.keys = learn_.after = false;
    EnterStep(0);
}

// Steps whose result is there already are passed over, as long as they say so without looking back.
void App::EnterStep(int step) {
    Learning& l = learn_;
    const std::vector<LearnStep>& steps = LessonAt(l.lesson).steps;
    l.hits = 0;
    l.moves = l.throwsDone = l.heard = 0;
    l.wrote = -1;
    l.lastPosition = core_.SeqStep();
    l.start = LearnNow();
    while (step < int(steps.size()) &&
           ((steps[size_t(step)].skip && steps[size_t(step)].skip(l.start, l.start)) ||
            steps[size_t(step)].done(l.start, l.start)))
        ++step;
    if (step >= int(steps.size())) {
        FinishLesson(true);
        return;
    }
    l.step = step;
    l.phase = LearnState::Phase::Do;
    PublishLearn(&l.start);
}

// Back to the list. The song of the lesson goes on until another one starts or the page is left.
void App::FinishLesson(bool finished) {
    const auto relaxed = std::memory_order_relaxed;
    Learning& l = learn_;
    StopShow();
    QuietModes();
    l.keys = false;
    l.after = finished;
    if (finished) {
        const int done = model_.lessonsDone.load(relaxed) | 1 << l.lesson;
        model_.lessonsDone.store(done, relaxed);
        // On to the next one that is not done yet.
        for (int i = 1; i <= kNumLessons; ++i)
            if ((done >> ((l.lesson + i) % kNumLessons) & 1) == 0) {
                l.lesson = (l.lesson + i) % kNumLessons;
                break;
            }
    }
    l.phase = LearnState::Phase::Choose;
    model_.overlay.store(uint8_t(Overlay::Learn), relaxed);
    PublishLearn(nullptr);
}

void App::OpenLearn() {
    Learning& l = learn_;
    const int done = model_.lessonsDone.load(std::memory_order_relaxed);
    if (l.phase == LearnState::Phase::Off)
        for (int i = kNumLessons - 1; i >= 0; --i)
            if ((done >> i & 1) == 0) l.lesson = i;
    l.phase = LearnState::Phase::Choose;
    model_.learnShown.store(true, std::memory_order_relaxed);
    model_.overlay.store(uint8_t(Overlay::Learn), std::memory_order_relaxed);
    PublishLearn(nullptr);
}

void App::SelectLesson(int direction) {
    learn_.lesson = std::min(kNumLessons - 1, std::max(0, learn_.lesson + direction));
    PublishLearn(nullptr);
}

void App::LearnAction(Action action) {
    Learning& l = learn_;
    const bool page = Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Learn;
    switch (action) {
        case Action::StartLesson:
            if (page) StartLesson(l.lesson);
            break;
        case Action::CloseLearn:
            if (page) model_.overlay.store(uint8_t(Overlay::None), std::memory_order_relaxed);
            break;
        case Action::ShowStep:
            if (!InLesson()) break;
            l.keys = false;
            l.show.on = true;
            l.show.next = Clock::now() + kLetGo;
            break;
        case Action::SkipStep:
            if (!InLesson()) break;
            StopShow();
            EnterStep(l.step + 1);
            break;
        case Action::RestartLesson:
            if (InLesson()) StartLesson(l.lesson);
            break;
        case Action::EndLesson:
            if (InLesson()) FinishLesson(false);
            break;
        default: break;
    }
}

// --- Input ---

// True if the event was for LEARN. Before everything else, so that its keys work on every page.
bool App::HandleLearn(const InputEvent& e) {
    Learning& l = learn_;
    const auto relaxed = std::memory_order_relaxed;
    const Overlay page = Overlay(model_.overlay.load(relaxed));
    if (page == Overlay::NoCard || page == Overlay::Goodbye) return false;
    if (l.show.on && IsUse(e)) StopShow();  // the hands of the user go first
    if (IsPress(e, Button::Select) && (shiftHeld_ || InLesson() || page == Overlay::Learn)) {
        WatchShift(e);
        if (InLesson() && !shiftHeld_) {
            l.keys = !l.keys;
        } else if (InLesson()) {
            FinishLesson(false);
        } else if (page == Overlay::Learn) {
            LearnAction(Action::CloseLearn);
        } else {
            OpenLearn();
        }
        return true;
    }
    const bool key = e.type == InputEvent::Type::Button && e.index >= uint8_t(Button::Action1) &&
                     e.index <= uint8_t(Button::Action4);
    if (InLesson() && l.keys && key) {
        if (e.value >= 0.5f) LearnAction(LessonKey(e.index - int(Button::Action1)));
        return true;
    }
    if (page != Overlay::Learn) return false;
    switch (e.type) {
        case InputEvent::Type::NavTurn:
            if (e.value != 0.0f) SelectLesson(e.value > 0.0f ? 1 : -1);
            return true;
        case InputEvent::Type::EncoderTurn: return true;  // the page has none
        case InputEvent::Type::Button:
            if (key && hold_.Any()) return false;  // they belong to the page of the held button
            if (key || e.index == uint8_t(Button::NavPush)) {
                if (e.value < 0.5f) return true;
                LearnAction(e.index == uint8_t(Button::NavPush)
                                ? Action::StartLesson
                                : ActionOf(Overlay::Learn, View::Sound, e.index - int(Button::Action1), false));
                return true;
            }
            // The 4D encoder pushed to a side.
            if (e.index >= uint8_t(Button::PrevTrack) && e.index <= uint8_t(Button::OctaveUp)) {
                const bool up = e.index == uint8_t(Button::OctaveUp), down = e.index == uint8_t(Button::OctaveDown);
                if (e.value >= 0.5f && (up || down)) SelectLesson(up ? -1 : 1);
                return true;
            }
            return false;
        default: return false;
    }
}

// After Handle: what a step counts.
void App::WatchLearn(const InputEvent& e) {
    if (!InLesson()) return;
    Learning& l = learn_;
    switch (e.type) {
        case InputEvent::Type::PadHit:
            if (e.value > 0.0f && !shiftHeld_) l.hits |= uint16_t(1u << (e.index & 15));
            if (e.value > 0.0f && !shiftHeld_ && !eraseHeld_ && !dupHeld_ && PadsChoose() && model_.track == 1)
                l.wrote = model_.selectedStep[1];
            if (e.value <= 0.0f && PerformActive()) ++l.throwsDone;
            break;
        case InputEvent::Type::NavTurn: ++l.moves;  // and a turn
            [[fallthrough]];
        case InputEvent::Type::EncoderTurn: l.turnedAt = Clock::now(); break;
        default: break;
    }
}

void App::ServiceLearn() {
    Learning& l = learn_;
    const auto relaxed = std::memory_order_relaxed;
    const Overlay page = Overlay(model_.overlay.load(relaxed));
    if (l.phase == LearnState::Phase::Off) return;
    if (l.phase == LearnState::Phase::Choose) {
        // Whatever has closed the page. A file that is on its way belongs to the lesson, so it arrives first.
        if (page == Overlay::Learn || page == Overlay::Goodbye || projectBusy_) return;
        l.phase = LearnState::Phase::Off;
        l.after = false;
        if (l.kept) RestoreSong();
        PublishLearn(nullptr);
        return;
    }
    const uint32_t position = core_.SeqStep();
    const int played = int(position - l.lastPosition);
    if (pattern_.playing && played > 0 && played < 64) l.heard += played;
    l.lastPosition = position;

    const auto now = Clock::now();
    const LearnStep& step = LessonAt(l.lesson).steps[size_t(l.step)];
    if (l.phase == LearnState::Phase::Done) {
        if (now - l.doneAt >= (step.got ? kPraiseLong : kPraise)) EnterStep(l.step + 1);
        return;
    }
    const LearnFacts facts = LearnNow();
    const bool turns = step.target.kind == LearnTarget::Kind::Turn || step.target.kind == LearnTarget::Kind::TurnNav;
    const bool done = step.done(facts, l.start);
    if (done && (!turns || now - l.turnedAt >= kTurned)) {
        StopShow();
        l.phase = LearnState::Phase::Done;
        l.doneAt = now;
    } else if (l.show.on && !done) {
        ShowStep(HintNow(facts));
    }
    PublishLearn(&facts);
}

// --- SHOW ME ---

// As if it had been done on the controller.
void App::Pretend(const InputEvent& e) {
    Handle(e);
    KeepHistory(&e);
    KeepSounds(&e);
    WatchLearn(e);
}

void App::StopShow() {
    Learning::Show show = learn_.show;
    learn_.show = {};
    const auto up = [this](int button) {
        if (button >= 0) Pretend({InputEvent::Type::Button, uint8_t(button), 0.0f});
    };
    const auto release = [this](int pad) {
        if (pad >= 0) Pretend({InputEvent::Type::PadHit, uint8_t(pad), 0.0f});
    };
    up(show.tapButton);
    release(show.tapPad);
    release(show.pad);
    up(show.button);
}

void App::ShowStep(const LearnHint& hint) {
    using Kind = LearnTarget::Kind;
    Learning::Show& show = learn_.show;
    const auto now = Clock::now();
    const auto after = [&](int ms) { show.next = now + std::chrono::milliseconds(ms); };
    const auto button = [this](Button b, bool down) { Pretend({InputEvent::Type::Button, uint8_t(b), down ? 1.0f : 0.0f}); };
    if ((show.tapButton >= 0 || show.tapPad >= 0) && now >= show.up) {
        if (show.tapButton >= 0) button(Button(show.tapButton), false);
        if (show.tapPad >= 0) Pretend({InputEvent::Type::PadHit, uint8_t(show.tapPad), 0.0f});
        show.tapButton = show.tapPad = -1;
        return;
    }
    if (now < show.next) return;
    const LearnTarget& t = hint.target;
    int pad = 0;
    while (pad < 15 && (t.pads >> pad & 1) == 0) ++pad;
    switch (t.kind) {
        case Kind::None: break;
        case Kind::Press:
        case Kind::PushNav:
            show.tapButton = int(t.kind == Kind::PushNav ? Button::NavPush : t.button);
            show.up = now + kLetGo;
            after(900);
            button(Button(show.tapButton), true);
            break;
        case Kind::Hold:
            if (show.button == int(t.button)) break;  // it is down, and counts as held in a moment
            show.button = int(t.button);
            after(700);
            button(t.button, true);
            break;
        case Kind::LetGo:
            show.button = -1;
            after(400);
            button(t.button, false);
            break;
        case Kind::Hit:
            show.tapPad = pad;
            show.up = now + kLetGo;
            after(450);
            Pretend({InputEvent::Type::PadHit, uint8_t(pad), 0.8f});
            break;
        case Kind::HoldPad:
            show.pad = pad;
            after(900);
            Pretend({InputEvent::Type::PadHit, uint8_t(pad), 0.8f});
            break;
        case Kind::LetGoPad:
            show.pad = -1;
            after(400);
            Pretend({InputEvent::Type::PadHit, uint8_t(pad), 0.0f});
            break;
        case Kind::Turn: {
            // Where either way will do, it goes up and down.
            const int way = t.way != 0 ? t.way : show.turns / 12 % 2 == 0 ? 1 : -1;
            ++show.turns;
            after(90);
            Pretend({InputEvent::Type::EncoderTurn, t.knob, float(way) * 0.026f});
            break;
        }
        case Kind::TurnNav:
            after(260);
            Pretend({InputEvent::Type::NavTurn, 0, t.way < 0 ? -1.0f : 1.0f});
            break;
    }
}

// --- For the rest of the program ---

bool App::SongUnsaved() const {
    return learn_.kept ? WriteProject(learn_.kept->project) != learn_.kept->saved : Unsaved();
}

}  // namespace monad
