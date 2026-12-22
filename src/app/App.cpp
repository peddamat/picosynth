#include "app/App.h"

#include <algorithm>
#include <chrono>

namespace monad {

using Clock = std::chrono::steady_clock;
constexpr auto kFrameTime = std::chrono::milliseconds(33);  // 30 fps

App::App(Mk3Backend& mk3) : mk3_(mk3) {
    for (int t = 0; t < kNumTracks; ++t) {
        model_.engine[t] = uint8_t(EngineId::DaisyVa);
        pendingEngine_[t] = -1;
        for (int p = 0; p < kNumParams; ++p) model_.params[t][p] = DefaultParam(EngineId::DaisyVa, t, p);
    }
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
            if (model_.view.load(relaxed) != int(View::Sound)) break;
            std::atomic<float>& param = model_.params[track][e.index & 7];
            const float value = std::min(1.0f, std::max(0.0f, param.load(relaxed) + e.value));
            param.store(value, relaxed);
            SendToAudio({AudioEvent::Type::Param, uint8_t(track), uint8_t(e.index & 7), value});
            break;
        }
        case InputEvent::Type::EncoderTouch: model_.touched.store(e.value > 0.5f ? e.index : -1, relaxed); break;
        case InputEvent::Type::NoteOn:
            noteTrack_[e.index & 127] = uint8_t(track);
            SendToAudio({AudioEvent::Type::NoteOn, uint8_t(track), uint8_t(e.index & 127), e.value});
            break;
        case InputEvent::Type::NoteOff:
            SendToAudio({AudioEvent::Type::NoteOff, noteTrack_[e.index & 127], uint8_t(e.index & 127), 0.0f});
            break;
        case InputEvent::Type::Button:
            if (e.value < 0.5f) break;
            if (e.index <= uint8_t(Button::ViewMix)) {
                model_.view.store(e.index, relaxed);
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
        s.audio = &core_.ReadSnapshot();
        ui_.Render(s, mk3_);

        PanelState panel;
        panel.view = int(s.view);
        panel.track = s.track;
        panel.engine = s.engine;
        panel.touchedEncoder = s.touchedEncoder;
        panel.mutedTracks = muted;
        std::copy(s.params, s.params + kNumEncoders, panel.encoders);
        mk3_.ShowPanel(panel);

        next = std::max(next + kFrameTime, Clock::now());
        std::this_thread::sleep_until(next);
    }
}

}  // namespace monad
