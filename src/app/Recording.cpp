// REC: what is played on the pads becomes notes of the pattern, with their timing. The rules are in docs/FEEL_PLAN.md.
#include <algorithm>
#include <cmath>

#include "app/App.h"
#include "engine/HitTime.h"
#include "engine/Limiter.h"
#include "ui/RecordingView.h"

namespace monad {

void App::SetRec(bool on) {
    const auto relaxed = std::memory_order_relaxed;
    if (on == model_.rec.load(relaxed)) return;
    model_.rec.store(on, relaxed);
    if (on) {
        // What REC waits for is in the title, and must not be covered by what was said before.
        if (Notice(model_.notice.load(relaxed)) == Notice::Pads) model_.notice.store(uint8_t(Notice::None), relaxed);
        if (model_.eventsMode.load(relaxed)) SetEventsMode(false);  // there the pads choose the note of a step
        for (Replacing& r : replacing_) r = {};
    } else if (pattern_.playing) {
        // The song has waited, and goes on: the scene counts its bars from the next one.
        sceneStartStep_ = (core_.SeqStep() / 16u + 1u) * 16u;
        PublishBank();
    }
}

// The steps count from here, so nothing that was played by hand before may silence one of them.
void App::StepsStartNow(int countIn) {
    pattern_.played = {};
    pattern_.countIn = uint8_t(countIn);
    playStarted_ = eventAt_;
}

bool App::CountingIn() {
    if (!pattern_.playing || pattern_.countIn == 0) return false;
    const SeqTime& time = core_.ReadTime();
    return !time.playing || time.position < 0.0;
}

void App::ToggleRecordingPage() {
    const auto relaxed = std::memory_order_relaxed;
    const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Recording;
    model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Recording), relaxed);
}

// SHIFT + TAP: always, and back to what the page says.
void App::ToggleClick() {
    const auto relaxed = std::memory_order_relaxed;
    const int click = model_.click.load(relaxed);
    if (click != 2) clickBefore_ = click;
    model_.click.store(click == 2 ? clickBefore_ : 2, relaxed);
    ShowNotice(Notice::Click, std::chrono::seconds(2));
}

void App::SetRecReplaces(bool replaces) {
    if (replaces == model_.recReplaces.load(std::memory_order_relaxed)) return;
    model_.recReplaces.store(replaces, std::memory_order_relaxed);
    for (Replacing& r : replacing_) r = {};
}

void App::TurnRecordingKnob(int slot, float change) {
    const auto relaxed = std::memory_order_relaxed;
    SeqTrackPattern& track = pattern_.tracks[model_.track.load(relaxed)];
    if (slot == recording::kTempo) {
        const float to = BpmEncoderValue(pattern_) + change;
        seqGlobalEnc_[0] = to < 0.0f ? 0.0f : to > 1.0f ? 1.0f : to;
        pattern_.bpm = kSeqMinBpm + seqGlobalEnc_[0] * (kSeqMaxBpm - kSeqMinBpm);
        PublishPattern();
        return;
    }
    if (slot > recording::kOverlap) return;
    static constexpr int kPositions[] = {2, recording::kLevelSteps, 2, 1, recording::kTightSteps, recording::kNumGates - 1, 1};
    const int now[] = {model_.click.load(relaxed), model_.clickLevel.load(relaxed) * recording::kLevelSteps / 100,
                       model_.countIn.load(relaxed), 0, int(track.tight) * recording::kTightSteps / 100,
                       recording::GateIndex(model_.noteLength.load(relaxed)), int(track.overlap)};
    const float steps = float(kPositions[slot]);
    const int next = int(TurnStepped(recordingKnobs_[slot], float(now[slot]) / steps, kPositions[slot], change) * steps + 0.5f);
    if (next == now[slot]) return;
    switch (slot) {
        case recording::kClick: model_.click.store(next, relaxed); return;
        case recording::kClickLevel: model_.clickLevel.store(next * 100 / recording::kLevelSteps, relaxed); return;
        case recording::kCountIn: model_.countIn.store(next, relaxed); return;
        case recording::kNoteLength: model_.noteLength.store(recording::kGates[next], relaxed); return;
        case recording::kTight: track.tight = uint8_t(next * 100 / recording::kTightSteps); break;
        default: track.overlap = next != 0; break;
    }
    PublishPattern();
}

