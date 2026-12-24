// The whole program with a scripted controller: three threads, real queues, no window.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "MakeSoundFont.h"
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

// Input comes from the test, one event at a time.
struct QueueMk3 final : Mk3Backend {
    std::mutex mutex;
    std::vector<InputEvent> events;
    std::atomic<int> engine{-1}, view{-1}, overlay{-1}, perform{0}, held{0}, stripMode{-1};
    std::atomic<float> amount{0.0f};
    std::atomic<float> knob[8]{};

    void Push(InputEvent::Type type, int index, float value) {
        std::lock_guard<std::mutex> lock(mutex);
        events.push_back({type, uint8_t(index), value});
    }
    void Press(Button b) { Push(InputEvent::Type::Button, int(b), 1.0f); }
    bool ReadInput(InputEvent& e, int) override {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (!events.empty()) {
                e = events.front();
                events.erase(events.begin());
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return false;
    }
    bool Blit(int, const Rect&, const uint16_t*, int) override { return true; }
    void ShowPanel(const PanelState& p) override {
        engine = int(p.engine);
        view = p.view;
        overlay = int(p.overlay);
        perform = p.perform;
        held = p.throwHeld;
        stripMode = int(p.stripMode);
        amount = p.throwAmount;
        for (int i = 0; i < 8; ++i) knob[i] = p.encoders[i];
    }
};

// 16-bit mono at a constant level, which passes through the low-pass filter unchanged.
static void WriteLevelWav(const std::filesystem::path& path, int16_t level, uint32_t frames) {
    std::string s = "RIFF....WAVEfmt ";
    const auto put = [&s](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) s.push_back(char(v >> (8 * i) & 255));
    };
    put(16, 4), put(1, 2), put(1, 2), put(48000, 4), put(96000, 4), put(2, 2), put(16, 2);
    s += "data";
    put(frames * 2, 4);
    for (uint32_t i = 0; i < frames; ++i) put(uint16_t(level), 2);
    std::ofstream(path, std::ios::binary).write(s.data(), std::streamsize(s.size()));
}

