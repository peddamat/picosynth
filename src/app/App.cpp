#include "app/App.h"

#include <algorithm>
#include <chrono>

namespace monad {

using Clock = std::chrono::steady_clock;
constexpr auto kFrameTime = std::chrono::milliseconds(33);  // 30 fps

App::App(Mk3Backend& mk3) : mk3_(mk3) {
    InitDefaultPatterns(pattern_);
    for (int t = 0; t < kNumTracks; ++t) {
        model_.engine[t] = uint8_t(EngineId::DaisyVa);
        model_.selectedStep[t] = 0;
        pendingEngine_[t] = -1;
        for (int p = 0; p < kNumParams; ++p) model_.params[t][p] = DefaultParam(EngineId::DaisyVa, t, p);
        for (int i = 0; i < 4; ++i) seqEnc_[t][i] = SeqEncoderValue(i, pattern_, t, 0);
    }
    for (int i = 0; i < 4; ++i) seqGlobalEnc_[i] = SeqEncoderValue(4 + i, pattern_, 0, 0);
    PublishPattern();
}

void App::PublishPattern() {
    ++pattern_.revision;
    core_.SetPattern(pattern_);
    uiPattern_.Back() = pattern_;
    uiPattern_.Publish();
}

void App::Start() {
    if (running_.exchange(true)) return;
    inputThread_ = std::thread([this] { InputLoop(); });
    uiThread_ = std::thread([this] { UiLoop(); });
}

void App::Stop() {
    running_ = false;
    if (inputThread_.joinable()) inputThread_.join();
    if (uiThread_.joinable()) uiThread_.join();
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
    const auto relaxed = std::memory_order_relaxed;
    for (int t = 0; t < kNumTracks; ++t) {
        if (pendingEngine_[t] < 0 || core_.SwapInFlight(t)) continue;
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = model_.params[t][p].load(relaxed);
        if (core_.SwapEngine(t, EngineId(pendingEngine_[t]), params)) pendingEngine_[t] = -1;
    }
}

void App::RequestEngineSwap(int track, EngineId engine) {
    core_.DrainRetired();
    if (core_.SwapInFlight(track)) {
        pendingEngine_[track] = int(engine);
        return;
    }
    const auto relaxed = std::memory_order_relaxed;
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = model_.params[track][p].load(relaxed);
    if (!core_.SwapEngine(track, engine, params)) pendingEngine_[track] = int(engine);
}

void App::InputLoop() {
    InputEvent event;
    while (running_) {
        if (mk3_.ReadInput(event, 20)) Handle(event);
        ServiceEngineSwaps();
    }
}

void App::Handle(const InputEvent& e) {
    const auto relaxed = std::memory_order_relaxed;
    const int track = model_.track.load(relaxed);
    switch (e.type) {
        case InputEvent::Type::EncoderTurn: {
            const int view = model_.view.load(relaxed);
            const int slot = e.index & 7;
            if (view == int(View::Sound)) {
                std::atomic<float>& param = model_.params[track][slot];
                const float value = std::min(1.0f, std::max(0.0f, param.load(relaxed) + e.value));
                param.store(value, relaxed);
                SendToAudio({AudioEvent::Type::Param, uint8_t(track), uint8_t(slot), value});
            } else if (view == int(View::Seq)) {
                SeqTrackPattern& trk = pattern_.tracks[track];
                int sel = model_.selectedStep[track].load(relaxed);
                if (slot < 4) {
                    seqEnc_[track][slot] = std::min(1.0f, std::max(0.0f, seqEnc_[track][slot] + e.value));
                    const float v = seqEnc_[track][slot];
                    if (slot == 0) {
                        sel = std::min(kSeqSteps - 1, std::max(0, int(v * float(kSeqSteps - 1) + 0.5f)));
                        model_.selectedStep[track].store(sel, relaxed);
                        seqEnc_[track][1] = SeqEncoderValue(1, pattern_, track, sel);
                        seqEnc_[track][2] = SeqEncoderValue(2, pattern_, track, sel);
                    } else if (slot == 1) {
                        trk.steps[sel].velocity = uint8_t(std::min(127, std::max(1, int(v * 127.0f + 0.5f))));
                    } else if (slot == 2) {
                        trk.steps[sel].prob = uint8_t(std::min(100, std::max(0, int(v * 100.0f + 0.5f))));
                    } else {
                        trk.length = uint8_t(std::min(kSeqSteps, std::max(1, int(v * float(kSeqSteps - 1) + 1.5f))));
                        if (trk.euclidK > trk.length) trk.euclidK = trk.length;
                    }
                } else {
                    const int g = slot - 4;
                    if (g == 0) {
                        seqGlobalEnc_[0] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[0] + e.value));
                        pattern_.bpm = kSeqMinBpm + seqGlobalEnc_[0] * (kSeqMaxBpm - kSeqMinBpm);
                    } else if (g == 1) {
                        seqGlobalEnc_[1] = std::min(1.0f, std::max(0.0f, seqGlobalEnc_[1] + e.value));
                        pattern_.swing = seqGlobalEnc_[1] * kSeqMaxSwing;
                    } else if (g == 2) {
                        const float cur = SeqEncoderValue(6, pattern_, track, sel);
                        const float next = std::min(1.0f, std::max(0.0f, cur + e.value * 1.5f));
                        const int k = int(next * float(kSeqSteps) + 0.5f);
                        trk.euclidK = uint8_t(std::min<int>(trk.length, std::max(0, k)));
                        ApplyEuclidean(trk);
                    } else {
                        const float cur = SeqEncoderValue(7, pattern_, track, sel);
                        const float next = std::min(1.0f, std::max(0.0f, cur + e.value * 1.5f));
                        trk.euclidRotate = uint8_t(std::min(kSeqSteps - 1, std::max(0, int(next * 15.0f + 0.5f))));
                        if (trk.euclidK > 0) ApplyEuclidean(trk);
                    }
                }
                PublishPattern();
            }
            break;
        }
        case InputEvent::Type::EncoderTouch: model_.touched.store(e.value > 0.5f ? e.index : -1, relaxed); break;
        case InputEvent::Type::NoteOn:
            if (model_.view.load(relaxed) == int(View::Seq)) {
                const int sel = model_.selectedStep[track].load(relaxed);
                pattern_.tracks[track].steps[sel].note = uint8_t(e.index & 127);
                PublishPattern();
            }
            noteTrack_[e.index & 127] = uint8_t(track);
            SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), uint8_t(e.index & 127), e.value});
            break;
        case InputEvent::Type::NoteOff:
            SendToAudio({AudioEvent::Type::NoteOff, noteTrack_[e.index & 127], uint8_t(e.index & 127), 0.0f});
            break;
        case InputEvent::Type::StepToggle: {
            const int step = e.index & (kSeqSteps - 1);
            SeqStep& st = pattern_.tracks[track].steps[step];
            st.active = !st.active;
            model_.selectedStep[track].store(step, relaxed);
            seqEnc_[track][0] = float(step) / float(kSeqSteps - 1);
            seqEnc_[track][1] = SeqEncoderValue(1, pattern_, track, step);
            seqEnc_[track][2] = SeqEncoderValue(2, pattern_, track, step);
            PublishPattern();
            break;
        }
        case InputEvent::Type::Button:
            if (e.value < 0.5f) break;
            if (e.index <= uint8_t(Button::ViewMix)) {
                model_.view.store(e.index, relaxed);
            } else if (e.index == uint8_t(Button::Play)) {
                pattern_.playing = !pattern_.playing;
                PublishPattern();
            } else if (e.index == uint8_t(Button::Mute)) {
                const uint8_t muted = model_.muted.load(relaxed) ^ uint8_t(1u << track);
                model_.muted.store(muted, relaxed);
                SendToAudio({AudioEvent::Type::Mute, uint8_t(track), 0, float(muted >> track & 1)});
            } else if (e.index == uint8_t(Button::Engine)) {
                const EngineId current = EngineId(model_.engine[track].load(relaxed));
                const EngineId next = NextAvailableEngine(current);
                if (next != current) {
                    model_.engine[track].store(uint8_t(next), relaxed);
                    for (int p = 0; p < 4; ++p) model_.params[track][p].store(DefaultParam(next, track, p), relaxed);
                    RequestEngineSwap(track, next);
                }
            } else {
                const int selected = e.index - int(Button::Track1);
                if (selected < 0 || selected >= kNumTracks) break;
                model_.track.store(selected, relaxed);
                SendToAudio({AudioEvent::Type::ScopeTrack, uint8_t(selected), 0, 0.0f});
            }
            break;
    }
}