// The count-in is always heard, and the rest as CLICK says.
void App::ServiceClick() {
    const auto relaxed = std::memory_order_relaxed;
    const int when = model_.click.load(relaxed), level = std::max(0, std::min(100, model_.clickLevel.load(relaxed)));
    const bool on = when == 2 || (when == 1 && model_.rec.load(relaxed));
    const int wanted = level * 2 + int(on);
    if (wanted == clickSent_) return;
    clickSent_ = wanted;
    SendToAudio({AudioEvent::Type::Click, 0, uint8_t(on), float(level) * 0.01f});
}

// Steps since PLAY of what one heard at that moment, without swing.
double App::HeardAt(SeqTime::Clock::time_point when) {
    const SeqTime& time = core_.ReadTime();
    const double delay = double(size_t(devicePeriods_.load(std::memory_order_relaxed)) * kAudioFrames + Limiter::kLatency);
    if (time.playing && time.restart == pattern_.restartCounter) return HeardPosition(time, when, delay);
    // The audio thread has not started yet. That is a few milliseconds after the first pad, so the rest of its chord
    // comes here.
    return std::chrono::duration<double>(when - playStarted_).count() * double(kSampleRate) / time.samplesPerStep - pattern_.countIn;
}

// The pattern that plays at a step. That is the next one if the hit is early and the patterns change just then.
SeqTrackPattern& App::PatternAt(int track, uint32_t step, uint8_t& source) {
    source = pattern_.source[track];
    if (planned_.Any() && step >= planned_.atStep) {
        const int slot = planned_.scene >= 0 ? scenes_[planned_.scene].patternIdx[track] & 3 : planned_.pattern[track];
        if (slot >= 0 && slot != (bank_.activePat[track] & 3)) {
            ++source;  // as TakePatternSlot does
            return patternBank_[track][slot];
        }
    }
    return pattern_.tracks[track];
}

// After a change to the pattern of `source`, which may be the one that comes next.
void App::PublishRecorded(int track, uint8_t source) {
    if (source != pattern_.source[track]) ScenesChanged();  // so it is handed over again
    PublishPattern();
}

// A pad that plays notes was hit while REC is on. While stopped it starts everything, and its note is on step 1.
void App::RecordHit(int pad, int track, const uint8_t* notes, int count, float velocity) {
    const auto relaxed = std::memory_order_relaxed;
    HitTime hit;
    double position = 0.0;
    if (!pattern_.playing) {
        StopListening();
        ++pattern_.restartCounter;
        sceneStartStep_ = 0;
        pattern_.playing = true;
        StepsStartNow();
    } else {
        position = HeardAt(eventAt_);
        if (position < -0.5) {  // played along with the count
            recorded_[pad].on = false;
            return;
        }
        hit = NearestStep(position, pattern_.swing);
    }
    uint8_t source = 0;
    SeqTrackPattern& trk = PatternAt(track, hit.step, source);
    const uint32_t len = uint32_t(std::max(1, std::min(kSeqSteps, int(trk.length))));
    if (model_.recReplaces.load(relaxed)) {
        Replacing& r = replacing_[track];
        if (!r.began) r = {hit.step, hit.step + len, pattern_.source[track], true};
        EmptySteps(track, hit.step);
    }
    SeqStep& st = trk.steps[hit.step % len];
    RecordedNote recorded;
    bool full = false;
    for (int i = 0; i < count; ++i) {
        StepNote note;
        note.note = uint8_t(notes[i] & 127);
        note.velocity = uint8_t(std::min(127, std::max(1, int(velocity * 127.0f + 0.5f))));
        note.offset = int16_t(hit.offset);
        const int fixed = model_.noteLength.load(relaxed);
        if (fixed > 0) note.gate = uint16_t(std::min(fixed, kMaxGate));
        if (!st.active) {
            SetNote(st, note.note);  // forgets the notes that an empty step still had
            NoteAt(st, 0) = note;
            st.active = true;
        } else if (!AddNote(st, note)) {
            full = true;  // it is heard, but there is no room for it
            continue;
        }
        pattern_.played.Add(hit.step, track, note.note);
        recorded.notes[recorded.count++] = note.note;
    }
    model_.stepFull.store(full, relaxed);
    // NOTE REPEAT plays many short notes while the pad is held.
    recorded.on = recorded.count > 0 && !pattern_.repeat.enabled && model_.noteLength.load(relaxed) == 0;
    recorded.track = uint8_t(track), recorded.step = uint8_t(hit.step % len), recorded.source = source;
    recorded.restart = pattern_.restartCounter;
    recorded.start = position;
    recorded_[pad] = recorded;
    PublishRecorded(track, source);
}