// Picks files in the SAMPLER view and loads them while the track plays.
static void TestSampler() {
    // Several builds may run their tests at the same time, so each run needs its own folder.
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_app_test_" + std::to_string(std::random_device()()));
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    constexpr uint32_t kFrames = 480000;
    WriteLevelWav(folder / "1_up.wav", 12000, kFrames);
    WriteLevelWav(folder / "2_down.wav", -12000, kFrames);
    const std::string font = SoundFontMaker::Make();
    std::ofstream(folder / "3_font.sf2", std::ios::binary).write(font.data(), std::streamsize(font.size()));

    QueueMk3 mk3;
    // Room for one of the files only, so the second has to push out the first.
    auto app = std::make_unique<App>(mk3, size_t(kFrames) * 2 * 3 / 2);
    app->SetSampleFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::atomic<float> last{0.0f};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            last = out[0];
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        for (int i = 0; i < 6000 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        CHECK(done(), "timed out: %s", what);
    };
    // Files load in the background, so a push may come before the list. Keep trying, like a person would.
    const auto playUntil = [&](const char* what, bool load, float sign) {
        for (int i = 0; i < 200; ++i) {
            // More pushes than the loader's queue has places must not lose the last one.
            for (int k = 0; load && i == 0 && k < 40; ++k) mk3.Press(Button::NavPush);
            mk3.Push(InputEvent::Type::NoteOn, 48, 1.0f);
            for (int k = 0; k < 40; ++k) {
                if (last * sign > 0.1f) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }
        CHECK(false, "never heard: %s", what);
    };
    mk3.Press(Button::ViewSampler);
    waitFor("view", [&] { return mk3.view == int(View::Sampler); });
    mk3.Press(Button::NavPush);
    waitFor("first sample", [&] {
        if (mk3.engine == int(EngineId::Sampler)) return true;
        mk3.Press(Button::NavPush);
        return false;
    });
    playUntil("first file", false, 1.0f);
    mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
    playUntil("second file, in place of the first", true, -1.0f);
    mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
    mk3.Press(Button::NavPush);
    waitFor("SoundFont", [&] { return mk3.engine == int(EngineId::SoundFont); });
    playUntil("SoundFont", false, 1.0f);
    playUntil("SoundFont", false, -1.0f);  // a sine, so not the constant level of either WAV file
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    std::filesystem::remove_all(folder);
}

// Hears files in the browser before they are on a track, with too little RAM for two files.
static void TestBrowser() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_browser_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    constexpr uint32_t kFrames = 480000;
    WriteLevelWav(folder / "1_up.wav", 12000, kFrames);
    WriteLevelWav(folder / "2_down.wav", -12000, kFrames);
    const std::string font = SoundFontMaker::Make();
    std::ofstream(folder / "0_font.sf2", std::ios::binary).write(font.data(), std::streamsize(font.size()));

    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3, size_t(kFrames) * 2 * 3 / 2);
    app->SetSampleFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::atomic<float> last{0.0f};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            last = out[0];
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        for (int i = 0; i < 6000 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        CHECK(done(), "timed out: %s", what);
    };
    const auto browserIs = [&](bool open) {
        return [&mk3, open] { return mk3.overlay == int(open ? Overlay::Browser : Overlay::None); };
    };
    mk3.Press(Button::Browser);
    waitFor("browser", browserIs(true));
    waitFor("second WAV file", [&] {
        if (mk3.knob[1] > 0.99f) return true;
        mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
        return false;
    });
    waitFor("preview of the second file", [&] { return last < -0.1f; });
    CHECK(mk3.engine == int(EngineId::DaisyVa), "a preview must leave the track alone");
    mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
    waitFor("preview of the first file", [&] { return last > 0.1f; });

    mk3.Press(Button::NavPush);
    waitFor("first file on the track", [&] { return mk3.engine == int(EngineId::Sampler); });
    CHECK(mk3.overlay == int(Overlay::Browser), "it stays open for the next track");
    mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
    waitFor("preview beside a loaded file", [&] { return last < -0.1f; });
    mk3.Press(Button::Browser);
    waitFor("closed", browserIs(false));
    waitFor("silence after closing", [&] { return last == 0.0f; });

    // SHIFT + BROWSER plays the selected file again. This load has to push out the preview and the old file.
    mk3.Press(Button::Browser);
    waitFor("browser again", browserIs(true));
    mk3.Press(Button::Shift);
    mk3.Press(Button::Browser);
    mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    waitFor("preview again", [&] { return last < -0.1f; });
    CHECK(mk3.overlay == int(Overlay::Browser));
    mk3.Press(Button::NavPush);
    waitFor("the preview makes way", [&] { return last == 0.0f; });
    waitFor("second file on the track", [&] {
        mk3.Push(InputEvent::Type::NoteOn, 48, 1.0f);
        return last < -0.1f;
    });

    mk3.Push(InputEvent::Type::EncoderTurn, 0, 0.1f);
    waitFor("SF2 list", [&] { return mk3.knob[0] > 0.4f; });
    mk3.Press(Button::NavPush);
    waitFor("SoundFont on the track", [&] { return mk3.engine == int(EngineId::SoundFont); });
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    std::filesystem::remove_all(folder);
}