void App::UiLoop() {
    const auto relaxed = std::memory_order_relaxed;
    auto next = Clock::now();
    while (running_) {
        UiState s;
        s.view = View(model_.view.load(relaxed));
        s.track = model_.track.load(relaxed);
        s.engine = EngineId(model_.engine[s.track].load(relaxed));
        s.touchedEncoder = model_.touched.load(relaxed);
        const uint8_t muted = model_.muted.load(relaxed);
        s.muted = muted >> s.track & 1;
        for (int p = 0; p < kNumParams; ++p) s.params[p] = model_.params[s.track][p].load(relaxed);
        const PatternState& pat = uiPattern_.Read();
        s.pattern = &pat;
        s.selectedStep = model_.selectedStep[s.track].load(relaxed);
        s.audio = &core_.ReadSnapshot();
        ui_.Render(s, mk3_);

        PanelState panel;
        panel.view = int(s.view);
        panel.track = s.track;
        panel.engine = s.engine;
        panel.touchedEncoder = s.touchedEncoder;
        panel.mutedTracks = muted;
        panel.playing = pat.playing;
        panel.seqStep = s.audio->seqStep;
        panel.seqLength = pat.tracks[s.track].length;
        panel.seqSelectedStep = uint8_t(s.selectedStep);
        panel.seqStepNote = pat.tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)].note;
        panel.seqActiveMask = 0;
        for (int i = 0; i < kSeqSteps; ++i)
            if (pat.tracks[s.track].steps[i].active) panel.seqActiveMask |= uint16_t(1u << i);
        if (s.view == View::Seq) {
            for (int i = 0; i < kNumEncoders; ++i)
                panel.encoders[i] = SeqEncoderValue(i, pat, s.track, s.selectedStep);
        } else {
            std::copy(s.params, s.params + kNumEncoders, panel.encoders);
        }
        mk3_.ShowPanel(panel);

        next = std::max(next + kFrameTime, Clock::now());
        std::this_thread::sleep_until(next);
    }
}

}  // namespace monad