// The pad was let go, which is the end of its notes.
void App::EndRecordedNote(int pad) {
    RecordedNote& recorded = recorded_[pad];
    if (!recorded.on) return;
    recorded.on = false;
    // Not if the sequencer was stopped or started again, or the pattern is another one by now.
    if (!pattern_.playing || recorded.restart != pattern_.restartCounter) return;
    const int track = recorded.track;
    SeqTrackPattern* trk = &pattern_.tracks[track];
    if (recorded.source != pattern_.source[track]) {
        uint8_t source = 0;
        trk = &PatternAt(track, planned_.atStep, source);
        if (source != recorded.source) return;
    }
    SeqStep& st = trk->steps[recorded.step];
    const long gate = std::lround((HeardAt(eventAt_) - recorded.start) * double(kGateUnits));
    if (!st.active || gate < 0) return;
    for (int i = 0; i < NoteCount(st); ++i)
        for (int n = 0; n < recorded.count; ++n)
            if (NoteAt(st, i).note == recorded.notes[n]) NoteAt(st, i).gate = uint16_t(std::min(long(kMaxGate), std::max(1l, gate)));
    PublishRecorded(track, recorded.source);
}

// REPLACE: empties the steps that have passed since the first hit, up to this one. True if it did.
bool App::EmptySteps(int track, uint32_t last) {
    Replacing& r = replacing_[track];
    if (r.source != pattern_.source[track]) r.next = r.end;  // another pattern plays, which nobody wanted to replace
    bool any = false;
    for (; r.next < r.end && r.next <= last; ++r.next) {
        uint8_t source = 0;
        SeqTrackPattern& trk = PatternAt(track, r.next, source);
        if (source != r.source) continue;
        SeqStep& st = trk.steps[r.next % uint32_t(std::max(1, std::min(kSeqSteps, int(trk.length))))];
        any |= st.active || LockCount(st) > 0;
        ClearStep(st);
    }
    return any;
}

// A step is emptied just before the audio thread decides what it plays. So the old notes are not heard any more.
void App::ServiceRecording() {
    ServiceClick();
    if (!pattern_.playing || !model_.rec.load(std::memory_order_relaxed)) return;
    bool any = false;
    for (int t = 0; t < kNumTracks; ++t) {
        if (replacing_[t].next >= replacing_[t].end) continue;
        const SeqTime& time = core_.ReadTime();
        if (!time.playing || time.restart != pattern_.restartCounter) return;
        any |= EmptySteps(t, uint32_t(std::max(0.0, HeardPosition(time, eventAt_, 0.0)) + 1.0));
    }
    if (any) PublishPattern();
}

}  // namespace monad