// Sets up two tracks, saves them, changes them, and gets them back. Then again in a new App.
static void TestProjects() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_project_app_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    WriteLevelWav(folder / "1_up.wav", 12000, 480000);
    WriteLevelWav(folder / "2_down.wav", -12000, 480000);
    std::string bank("\xF0\x43\x00\x09\x20\x00", 6);
    const char op[17] = {99, 99, 99, 99, 99, 99, 99, 0, 0, 0, 0, 0, 7 << 3, 0, 99, 1 << 1, 0};  // loud at once, 1:1
    for (int v = 0; v < 32; ++v) {
        for (int i = 0; i < 6; ++i) bank.append(op, sizeof op);
        bank += std::string(4, char(99)) + std::string(4, char(50)) + std::string(1, char(v));
        bank += std::string(6, char(0)) + std::string(1, char(24)) + std::string(10, 'A');
    }
    std::ofstream(folder / "voices.syx", std::ios::binary).write(bank.data(), std::streamsize(bank.size()));

    for (int round = 0; round < 2; ++round) {
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder(folder.u8string());
        app->SetProjectFolder((folder / "projects").u8string());
        std::atomic<bool> running{true};
        std::atomic<float> last{0.0f};
        std::thread audio([&] {
            float out[kAudioFrames * 2];
            while (running) {
                App::AudioCallback(app.get(), out, kAudioFrames);
                last = out[0];
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        });
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            for (int i = 0; i < 4000 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            CHECK(done(), "round %d, timed out: %s", round, what);
        };
        const auto engineIs = [&](EngineId e) { return [&mk3, e] { return mk3.engine == int(e); }; };
        const auto shifted = [&](Button b) {
            mk3.Press(Button::Shift);
            mk3.Press(b);
            mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
        };
        const auto saved = [&](const char* name) {
            waitFor(name, [&] { return std::filesystem::exists(folder / "projects" / name); });
        };
        const auto track = [&](int t) { mk3.Press(Button(int(Button::Track1) + t)); };
        const auto hearDown = [&] {
            mk3.Push(InputEvent::Type::NoteOn, 48, 1.0f);
            return last < -0.1f;
        };

        if (round == 0) {
            // Track 1: a DX7 voice from the bank. Track 2: the second WAV file.
            mk3.Press(Button::Browser);
            waitFor("DX7 list", [&] {
                if (mk3.overlay == int(Overlay::Browser) && mk3.knob[0] > 0.9f) return true;
                mk3.Push(InputEvent::Type::EncoderTurn, 0, 0.03f);
                return false;
            });
            for (int i = 0; i < 7; ++i) mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
            waitFor("preview of a voice", [&] { return std::fabs(last) > 0.001f; });
            waitFor("DX7 voice", [&] {
                mk3.Press(Button::NavPush);
                return mk3.engine == int(EngineId::MsfaDx7);
            });
            track(1);
            waitFor("track 2", engineIs(EngineId::DaisyVa));
            waitFor("WAV list", [&] {
                if (mk3.knob[0] < 0.1f) return true;
                mk3.Push(InputEvent::Type::EncoderTurn, 0, -0.03f);
                return false;
            });
            mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
            mk3.Press(Button::NavPush);
            waitFor("sampler", engineIs(EngineId::Sampler));
            mk3.Press(Button::ViewMix);
            waitFor("0 dB", [&] { return mk3.view == int(View::Mix) && mk3.knob[0] == kDefaultLevel; });
            mk3.Push(InputEvent::Type::EncoderTurn, 0, -0.1f);
            mk3.Push(InputEvent::Type::EncoderTurn, 1, 0.05f);
            waitFor("level and pan", [&] { return std::fabs(mk3.knob[0] - 0.65f) + std::fabs(mk3.knob[1] - 0.55f) < 0.001f; });
            mk3.Push(InputEvent::Type::EncoderTurn, 3, 0.3f);
            mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
            mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
            waitFor("DELAY page", [&] { return mk3.knob[4] == DefaultFxParam(kDelayTime) && mk3.knob[3] > 0.29f; });
            mk3.Push(InputEvent::Type::EncoderTurn, 5, 0.5f);
            mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
            mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
            mk3.Press(Button::ViewSound);
            shifted(Button::File);
            saved("PROJECT_001.monad");
            waitFor("FILE after saving", [&] { return mk3.overlay == int(Overlay::File); });

            // Now spoil it. The first push only warns.
            mk3.Press(Button::Engine);
            waitFor("another engine", [&] { return mk3.engine != int(EngineId::Sampler); });
            const int changed = mk3.engine;
            mk3.Press(Button::NavPush);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            CHECK(mk3.engine == changed, "unsaved changes need a second push");
            mk3.Press(Button::NavPush);
        } else {
            mk3.Press(Button::File);
            waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });
            track(1);
            waitFor("project in a new App", [&] {
                if (mk3.engine == int(EngineId::Sampler)) return true;
                mk3.Press(Button::NavPush);
                return false;
            });
        }
        waitFor("project is back", engineIs(EngineId::Sampler));
        waitFor("its sample plays", hearDown);
        track(0);
        waitFor("its DX7 voice", engineIs(EngineId::MsfaDx7));
        mk3.Press(Button::File);
        waitFor("closed", [&] { return mk3.overlay == int(Overlay::None); });
        waitFor("voice 8 has algorithm 8", [&] { return std::fabs(mk3.knob[0] - 7.0f / 31.0f) < 0.001f; });
        mk3.Press(Button::ViewMix);
        waitFor("track 1 at 0 dB", [&] { return mk3.view == int(View::Mix) && mk3.knob[0] == kDefaultLevel; });
        mk3.Press(Button::NextTrack);
        waitFor("its level and pan", [&] { return std::fabs(mk3.knob[0] - 0.65f) + std::fabs(mk3.knob[1] - 0.55f) < 0.001f; });
        waitFor("its SEND B", [&] { return std::fabs(mk3.knob[3] - 0.3f) < 0.001f; });
        mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
        mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
        waitFor("the delay", [&] { return std::fabs(mk3.knob[5] - DefaultFxParam(kDelayFeedback) - 0.5f) < 0.001f; });

        if (round == 0) {
            mk3.Press(Button::File);
            shifted(Button::NavPush);
            saved("PROJECT_002.monad");
        }
        app->Stop();
        running = false;
        audio.join();
    }
    std::filesystem::remove_all(folder);
}

