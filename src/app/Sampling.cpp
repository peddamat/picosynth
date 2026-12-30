// SAMPLING: records a take into RAM, writes it to the sample folder and puts it on a track.
//
// The memory belongs to the input thread. The recorder's writing thread (engine/Recorder.h) only fills it while the
// recorder is busy, so it is freed at no other time.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "app/App.h"
#include "ui/SamplingView.h"

namespace monad {

namespace {
using Take = SamplingState::Take;

constexpr uint32_t kShortestRoom = kSampleRate / 2;
constexpr uint32_t kShortestTake = 64;
float FromDb(float db) { return std::pow(10.0f, db / 20.0f); }
}  // namespace

RecordSettings App::RecordNow() const {
    RecordSettings s;
    s.source = sampling_.source;
    s.start = sampling_.start;
    s.track = model_.track.load(std::memory_order_relaxed);
    s.gain = FromDb(float(sampling_.gain));
    s.threshold = FromDb(float(sampling_.level));
    return s;
}

// The groovebox can go on recording while other pages are open, for example to record its own output.
void App::ToggleSamplingPage() {
    const auto relaxed = std::memory_order_relaxed;
    const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Sampling;
    if (!open && sampling_.take == Take::None) sampling_.track = uint8_t(model_.track.load(relaxed) & 7);
    if (!open) takeKept_ = -1;
    model_.overlay.store(uint8_t(open ? Overlay::None : Overlay::Sampling), relaxed);
}

// DONE. If a take was kept, one wants to play it, so this goes to its track, with the slices on the pads.
void App::CloseSampling() {
    const auto relaxed = std::memory_order_relaxed;
    model_.overlay.store(uint8_t(Overlay::None), relaxed);
    const int track = takeSaving_ ? int(sampling_.track) : takeKept_;
    if (track < 0) return;
    takeKept_ = -1;
    SelectTrack(track);
    SetEventsMode(false);
    model_.view.store(int(View::Sampler), relaxed);
    if (sampling_.slices > 1) {
        model_.padMode.store(uint8_t(PadMode::Pad), relaxed);
        model_.noteMode.store(uint8_t(PadMode::Pad), relaxed);
    }
}

void App::RecordTake() {
    Recorder& recorder = core_.Tape();
    if (recorder.Busy()) {
        recorder.Finish();
        return;
    }
    if (sampling_.take != Take::None || !takeRam_) return;
    if (sampling_.source == RecordSource::LineIn && sampling_.inputFailed) return;
    const float bar = 16.0f * float(kSampleRate) * 60.0f / (pattern_.bpm * 4.0f);
    uint32_t frames = takeRam_->frames;
    if (const int bars = TakeBars(sampling_.length)) frames = std::min(frames, uint32_t(float(bars) * bar + 0.5f));
    if (!recorder.Arm(RecordNow(), takeRam_->Data(), frames)) return;
    sampling_.take = Take::Waiting;
    sampling_.barFrames = bar;
    sampling_.total = frames;
    sampling_.columns = 0;
    sampling_.frames = 0;
    sampling_.message[0] = 0;
}

void App::KeepTake() {
    if (sampling_.take != Take::Taken || takeSaving_) return;
    if (!loader_.RequestSaveTake(takeRam_, sampling_.frames, sampling_.mono)) return;
    takeSaving_ = true;
    sampling_.take = Take::Saving;
    sampling_.message[0] = 0;
}

void App::DiscardTake() {
    if (sampling_.take == Take::Saving) return;
    if (core_.Tape().Busy()) {
        takeDropped_ = true;
        core_.Tape().Finish();
        return;
    }
    sampling_.take = Take::None;
    sampling_.frames = 0;
    sampling_.columns = 0;
    sampling_.message[0] = 0;
}

void App::TurnSamplingKnob(int slot, float change) {
    if (slot < 0 || slot >= kNumEncoders || change == 0.0f) return;
    SamplingState& r = sampling_;
    const auto turned = [&](int value, int steps) {
        float& knob = samplingKnobs_[slot];
        if (int(knob * float(steps) + 0.5f) != value) knob = float(value) / float(steps);
        knob += change;
        knob = knob < 0.0f ? 0.0f : knob > 1.0f ? 1.0f : knob;
        return int(knob * float(steps) + 0.5f);
    };
    const bool busy = core_.Tape().Busy();  // it goes on as it was started
    switch (slot) {
        case sampling::kFrom:
            if (!busy) r.source = RecordSource(turned(int(r.source), int(RecordSource::Count) - 1));
            break;
        case sampling::kGain:
            if (!busy) r.gain = int8_t(turned(r.gain, kMaxRecordGain));
            break;
        case sampling::kStart:
            if (!busy) r.start = RecordStart(turned(int(r.start), int(RecordStart::Count) - 1));
            break;
        case sampling::kLevel:
            if (!busy && r.start == RecordStart::AtLevel)
                r.level = int8_t(kQuietestStart + turned(r.level - kQuietestStart, kLoudestStart - kQuietestStart));
            break;
        case sampling::kLength:
            if (!busy) r.length = uint8_t(turned(r.length, kTakeLengths - 1));
            break;
        case sampling::kToTrack: r.track = uint8_t(turned(r.track, kNumTracks - 1)); break;
        case sampling::kSlices: r.slices = uint8_t(1 + turned(r.slices - 1, 15)); break;
        case sampling::kSaveAs: r.mono = change < 0.0f; break;
        default: break;
    }
}

void App::LineInCallback(void* user, const float* stereo, size_t frames) {
    static_cast<App*>(user)->core_.Tape().Write(RecordSource::LineIn, stereo, stereo + 1, 2, frames);
}

void App::ServiceSampling() {
    SamplingState& r = sampling_;
    Recorder& recorder = core_.Tape();
    const bool open = Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Sampling;
    if (!open && r.take == Take::None && !takeRam_ && !inputOpen_) return;  // nearly always

    // The line input is open only while it is needed.
    const bool wantInput = audioInput_ && r.source == RecordSource::LineIn && (open || recorder.Busy());
    if (wantInput != inputOpen_) {
        if (wantInput)
            audioInput_->Start(LineInCallback, this);
        else
            audioInput_->Stop();
        inputOpen_ = wantInput;
    }
    r.inputFailed = !audioInput_ || (inputOpen_ && audioInput_->Now() == AudioInput::State::Failed);
    if (r.source == RecordSource::LineIn && r.inputFailed && recorder.Busy()) {  // unplugged: keep what there is
        if (inputOpen_) audioInput_->Stop();
        inputOpen_ = false;
        r.frames = recorder.Frames();
        recorder.Reset();
        TakeEnded();
    }

    if (open && !takeRam_ && takeTrack_ < 0) {
        // Less than the longest take if the samples of the song leave no more room.
        for (uint32_t frames = uint32_t(kMaxTakeSeconds) * uint32_t(kSampleRate); frames >= kShortestRoom && !takeRam_;
             frames = frames / 4 * 3)
            takeRam_ = samplePool_.Allocate(frames, 2);
        if (takeRam_) std::memset(takeRam_->Data(), 0, size_t(takeRam_->frames) * 4);  // the pages are there from now on
        r.room = takeRam_ ? takeRam_->frames : 0;
    }
    if (!recorder.Busy() && open) recorder.Listen(RecordNow());

    const Recorder::State now = recorder.Now();
    if (r.take == Take::Waiting || r.take == Take::Recording) {
        r.frames = recorder.Frames();
        if (now == Recorder::State::Recording) r.take = Take::Recording;
        while (r.columns < kOverviewColumns) {
            const uint32_t from = uint32_t(uint64_t(r.total) * uint64_t(r.columns) / kOverviewColumns);
            const uint32_t to = std::max(from + 1, uint32_t(uint64_t(r.total) * uint64_t(r.columns + 1) / kOverviewColumns));
            if (to > r.frames) break;
            const int16_t* p = takeRam_->Data() + size_t(from) * 2;
            int low = p[0], high = p[0];
            for (const int16_t* const end = takeRam_->Data() + size_t(to) * 2; p < end; ++p) {
                low = std::min<int>(low, *p);
                high = std::max<int>(high, *p);
            }
            r.live.low[r.columns] = int8_t(low * 127 / 32768);
            r.live.high[r.columns] = int8_t(high * 127 / 32768);
            ++r.columns;
        }
        if (now == Recorder::State::Done) TakeEnded();
    }

    TakeResult saved{};
    while (loader_.PopTake(saved)) {
        takeSaving_ = false;
        if (saved.error != LoadError::None) {
            r.take = Take::Taken;
            std::snprintf(r.message, sizeof r.message, "%s", LoadErrorText(saved.error));
            continue;
        }
        std::snprintf(r.message, sizeof r.message, "SAVED, TRACK %c", TrackLetter(r.track));
        r.take = Take::None;
        r.frames = 0;
        r.columns = 0;
        ++r.number;
        takeRam_.reset();  // the track needs the room. The page gets new memory when the file is there
        LoadFileOnto(r.track, saved.name, false);
        takeTrack_ = r.track;
        takeSerial_ = loads_[r.track].serial;
        takeSlices_ = r.slices;
        if (open) takeKept_ = r.track;
    }

    if (!open && r.take == Take::None && !recorder.Busy()) {
        takeRam_.reset();
        recorder.Reset();
        r.room = 0;
    }
    for (int c = 0; c < 2; ++c) r.peak[c] = uint8_t(std::min(100.0f, std::max(0.0f, recorder.Peak(c)) * 100.0f));
    r.poolUsed = uint32_t(samplePool_.Used());
    r.poolLimit = uint32_t(samplePool_.Limit());
    uiSampling_.Back() = r;
    uiSampling_.Publish();
}

void App::TakeEnded() {
    SamplingState& r = sampling_;
    if (takeDropped_ || r.frames < kShortestTake) {
        takeDropped_ = false;
        r.take = Take::None;
        r.frames = 0;
        r.columns = 0;
        return;
    }
    r.take = Take::Taken;
    BuildOverview(*takeRam_, r.frames, r.taken);
}

// After the file of a take has arrived on its track.
void App::SliceTake(int track, uint32_t serial) {
    if (takeTrack_ != track || takeSerial_ != serial) return;
    takeTrack_ = -1;
    SetKnob(track, 0, 0.0f);
    SetKnob(track, 1, 1.0f);
    SetKnob(track, 2, float(takeSlices_ - 1) / 15.0f);
}

}  // namespace monad
