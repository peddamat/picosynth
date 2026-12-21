// The whole program with a scripted controller: three threads, real queues, no window.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <thread>

#include "app/App.h"
#include "check.h"

using namespace monad;

struct ScriptedMk3 final : Mk3Backend {
    std::atomic<int> step{0}, blits{0}, view{-1}, track{-1}, muted{-1};
    std::atomic<float> detune{-1.0f};

    bool ReadInput(InputEvent& e, int) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        const int i = step++;
        if (i >= 1000) return false;
        using T = InputEvent::Type;
        if (i == 999) e = {T::Button, uint8_t(int(Button::Track1) + 2), 1.0f};  // finish on track 3
        else if (i % 97 == 0) e = {T::Button, uint8_t(int(Button::Track1) + i / 97 % 8), 1.0f};
        else if (i % 89 == 0) e = {T::Button, uint8_t(Button::Mute), 1.0f};
        else if (i % 73 == 0) e = {T::Button, uint8_t(Button::Engine), 1.0f};
        else if (i % 8 == 0) e = {T::NoteOn, uint8_t(40 + i / 8 % 24), 0.9f};
        else if (i % 8 == 6) e = {T::NoteOff, uint8_t(40 + i / 8 % 24), 0.0f};
        else if (i % 8 == 3) e = {T::EncoderTouch, uint8_t(i / 8 % 8), 1.0f};
        else e = {T::EncoderTurn, uint8_t(i / 8 % 8), i / 64 % 2 ? 0.03f : -0.03f};
        return true;
    }
    bool Blit(int, const Rect&, const uint16_t*, int) override { ++blits; return true; }
    void ShowPanel(const PanelState& p) override {
        view = p.view;
        track = p.track;
        muted = p.mutedTracks;
        detune = p.encoders[1];
    }
};

int main() {
    ScriptedMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    std::atomic<bool> running{true};
    std::atomic<float> peak{0.0f};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            for (float v : out) {
                CHECK(std::isfinite(v) && std::fabs(v) <= 1.0f);
                if (std::fabs(v) > peak) peak = std::fabs(v);
            }
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    while (mk3.step < 1050) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    app->Stop();
    running = false;
    audio.join();
    CHECK(peak > 0.05f, "no sound");
    CHECK(mk3.blits > 20, "screens not updated");
    CHECK(mk3.track == 2 && mk3.view == 0);
    std::printf("app_test ok (peak %.2f, %d transfers)\n", double(peak.load()), mk3.blits.load());
}