// Tap, hold and SHIFT on PERFORM, and pads that outlive it.
static void TestPerform() {
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    std::atomic<bool> running{true};
    std::atomic<float> last{0.0f};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            for (float v : out) last = std::max(last * 0.999f, std::fabs(v));
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        for (int i = 0; i < 4000 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        CHECK(done(), "timed out: %s", what);
    };
    const auto button = [&](Button b, bool down) { mk3.Push(InputEvent::Type::Button, int(b), down ? 1.0f : 0.0f); };
    const auto pad = [&](int p, bool down) { mk3.Push(InputEvent::Type::PadHit, p, down ? 0.9f : 0.0f); };

    waitFor("start", [&] { return mk3.stripMode == int(StripMode::Pitch); });
    button(Button::StripPerform, true);
    button(Button::StripPerform, false);
    waitFor("a tap selects the strip mode", [&] { return mk3.stripMode == int(StripMode::Perform); });
    CHECK(mk3.perform == 0 && mk3.held == 0);
    button(Button::StripPitch, true);
    waitFor("PITCH", [&] { return mk3.stripMode == int(StripMode::Pitch); });

    button(Button::StripPerform, true);
    waitFor("the page", [&] { return mk3.perform == 1; });
    pad(kOctaveUp, true);
    waitFor("an effect", [&] { return mk3.held == 1 << kOctaveUp; });
    CHECK(last == 0.0f, "the pad must not play a note");
    mk3.Push(InputEvent::Type::StripTouch, 0, 0.25f);
    mk3.Push(InputEvent::Type::StripTouch, 0, -1.0f);
    waitFor("the amount stays", [&] { return std::fabs(mk3.amount - 0.25f) < 0.001f; });
    button(Button::StripPerform, false);
    waitFor("the page is gone", [&] { return mk3.perform == 0; });
    CHECK(mk3.held == 1 << kOctaveUp && mk3.stripMode == int(StripMode::Pitch), "the pad is still down");
    pad(kOctaveUp, false);
    waitFor("the effect ends with its pad", [&] { return mk3.held == 0; });
    pad(3, true);
    waitFor("pads play again", [&] { return last > 0.01f; });
    pad(3, false);

    button(Button::Shift, true);
    button(Button::StripPerform, true);
    button(Button::StripPerform, false);
    button(Button::Shift, false);
    waitFor("SHIFT keeps it", [&] { return mk3.perform == 1; });
    CHECK(std::fabs(mk3.amount - kThrowAmount) < 0.001f, "it starts again");
    pad(kSoloThrow, true);
    waitFor("SOLO", [&] { return mk3.held == 1 << kSoloThrow; });
    button(Button::Stop, true);
    button(Button::Stop, true);
    waitFor("two STOPs end everything", [&] { return mk3.held == 0; });
    button(Button::StripPerform, true);
    button(Button::StripPerform, false);
    waitFor("a tap ends it", [&] { return mk3.perform == 0; });
    CHECK(mk3.stripMode == int(StripMode::Pitch), "that tap does nothing else");
    app->Stop();
    running = false;
    audio.join();
}

int main() {
    TestPerform();
    TestSampler();
    TestBrowser();
    TestProjects();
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
