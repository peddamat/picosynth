// The whole program with a scripted controller: three threads, real queues, no window.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "MakeSoundFont.h"
#include "app/App.h"
#include "app/Export.h"
#include "app/DemoCopy.h"
#include "app/DeviceSettings.h"
#include "check.h"
#include "hal/AudioFallback.h"
#include "hal/Lights.h"
#include "ui/BrowserView.h"
#include "ui/CopyView.h"
#include "ui/EngineView.h"
#include "ui/EraseView.h"
#include "ui/LearnView.h"
#include "ui/MixView.h"
#include "ui/SamplingView.h"
#include "ui/SeqView.h"
#include "ui/ShiftPads.h"
#include "ui/ShiftView.h"
#include "ui/SnapshotView.h"
#include "ui/StepView.h"

using namespace monad;

// An exception that nobody catches ends the test, and only Windows says nothing about it.
static void WhatEnded() {
    try {
        if (const std::exception_ptr e = std::current_exception()) std::rethrow_exception(e);
        std::printf("FAILED: std::terminate\n");
    } catch (const std::exception& e) {
        std::printf("FAILED: %s\n", e.what());
    } catch (...) {
        std::printf("FAILED: an unknown exception\n");
    }
    std::fflush(stdout);
    std::abort();
}

// On Windows a virus scanner or the indexer may still have a file open that was just written.
static void RemoveAll(const std::filesystem::path& folder) {
    std::error_code error;
    for (int i = 0; i < 100; ++i) {
        std::filesystem::remove_all(folder, error);
        if (!error) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(false, "cannot remove %s: %s", folder.u8string().c_str(), error.message().c_str());
}

// A file that is being removed or replaced can be neither there nor gone on Windows, and then the question fails.
static bool Exists(const std::filesystem::path& path) {
    std::error_code error;
    for (int i = 0; i < 100; ++i) {
        const bool there = std::filesystem::exists(path, error);
        if (!error) return there;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(false, "cannot look at %s: %s", path.u8string().c_str(), error.message().c_str());
    return false;
}

// Looks every 2 ms. What counts is that it was true once: asked again a moment later, it may be over.
template <typename Done>
static bool InTime(const Done& done, int tries) {
    for (int i = 0; i < tries; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return done();
}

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
        else if (i % 89 == 1) e = {T::Button, uint8_t(Button::Mute), 0.0f};
        else if (i % 73 == 0) e = {T::Button, uint8_t(int(Button::Action1) + 1), 1.0f};  // ENGINE
        else if (i % 73 == 1) e = {T::NavTurn, 0, i / 73 % 3 ? 1.0f : -1.0f};
        else if (i % 73 == 2) e = {T::Button, uint8_t(Button::NavPush), 1.0f};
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
    std::atomic<int> engine{-1}, view{-1}, overlay{-1}, perform{0}, held{0}, stripMode{-1}, track{-1};
    std::atomic<float> amount{0.0f};
    std::atomic<uint32_t> step{0};
    std::atomic<int> page{-1}, pages{-1}, selected{-1}, follow{-1}, steps{0};
    std::atomic<bool> automation{false}, playing{false}, macroAssign{false};
    std::atomic<float> knob[8]{};
    std::atomic<int> scene{-1}, pattern{-1}, muted{-1}, scenesSeen{0};
    std::atomic<int> missing{0}, listDown{0};
    std::atomic<int> key[kActionKeys]{};

    void Push(InputEvent::Type type, int index, float value) {
        std::lock_guard<std::mutex> lock(mutex);
        events.push_back({type, uint8_t(index), value});
    }
    // A push of the 4D encoder may work only when it is let go.
    void Press(Button b) {
        Push(InputEvent::Type::Button, int(b), 1.0f);
        if (b == Button::NavPush || HasTapAndHold(b) || IsActionKey(b)) Push(InputEvent::Type::Button, int(b), 0.0f);
    }
    // ENGINE, so many further, and take it.
    void NextEngine(int clicks = 1) {
        Press(Button(int(Button::Action1) + 1));
        for (int i = 0; i < std::abs(clicks); ++i) Push(InputEvent::Type::NavTurn, 0, clicks > 0 ? 1.0f : -1.0f);
        Press(Button::NavPush);
    }
    void Turn(int knob, float change) { Push(InputEvent::Type::EncoderTurn, knob, change); }
    // For MUTE and SOLO, which change the selected track when they are let go.
    void Tap(Button b) {
        Press(b);
        Push(InputEvent::Type::Button, int(b), 0.0f);
    }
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
        perform = p.perform;
        held = p.throwHeld;
        stripMode = int(p.stripMode);
        amount = p.throwAmount;
        step = p.seqStep;
        page = p.seqPage;
        pages = p.seqPages;
        selected = p.seqSelectedStep;
        follow = p.follow;
        steps = p.seqActiveMask;
        automation = p.automation;
        macroAssign = p.macroAssign;
        track = p.track;
        playing = p.playing;
        for (int i = 0; i < 8; ++i) knob[i] = p.encoders[i];
        scene = p.activeScene;
        pattern = p.activePat;
        muted = p.mutedTracks;
        missing = p.missingTracks;
        listDown = p.listDown;
        for (int i = 0; i < kActionKeys; ++i) key[i] = p.keys[i].state;
        overlay = int(p.overlay);  // last, so that who sees a page also sees its keys
        scenesSeen |= 1 << p.activeScene;
    }
};

// On the FILE page. One push only, once the list has been read: a second one opens the project again, and that stops
// what plays by then.
template <typename WaitFor>
static void OpenFirstProject(QueueMk3& mk3, EngineId engine, const WaitFor& waitFor) {
    waitFor("OPEN", [&] { return mk3.overlay == int(Overlay::File) && mk3.key[0] == ActionKey::Ready; });
    mk3.Press(Button::NavPush);
    waitFor("the project", [&] { return mk3.engine == int(engine); });
    waitFor("FILE closes", [&] { return mk3.overlay != int(Overlay::File); });
}

// The key for ENGINE is one of the views, so the FILE page is closed for it and opened again.
static void PressEngine(QueueMk3& mk3, int clicks = 1) {
    mk3.Press(Button::File);
    mk3.NextEngine(clicks);
    mk3.Press(Button::File);
}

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
    RemoveAll(folder);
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
        CHECK(InTime(done, 6000), "timed out: %s", what);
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
    RemoveAll(folder);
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
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto browserIs = [&](bool open) {
        return [&mk3, open] { return mk3.overlay == int(open ? Overlay::Browser : Overlay::None); };
    };
    mk3.Press(Button::Browser);
    waitFor("browser", browserIs(true));
    for (int i = 0; i < BrowserState::Files; ++i) mk3.Press(Button::NextTrack);  // from ALL to FILES, the last one
    waitFor("the files", [&] { return std::fabs(mk3.knob[0] - 1.0f) < 0.01f; });
    waitFor("second WAV file", [&] {
        if (mk3.knob[1] > 0.99f) return true;
        mk3.Press(Button::OctaveDown);  // the 4D encoder pushed down
        return false;
    });
    waitFor("preview of the second file", [&] { return last < -0.1f; });
    CHECK(mk3.engine == int(EngineId::DaisyVa), "a preview must leave the track alone");
    mk3.Press(Button::OctaveUp);
    waitFor("preview of the first file", [&] { return last > 0.1f; });

    mk3.Press(Button::NavPush);
    waitFor("first file on the track", [&] { return mk3.engine == int(EngineId::Sampler); });
    waitFor("closed with the file", browserIs(false));
    mk3.Press(Button::Browser);
    waitFor("browser for another file", browserIs(true));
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
    waitFor("closed with the second file", browserIs(false));
    mk3.Press(Button::Browser);
    waitFor("browser for the SoundFont", browserIs(true));

    mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);  // the SoundFont is the first of the files
    mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
    waitFor("the SoundFont", [&] { return mk3.knob[1] < 0.01f; });
    mk3.Press(Button::NavPush);
    waitFor("SoundFont on the track", [&] { return mk3.engine == int(EngineId::SoundFont); });
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    RemoveAll(folder);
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
            CHECK(InTime(done, 4000), "round %d, timed out: %s", round, what);
        };
        const auto engineIs = [&](EngineId e) { return [&mk3, e] { return mk3.engine == int(e); }; };
        const auto shifted = [&](Button b) {
            mk3.Press(Button::Shift);
            mk3.Press(b);
            mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
        };
        const auto saved = [&](const char* name) {
            waitFor(name, [&] { return Exists(folder / "projects" / name); });
        };
        const auto track = [&](int t) { mk3.Press(Button(int(Button::Track1) + t)); };
        const auto hearDown = [&] {
            mk3.Push(InputEvent::Type::NoteOn, 48, 1.0f);
            return last < -0.1f;
        };

        if (round == 0) {
            // Track 1: a DX7 voice from the bank. Track 2: the second WAV file.
            mk3.Press(Button::Browser);
            for (int i = 0; i < BrowserState::Banks; ++i) mk3.Push(InputEvent::Type::EncoderTurn, 0, 0.026f);  // from ALL
            const float banks = float(BrowserState::Banks) / float(BrowserState::kTabs - 1);
            waitFor("DX7 list", [&] { return std::fabs(mk3.knob[0] - banks) < 0.01f; });
            const float voice8 = 7.0f / float(kDx7BankVoices - 1);
            // All voices of this bank have one name. The first that is heard must not pass for the others.
            waitFor("the first voice", [&] { return mk3.knob[1] == 0.0f; });
            mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
            waitFor("the second voice", [&] { return mk3.knob[1] > 0.0f; });
            waitFor("it is on the track", engineIs(EngineId::MsfaDx7));
            // One step, then wait until the screen shows it. A second turn sent before that is still on its way
            // when the knob reads voice 8, and goes on to voice 9. ThreadSanitizer on a busy computer once took 2 s.
            waitFor("voice 8", [&] {
                const float before = mk3.knob[1];
                if (std::fabs(before - voice8) < 0.001f) return true;
                mk3.Push(InputEvent::Type::NavTurn, 0, before < voice8 ? 1.0f : -1.0f);
                for (int i = 0; i < 30000 && mk3.knob[1] == before; ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                return false;
            });
            waitFor("preview of a voice", [&] { return std::fabs(last) > 0.001f; });
            mk3.Press(Button::NavPush);  // only one: it closes the page, and the next would be for the view under it
            waitFor("DX7 voice", engineIs(EngineId::MsfaDx7));
            waitFor("closed with the voice", [&] { return mk3.overlay == int(Overlay::None); });
            track(1);
            waitFor("track 2", engineIs(EngineId::DaisyVa));
            mk3.Press(Button::Browser);
            waitFor("the sounds", [&] { return mk3.overlay == int(Overlay::Browser); });
            for (int i = 0; i < BrowserState::kTabs; ++i) mk3.Push(InputEvent::Type::EncoderTurn, 0, 0.026f);  // to the files
            waitFor("WAV list", [&] { return std::fabs(mk3.knob[0] - 1.0f) < 0.01f; });
            mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
            mk3.Press(Button::NavPush);
            waitFor("sampler", engineIs(EngineId::Sampler));
            mk3.Press(Button::ViewMix);
            waitFor("0 dB", [&] { return mk3.view == int(View::Mix) && mk3.knob[0] == kDefaultLevel; });
            mk3.Push(InputEvent::Type::EncoderTurn, 0, -0.1f);
            mk3.Push(InputEvent::Type::EncoderTurn, 1, 0.05f);
            waitFor("level and pan", [&] { return std::fabs(mk3.knob[0] - 0.65f) + std::fabs(mk3.knob[1] - 0.55f) < 0.001f; });
            mk3.Push(InputEvent::Type::EncoderTurn, 3, 0.3f);
            mk3.Press(Button::NextTrack);
            mk3.Press(Button::NextTrack);
            waitFor("DELAY page", [&] { return mk3.knob[4] == DefaultFxParam(kDelayTime) && mk3.knob[3] > 0.29f; });
            mk3.Push(InputEvent::Type::EncoderTurn, 5, 0.5f);
            mk3.Press(Button::PrevTrack);
            mk3.Press(Button::PrevTrack);
            mk3.Press(Button::ViewSound);
            shifted(Button::File);
            saved("PROJECT_001.monad");
            CHECK(mk3.overlay == int(Overlay::None), "saving opens no page");
            mk3.Press(Button::File);
            waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });

            // Now spoil it. The first push only warns.
            PressEngine(mk3, -2);  // from the FILE page, to DX7: SF2 has no file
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
            OpenFirstProject(mk3, EngineId::Sampler, waitFor);
        }
        waitFor("project is back", engineIs(EngineId::Sampler));
        waitFor("its sample plays", hearDown);
        track(0);
        waitFor("its DX7 voice", engineIs(EngineId::MsfaDx7));
        waitFor("closed", [&] { return mk3.overlay == int(Overlay::None); });
        waitFor("voice 8 has algorithm 8", [&] { return std::fabs(mk3.knob[0] - 7.0f / 31.0f) < 0.001f; });
        mk3.Press(Button::ViewMix);
        waitFor("track 1 at 0 dB", [&] { return mk3.view == int(View::Mix) && mk3.knob[0] == kDefaultLevel; });
        mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
        waitFor("its level and pan", [&] { return std::fabs(mk3.knob[0] - 0.65f) + std::fabs(mk3.knob[1] - 0.55f) < 0.001f; });
        waitFor("its SEND B", [&] { return std::fabs(mk3.knob[3] - 0.3f) < 0.001f; });
        mk3.Press(Button::NextTrack);
        mk3.Press(Button::NextTrack);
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
    RemoveAll(folder);
}

// Saving a project that a later version wrote must not touch its file.
static void TestNewerProject() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_newer_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    const auto textOf = [&](const char* name) {
        std::ifstream in(folder / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const std::string newer = "monad-project 2\nmeta title=\"Later\"\ntrack 1 engine=plaits warmth=1\nend\n";
    std::ofstream(folder / "later.monad", std::ios::binary) << newer;

    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 4000), "timed out: %s", what);
    };
    const auto save = [&](const char* name) {
        waitFor(name, [&] {
            if (Exists(folder / name)) return true;
            mk3.Press(Button::Shift);
            mk3.Press(Button::File);
            mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
            // Again only if nothing came of it, because the save before was not over. During a save it opens FILE.
            return InTime([&] { return Exists(folder / name); }, 1000);
        });
    };
    mk3.Press(Button::File);
    waitFor("the newer project", [&] {
        if (mk3.engine == int(EngineId::Plaits)) return true;
        mk3.Press(Button::NavPush);
        return false;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(mk3.overlay == int(Overlay::File), "the page says that something was left out");
    save("PROJECT_001.monad");
    CHECK(textOf("later.monad") == newer);
    const std::string first = textOf("PROJECT_001.monad");
    CHECK(first.find("title=\"Later\"") != std::string::npos && first.find("engine=plaits") != std::string::npos);

    // From then on it is a normal project, saved in place.
    std::filesystem::remove(folder / "PROJECT_001.monad");
    save("PROJECT_001.monad");
    CHECK(textOf("PROJECT_001.monad") == first && !Exists(folder / "PROJECT_002.monad"));
    app->Stop();
    running = false;
    audio.join();
    RemoveAll(folder);
}

// The trim comes with a project, is saved with it, and goes when ENGINE takes the sound away.
static void TestTrim() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_trim_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    const auto text = [&] {
        std::ifstream in(folder / "PROJECT_001.monad", std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    std::ofstream(folder / "PROJECT_001.monad", std::ios::binary)
        << "monad-project 2\ntrack 1 engine=plaits trim=-6\nend\n";

    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 4000), "timed out: %s", what);
    };
    const auto saveUntil = [&](const char* what, auto done) {
        waitFor(what, [&] {
            if (done(text())) return true;
            mk3.Press(Button::Shift);
            mk3.Press(Button::File);
            mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
            // Again only if nothing came of it, because the save before was not over. During a save it opens FILE.
            return InTime([&] { return done(text()); }, 1000);
        });
    };
    mk3.Press(Button::File);
    OpenFirstProject(mk3, EngineId::Plaits, waitFor);
    saveUntil("saved with its trim", [](const std::string& t) {
        return t.find("tempo") != std::string::npos && t.find("trim=-6") != std::string::npos;
    });
    CHECK(mk3.overlay == int(Overlay::None));
    mk3.NextEngine();
    waitFor("another engine", [&] { return mk3.engine != int(EngineId::Plaits); });
    saveUntil("saved without a trim", [](const std::string& t) {
        return !t.empty() && t.find("trim=") == std::string::npos;
    });
    app->Stop();
    running = false;
    audio.join();
    RemoveAll(folder);
}

// A project whose samples were moved or replaced: what it plays, what it saves, and that this alone is no
// reason to ask about unsaved changes.
static void TestProjectSamples() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_samples_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "new");
    const auto textOf = [&](const std::string& name) {
        std::ifstream in(folder / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto check = [&](const std::string& bytes) {
        char text[64];
        std::snprintf(text, sizeof text, "bytes=%d crc32=%08x", int(bytes.size()), unsigned(Crc32(0, bytes.data(), bytes.size())));
        return std::string(text);
    };
    WriteLevelWav(folder / "new" / "moved.wav", 1000, 2000);
    WriteLevelWav(folder / "replaced.wav", 2000, 2000);
    WriteLevelWav(folder / "old.wav", 3000, 2000);
    const std::string moved = check(textOf("new/moved.wav")), old = check(textOf("old.wav")), other = check("something else");
    // The first in the list is the one that a push loads.
    std::ofstream(folder / "a.monad", std::ios::binary)
        << "monad-project 2\ntrack 1 engine=sampler\nfile 1 path=\"moved.wav\" " << moved
        << "\ntrack 2 engine=sampler\nfile 2 path=\"replaced.wav\" " << other
        << "\ntrack 3 engine=sampler\nfile 3 path=\"old.wav\"\ntrack 4 engine=sampler\nfile 4 path=\"gone.wav\" " << other << "\nend\n";
    std::ofstream(folder / "b.monad", std::ios::binary) << "monad-project 2\ntrack 1 engine=plaits\nend\n";

    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 4000), "timed out: %s", what);
    };
    const auto withProject = [&](auto use) {
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder(folder.u8string());
        app->SetProjectFolder(folder.u8string());
        std::atomic<bool> running{true};
        std::thread audio([&] {
            float out[kAudioFrames * 2];
            while (running) {
                App::AudioCallback(app.get(), out, kAudioFrames);
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        });
        app->Start();
        mk3.Press(Button::File);
        OpenFirstProject(mk3, EngineId::Sampler, waitFor);
        // gone.wav is not there, so the page for missing files opens over the list, once all files are read. FILE goes back.
        waitFor("the page for missing files", [&] { return mk3.overlay == int(Overlay::Missing); });
        mk3.Press(Button::File);
        waitFor("the list again", [&] { return mk3.overlay == int(Overlay::File); });
        mk3.Press(Button::Track1);  // the page had selected the track of the file, and engines are those of the selected one
        use(mk3);
        app->Stop();
        running = false;
        audio.join();
    };

    // A single push loads another project, although the first one knows more about its files now.
    withProject([&](QueueMk3& mk3) {
        mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
        mk3.Press(Button::NavPush);
        waitFor("the other project, without a question", [&] { return mk3.engine == int(EngineId::Plaits); });
    });

    const std::string wanted[] = {"file 1 path=\"new/moved.wav\" mono=off " + moved + "\n",
                                  "file 2 path=\"replaced.wav\" mono=off " + other + "\n",  // still asks for the original
                                  "file 3 path=\"old.wav\" mono=off " + old + "\n",
                                  "file 4 path=\"gone.wav\" mono=off " + other + "\n"};
    withProject([&](QueueMk3& mk3) {
        int files = 0;
        waitFor("a save with all files", [&] {
            char name[32];
            std::snprintf(name, sizeof name, "PROJECT_%03d.monad", ++files);
            waitFor(name, [&] {
                if (Exists(folder / name)) return true;
                mk3.Press(Button::Shift);  // SHIFT + push saves as new
                mk3.Press(Button::NavPush);
                mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                return false;
            });
            const std::string saved = textOf(name);
            for (const std::string& line : wanted)
                if (saved.find(line) == std::string::npos) return false;
            return true;
        });
    });
    RemoveAll(folder);
}

// The last song opens at the start with a renamed, a replaced and a lost file. The page offers what looks alike,
// plays it, and what is chosen or skipped is what SAVE writes.
static void TestMissingFiles() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_missing_test_" + std::to_string(std::random_device()()));
    const fs::path samples = folder / "samples", projects = folder / "projects";
    fs::create_directories(samples / "old");
    fs::create_directories(samples / "breaks");
    fs::create_directories(projects);
    const auto textOf = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto check = [&](const std::string& bytes) {
        char text[64];
        std::snprintf(text, sizeof text, "bytes=%d crc32=%08x", int(bytes.size()), unsigned(Crc32(0, bytes.data(), bytes.size())));
        return std::string(text);
    };
    WriteLevelWav(samples / "old" / "amen_break.wav", 12000, 400000);  // breaks/amen.wav under another name
    WriteLevelWav(samples / "amen_165.wav", -12000, 300000);
    WriteLevelWav(samples / "snare.wav", 100, 100);
    WriteLevelWav(samples / "breaks" / "replaced.wav", 200, 1000);  // no longer the file of the project
    const std::string amen = check(textOf(samples / "old" / "amen_break.wav"));
    const std::string replaced = check(textOf(samples / "breaks" / "replaced.wav"));
    const std::string before = check("something else"), rhodes = check("a sound font");
    const std::string lost = "file 6 path=\"keys/rhodes.sf2\" mono=off " + rhodes + "\n";
    std::ofstream(projects / "a.monad", std::ios::binary)
        << "monad-project 2\ntrack 1 engine=sampler\nfile 1 path=\"breaks/replaced.wav\" " << before
        << "\ntrack 2 engine=sampler\nfile 2 path=\"breaks/amen.wav\" " << amen
        << "\ntrack 5 engine=sampler\nfile 5 path=\"breaks/amen.wav\" mono=on " << amen
        << "\ntrack 6 engine=soundfont\n" << lost << "end\n";
    std::ofstream(projects / ".last", std::ios::binary) << "a.monad";

    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(samples.u8string());
    app->SetProjectFolder(projects.u8string());
    app->SetContinueLast(true);
    std::atomic<bool> running{true};
    std::atomic<float> loudest{0.0f};
    std::atomic<int> blocks{0};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            float level = 0.0f;
            for (float v : out)
                if (std::fabs(v) > std::fabs(level)) level = v;
            loudest = level;
            ++blocks;
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 5000), "timed out: %s (page %d, missing %d, track %d)", what, mk3.overlay.load(), mk3.missing.load(),
              mk3.track.load());
    };
    const auto pageIs = [&](Overlay o) { return [&mk3, o] { return mk3.overlay == int(o); }; };
    const auto silent = [&](const char* what) {
        waitFor(what, [&] {
            const int from = blocks;
            while (blocks < from + 40) {
                if (std::fabs(loudest.load()) > 0.001f) return false;
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
            return true;
        });
    };
    const auto shifted = [&](Button b) {
        mk3.Press(Button::Shift);
        mk3.Press(b);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    };
    int saves = 0;
    const auto save = [&] {
        char name[32];
        std::snprintf(name, sizeof name, "PROJECT_%03d.monad", ++saves);
        if (mk3.overlay != int(Overlay::File)) mk3.Press(Button::File);
        waitFor("the file page", pageIs(Overlay::File));
        shifted(Button::NavPush);  // saves as new
        waitFor(name, [&] { return Exists(projects / name); });
        // The keys of the page do nothing until the app has heard of it.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        waitFor("SAVE", [&] { return mk3.key[1] == ActionKey::Ready; });
        return textOf(projects / name);
    };

    // By itself, with the first file selected and its track.
    waitFor("the page", pageIs(Overlay::Missing));
    waitFor("the groups", [&] { return mk3.missing == 0x33; });
    CHECK(mk3.track == 0, "%d", mk3.track.load());

    // The replaced file: skip it. The old name and checksum stay in the project.
    mk3.Press(Button(int(Button::Action1) + 1));
    waitFor("the next file", [&] { return mk3.missing == 0x32 && mk3.track == 1; });

    // The amen: the file of the right size is first. Another choice is heard, and both are.
    waitFor("choices", [&] { return mk3.listDown == 1; });
    mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
    waitFor("the second choice", [&] { return loudest < -0.05f; });
    mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
    waitFor("the first choice", [&] { return loudest > 0.05f; });
    // Leaving the page stops it. The way back is a tap on the second knob of the FILE page.
    mk3.Press(Button::ViewSound);
    waitFor("the view", pageIs(Overlay::None));
    silent("the preview stops with the page");
    CHECK(mk3.missing == 0x32);
    const auto tapBack = [&] {
        if (mk3.overlay != int(Overlay::File)) mk3.Press(Button::File);  // a second press would close it
        waitFor("the file page", pageIs(Overlay::File));
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        mk3.Push(InputEvent::Type::EncoderTouch, 1, 1.0f);
        mk3.Push(InputEvent::Type::EncoderTouch, 1, 0.0f);
        waitFor("the page again", pageIs(Overlay::Missing));
    };
    tapBack();
    // All of them again, also the skipped one.
    waitFor("all three", [&] { return mk3.missing == 0x33 && mk3.track == 0; });
    mk3.Press(Button(int(Button::Action1) + 1));
    waitFor("the amen", [&] { return mk3.missing == 0x32 && mk3.track == 1; });

    // One choice settles both tracks that want this file.
    mk3.Press(Button::Action1);
    waitFor("the last file", [&] { return mk3.missing == 0x20 && mk3.track == 5; });
    CHECK(mk3.overlay == int(Overlay::Missing));

    // The last entry leads to the browser, for the track of the file.
    mk3.Press(Button::Action1);  // nothing has a name like it, so this is the only entry
    waitFor("the browser", pageIs(Overlay::Browser));
    CHECK(mk3.track == 5 && mk3.missing == 0x20);
    tapBack();  // with the skipped one again
    waitFor("both", [&] { return mk3.missing == 0x21 && mk3.track == 0; });
    mk3.Press(Button(int(Button::Action1) + 1));
    waitFor("the lost one again", [&] { return mk3.missing == 0x20 && mk3.track == 5; });
    mk3.Press(Button(int(Button::Action1) + 1));
    waitFor("the page to close", [&] { return mk3.overlay == int(Overlay::None) && mk3.missing == 0; });

    const std::string saved = save();
    for (const std::string& line : {"file 1 path=\"breaks/replaced.wav\" mono=off " + before + "\n",
                                    "file 2 path=\"old/amen_break.wav\" mono=off " + amen + "\n",
                                    "file 5 path=\"old/amen_break.wav\" mono=on " + amen + "\n", lost})
        CHECK(saved.find(line) != std::string::npos, "%s not in\n%s", line.c_str(), saved.c_str());

    // The replaced file is taken on purpose: choose it, and the project keeps its checksum.
    tapBack();
    waitFor("the replaced one", [&] { return mk3.missing == 0x21 && mk3.track == 0 && mk3.listDown == 1; });
    mk3.Press(Button::Action1);
    waitFor("the lost one", [&] { return mk3.missing == 0x20; });
    mk3.Press(Button(int(Button::Action1) + 2));  // SKIP ALL
    waitFor("the page to close", [&] { return mk3.overlay == int(Overlay::None) && mk3.missing == 0; });
    const std::string accepted = save();
    for (const std::string& line : {"file 1 path=\"breaks/replaced.wav\" mono=off " + replaced + "\n", lost})
        CHECK(accepted.find(line) != std::string::npos, "%s not in\n%s", line.c_str(), accepted.c_str());

    // NEW drops all of it.
    mk3.Press(Button(int(Button::Action1) + 2));
    waitFor("an empty project", [&] { return mk3.engine != int(EngineId::Sampler) && mk3.engine != int(EngineId::SoundFont); });
    CHECK(mk3.missing == 0);
    app->Stop();
    running = false;
    audio.join();
    RemoveAll(folder);
}

// NOTE on the SEQ view sets the length of the selected step's note, and leaves the tempo alone.
static void TestNoteLength() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_length_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "a.monad", std::ios::binary)
        << "monad-project 2\ntempo bpm=97\ntrack 1 engine=drum\nstep 1 1 1 note=42 gate=0.25\nstep 1 1 2 note=43 gate=8\nend\n";
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto shows = [&](int gate) {
        return [&mk3, gate] { return std::fabs(mk3.knob[4] - float(GatePosition(gate)) / float(kGatePositions - 1)) < 0.001f; };
    };
    const auto turn = [&](float positions) {
        mk3.Push(InputEvent::Type::EncoderTurn, 4, positions / float(kGatePositions - 1));
    };
    mk3.Press(Button::File);
    OpenFirstProject(mk3, EngineId::DaisyDrum, waitFor);
    mk3.Press(Button::ViewSeq);
    waitFor("the first step", [&] { return mk3.view == int(View::Seq) && shows(4)(); });
    turn(12.0f);
    waitFor("one step", shows(kGateUnits));
    for (int i = 0; i < 10; ++i) turn(0.2f);  // slowly
    waitFor("a step and a half", shows(kGateUnits * 3 / 2));
    mk3.Push(InputEvent::Type::EncoderTurn, 0, 1.0f / float(kPageSteps - 1));  // STEP, over the one page of this pattern
    waitFor("the second step", shows(8 * kGateUnits));
    turn(200.0f);
    waitFor("the longest", shows(kMaxGate));
    mk3.Press(Button::File);
    waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });
    mk3.Press(Button::Shift);
    mk3.Press(Button::NavPush);
    mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    const std::filesystem::path saved = folder / "PROJECT_001.monad";
    waitFor("saved", [&] { return Exists(saved); });
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    std::ifstream in(saved, std::ios::binary);
    auto p = std::make_unique<ProjectData>();
    CHECK(ReadProject(std::string(std::istreambuf_iterator<char>(in), {}), *p) == LoadError::None && !p->fromNewer);
    const SeqStep* steps = p->tracks[0].patterns[0].steps;
    CHECK(steps[0].gate == 24 && steps[1].gate == kMaxGate && p->bpm == 97.0f, "%d %d", int(steps[0].gate), int(steps[1].gate));
    in.close();
    RemoveAll(folder);
}

// Two scenes of one bar each, the first with a note in the middle, the second with one on its first step. If the switch
// comes after that step has started, the note is a whole bar late.
// The arrows and FOLLOW choose the 16 steps that the screen and the pads work on.
static void TestPages() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_page_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "a.monad", std::ios::binary)
        << "monad-project 2\ntempo bpm=200\ntrack 1 engine=drum\npattern 1 1 length=" << kSeqSteps << "\nstep 1 1 1 note=42\nend\n";
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto step = [&](int column) { mk3.Push(InputEvent::Type::StepToggle, column, 1.0f); };
    mk3.Press(Button::File);
    OpenFirstProject(mk3, EngineId::DaisyDrum, waitFor);
    mk3.Press(Button::StepMode);
    constexpr int kPages = kSeqSteps / kPageSteps;
    waitFor("the first page", [&] { return mk3.pages == kPages && mk3.page == 0 && mk3.steps == 1 && mk3.follow == 1; });
    step(3);
    waitFor("step 4", [&] { return mk3.steps == 0x9 && mk3.selected == 3; });
    mk3.Press(Button::PagePrev);
    mk3.Press(Button::PageNext);
    waitFor("page 2", [&] { return mk3.page == 1 && mk3.steps == 0 && mk3.selected == 19 && mk3.follow == 0; });
    step(0);
    waitFor("step 17", [&] { return mk3.steps == 1 && mk3.selected == 16; });
    mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
    waitFor("back to step 16", [&] { return mk3.page == 0 && mk3.selected == 15; });
    mk3.Push(InputEvent::Type::EncoderTurn, 0, 1.0f / float(kSeqSteps - 1));
    waitFor("step 17 with the knob", [&] { return mk3.page == 1 && mk3.selected == 16; });
    mk3.Press(Button::Erase);
    mk3.Push(InputEvent::Type::PadHit, 0, 1.0f);
    waitFor("erased", [&] { return mk3.steps == 0; });
    mk3.Push(InputEvent::Type::Button, int(Button::Erase), 0.0f);
    mk3.Press(Button(int(Button::Track1) + 1));
    waitFor("a track with one page", [&] { return mk3.pages == 1 && mk3.page == 0; });
    mk3.Press(Button::PageNext);
    step(6);
    waitFor("the arrow did nothing", [&] { return mk3.selected == 6 && mk3.page == 0; });
    mk3.Press(Button::Track1);
    waitFor("the selection comes to the page", [&] { return mk3.pages == kPages && mk3.page == 0 && mk3.selected == 0; });

    mk3.Press(Button::Follow);
    mk3.Press(Button::Play);
    for (int page : {1, 2, 0}) waitFor("following", [&] { return mk3.page == page && mk3.follow == 1; });
    mk3.Press(Button::PageNext);
    waitFor("chosen by hand", [&] { return mk3.page == 1 && mk3.follow == 0; });
    const uint32_t now = mk3.step;
    waitFor("two pages later", [&] { return mk3.step > now + 2 * kPageSteps; });
    CHECK(mk3.page == 1);
    mk3.Push(InputEvent::Type::EncoderTurn, 3, -1.0f);  // LENGTH
    mk3.Push(InputEvent::Type::EncoderTurn, 3, 15.0f / float(kSeqSteps - 1));
    waitFor("shortened", [&] { return mk3.pages == 1 && mk3.page == 0 && mk3.selected < kPageSteps; });

    // Many small turns add up, also where one step of the knob is small.
    const auto shows = [&](int knob, float value) {
        return [&mk3, knob, value] { return std::fabs(mk3.knob[knob] - value) < 0.001f; };
    };
    mk3.Push(InputEvent::Type::EncoderTurn, 3, 1.0f);
    waitFor("the full length", [&] { return mk3.pages == kPages; });
    for (int i = 0; i < 30; ++i) mk3.Push(InputEvent::Type::EncoderTurn, 6, 0.1f / 1.5f / float(kSeqSteps));
    // It starts from the two steps that were set by hand.
    waitFor("EUCLID 5", shows(6, 5.0f / float(kSeqSteps)));
    for (int i = 0; i < 50; ++i) mk3.Push(InputEvent::Type::EncoderTurn, 7, 0.1f / 1.5f / float(kSeqSteps - 1));
    waitFor("ROTATE 5", shows(7, 5.0f / float(kSeqSteps - 1)));

    // Knob 4 of the pad page has two values, and each one stays while the other is shown.
    mk3.Press(Button::PadMode);  // the first tap only changes the pads
    mk3.Press(Button::PadMode);
    waitFor("the sensitivity", shows(3, kDefaultPadSensitivity));
    mk3.Push(InputEvent::Type::EncoderTurn, 3, 0.1f);
    waitFor("more sensitive", shows(3, kDefaultPadSensitivity + 0.1f));
    mk3.Press(Button::FixedVel);
    waitFor("the fixed velocity", shows(3, 110.0f / 127.0f));
    mk3.Push(InputEvent::Type::EncoderTurn, 3, -0.2f);
    waitFor("a lower fixed velocity", shows(3, 110.0f / 127.0f - 0.2f));
    mk3.Press(Button::FixedVel);
    waitFor("the sensitivity again", shows(3, kDefaultPadSensitivity + 0.1f));
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    RemoveAll(folder);
}

static bool SameStep(const SeqStep& a, const SeqStep& b) {
    for (int slot = 0; slot < kNumLockSlots; ++slot) {
        const StepLock *x = FindLock(a, slot), *y = FindLock(b, slot);
        if (!x != !y || (x && x->value != y->value)) return false;
    }
    return a.active == b.active && a.note == b.note && a.velocity == b.velocity && a.gate == b.gate && a.prob == b.prob &&
           a.condA == b.condA && a.condB == b.condB && a.ratchet == b.ratchet && a.trick == b.trick;
}

// REC keeps how long a pad was held, and DUPLICATE + > makes the pattern twice as long.
static void TestRecordAndDouble() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_record_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "a.monad", std::ios::binary)
        << "monad-project 2\ntempo bpm=60\ntrack 1 engine=drum\npattern 1 1 length=32\nend\n";
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto pad = [&](int p, bool down) { mk3.Push(InputEvent::Type::PadHit, p, down ? 0.9f : 0.0f); };
    int files = 0;
    const auto save = [&] {
        char name[32];
        std::snprintf(name, sizeof name, "PROJECT_%03d.monad", ++files);
        mk3.Press(Button::File);
        waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });
        mk3.Press(Button::Shift);
        mk3.Press(Button::NavPush);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
        waitFor(name, [&] { return Exists(folder / name); });
        // The next save does nothing until the app has heard of this one.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        waitFor("SAVE", [&] { return mk3.key[1] == ActionKey::Ready; });
        mk3.Press(Button::File);
        waitFor("closed", [&] { return mk3.overlay == int(Overlay::None); });
        std::ifstream in(folder / name, std::ios::binary);
        auto project = std::make_unique<ProjectData>();
        CHECK(ReadProject(std::string(std::istreambuf_iterator<char>(in), {}), *project) == LoadError::None);
        return project;
    };
    mk3.Press(Button::File);
    OpenFirstProject(mk3, EngineId::DaisyDrum, waitFor);
    mk3.Press(Button::ViewSeq);
    mk3.Press(Button::PadMode);
    mk3.Press(Button::Rec);
    mk3.Press(Button::Play);
    waitFor("the second step", [&] { return mk3.playing && mk3.step >= 1; });
    pad(0, true);
    waitFor("a note", [&] { return mk3.steps != 0; });
    const int from = int(mk3.step);
    waitFor("eight steps", [&] { return int(mk3.step) >= from + 8; });
    pad(0, false);
    mk3.Press(Button::Follow);  // shows when the pad has been handled
    waitFor("let go", [&] { return mk3.follow == 0; });
    const int held = int(mk3.step) - from;
    pad(1, true);
    const int second = int(mk3.step);
    waitFor("four steps", [&] { return int(mk3.step) >= second + 4; });
    mk3.Press(Button::Stop);
    waitFor("stopped", [&] { return !mk3.playing; });
    pad(1, false);  // the end was not played, so the length stays as it was
    mk3.Press(Button::Rec);
    auto p = save();
    int gates[2] = {}, notes = 0;
    for (const SeqStep& s : p->tracks[0].patterns[0].steps)
        if (s.active && notes < 2) gates[notes++] = s.gate;
    // The step on the panel is up to one picture late.
    CHECK(notes == 2 && std::abs(gates[0] - held * kGateUnits) <= 3 * kGateUnits, "%d steps held, gate %d", held, gates[0]);
    CHECK(gates[1] == SeqStep{}.gate, "%d", gates[1]);

    const auto twice = [&] {
        mk3.Press(Button::Shift);
        mk3.Press(Button::Duplicate);
        mk3.Push(InputEvent::Type::Button, int(Button::Duplicate), 0.0f);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    };
    CHECK(mk3.pages == 2);
    twice();
    waitFor("64 steps", [&] { return mk3.pages == 4; });
    twice();  // no room
    p = save();
    const SeqTrackPattern& doubled = p->tracks[0].patterns[0];
    CHECK(doubled.length == 64 && p->tracks[0].activePattern == 0);
    for (int i = 0; i < 32; ++i) CHECK(SameStep(doubled.steps[i], doubled.steps[i + 32]), "step %d", i);
    mk3.Press(Button::Shift);
    pad(0, true);  // undo
    pad(0, false);
    mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    waitFor("32 steps again", [&] { return mk3.pages == 2; });
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    RemoveAll(folder);
}

// What SHIFT + pad 1 takes back belongs to one pattern slot, and must not end up in another.
static void TestUndo() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_undo_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "a.monad", std::ios::binary)
        << "monad-project 2\ntrack 1 engine=drum\nstep 1 1 1 note=42\nstep 1 2 3 note=42\nstep 1 3 4 note=42\nend\n";
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto held = [&](Button hold, auto press) {
        mk3.Press(hold);
        press();
        mk3.Push(InputEvent::Type::Button, int(hold), 0.0f);
    };
    const auto pad = [&](int p) {
        mk3.Push(InputEvent::Type::PadHit, p, 0.9f);
        mk3.Push(InputEvent::Type::PadHit, p, 0.0f);
    };
    const auto twice = [&] { held(Button::Shift, [&] { held(Button::Duplicate, [] {}); }); };
    // The PATTERN screen stays open. Its fourth knob shows whether there is something to undo.
    const auto shows = [&](const char* what, int steps, int pages, bool canUndo) {
        waitFor(what, [&] { return mk3.steps == steps && mk3.pages == pages && (mk3.knob[3] > 0.5f) == canUndo; });
    };
    // FOLLOW shows when everything before it has been handled, also if that changed nothing.
    const auto undo = [&] {
        const int follow = mk3.follow;
        held(Button::Shift, [&] { pad(0); });
        mk3.Press(Button::Follow);
        waitFor("undo handled", [&] { return mk3.follow != follow; });
    };
    mk3.Press(Button::File);
    OpenFirstProject(mk3, EngineId::DaisyDrum, waitFor);
    mk3.Press(Button::ViewSeq);
    mk3.Push(InputEvent::Type::Button, int(Button::Pattern), 1.0f);  // held, or the page closes with the first pad
    waitFor("PATTERN", [&] { return mk3.overlay == int(Overlay::Pattern); });
    shows("pattern 1", 0x1, 1, false);
    twice();
    shows("twice as long", 0x1, 2, true);

    pad(1);
    shows("pattern 2 has nothing to undo", 0x4, 1, false);
    undo();
    shows("pattern 2 is untouched", 0x4, 1, false);
    mk3.Press(Button(int(Button::Track1) + 1));
    waitFor("track 2", [&] { return mk3.track == 1 && mk3.knob[3] < 0.5f; });
    mk3.Press(Button::Track1);
    pad(0);
    shows("pattern 1 still has", 0x1, 2, true);
    undo();
    shows("undone", 0x1, 1, false);

    // Pattern 3 is copied over the one that could be undone.
    twice();
    shows("twice as long again", 0x1, 2, true);
    pad(2);
    shows("pattern 3", 0x8, 1, false);
    held(Button::Duplicate, [&] { pad(0); });
    shows("a copy of pattern 3", 0x8, 1, true);
    undo();
    shows("what the copy replaced", 0x1, 2, false);
    held(Button::Shift, [&] { pad(1); });  // redo
    shows("the copy again", 0x8, 1, true);

    // Track 2 has nothing to undo, also right after track 1 had.
    twice();
    shows("once more", 0x8, 2, true);
    mk3.Press(Button(int(Button::Track1) + 1));
    waitFor("nothing on track 2", [&] { return mk3.track == 1 && mk3.knob[3] < 0.5f; });
    app->Stop();
    app.reset();
    RemoveAll(folder);
}

static void TestSceneChain() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_chain_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "a.monad", std::ios::binary)
        << "monad-project 2\ntempo bpm=200 swing=0\nsong scene=1 quantize=bar chain=on muted=none\n"
           "scene 1 muted=none bars=1 chain=on patterns=1,1,1,1,1,1,1,1\n"
           "scene 2 muted=none bars=1 chain=on patterns=2,1,1,1,1,1,1,1\n"
           "scene 3 chain=off\nscene 4 chain=off\nscene 5 chain=off\nscene 6 chain=off\nscene 7 chain=off\nscene 8 chain=off\n"
           "track 1 engine=drum\nparam 1 length=0\nstep 1 1 9 note=42 vel=127\nstep 1 2 1 note=42 vel=127\nend\n";
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true}, record{false};
    std::vector<int> onsets;  // in frames
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        int frame = 0, quiet = 0;
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            for (size_t i = 0; record && i < kAudioFrames; ++i, ++frame) {
                const bool loud = std::fabs(out[i * 2]) > 0.02f;
                if (loud && quiet > 6000) onsets.push_back(frame);
                quiet = loud ? 0 : quiet + 1;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    mk3.Press(Button::File);
    OpenFirstProject(mk3, EngineId::DaisyDrum, waitFor);
    record = true;
    mk3.Press(Button::Play);
    waitFor("four bars and a bit", [&] { return mk3.step >= 66; });
    app->Stop();
    running = false;
    audio.join();
    constexpr int kStep = 3600;  // frames at 200 BPM
    const int expected[] = {8, 16, 40, 48};
    CHECK(onsets.size() == 4, "%d notes", int(onsets.size()));
    for (int i = 1; i < 4; ++i) {
        const int steps = expected[i] - expected[0], frames = onsets[size_t(i)] - onsets[0];
        CHECK(std::abs(frames - steps * kStep) < 300, "note %d came after %.2f steps, not %d", i + 1, double(frames) / kStep, steps);
    }
    RemoveAll(folder);
}

// Stores three scenes, plays them as a song, and gets the same after saving and loading.
static void TestStoreScenes() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_scene_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "saved");
    std::string text = "monad-project 2\ntempo bpm=200 swing=0\nsong scene=1 quantize=bar chain=off muted=none\n";
    for (int i = 1; i <= kNumScenes; ++i) text += "scene " + std::to_string(i) + " chain=off\n";
    std::ofstream(folder / "a.monad", std::ios::binary)
        << text << "track 1 engine=drum\nstep 1 1 1 note=42\nstep 1 2 3 note=42\nstep 1 3 4 note=42\nend\n";

    // Opens the only project in a folder, runs the test and gives back what SHIFT + push in FILE then saves.
    const auto session = [&](const fs::path& projects, auto test) {
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder(folder.u8string());
        app->SetProjectFolder(projects.u8string());
        std::atomic<bool> running{true};
        std::thread audio([&] {
            float out[kAudioFrames * 2];
            while (running) {
                App::AudioCallback(app.get(), out, kAudioFrames);
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        });
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 6000), "timed out: %s", what);
        };
        mk3.Press(Button::File);
        OpenFirstProject(mk3, EngineId::DaisyDrum, waitFor);
        test(mk3, waitFor);
        const fs::path file = projects / "PROJECT_001.monad";
        if (Overlay(mk3.overlay.load()) != Overlay::File) mk3.Press(Button::File);
        waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });
        mk3.Press(Button::Shift);
        mk3.Press(Button::NavPush);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
        waitFor("the file", [&] { return Exists(file); });
        app->Stop();
        running = false;
        audio.join();
        app.reset();
        std::ifstream in(file, std::ios::binary);
        auto project = std::make_unique<ProjectData>();
        CHECK(ReadProject(std::string(std::istreambuf_iterator<char>(in), {}), *project) == LoadError::None);
        return project;
    };
    const auto pad = [](QueueMk3& mk3, int p) {
        mk3.Push(InputEvent::Type::PadHit, p, 0.9f);
        mk3.Push(InputEvent::Type::PadHit, p, 0.0f);
    };
    const auto held = [&](QueueMk3& mk3, Button hold, int p) {
        mk3.Press(hold);
        pad(mk3, p);
        mk3.Push(InputEvent::Type::Button, int(hold), 0.0f);
    };
    const auto turn = [](QueueMk3& mk3, int slot, float by) { mk3.Push(InputEvent::Type::EncoderTurn, slot, by); };
    const auto playSong = [](QueueMk3& mk3, auto& waitFor) {
        const auto plays = [&](const char* what, int scene, int muted) {
            waitFor(what, [&] { return mk3.scene == scene && mk3.pattern == scene && mk3.muted == muted; });
        };
        mk3.Press(Button::Play);
        plays("scene 1", 0, 0x02);
        mk3.scenesSeen = 0;
        plays("scene 2", 1, 0x00);
        plays("scene 3", 2, 0x04);
        plays("scene 1 again", 0, 0x02);
        CHECK(mk3.scenesSeen == 7, "scenes %x", mk3.scenesSeen.load());
        mk3.Press(Button::Stop);
        waitFor("stopped", [&] { return !mk3.playing; });
    };

    const auto same = [](const SceneSlot& s, int pattern, int muted, int bars, bool inSong) {
        bool ok = s.patternIdx[0] == pattern && s.mutedMask == muted && s.bars == bars && s.inChain == inSong;
        for (int t = 1; t < kNumTracks; ++t) ok = ok && s.patternIdx[t] == 0;
        return ok;
    };
    auto p = session(folder, [&](QueueMk3& mk3, auto& waitFor) {
        const auto mute = [&](int track) {
            mk3.Press(Button(int(Button::Track1) + track));
            mk3.Tap(Button::Mute);
            mk3.Press(Button::Track1);
        };
        const auto store = [&](int scene) {
            pad(mk3, scene);  // PATTERN: the pattern with the same number
            mk3.Press(Button::Scene);
            if (scene == 0) {
                held(mk3, Button::Duplicate, scene);
            } else {
                mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
                mk3.Press(Button::Action1);  // STORE NOW
            }
            turn(mk3, kSceneBars, -1.0f);
            waitFor("stored", [&] { return mk3.scene == scene && mk3.pattern == scene && mk3.knob[kSceneInSong] > 0.5f; });
            mk3.Press(Button::Pattern);
        };
        mk3.Press(Button::Pattern);
        mk3.Tap(Button::Solo);  // is not part of a scene
        mute(1);
        store(0);
        mk3.Tap(Button::Solo);
        mute(1);
        store(1);
        mute(2);
        store(2);
        mk3.Press(Button::Select);  // the Song page
        mk3.Press(Button(int(Button::Action1) + 3));  // SONG
        pad(mk3, 0);
        waitFor("back in scene 1", [&] { return mk3.scene == 0 && mk3.pattern == 0 && mk3.muted == 0x02; });
        playSong(mk3, waitFor);
    });
    const auto song = [&](const ProjectData& d) {
        CHECK(d.songChain);
        CHECK(same(d.scenes[0], 0, 0x02, 1, true) && same(d.scenes[1], 1, 0, 1, true) && same(d.scenes[2], 2, 0x04, 1, true));
        for (int i = 3; i < kNumScenes; ++i) CHECK(!SceneUsed(d.scenes[i]), "scene %d", i + 1);
    };
    song(*p);
    fs::rename(folder / "PROJECT_001.monad", folder / "saved" / "b.monad");
    p = session(folder / "saved", [&](QueueMk3& mk3, auto& waitFor) { playSong(mk3, waitFor); });
    song(*p);

    // The knobs of the Song page, first for a scene that does not play.
    RemoveAll(folder / "saved" / "PROJECT_001.monad");
    p = session(folder / "saved", [&](QueueMk3& mk3, auto& waitFor) {
        mk3.Press(Button::Scene);
        pad(mk3, 0);
        waitFor("scene 1", [&] { return mk3.scene == 0 && mk3.pattern == 0 && mk3.muted == 0x02; });
        turn(mk3, kSceneSelect, 1.0f);  // scene 8
        turn(mk3, kScenePattern, 1.0f);
        turn(mk3, kSceneMuted, 0.01f);
        turn(mk3, kSceneInSong, 0.01f);
        for (int i = 0; i < 8; ++i) turn(mk3, kSceneBars, 0.01f);  // small turns add up: 5 of 63 steps
        waitFor("scene 8", [&] { return mk3.knob[kSceneSelect] > 0.99f && mk3.knob[kSceneBars] > 7.9f / 63.0f; });
        CHECK(mk3.scene == 0 && mk3.pattern == 0 && mk3.muted == 0x02);
        turn(mk3, kSceneSelect, -1.0f);  // scene 1, which plays: the changes are heard
        turn(mk3, kScenePattern, 0.34f);
        turn(mk3, kSceneMuted, 0.01f);
        turn(mk3, kSceneTrack, 1.0f / 7.0f);
        turn(mk3, kSceneMuted, -0.01f);
        waitFor("track 2", [&] { return mk3.track == 1 && mk3.muted == 0x01; });
        turn(mk3, kSceneTrack, -1.0f);
        waitFor("pattern 2", [&] { return mk3.track == 0 && mk3.pattern == 1; });
        held(mk3, Button::Erase, 2);
        held(mk3, Button::Erase, 9);      // no scene, and must not erase a step
        held(mk3, Button::Duplicate, 9);  // nor copy the pattern
        waitFor("scene 3", [&] { return std::fabs(mk3.knob[kSceneSelect] - 2.0f / 7.0f) < 0.01f; });
        CHECK(mk3.scene == 0 && mk3.pattern == 1 && mk3.muted == 0x01);
        mk3.Press(Button::Follow);
        waitFor("all handled", [&] { return mk3.follow == 0; });
    });
    CHECK(same(p->scenes[0], 1, 0x01, 1, true) && same(p->scenes[1], 1, 0, 1, true) && !SceneUsed(p->scenes[2]));
    CHECK(same(p->scenes[7], 3, 0x01, 9, true), "%d bars", p->scenes[7].bars);
    CHECK(p->activeScene == 0 && p->tracks[0].activePattern == 1);
    for (int i = 0; i < kPatternSlots; ++i)
        CHECK(TrackPatternHasSteps(p->tracks[0].patterns[i]) == (i < 3), "pattern %d", i + 1);
    RemoveAll(folder);
}

// Makes a bundle with DUPLICATE in the FILE screen, and opens it where neither the project nor its sample exists.
static void TestBundle() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_bundle_app_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "samples" / "low");
    fs::create_directories(folder / "projects");
    const auto textOf = [&](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    WriteLevelWav(folder / "samples" / "low" / "down.wav", -12000, 480000);
    const std::string wav = textOf(folder / "samples" / "low" / "down.wav");
    char file[128];
    std::snprintf(file, sizeof file, "file 1 path=\"low/down.wav\" mono=off bytes=%d crc32=%08x\n", int(wav.size()),
                  unsigned(Crc32(0, wav.data(), wav.size())));
    std::ofstream(folder / "projects" / "Night Bus.monad", std::ios::binary)
        << "monad-project 2\ntrack 1 engine=sampler\n" << file << "end\n";
    const fs::path bundle = folder / "bundles" / "Night Bus";

    for (int round = 0; round < 2; ++round) {
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "round %d, timed out: %s", round, what);
        };
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder((folder / (round == 0 ? "samples" : "no samples")).u8string());
        app->SetProjectFolder((folder / (round == 0 ? "projects" : "no projects")).u8string());
        app->SetBundleFolder((folder / "bundles").u8string());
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
        const auto makeBundle = [&] {
            mk3.Press(Button::Shift);
            mk3.Press(Button::Action1);  // EXPORT
            mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
            mk3.Press(Button::Action1);  // BUNDLE
        };
        mk3.Press(Button::File);
        if (round == 0) {
            makeBundle();  // nothing was saved yet
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            CHECK(!Exists(folder / "bundles"));
        }
        OpenFirstProject(mk3, EngineId::Sampler, waitFor);
        waitFor("its sample", [&] {
            mk3.Push(InputEvent::Type::NoteOn, 48, 1.0f);
            return last < -0.1f;
        });
        if (round == 0) {
            mk3.Press(Button::File);
            waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });
            makeBundle();
            waitFor("the bundle", [&] { return Exists(bundle / "Night Bus.monad"); });
            CHECK(textOf(bundle / "samples" / "low" / "down.wav") == wav);
        } else {
            // Saving leaves the bundle alone, and the new project still knows its sample by the same name.
            const std::string before = textOf(bundle / "Night Bus.monad");
            mk3.Press(Button::Shift);
            mk3.Press(Button::File);
            mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
            waitFor("a new project", [&] { return Exists(folder / "no projects" / "PROJECT_001.monad"); });
            CHECK(textOf(folder / "no projects" / "PROJECT_001.monad").find(file) != std::string::npos);
            CHECK(textOf(bundle / "Night Bus.monad") == before);
        }
        app->Stop();
        running = false;
        audio.join();
    }
    RemoveAll(folder);
}

// Records knobs into the steps, erases them, and looks at the result in saved projects.
static void TestAutomation() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_auto_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            // Windows sleeps much longer than asked, so one period per sleep would take minutes.
            for (int i = 0; i < 2; ++i) App::AudioCallback(app.get(), out, kAudioFrames);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto turn = [&](int knob, float change) { mk3.Push(InputEvent::Type::EncoderTurn, knob, change); };
    const auto touch = [&](int knob, bool on) { mk3.Push(InputEvent::Type::EncoderTouch, knob, on ? 1.0f : 0.0f); };
    const auto pass = [&](uint32_t steps) {
        const uint32_t from = mk3.step;
        waitFor("steps", [&] { return mk3.step >= from + steps; });
    };
    const auto run = [&](bool on) {
        mk3.Press(on ? Button::Restart : Button::Stop);
        waitFor("play or stop", [&] { return mk3.playing == on; });
        if (on) waitFor("the first step", [&] { return mk3.step < 8; });
    };
    int files = 0;
    const auto save = [&] {  // SHIFT + push on the FILE page always makes a new file
        char name[32];
        std::snprintf(name, sizeof name, "PROJECT_%03d.monad", ++files);
        mk3.Press(Button::File);
        waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });
        mk3.Press(Button::Shift);
        mk3.Press(Button::NavPush);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
        waitFor(name, [&] { return Exists(folder / name); });
        // The next save does nothing until the app has heard of this one.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        waitFor("SAVE", [&] { return mk3.key[1] == ActionKey::Ready; });
        mk3.Press(Button::File);
        waitFor("closed", [&] { return mk3.overlay == int(Overlay::None); });
        std::ifstream in(folder / name, std::ios::binary);
        auto project = std::make_unique<ProjectData>();
        CHECK(ReadProject(std::string(std::istreambuf_iterator<char>(in), {}), *project) == LoadError::None);
        return project;
    };
    const auto locked = [](const ProjectData& p, int slot) {
        int count = 0;
        for (const SeqStep& s : p.tracks[0].patterns[0].steps) count += FindLock(s, slot) != nullptr;
        return count;
    };

    // Without AUTO, and with AUTO but stopped, a knob is only a knob.
    run(true);
    turn(kReso, 0.1f);
    pass(3);
    run(false);
    mk3.Press(Button::Auto);
    waitFor("AUTO", [&] { return mk3.automation.load(); });
    turn(kReso, 0.1f);
    auto p = save();
    CHECK(LockedSlots(p->tracks[0].patterns[0]) == 0);

    // Holding the knob after a turn goes on writing. Letting go ends it.
    run(true);
    touch(kCutoff, true);
    turn(kCutoff, -0.2f);
    pass(18);
    const float cutoff = mk3.knob[kCutoff];
    touch(kCutoff, false);
    run(false);
    p = save();
    CHECK(locked(*p, kCutoff) == 16 && LockedSlots(p->tracks[0].patterns[0]) == 1u << kCutoff);
    for (int i = 0; i < 16; ++i) {
        const SeqStep& s = p->tracks[0].patterns[0].steps[i];
        CHECK(std::fabs(FindLock(s, kCutoff)->Value01() - cutoff) < 0.003f && LockCount(s) == 1);
    }

    // A new pass replaces only the steps where the knob moves.
    run(true);
    pass(1);
    turn(kCutoff, 0.3f);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    run(false);
    p = save();
    int changed = 0;
    for (int i = 0; i < 16; ++i) changed += FindLock(p->tracks[0].patterns[0].steps[i], kCutoff)->Value01() > cutoff + 0.2f;
    CHECK(changed >= 1 && changed < 16, "%d", changed);

    // The mixer's knobs. The fifth knob finds no room and changes nothing that is there.
    mk3.Press(Button::ViewMix);
    waitFor("MIX", [&] { return mk3.view == int(View::Mix); });
    run(true);
    for (int knob : {0, 1, 3}) {
        touch(knob, true);
        turn(knob, 0.1f);
        pass(18);
        touch(knob, false);
    }
    touch(2, true);
    turn(2, 0.5f);
    pass(18);
    touch(2, false);
    run(false);
    p = save();
    CHECK(locked(*p, kLockLevel) == 16 && locked(*p, kLockPan) == 16 && locked(*p, kLockSendB) == 16);
    CHECK(locked(*p, kCutoff) == 16 && locked(*p, kFxSend) == 0 && std::fabs(p->tracks[0].params[kFxSend] - 0.5f) < 0.001f);

    // ERASE + a knob removes its locks and leaves the knob where it is, also while stopped and without AUTO.
    mk3.Press(Button::Auto);
    mk3.Press(Button::Erase);
    turn(0, 0.05f);
    mk3.Push(InputEvent::Type::Button, int(Button::Erase), 0.0f);
    const float level = p->tracks[0].level;
    p = save();
    CHECK(locked(*p, kLockLevel) == 0 && locked(*p, kLockPan) == 16 && p->tracks[0].level == level);

    // A held step gets the lock too, instead of the knob being moved.
    mk3.Press(Button::ViewMix);
    mk3.Press(Button::StepMode);
    mk3.Press(Button::ViewMix);
    mk3.Push(InputEvent::Type::PadHit, 0, 1.0f);
    turn(0, 0.1f);
    mk3.Push(InputEvent::Type::PadHit, 0, 0.0f);
    p = save();
    CHECK(locked(*p, kLockLevel) == 1 && LockCount(p->tracks[0].patterns[0].steps[0]) == 4);

    app->Stop();
    running = false;
    audio.join();
    app.reset();
    RemoveAll(folder);
}

// ENGINE brings its own knob positions. A lock that ends must go back to those, not to the ones from before.
static void TestLockAfterEngine() {
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / ("monad_lock_test_" + std::to_string(std::random_device()()) + ".wav");
    WriteLevelWav(file, 12000, 48000);
    {  // up in the first tenth, down after it, so the sign tells what START was
        std::fstream f(file, std::ios::binary | std::ios::in | std::ios::out);
        f.seekp(44 + 4800 * 2);
        const int16_t down = -12000;
        for (int i = 4800; i < 48000; ++i) f.write(reinterpret_cast<const char*>(&down), 2);
    }
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    std::string error;
    CHECK(app->LoadFile(0, file.u8string(), false, error), "%s", error.c_str());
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
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    waitFor("sampler", [&] { return mk3.engine == int(EngineId::Sampler); });
    mk3.NextEngine(-4);
    waitFor("another engine", [&] { return mk3.engine == int(EngineId::DaisyVa); });
    mk3.Push(InputEvent::Type::EncoderTurn, 0, 0.2f);
    mk3.NextEngine(4);
    waitFor("sampler again", [&] { return mk3.engine == int(EngineId::Sampler) && mk3.knob[0] == 0.0f; });
    mk3.Tap(Button::Solo);    // the other tracks would hide it
    mk3.Press(Button::StepMode);
    mk3.Press(Button::ViewSound);
    mk3.Push(InputEvent::Type::PadHit, 0, 1.0f);  // START of the first step
    mk3.Push(InputEvent::Type::EncoderTurn, 0, 0.6f);
    mk3.Push(InputEvent::Type::PadHit, 0, 0.0f);
    mk3.Press(Button::Play);
    waitFor("the locked step", [&] { return last < -0.05f; });
    waitFor("a step without a lock", [&] { return last > 0.05f; });
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    std::filesystem::remove(file);
}

// Assigns knobs on two tracks, moves them, and gets everything back from a saved project.
static void TestMacros() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_macro_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(folder.u8string());
    app->SetProjectFolder(folder.u8string());
    std::atomic<bool> running{true};
    std::thread audio([&] {
        float out[kAudioFrames * 2];
        while (running) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    });
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto near = [&](int knob, float value) { return std::fabs(mk3.knob[knob] - value) < 0.002f; };
    const auto turn = [&](int knob, float change) { mk3.Push(InputEvent::Type::EncoderTurn, knob, change); };
    const auto shifted = [&](Button b) {
        mk3.Press(Button::Shift);
        mk3.Press(b);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    };
    const auto overlay = [&](Button b, Overlay wanted) {
        mk3.Press(b);
        waitFor("overlay", [&] { return mk3.overlay == int(wanted); });
    };
    const auto show = [&](Button view, int track) {
        mk3.Press(view);
        mk3.Press(Button(int(Button::Track1) + track));
        waitFor("a view", [&] { return mk3.view == int(view) && mk3.track == track && mk3.overlay == 0; });
    };

    // CUTOFF of track 1 and LEVEL of track 2, both put at a known place first. Assigning moves nothing.
    waitFor("start", [&] { return mk3.view == int(View::Sound); });
    turn(kCutoff, -1.0f);
    turn(kCutoff, 0.3f);
    waitFor("cutoff", [&] { return near(kCutoff, 0.3f); });
    mk3.Press(Button::ViewSeq);
    shifted(Button::Macro);
    waitFor("SEQ has no track knobs", [&] { return mk3.macroAssign && mk3.view == int(View::Sound); });
    turn(kCutoff, 0.2f);
    show(Button::ViewMix, 1);
    turn(4, 0.2f);  // an effect knob, which belongs to no track
    turn(0, 0.2f);
    turn(0, 0.2f);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(near(0, kDefaultLevel) && mk3.macroAssign);
    overlay(Button::Macro, Overlay::Macro);
    waitFor("two targets at +50 %", [&] {  // the panel shows the overlay a moment before its knobs
        return !mk3.macroAssign && near(0, 0.0f) && near(4, 0.75f) && near(5, 0.75f) && near(6, 0.0f);
    });

    // Depths, then the macro. LEVEL runs into its end and comes back.
    turn(5, 0.25f);
    waitFor("full depth", [&] { return near(5, 1.0f); });
    turn(0, 0.6f);
    waitFor("macro 1", [&] { return near(0, 0.6f); });
    show(Button::ViewMix, 1);
    waitFor("level at its end", [&] { return near(0, 1.0f); });
    show(Button::ViewSound, 0);
    waitFor("cutoff follows", [&] { return near(kCutoff, 0.6f); });

    // Turned by hand while the macro is up, it keeps that distance.
    turn(kCutoff, -0.5f);
    waitFor("by hand", [&] { return near(kCutoff, 0.1f); });

    const auto save = [&](const char* name) {
        overlay(Button::File, Overlay::File);
        shifted(Button::NavPush);
        waitFor(name, [&] { return Exists(folder / name); });
        // The next save does nothing until the app has heard of this one.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        waitFor("SAVE", [&] { return mk3.key[1] == ActionKey::Ready; });
        overlay(Button::File, Overlay::None);
        std::ifstream in(folder / name, std::ios::binary);
        auto project = std::make_unique<ProjectData>();
        CHECK(ReadProject(std::string(std::istreambuf_iterator<char>(in), {}), *project) == LoadError::None);
        return project;
    };
    auto p = save("PROJECT_001.monad");
    const Macro& saved = p->macros[0];
    CHECK(saved.count == 2 && std::fabs(saved.value - 0.6f) < 0.001f && p->tracks[1].level == 1.0f);
    CHECK(saved.targets[0].track == 0 && saved.targets[0].slot == kCutoff && std::fabs(saved.targets[0].rest + 0.2f) < 0.001f);
    CHECK(saved.targets[1].track == 1 && saved.targets[1].slot == kLockLevel &&
          std::fabs(saved.targets[1].rest - kDefaultLevel) < 0.001f, "not lost although the knob is at its end");

    // ERASE + a depth removes that target, ERASE + a macro all of them. The knobs stay.
    overlay(Button::Macro, Overlay::Macro);
    mk3.Press(Button::Erase);
    turn(4, 0.1f);
    waitFor("one target left", [&] { return near(4, 1.0f) && near(5, 0.0f); });
    turn(0, 0.1f);
    waitFor("none left", [&] { return near(4, 0.0f) && near(0, 0.0f); });
    mk3.Push(InputEvent::Type::Button, int(Button::Erase), 0.0f);
    overlay(Button::Macro, Overlay::None);
    p = save("PROJECT_002.monad");
    CHECK(p->macros[0].count == 0 && p->tracks[1].level == 1.0f && std::fabs(p->tracks[0].params[kCutoff] - 0.1f) < 0.001f);

    // The first project again: down with the macro, and the knobs are where they were before it.
    overlay(Button::File, Overlay::File);
    mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
    mk3.Press(Button::NavPush);
    overlay(Button::Macro, Overlay::Macro);
    waitFor("macros from the file", [&] { return near(0, 0.6f) && near(4, 0.75f) && near(5, 1.0f); });
    turn(0, -1.0f);
    waitFor("macro at 0", [&] { return near(0, 0.0f); });
    show(Button::ViewMix, 1);
    waitFor("level is back", [&] { return near(0, kDefaultLevel); });
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    RemoveAll(folder);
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
        CHECK(InTime(done, 4000), "timed out: %s", what);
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

    // > shows the second page. A pad ends what it started, also after the page has changed.
    button(Button::StripPerform, true);
    button(Button::PageNext, true);
    pad(kTapeStop, true);
    waitFor("the second page", [&] { return mk3.held == int(1u << (kDrumThrows + kTapeStop)); });
    button(Button::PagePrev, true);
    pad(kStutter8, true);
    waitFor("both pages", [&] { return mk3.held == int(1u << (kDrumThrows + kTapeStop) | 1u << kStutter8); });
    pad(kTapeStop, false);
    waitFor("the first pad", [&] { return mk3.held == 1 << kStutter8; });
    pad(kStutter8, false);
    waitFor("the second pad", [&] { return mk3.held == 0; });
    button(Button::StripPerform, false);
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

// An App whose threads do not run, so a press has its whole effect at once.
namespace monad {
struct AppProbe {
    struct RecordingTake;
    static void TestRecording();
    static void TestRecordingPage(const std::string& folder);

    QueueMk3 mk3;
    std::unique_ptr<App> app = std::make_unique<App>(mk3);
    bool ownTime = false;  // the test sets App::eventAt_ itself

    void Send(InputEvent::Type type, int index, float value) {
        if (!ownTime) app->eventAt_ = std::chrono::steady_clock::now();
        const InputEvent event{type, uint8_t(index), value};
        if (!app->HandleLearn(event)) app->Pretend(event);
        app->ServicePerform();
        app->ServicePatternQueue();
        app->KeepHistory(nullptr);
        app->ServicePage();
        app->ServiceStepHold();
        app->ServiceHold();
    }
    void Press(Button b, bool down = true) {
        Send(InputEvent::Type::Button, int(b), down ? 1.0f : 0.0f);
        if ((b == Button::NavPush || HasTapAndHold(b) || IsActionKey(b)) && down) Send(InputEvent::Type::Button, int(b), 0.0f);
    }
    // As if the 4D encoder had been down for so long.
    void HoldEncoder(int ms) {
        Send(InputEvent::Type::Button, int(Button::NavPush), 1.0f);
        app->encoderSince_ -= std::chrono::milliseconds(ms);
        app->ServiceHold();
    }
    void Hit(int pad) { Send(InputEvent::Type::PadHit, pad, 0.9f); }
    void Shifted(int pad) {
        Press(Button::Shift);
        Hit(pad);
        Release(pad);
        Press(Button::Shift, false);
    }
    void Release(int pad) { Send(InputEvent::Type::PadHit, pad, 0.0f); }
    void Turn(int knob, float change) { Send(InputEvent::Type::EncoderTurn, knob, change); }
    // As if the pad had been down for so long.
    void Wait(int pad, int ms) {
        app->stepPads_[pad].since -= std::chrono::milliseconds(ms);
        app->ServiceStepHold();
    }

    PanelState Panel() {
        UiState s;
        app->ReadUi(s);
        PanelState panel = app->PanelFor(s);
        panel.beat = true;  // in a blink, the lit half
        return panel;
    }

    // One of the pages, and what the lights depend on besides it.
    struct Setup {
        View view = View::Sound;
        Overlay overlay = Overlay::None;
        PadMode padMode = PadMode::Pad;
        int variant = 0;
    };
    AppProbe() = default;
    // folder: for SHIFT + FILE. An App still saves what is waiting when it ends.
    AppProbe(const Setup& s, const std::string& folder) {
        app->SetProjectFolder(folder);
        app->SetBundleFolder(folder);
        const auto relaxed = std::memory_order_relaxed;
        App::Model& m = app->model_;
        m.view.store(int(s.view), relaxed);
        const bool mixes = s.overlay == Overlay::Mute || s.overlay == Overlay::Solo;
        const bool holds = mixes || s.overlay == Overlay::Copy || s.overlay == Overlay::Erase;
        m.overlay.store(uint8_t(holds ? Overlay::None : s.overlay), relaxed);
        m.mixAtBar.store(mixes && s.variant == 1, relaxed);  // that variant plays
        m.padMode.store(uint8_t(s.padMode), relaxed);
        m.eventsMode.store(s.overlay == Overlay::Step, relaxed);  // otherwise a pad would have to be held
        if (s.variant == 1) {  // plays the second of four pages, at the ends of what the octave buttons do
            app->pattern_.tracks[0].length = 64;
            app->pattern_.tracks[0].steps[18].active = true;
            SetLock(app->pattern_.tracks[0].steps[20], kCutoff, 0.5f);
            app->pattern_.playing = true;
            m.follow.store(false, relaxed);
            m.octave.store(7, relaxed);
            m.stripMode.store(uint8_t(StripMode::Notes), relaxed);
            app->SelectStep(0, 17);
            app->pattern_.tracks[0].steps[17].active = true;
            app->stepClipboard_.note = 71;
            m.stepCopied.store(true, relaxed);
            app->patternClipboard_.steps[2].active = true;
            app->patternCopied_ = true;
            // Something to undo and something to do again.
            for (int length : {63, 64}) {
                app->pattern_.tracks[0].length = uint8_t(length);
                app->PublishPattern();
                app->KeepHistory(nullptr);
                app->history_[0].EndRecording();
            }
            app->Undo(0);
            app->pattern_.tracks[0].length = 64;
            app->seen_[0] = app->pattern_.tracks[0];
            app->patternBank_[0][1].steps[4].active = true;
            app->bank_.filledMask[0] |= 2;
            std::strcpy(app->selectedProjectName_, "Night Bus.monad");
        } else if (s.variant == 2) {
            m.track.store(2, relaxed);
            m.octave.store(0, relaxed);
            m.rec.store(true, relaxed);
            m.muted.store(0x05, relaxed);
            app->macros_.assigning = s.overlay == Overlay::None && s.view != View::Seq;
            app->bank_.songChain = true;
            app->bank_.activeScene = app->bank_.editScene = 1;
            app->scenes_[6].patternIdx[3] = 2;
            if (s.overlay == Overlay::Pad) {
                app->brain_.on = app->brain_.leading = true;
                app->brain_.degree = 1;
                app->PublishBrain();
            }
        } else if (s.variant == 3) {  // a held step
            app->pattern_.tracks[0].length = 64;
            app->SelectStep(0, 20);
        }
        app->PublishPattern();
        app->KeepHistory(nullptr);
        app->PublishMacros();
        if (s.overlay == Overlay::Sampling) {  // without a line input, ready, and with a take
            app->sampling_.source = s.variant == 0 ? RecordSource::LineIn : RecordSource::Output;
            app->ServiceSampling();
            if (s.variant == 2) {
                app->sampling_.frames = 4800;
                app->TakeEnded();
            }
            app->ServiceSampling();
        }
        if (s.overlay == Overlay::Missing) {  // two files that are not there, and in one variant two that look like them
            std::strcpy(app->sources_[0].file, "amen.wav");  // the track that the variant has its steps on
            std::strcpy(app->sources_[5].file, "rhodes.sf2");
            if (s.variant == 1) {
                std::strcpy(app->missingName_, "amen.wav");
                std::strcpy(app->missingChoices_[0], "amen_1.wav");
                std::strcpy(app->missingChoices_[1], "amen_2.wav");
                app->missingCount_ = 2;
            }
            app->missingState_ = App::MissingCheck::Known;
            app->ServiceMissing();
        }
        if (s.overlay == Overlay::Engines) app->OpenEngines(false);
        if (s.overlay == Overlay::StripEffects) {  // at both ends of the list, and in the middle
            m.stripMode.store(uint8_t(StripMode::Perform), relaxed);
            m.stripEffect.store(uint8_t(std::min(kNumStripEffects - 1, s.variant * 5)), relaxed);
        }
        if (s.overlay == Overlay::Learn) {
            app->OpenLearn();
            app->SelectLesson(s.variant * 5);  // at the ends of the list, and in the middle
        }
        if (s.overlay == Overlay::Snapshot) {  // the page is only there with a snapshot
            app->LockKnobs();
            app->SetLockActive(true);
            m.overlay.store(uint8_t(s.overlay), relaxed);
            const int track = m.track.load(relaxed);
            if (s.variant == 0) app->SetKnob(track, kCutoff, 0.1f);
            if (s.variant == 1) {  // more than the list shows, and it is not at its top
                for (int slot : {0, 1, int(kCutoff), int(kReso), int(kLockLevel)}) app->SetKnob(track, slot, 0.13f);
                m.fx[kFxSize].store(0.9f, relaxed);
                m.snapshotRow.store(1, relaxed);
                m.snapshotRowTrack.store(track, relaxed);
            }
        }
        if (s.overlay == Overlay::Settings && s.variant == 1) {  // in the middle of the list, with something to undo
            m.settingsPage.store(int(DevicePage::Pads), relaxed);
            m.padSensitivity.store(0.3f, relaxed);
        }
        if (s.overlay == Overlay::Versions && s.variant == 1) {
            app->versions_ = std::make_unique<ProjectVersions>();
            app->versions_->saves[0] = {LoadError::None, std::make_unique<ProjectData>()};
            app->sampler_.versions.selected = 1;
            app->CompareVersion();
        }
        if (s.variant == 1 || s.variant == 2) app->sampler_.browser.tab = BrowserState::Files;  // with and without one
        app->PublishSampler();
        // As if the loader had looked, and in one variant found a file.
        app->sampler_.listRead = true;
        app->browserLists_[0].count = s.variant == 1;
        if (app->sampler_.browser.tab == BrowserState::Files) app->sampler_.browser.count = s.variant == 1;
        app->sampler_.project.count = s.variant == 1;
        app->uiSampler_.Back() = app->sampler_;
        app->uiSampler_.Publish();
        if (s.overlay == Overlay::Name && s.variant == 1) {  // a name that OK and DELETE can do something with
            std::strcpy(app->renameFrom_, "Night Bus.monad");
            StartName(app->sampler_.naming, "Night Bu", "Night Bus");
            app->uiSampler_.Back() = app->sampler_;
            app->uiSampler_.Publish();
        }
        if (s.variant == 3) {
            Hit(5);
            Wait(5, 1000);
        }
        if (holds) m.copyWhat.store(uint8_t(s.variant % 3), relaxed);
        if (holds) Press(HeldFor(s.overlay));
        // The knobs were put there from outside. Some setups can undo a sound, and do it again.
        for (int t = 0; t < kNumTracks; ++t) {
            app->ForgetSounds(t);
            if (s.variant == 0) continue;
            App::SoundStep step = app->SoundStepOf(t);
            for (int i = 0; i < 2; ++i) app->soundHistory_[t].Add(step, PatternHistory::kNoGesture, {});
            app->soundHistory_[t].Undo(step);
        }
        app->PublishBank();
    }

    static Button HeldFor(Overlay page) {
        return page == Overlay::Mute    ? Button::Mute
               : page == Overlay::Solo  ? Button::Solo
               : page == Overlay::Copy  ? Button::Duplicate
               : page == Overlay::Erase ? Button::Erase
                                        : Button(255);
    }
    static void TestCopyHold(const std::string& folder);
    static void TestEraseHold(const std::string& folder);
    static void TestMix(const std::string& folder);
    static void TestMissingPage(const std::string& folder);
    static void KeepUnsavedFast(App& app) {
        app.SetKeepUnsaved(true);
        app.recovery_.quiet = std::chrono::milliseconds(60);
        app.recovery_.look = std::chrono::milliseconds(20);
    }
    static Goodbye GoodbyeOf(const App& app) { return app.goodbye_; }
    static ProjectState::Status StatusOf(App& app) { return app.sampler_.project.status; }  // after Stop
    static void TestTraps();
    static void TestNewSteps();
    static void TestViewKeys();
    static void TestTapAndHold();
    static void TestDrumKnob();
    static void TestEnginePopup();
    static void TestClearAll();
    static void TestAfterEnd();
    static void TestSeqEncoder();
    static void TestListKnobs();
    static void TestPadThatSounds();
    static void TestStripEffects();
    static void TestListening();
    static void TestLessons(int how);
    static void TestAutoLesson();
    static void TestSettingsEncoder();
    static void TestStepPads(const std::string& folder);
    static void TestStepPage(const std::string& folder);
    static void TestStepNotes(AppProbe& probe);
    static void TestShiftPads(const std::string& folder);
    static void TestHistory(const std::string& folder);
    static void TestSong(const std::string& folder);
    static void TestMuteHold(const std::string& folder);
    // As if MUTE or SOLO had been down for so long.
    void WaitHeld(int ms) {
        for (ButtonHold::Entry& e : app->hold_.held) e.since -= std::chrono::milliseconds(ms);
        app->ServiceHold();
    }
    static void TestNamePage(const std::string& folder);
    static void TestLock(const std::string& folder);
    static void TestArrows(const std::string& folder);
    static void TestKnobTap(const std::string& folder);
    static void TestAutomationPage(const std::string& folder);
    static void TestShiftPage(const std::string& folder);
    static void TestSoundPage();
    static void TestSoundEncoder();
    static void TestSoundKinds();
    static void TestSoundFiles();
    static void TestFiles();
    static void TestBrain(const std::string& folder);
    static void TestArp(const std::string& folder);
    static void TestSampling(const std::string& folder);
    static void TestThrowLane(const std::string& folder);
    // As if SHIFT had been down for so long.
    void WaitShift(int ms) {
        for (ButtonHold::Entry& e : app->shiftHold_.held) e.since -= std::chrono::milliseconds(ms);
        app->ServiceHold();
    }

    // Everything a button or a pad can change, except which button is held.
    static constexpr size_t kDupHeld = 0;  // its place in State
    static constexpr size_t kHolding = 1;
    std::vector<int> State() const {
        const App& a = *app;
        const App::Model& m = a.model_;
        std::vector<int> s = {
            m.dupHeld, m.holding, m.asked, m.view, m.track, m.muted, m.solo, m.seqPage, m.padMode, m.overlay, m.fixedVel, m.octave, m.rec, m.follow,
            m.noteRepeat, m.stripMode, m.stripEffect, m.autoSlot, m.transportFocus, m.lockActive, m.eventsMode, m.stepHeld, m.stepCopied, a.stepClipboard_.note, a.patternCopied_, SamePattern(a.patternClipboard_, a.pattern_.tracks[m.track]), m.automation,
            m.perform, int(m.throwHeld), m.throwPage, int(a.pattern_.lane.Any()), m.padsHeld, int(m.taps), m.eraseHeld, a.performHeld_, a.performLatched_,
            a.pattern_.playing, int(a.pattern_.restartCounter), int(a.pattern_.revision), a.bank_.songChain,
            m.mixAtBar, m.waiting.load().muteMask, m.waiting.load().soloMask, m.copyWhat,
            a.pattern_.repeat.arp.on, int(a.pattern_.repeat.arp.order), a.pattern_.repeat.arp.octaves, a.pattern_.repeat.arp.hold,
            int(a.sampling_.take), int(a.sampling_.source), int(a.sampling_.start), a.takeSaving_,
            a.brain_.on, a.brain_.leading, a.brain_.degree, a.brain_.cue,
            a.bank_.queuedScene, a.bank_.activeScene, a.bank_.editScene, int(a.scenesRevision_), a.bank_.dupTarget, a.macros_.assigning, a.macros_.selected,
            int(a.sampler_.project.status), a.projectBusy_, a.preview_.wanted, a.sampler_.browser.tab,
            a.browserLists_[0].selected, a.SelectedEntry(), a.selectedProject_, a.selectedFile_, m.snapshotRow, a.sampler_.versions.selected,
            a.skipped_, a.missingTrack_, a.missingChoice_, a.loads_[0].wanted, a.sampler_.missing.loading,
            int(a.learn_.phase), a.learn_.lesson, a.learn_.keys, m.settingsPage, a.SettingsNow().Same({}), a.tones_, a.sampler_.naming.place, a.sampler_.naming.lower, int(std::hash<std::string>{}(a.sampler_.naming.text)),
            m.soundPage, m.fxPage, a.pick_.open, int(a.pick_.choice), m.click, m.recReplaces,
            int(std::hash<std::string>{}(a.sampler_.patternNote)), a.audition_.pending, a.audition_.hear, int(a.favourites_.size())};
        // What LOCK has kept.
        float kept = 0.0f;
        for (int t = 0; t < kNumTracks; ++t)
            for (int slot = 0; slot < kNumLockSlots; ++slot) kept += a.lock_.knobs[t][slot] * float(1 + t * 13 + slot);
        for (int i = 0; i < kNumFxParams; ++i) kept += a.lock_.fx[i] * float(200 + i);
        s.push_back(int(kept * 100.0f));
        // And the knobs themselves, which RESTORE moves.
        float knobs = 0.0f;
        for (int t = 0; t < kNumTracks; ++t)
            for (int slot = 0; slot < kNumLockSlots; ++slot) knobs += a.Knob(t, slot) * float(1 + t * 13 + slot);
        s.push_back(int(knobs * 100.0f));
        for (int t = 0; t < kNumTracks; ++t) {
            const SeqTrackPattern& pattern = a.pattern_.tracks[t];
            float sound = m.trim[t];
            for (int p = 0; p < kNumParams; ++p) sound = sound * 31.0f + m.params[t][p];
            s.insert(s.end(), {int(std::hash<float>{}(sound)), int(std::hash<std::string>{}(a.sources_[t].file)),
                               m.engine[t], m.selectedStep[t], a.bank_.activePat[t], a.bank_.queuedPat[t],
                               a.history_[t].UndoCount(), a.history_[t].RedoCount(), a.soundHistory_[t].UndoCount(),
                               a.soundHistory_[t].RedoCount(), pattern.length});
            for (const SeqStep& step : pattern.steps) s.push_back((step.active ? step.note : -1) * 8 + LockCount(step));
        }
        return s;
    }
};
}  // namespace monad

// The page for missing files opens by itself only over what was there when the project arrived.
void monad::AppProbe::TestMissingPage(const std::string& folder) {
    const auto project = std::make_unique<ProjectData>();
    project->tracks[2].engine = EngineId::Sampler;
    std::strcpy(project->tracks[2].file, "gone.wav");
    std::fill(project->scenes, project->scenes + kNumScenes, EmptyScene());
    for (const bool moved : {false, true}) {
        AppProbe probe({View::Sound, Overlay::File, PadMode::Pad, 0}, folder);
        App& app = *probe.app;
        app.ApplyProject(*project);
        app.ServiceMissing();  // the file is still being read
        CHECK(app.model_.missing == 0 && app.model_.overlay == int(Overlay::File));
        if (moved) probe.Press(Button::ViewSeq);
        app.loads_[2].wanted = false;  // as if the loader had not found it
        app.ServiceMissing();
        CHECK(app.model_.missing == 0x04);
        CHECK(app.model_.overlay == int(moved ? Overlay::None : Overlay::Missing), "%d", app.model_.overlay.load());
        // It blinks with the beat, also while another track is selected.
        probe.Press(Button::Track1);
        app.ServiceMissing();
        PanelState panel = probe.Panel();
        const Button group = Button(int(Button::Track1) + 2);
        CHECK(LightsFor(panel)[group].level == Light::Bright);
        panel.beat = false;
        CHECK(LightsFor(panel)[group].level == Light::Off);
        if (!moved) {
            // A held page lies over this one, and it is still there afterwards.
            probe.Press(Button::Duplicate);
            probe.WaitHeld(1000);
            CHECK(probe.Panel().overlay == Overlay::Copy);
            probe.Press(Button::Duplicate, false);
            CHECK(app.model_.overlay == int(Overlay::Missing));
            // A copied sound takes its missing file along. The selection stays, although track 1 comes first now.
            probe.Press(Button(int(Button::Track1) + 2));
            app.CopySoundTo(2, 0);
            app.ServiceMissing();
            CHECK(app.model_.missing == 0x05 && app.model_.track == 2);
            CHECK(app.sampler_.missing.count == 1 && app.sampler_.missing.files[0].tracks == 0x05);
            // The copy of a skipped one is skipped too.
            probe.Press(Button(int(Button::Action1) + 1));
            app.ServiceMissing();
            CHECK(app.model_.overlay == int(Overlay::None) && app.model_.missing == 0);
            app.CopySoundTo(2, 4);
            app.ServiceMissing();
            CHECK(app.model_.missing == 0 && app.sampler_.project.missing == 0x15);
            // A sound without a file settles the track.
            app.CopySoundTo(1, 2);
            app.ServiceMissing();
            CHECK(app.sampler_.project.missing == 0x11);
        }
        // Another project drops all of it.
        app.ApplyProject(ProjectData{});
        app.ServiceMissing();
        CHECK(app.model_.missing == 0 && app.model_.overlay != int(Overlay::Missing));
        CHECK(app.sampler_.missing.count == 0 && app.sampler_.project.missing == 0);
    }
}

// A short press is about the selected track. While MUTE or SOLO is held, the pads are about all of them.
void monad::AppProbe::TestMuteHold(const std::string& folder) {
    AppProbe probe({View::Seq, Overlay::None, PadMode::Step, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto shown = [&] {
        UiState s;
        app.ReadUi(s);
        return s.overlay;
    };
    const auto waiting = [&] { return m.waiting.load(); };
    const auto lights = [&](bool beat) {
        PanelState panel = probe.Panel();
        panel.beat = beat;
        return LightsFor(panel);
    };
    const auto hit = [&](int pad) {
        probe.Hit(pad);
        probe.Release(pad);
    };
    const uint16_t steps = probe.Panel().seqActiveMask;

    probe.Press(Button::Mute);
    CHECK(m.muted == 0 && shown() == Overlay::None, "nothing yet, and the page does not flash");
    probe.WaitHeld(200);
    probe.Press(Button::Mute, false);
    CHECK(m.muted == 0x01 && shown() == Overlay::None && m.holding == 0, "a short press, on release");
    probe.Press(Button::Mute);
    probe.WaitHeld(300);
    CHECK(shown() == Overlay::Mute);
    probe.Press(Button::Mute, false);
    CHECK(m.muted == 0x01 && shown() == Overlay::None, "a long one changes nothing");

    // Pads 1 to 8 are the tracks, also in STEP, and also before the page shows.
    probe.Press(Button::Mute);
    hit(1);
    hit(2);
    CHECK(m.muted == 0x07 && shown() == Overlay::Mute && probe.Panel().seqActiveMask == steps);
    hit(9);
    probe.Turn(1, 0.2f);
    CHECK(m.muted == 0x07 && probe.Panel().seqActiveMask == steps);
    CHECK(lights(true).pads[1].level == Light::Dim && lights(true).pads[3].level == Light::Bright);
    CHECK(lights(true).pads[8].level == Light::Off);
    CHECK(lights(true).buttons[int(Button::Play)].level == Light::Off);
    probe.Press(Button::Mute, false);
    CHECK(m.muted == 0x07, "the selected track stays as it is");

    // SHIFT and another page do not keep it open.
    probe.Press(Button::Browser);
    probe.Press(Button::Shift);
    probe.Press(Button::Mute);
    hit(1);
    CHECK(m.muted == 0x05 && shown() == Overlay::Mute);
    probe.Press(Button::Mute, false);
    CHECK(shown() == Overlay::Browser);
    probe.Press(Button::Shift, false);
    probe.Press(Button::Browser);

    // SOLO has the same page, and on top of MUTE it goes back to it.
    probe.Press(Button::Mute);
    probe.Press(Button::Solo);
    CHECK(shown() == Overlay::Solo);
    hit(3);
    CHECK(m.solo == 0x08);
    hit(3);
    probe.Press(Button::Solo, false);
    CHECK(m.solo == 0 && shown() == Overlay::Mute);
    probe.Press(Button::Mute, false);
    CHECK(m.muted == 0x05 && m.solo == 0 && shown() == Overlay::None);

    // NEXT BAR: while stopped it is at once. While playing it waits, also after the button is let go.
    const auto key = [&](int i) { probe.Press(Button(int(Button::Action1) + i)); };
    probe.Press(Button::Mute);
    key(2);
    hit(1);
    CHECK(m.mixAtBar && m.muted == 0x07 && !waiting().Any());
    hit(1);
    probe.Press(Button::Mute, false);
    probe.Press(Button::Play);
    probe.Press(Button::Mute);
    CHECK(probe.Panel().keys[2].state == ActionKey::On, "the choice stays");
    hit(1);
    hit(2);
    CHECK(m.muted == 0x05 && waiting().muteMask == 0x06 && waiting().muteValue == 0x02);
    CHECK(app.planned_.mutes && app.planned_.muteStep == 16 && app.nextSwitch_.silent == 0x03);
    CHECK(lights(true).pads[1].level == Light::Bright && lights(false).pads[1].level == Light::Off);
    hit(2);
    CHECK(waiting().muteMask == 0x02, "a second hit takes it back");
    probe.Press(Button::Mute, false);
    CHECK(waiting().muteMask == 0x02 && m.muted == 0x05);
    CHECK(lights(true).buttons[int(Button::Mute)].level == Light::Bright);
    CHECK(lights(false).buttons[int(Button::Mute)].level == Light::Off);

    // A waiting pattern and a waiting mute: neither loses the other.
    app.patternBank_[0][1] = app.pattern_.tracks[0];
    app.RequestPatternSlot(0, 1);
    app.ServicePatternQueue();
    CHECK(app.planned_.pattern[0] == 1 && app.planned_.mutes && app.nextSwitch_.trackMask == 0x01);
    CHECK(app.nextSwitch_.muteAtStep == 16 && app.nextSwitch_.silent == 0x07);
    // A scene at the same bar: its mutes, and then the changes that wait.
    app.scenes_[2].mutedMask = 0x80;
    app.bank_.queuedPat[0] = -1;
    app.RequestScene(2);
    app.ServicePatternQueue();
    CHECK(app.planned_.scene == 2 && app.nextSwitch_.muted == 0x80 && app.nextSwitch_.silent == 0x82);

    // ALL ON waits as well, and STOP does at once what waits.
    probe.Press(Button::Mute);
    key(0);
    CHECK(waiting().muteMask == 0x05 && waiting().muteValue == 0 && m.muted == 0x05);
    probe.Press(Button::Mute, false);
    probe.Press(Button::Stop);
    CHECK(!waiting().Any() && !app.planned_.mutes && app.nextSwitch_.muteAtStep == UINT32_MAX);
    CHECK(m.muted == 0x80, "the scene, and then all on");
}

// While DUPLICATE is held, pads 1 to 4 copy the pattern as before, and the group buttons copy the pattern, the sound or
// both to another track.
void monad::AppProbe::TestCopyHold(const std::string& folder) {
    const std::filesystem::path dir = std::filesystem::u8path(folder);
    WriteLevelWav(dir / "copied.wav", 12000, 4800);
    AppProbe probe({View::Seq, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto relaxed = std::memory_order_relaxed;
    std::string error;
    CHECK(app.LoadFile(0, (dir / "copied.wav").u8string(), false, error), "%s", error.c_str());
    const auto state = [&] {
        UiState s;
        app.ReadUi(s);
        return s;
    };
    const auto group = [](int t) { return Button(int(Button::Track1) + t); };
    const auto key = [&](int i) { probe.Press(Button(int(Button::Action1) + i)); };
    // The tiles say what the bank holds.
    const auto matches = [&] {
        const UiState s = state();
        const int slot = app.bank_.activePat[s.track] & 3;
        for (int i = 0; i < kPatternSlots; ++i) {
            const std::string word = i == slot ? "THIS ONE"
                                     : TrackPatternHasSteps(app.PatternIn(s.track, i)) ? "REPLACES"
                                                                                       : "EMPTY";
            CHECK(word == copy::PadWord(s, i), "pad %d: %s", i, copy::PadWord(s, i));
        }
        for (int t = 0; t < kNumTracks && s.copy.what != CopyWhat::Sound; ++t)
            CHECK(copy::GroupHolds(s, t) == TrackPatternHasSteps(app.PatternIn(t, slot)), "group %d", t);
    };
    const auto mix = [&](int t) {
        return std::vector<float>{m.level[t], m.pan[t], m.params[t][kFxSend], m.sendB[t], m.pump[t]};
    };

    // Letting go without a target copies nothing.
    const std::vector<int> before = probe.State();
    probe.Press(Button::Duplicate);
    CHECK(state().overlay == Overlay::None, "the page does not flash");
    probe.WaitHeld(300);
    CHECK(state().overlay == Overlay::Copy);
    matches();
    probe.Press(Button::Duplicate, false);
    CHECK(state().overlay == Overlay::None && probe.State() == before);

    // A pattern to a track that plays another slot: it stays where it is, and UNDO there gives the old one back.
    app.patternBank_[4][0] = {};
    app.pattern_.tracks[4].steps[1].active = true;
    app.PublishPattern();
    app.KeepHistory(nullptr);
    const SeqTrackPattern old = app.pattern_.tracks[4];
    probe.Press(Button::Duplicate);
    matches();
    CHECK(state().copy.what == CopyWhat::Pattern && probe.Panel().keys[0].state == ActionKey::On);
    CHECK(LightsFor(probe.Panel())[group(4)].level == Light::Bright);
    probe.Press(group(4));
    CHECK(SamePattern(app.pattern_.tracks[4], app.pattern_.tracks[0]) && m.track == 0);
    CHECK(m.engine[4] != m.engine[0] && app.trackFile_[4].sample == nullptr, "the sound stays");
    CHECK(LightsFor(probe.Panel())[group(4)].level == Light::Off, "nothing left to copy");
    matches();
    probe.Press(Button::Duplicate, false);
    probe.Press(group(4));
    probe.Shifted(0);
    CHECK(SamePattern(app.pattern_.tracks[4], old), "undone");
    probe.Press(group(0));

    // Pads are the patterns of this track, as before, and what they replace can be had back too.
    app.patternBank_[0][1] = old;
    app.PublishBank();
    probe.Press(Button::Duplicate);
    probe.Hit(1);
    probe.Release(1);
    CHECK(app.bank_.activePat[0] == 1 && SamePattern(app.pattern_.tracks[0], app.patternBank_[0][0]));
    probe.Press(Button::Duplicate, false);
    probe.Shifted(0);
    CHECK(SamePattern(app.pattern_.tracks[0], old), "undone");
    app.ApplyPatternSlot(0, 0);

    // The sound, with its sample, and the choice stays. An untouched target is replaced at once.
    app.pattern_.playing = true;
    app.PublishPattern();
    float out[kAudioFrames * 2];
    const auto audio = [&] {
        for (int i = 0; i < 40; ++i) App::AudioCallback(&app, out, kAudioFrames);
        app.ServiceEngineSwaps();
    };
    audio();
    m.params[0][kCutoff] = 0.3f;
    app.SetTrim(0, -3.0f);
    CHECK(app.PlainSound(1) && !app.PlainSound(0));
    const SeqTrackPattern notes = app.pattern_.tracks[1];
    const std::vector<float> mixer = mix(1);
    probe.Send(InputEvent::Type::NoteOn, 60, 0.9f);
    probe.Press(Button::Duplicate);
    key(1);
    CHECK(state().copy.what == CopyWhat::Sound);
    m.track.store(0, relaxed);
    probe.Press(group(1));
    audio();
    CHECK(app.pendingEngine_[1] < 0 && !app.core_.SwapInFlight(1), "swapped while playing");
    CHECK(m.engine[1] == m.engine[0] && m.params[1][kCutoff] == 0.3f && m.trim[1] == -3.0f);
    CHECK(app.trackFile_[1] == app.trackFile_[0] && app.trackFile_[1].sample != nullptr, "shared, not copied");
    CHECK(mix(1) == mixer, "LEVEL, PAN, the sends and PUMP stay");
    CHECK(SamePattern(app.pattern_.tracks[1], notes), "the notes stay");
    probe.Press(Button::Duplicate, false);

    // A sound that was worked on wants the same button twice.
    m.params[2][kReso] = 0.9f;
    const uint8_t engine = m.engine[2];
    probe.Press(Button::Duplicate);
    CHECK(state().copy.what == CopyWhat::Sound, "the choice stays");
    probe.Press(group(2));
    CHECK(m.engine[2] == engine && m.params[2][kReso] == 0.9f && state().asked == Action::CopySound);
    CHECK(probe.Panel().copyAsks == 2);
    probe.Hit(9);  // anything else means no
    probe.Press(group(2));
    CHECK(m.engine[2] == engine, "asks again");
    probe.Press(Button::Duplicate, false);
    CHECK(state().asked == Action::None);
    probe.Press(Button::Duplicate);
    probe.Press(group(2));
    CHECK(m.engine[2] == engine, "letting go is a no as well");
    probe.Press(group(2));
    CHECK(m.engine[2] == m.engine[0] && m.params[2][kReso] == m.params[0][kReso] && app.trackFile_[2] == app.trackFile_[0]);

    // Both. The project keeps it.
    key(2);
    probe.Press(group(3));
    if (state().asked == Action::CopySound) probe.Press(group(3));
    probe.Press(Button::Duplicate, false);
    CHECK(SamePattern(app.pattern_.tracks[3], app.pattern_.tracks[0]) && app.trackFile_[3] == app.trackFile_[0]);
    CHECK(app.SameSound(0, 3));
    ProjectData loaded;
    CHECK(ReadProject(WriteProject(app.CollectProject()), loaded) == LoadError::None);
    CHECK(loaded.tracks[3].engine == loaded.tracks[0].engine && loaded.tracks[3].trim == -3.0f);
    CHECK(std::string(loaded.tracks[3].file) == "copied.wav" && SamePattern(loaded.tracks[3].patterns[0], app.pattern_.tracks[0]));

    // SHIFT + DUPLICATE doubles, without a page. On the Song page DUPLICATE is about scenes.
    probe.Press(Button::Shift);
    probe.Press(Button::Duplicate);
    probe.WaitHeld(300);
    CHECK(state().overlay == Overlay::None && app.pattern_.tracks[0].length == 32);
    probe.Press(Button::Duplicate, false);
    probe.Press(Button::Shift, false);
    probe.Press(Button::Scene);
    probe.Press(Button::Duplicate);
    probe.WaitHeld(300);
    CHECK(state().overlay == Overlay::Song);
    probe.Press(group(5));
    CHECK(m.track == 5, "a group button selects its track there");
    probe.Press(Button::Duplicate, false);
}

// While ERASE is held: what a pad or a knob would clear. ERASE itself does what it did.
void monad::AppProbe::TestEraseHold(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto state = [&] {
        UiState s;
        app.ReadUi(s);
        return s;
    };
    SetLock(app.pattern_.tracks[0].steps[2], kCutoff, 0.5f);
    app.PublishPattern();

    probe.Press(Button::Erase);
    CHECK(state().overlay == Overlay::None);
    probe.WaitHeld(300);
    CHECK(state().overlay == Overlay::Erase);
    const UiState s = state();
    for (int i = 0; i < kPageSteps; ++i) {
        const SeqStep& step = app.pattern_.tracks[0].steps[i];
        CHECK(erase::PadClears(s, i) == (step.active || LockCount(step) > 0), "pad %d", i);
    }
    CHECK(std::string(erase::KnobOf(s, 4).text) == "1 step" && !erase::KnobOf(s, 5).name[0]);
    const float reso = m.params[0][kReso];
    probe.Turn(kReso, 0.2f);
    CHECK(m.params[0][kReso] == reso, "ERASE + a knob does not turn it");
    probe.Turn(kCutoff, 0.2f);
    CHECK(!FindLock(app.pattern_.tracks[0].steps[2], kCutoff) && !erase::KnobOf(state(), 4).name[0]);
    probe.Hit(0);
    CHECK(!app.pattern_.tracks[0].steps[0].active && !erase::PadClears(state(), 0));
    probe.Press(Button::Erase, false);
    CHECK(state().overlay == Overlay::None);

    // A touch clears like a turn, also with the page showing. A mouse that only passes does not.
    const auto locked = [&](int slot) { return FindLock(app.pattern_.tracks[0].steps[2], slot) != nullptr; };
    const auto touch = [&](int knob, float value) {
        probe.Send(InputEvent::Type::EncoderTouch, knob, value);
        probe.Send(InputEvent::Type::EncoderTouch, knob, 0.0f);
    };
    SetLock(app.pattern_.tracks[0].steps[2], kCutoff, 0.5f);
    app.PublishPattern();
    probe.Press(Button::Erase);
    probe.WaitHeld(300);
    CHECK(state().overlay == Overlay::Erase && erase::KnobOf(state(), kCutoff).name[0]);
    touch(kCutoff, kHoverTouch);
    CHECK(locked(kCutoff));
    touch(kCutoff, 1.0f);
    CHECK(!locked(kCutoff) && state().overlay == Overlay::Erase && !erase::KnobOf(state(), kCutoff).name[0]);
    probe.Press(Button::Erase, false);

    // In SEQ the knobs clear nothing, so they must not change a step behind the page.
    SetLock(app.pattern_.tracks[0].steps[2], kCutoff, 0.5f);
    app.PublishPattern();
    probe.Press(Button::ViewSeq);
    probe.Press(Button::Erase);
    const uint32_t revision = app.pattern_.revision;
    probe.Turn(1, 0.3f);
    touch(kCutoff, 1.0f);
    CHECK(app.pattern_.revision == revision && state().overlay == Overlay::Erase && locked(kCutoff));
    probe.Press(Button::Erase, false);

    // On the Automation page ERASE is about the shown knob, so its own page stays away and the strip still works on a
    // held step. DUPLICATE shows its page there, and nothing under it changes unseen.
    probe.Press(Button::Shift);
    probe.Press(Button::Auto);
    probe.Press(Button::Shift, false);
    CHECK(state().overlay == Overlay::Automation);
    probe.Hit(3);
    probe.Press(Button::Erase);
    probe.WaitHeld(300);
    CHECK(state().overlay == Overlay::Automation);
    probe.Send(InputEvent::Type::StripTouch, 0, 0.8f);
    CHECK(FindLock(app.pattern_.tracks[0].steps[3], kCutoff) != nullptr);
    probe.Send(InputEvent::Type::StripTouch, 0, -1.0f);
    probe.Press(Button::Erase, false);
    probe.Press(Button::Duplicate);
    probe.WaitHeld(300);
    CHECK(state().overlay == Overlay::Copy);
    const uint32_t under = app.pattern_.revision;
    probe.Send(InputEvent::Type::StripTouch, 0, 0.2f);
    probe.Send(InputEvent::Type::StripTouch, 0, -1.0f);
    CHECK(app.pattern_.revision == under);
    probe.Press(Button::Duplicate, false);
    probe.Release(3);
}

// The lights promise what a button does, so ask the buttons. Dim: a press changes something. Off: it does not.
// Bright is also what is on already. While a button is held: lit is what does something else than without it.
static std::atomic<int> g_presses{0};
constexpr int kButtons = int(Button::Last) + 1;
constexpr Button kNone = Button(255);
struct Seen {
    bool lit[kButtons] = {}, works[kButtons] = {};
};

// input: a Button, or a pad after them.
static void TestLightsOf(const AppProbe::Setup& setup, const std::string& folder, Seen& seen) {
    struct Result {
        PanelLights lights;
        std::vector<int> before, after[kButtons + 16];
    };
    // Each press needs an App of its own, unless the one before it changed nothing.
    const auto pressAll = [&](Button held, bool onlyLit) {
        auto result = std::make_unique<Result>();
        std::unique_ptr<AppProbe> probe;
        for (int input = 0; input < kButtons + 16; ++input) {
            if (!probe) {
                probe = std::make_unique<AppProbe>(setup, folder);
                if (held != kNone) probe->Press(held);
                result->lights = LightsFor(probe->Panel());
                result->before = probe->State();
            }
            const Light& light = input < kButtons ? result->lights.buttons[input] : result->lights.pads[input - kButtons];
            result->after[input] = result->before;
            if (input == int(held) || (onlyLit && light.level == Light::Off)) continue;
            if (input < kButtons) {
                probe->Press(Button(input));
                // What these do is only decided when they are let go.
                if (input == int(Button::Mute) || input == int(Button::Solo) || (input == int(Button::Erase) && int(held) == int(Button::Shift)))
                    probe->Press(Button(input), false);
            } else
                probe->Hit(input - kButtons);
            ++g_presses;
            result->after[input] = probe->State();
            // SHIFT changes what the next press does, which State leaves out.
            if (result->after[input] != result->before || input == int(Button::Shift)) probe.reset();
        }
        return result;
    };
    const auto lightOf = [](const Result& result, int input) {
        return input < kButtons ? result.lights.buttons[input] : result.lights.pads[input - kButtons];
    };
    const auto isGroup = [](int input) { return input >= int(Button::Track1) && input < int(Button::Play); };
    char text[128];
    const auto where = [&](const char* what, int input) {
        std::snprintf(text, sizeof text, "%s: %s %d, view %d, page %d, pad mode %d, variant %d", what,
                      input < kButtons ? "button" : "pad", input < kButtons ? input : input - kButtons, int(setup.view),
                      int(setup.overlay), int(setup.padMode), setup.variant);
        return text;
    };

    const auto alone = pressAll(kNone, false);
    const bool pageHeld = AppProbe::HeldFor(setup.overlay) != kNone;
    for (int input = 0; input < kButtons + 16; ++input) {
        if (input == int(Button::NavPush) || input == int(Button::Shift)) continue;  // no light, no effect of its own
        const bool changes = alone->after[input] != alone->before;
        const bool stepPad = input >= kButtons && setup.padMode == PadMode::Step && setup.overlay != Overlay::Pattern &&
                             setup.overlay != Overlay::Song;
        const bool autoPad = input >= kButtons && setup.overlay == Overlay::Automation;  // the pads are steps there
        const int level = lightOf(*alone, input).level;
        if (level == Light::Dim) CHECK(changes, "%s", where("dim, but does nothing", input));
        // While a button with a page is held, the other buttons still work, as with ERASE.
        // ERASE + an empty step publishes the pattern again, which changes nothing that is seen.
        const bool emptied = setup.overlay == Overlay::Erase && input >= kButtons;
        if (level == Light::Off && !isGroup(input) && !stepPad && !emptied && !autoPad && !(pageHeld && input < kButtons))
            CHECK(!changes, "%s", where("off, but does something", input));
        if (input < kButtons) seen.lit[input] |= level != Light::Off, seen.works[input] |= changes;
    }
    if (pageHeld) return;  // a button is held already
    if (setup.overlay == Overlay::NoCard) return;  // a held button is ignored there, so PLAY is no function of its own
    for (const Button held : {Button::Shift, Button::Duplicate, Button::Erase}) {
        if (setup.overlay == Overlay::Engines && held != Button::Shift) continue;  // they leave that page
        const auto together = pressAll(held, held == Button::Erase);
        for (int input = 0; input < kButtons + 16; ++input) {
            if (input == int(Button::NavPush) || input == int(Button::Shift) || input == int(held)) continue;
            const Light light = lightOf(*together, input);
            // With SHIFT, a dim pad has a function with nothing to do now.
            const bool padEdit = held == Button::Shift && input >= kButtons;
            const bool on = padEdit ? light.level == Light::Bright : light.level != Light::Off;
            const bool selected = isGroup(input) && light.level == Light::Bright;
            const bool changes = together->after[input] != together->before;
            // The key of what is copied is bright because it is chosen, so it is still lit with nothing left to do.
            const int chosen = int(Button::Action1);  // PATTERN, as at the start
            if (held == Button::Duplicate && light.level == Light::Bright && input == chosen && !changes) continue;
            if (on && !selected) CHECK(changes, "%s, held %d", where("lit, but does nothing", input), int(held));
            // SAVE and SAVE AS NEW only differ in the name of the file. TestActionKeys looks at that.
            if (held == Button::Shift && setup.overlay == Overlay::File && input == int(Button::Action1) + 1) continue;
            // Another page or track is useful while ERASE or DUPLICATE is held, but it is not special.
            if (held == Button::Erase || isGroup(input)) continue;
            std::vector<int> without = alone->after[input];
            without[AppProbe::kDupHeld] = together->after[input][AppProbe::kDupHeld];
            without[AppProbe::kHolding] = together->after[input][AppProbe::kHolding];
            CHECK(on == (changes && together->after[input] != without), "%s, held %d",
                  where(on ? "lit, but nothing special" : "special, but off", input), int(held));
        }
    }
}

// The Shift page: it comes after half a second, never over something that was just done, and it lists every SHIFT
// function of the two tables.
void monad::AppProbe::TestShiftPage(const std::string& folder) {
    const auto state = [](AppProbe& probe) {
        UiState s;
        probe.app->ReadUi(s);
        return s;
    };
    const auto shown = [&](AppProbe& probe) { return state(probe).shiftPage; };
    {
        AppProbe probe({View::Seq, Overlay::None, PadMode::Pad, 0}, folder);
        const auto shift = [&](bool down) { probe.Press(Button::Shift, down); };
        shift(true);
        probe.WaitShift(400);
        CHECK(!shown(probe), "not before half a second");
        probe.WaitShift(200);
        CHECK(shown(probe) && state(probe).overlay == Overlay::None, "the page below stays as it is");
        probe.Send(InputEvent::Type::EncoderTouch, 0, 1.0f);
        probe.Send(InputEvent::Type::EncoderTouch, 0, 0.0f);
        CHECK(shown(probe), "a resting hand is not a use");
        shift(false);
        CHECK(!shown(probe));

        // A function before the page shows works at once, and the page does not come late.
        shift(true);
        probe.Press(Button::File);
        CHECK(probe.app->projectBusy_ && state(probe).overlay == Overlay::None, "it saves");
        probe.WaitShift(2000);
        CHECK(!shown(probe));
        shift(false);

        // Using one while it shows puts it away until the next press.
        probe.app->pattern_.tracks[0].steps[0].active = true;
        probe.app->PublishPattern();
        shift(true);
        probe.WaitShift(600);
        probe.Hit(8);  // Clear
        probe.Release(8);
        CHECK(!shown(probe) && !probe.app->pattern_.tracks[0].steps[0].active);
        probe.WaitShift(2000);
        CHECK(!shown(probe));
        shift(false);
        for (const InputEvent::Type type : {InputEvent::Type::EncoderTurn, InputEvent::Type::NavTurn,
                                            InputEvent::Type::StripTouch}) {
            shift(true);
            probe.Send(type, 0, 0.1f);
            probe.WaitShift(600);
            CHECK(!shown(probe), "event %d", int(type));
            probe.Send(InputEvent::Type::StripTouch, 0, -1.0f);
            shift(false);
        }

        // SHIFT that goes with a button or a pad which is down already brings no page, also after that is let go.
        for (const Button other : {Button::Mute, Button::Erase, Button::Duplicate}) {
            probe.Press(other);
            shift(true);
            probe.Press(other, false);
            probe.WaitShift(600);
            CHECK(!shown(probe), "with button %d", int(other));
            shift(false);
        }
        probe.Hit(0);
        shift(true);
        probe.WaitShift(600);
        CHECK(!shown(probe));
        probe.Release(0);
        shift(false);

        // In SEQ, the two knobs that SHIFT changes say so.
        CHECK(std::strcmp(Ui::KnobOf(state(probe), 2).name, "PLAYS") != 0);
        shift(true);
        CHECK(std::strcmp(Ui::KnobOf(state(probe), 2).name, "PLAYS") == 0 &&
              std::strcmp(Ui::KnobOf(state(probe), 3).name, "REPEATS") == 0);
        const SeqStep& step = probe.app->pattern_.tracks[0].steps[probe.app->model_.selectedStep[0].load()];
        const int ratchet = step.ratchet;
        probe.Turn(3, 0.07f);
        CHECK(step.ratchet == ratchet + 1);
        shift(false);
    }

    // Every pad with a function is on the right screen.
    bool listed[16] = {};
    shift::PadLine lines[4];
    const int lineCount = shift::PadLines(lines);
    for (int i = 0; i < lineCount; ++i)
        for (int k = 0; k < lines[i].count; ++k) listed[lines[i].pads[k]] = true;
    for (int pad = 0; pad < 16; ++pad)
        CHECK(listed[pad] == (ShiftPadOf(pad).edit != PadEdit::None) && (!listed[pad] || ShiftPadOf(pad).says[0]),
              "pad %d", pad);

    // Every button function is on the left screen, DOUBLE among them. The 4D push only where it does something.
    struct Place {
        View view;
        Overlay overlay;
    };
    bool found[kNumShiftButtons] = {};
    for (const Place place : {Place{View::Sound, Overlay::None}, Place{View::Mix, Overlay::None},
                              Place{View::Sampler, Overlay::None}, Place{View::Sound, Overlay::File},
                              Place{View::Sound, Overlay::Browser}}) {
        AppProbe probe({place.view, place.overlay, PadMode::Pad, 1}, folder);
        probe.app->sampler_.fileCount = 1;
        probe.app->uiSampler_.Back() = probe.app->sampler_;
        probe.app->uiSampler_.Publish();
        UiState s = state(probe);
        s.canMark = place.overlay == Overlay::None;  // twelve lines at most
        shift::Cell cells[kNumShiftButtons];
        const int count = shift::ButtonCells(s, cells);
        CHECK(count <= 15, "two columns of eight, %d", count);
        for (int i = 0; i < kNumShiftButtons; ++i) {
            const ShiftButton& row = ShiftButtonAt(i);
            const bool here = (row.button != Button::NavPush && row.button != Button::Settings) || row.works(s);
            bool on = false;
            for (int c = 0; c < count; ++c)
                on |= !std::strcmp(cells[c].key, row.key) && !std::strcmp(cells[c].name, row.name) &&
                      (cells[c].works || !row.works(s));
            CHECK(on == here, "%s %s, page %d", row.key, row.name, int(place.overlay));
            found[i] |= on;
        }
    }
    for (int i = 0; i < kNumShiftButtons; ++i) CHECK(found[i], "%s %s", ShiftButtonAt(i).key, ShiftButtonAt(i).name);

    // The 4D push has no light, so TestLights does not try it.
    AppProbe probe({View::Mix, Overlay::None, PadMode::Pad, 0}, folder);
    probe.Press(Button::Shift);
    probe.Press(Button::NavPush);
    probe.Press(Button::Shift, false);
    probe.Press(Button::NavPush);
    CHECK(probe.app->model_.solo.load() == 0 && probe.app->model_.muted.load() == 0, "a push does not mute");
}

// Records what the groovebox plays, keeps it as a file and gets it onto a track.
// REC, PLAY and PERFORM: the pads are recorded step by step.
void monad::AppProbe::TestThrowLane(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    float out[kAudioFrames * 2];
    // Plays until so many steps after PLAY.
    const auto playTo = [&](double step) {
        while (double(app.core_.SeqPosition()) < step * kGateUnits) {
            App::AudioCallback(&app, out, kAudioFrames);
            app.ServiceThrowLane();
        }
    };
    const ThrowLane& lane = app.pattern_.lane;
    app.pattern_.tracks[3].length = 32;
    probe.Press(Button::StripPerform);
    probe.Hit(kStutter8);
    probe.Release(kStutter8);
    CHECK(lane.length == 0, "only while REC is on");
    probe.Press(Button::Rec);
    probe.Hit(kStutter8);
    probe.Release(kStutter8);
    CHECK(lane.length == 0, "and only while it plays");
    probe.Press(Button::Play);
    playTo(3.7);
    probe.Send(InputEvent::Type::StripTouch, 0, 0.4f);
    probe.Hit(kStutter8);  // a little early
    playTo(6.2);
    probe.Release(kStutter8);
    CHECK(lane.length == 32, "as long as the longest pattern, not %d", lane.length);
    for (int i = 0; i < 32; ++i)
        CHECK(lane.held[i] == (i == 4 || i == 5 ? 1u << kStutter8 : 0u), "step %d: %x", i, unsigned(lane.held[i]));
    CHECK(lane.amount[4] == 102 && lane.amount[6] == 0);
    probe.Press(Button::PageNext);
    playTo(31.0);
    probe.Hit(8 + kCut);  // over the end
    playTo(33.7);
    probe.Release(8 + kCut);
    CHECK(lane.held[31] == 1u << (kRestThrows + kCut) && lane.held[0] == lane.held[31] && lane.held[1] == lane.held[31]);
    CHECK(lane.held[2] == 0);
    probe.Press(Button::Rec);
    probe.Press(Button::PagePrev);
    playTo(36.3);
    probe.app->core_.ReadSnapshot();
    CHECK(probe.Panel().throwHeld == 1u << kStutter8, "the lane plays, and its pad is lit");
    CHECK(app.model_.throwHeld == 0);

    // Saved, and erased pad by pad.
    ProjectData back;
    CHECK(ReadProject(WriteProject(app.CollectProject()), back) == LoadError::None && !back.fromNewer && back.lane == lane);
    CHECK(probe.Panel().throwLane == (1u << kStutter8 | 1u << (kRestThrows + kCut)));
    probe.Press(Button::Erase);
    probe.Hit(kStutter8);
    probe.Release(kStutter8);
    CHECK(probe.Panel().throwLane == 1u << (kRestThrows + kCut) && app.model_.throwHeld == 0);
    probe.Press(Button::Erase, false);
    probe.Press(Button::PageNext);
    probe.Press(Button::Erase);
    probe.Hit(8 + kCut);
    CHECK(lane == ThrowLane());
    app.ApplyProject(back);
    CHECK(app.pattern_.lane == back.lane && !app.pattern_.playing);
}

void monad::AppProbe::TestSampling(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    const std::string samples = folder + "/sampling";
    app.SetSampleFolder(samples);
    app.loader_.Start();
    float out[kAudioFrames * 2];
    float loudest = 0.0f;
    const auto play = [&](int blocks) {
        for (int i = 0; i < blocks; ++i) {
            App::AudioCallback(&app, out, kAudioFrames);
            for (const float x : out) loudest = std::max(loudest, std::fabs(x));
        }
        app.ServiceEngineSwaps();
        app.ServiceLoader();
        app.ServiceSampling();
    };
    const SamplingState& r = app.sampling_;
    const size_t usedBefore = app.samplePool_.Used();
    probe.Press(Button::Sampling);
    play(1);
    CHECK(app.model_.overlay == int(Overlay::Sampling) && r.room == uint32_t(kMaxTakeSeconds * kSampleRate));
    CHECK(r.inputFailed && !probe.Panel().canRecord, "there is no line input here");
    probe.Press(Button::Rec);
    CHECK(r.take == SamplingState::Take::None && !app.model_.rec);

    // The output, from the first sound to the end of a bar.
    probe.Turn(sampling::kFrom, 0.5f);
    play(1);
    CHECK(r.source == RecordSource::Output && probe.Panel().canRecord);
    probe.Turn(sampling::kLength, 0.25f);
    CHECK(TakeBars(r.length) == 1);
    probe.Turn(sampling::kToTrack, 5.0f / 7.0f);
    probe.Turn(sampling::kSlices, 3.0f / 15.0f);
    CHECK(r.track == 5 && r.slices == 4);
    probe.Press(Button::Rec);
    play(20);
    CHECK(r.take == SamplingState::Take::Waiting && r.frames == 0, "silence does not start it");
    app.Handle({InputEvent::Type::NoteOn, 60, 1.0f});
    play(20);
    CHECK(r.take == SamplingState::Take::Recording && r.frames > 0);
    probe.Press(Button::ViewSeq);  // it goes on under another page
    const uint32_t bar = uint32_t(r.barFrames + 0.5f);
    for (uint32_t i = 0; i < bar / kAudioFrames / 20 + 2; ++i) play(20);
    CHECK(r.take == SamplingState::Take::Taken && r.frames == bar, "%u, not %u", unsigned(r.frames), unsigned(bar));
    CHECK(probe.Panel().take == SamplingState::Take::Taken);
    int top = 0;
    for (int c = 0; c < kOverviewColumns; ++c) top = std::max({top, int(r.taken.high[c]), -int(r.taken.low[c])});
    CHECK(std::abs(top - int(loudest * 127.0f)) <= 6, "%d and %f", top, double(loudest));

    probe.Press(Button::Sampling);
    probe.Turn(sampling::kSaveAs, -0.1f);
    CHECK(r.mono);
    probe.Press(Button::Action1);
    CHECK(r.take == SamplingState::Take::Saving);
    const auto until = [&](const char* what, auto done) {
        for (int i = 0; i < 2000 && !done(); ++i) {
            play(1);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        CHECK(done(), "%s", what);
    };
    until("the file on the track", [&] { return app.trackFile_[5].sample && app.takeTrack_ < 0; });
    const Sample& sample = *app.trackFile_[5].sample;
    CHECK(sample.frames == bar && sample.channels == 1 && sample.sampleRate == uint32_t(kSampleRate));
    CHECK(std::string(app.sources_[5].file) == "TAKES/take_001.wav", "%s", app.sources_[5].file);
    CHECK(app.model_.engine[5] == uint8_t(EngineId::Sampler) && std::fabs(app.model_.params[5][2] - 3.0f / 15.0f) < 1e-4f);
    CHECK(r.take == SamplingState::Take::None && r.number == 2);

    // Dropped while it records. Then the page closes and gives its memory back.
    until("memory for the next take", [&] { return r.room > 0 && app.takeRam_; });
    probe.Turn(sampling::kStart, -1.0f);
    CHECK(r.start == RecordStart::Now);
    probe.Press(Button::Rec);
    play(4);
    CHECK(r.take == SamplingState::Take::Recording);
    probe.Press(Button(int(Button::Action1) + 1));
    play(2);
    CHECK(r.take == SamplingState::Take::None && r.frames == 0);
    app.model_.padMode = uint8_t(PadMode::Step);
    probe.Press(Button::Action4);
    play(2);
    CHECK(app.model_.overlay == int(Overlay::None) && !app.takeRam_);
    CHECK(app.model_.track == 5 && app.model_.view == int(View::Sampler) && app.model_.padMode == uint8_t(PadMode::Pad),
          "DONE goes to the take, with its slices on the pads");
    probe.Press(Button::ViewMix);
    probe.Press(Button::Track1);
    probe.Press(Button::Sampling);
    probe.Press(Button::Action4);
    CHECK(app.model_.track == 0 && app.model_.view == int(View::Mix), "without a take it only closes");
    CHECK(app.samplePool_.Used() == usedBefore + sample.bytes, "%d", int(app.samplePool_.Used()));

    // The line input, with a card that is pulled out.
    struct FakeInput : AudioInput {
        Callback callback = nullptr;
        void* user = nullptr;
        State state = State::Closed;
        void Start(Callback c, void* u) override { callback = c, user = u, state = State::Running; }
        void Stop() override { state = State::Closed; }
        State Now() const override { return state; }
    } input;
    app.SetAudioInput(&input);
    probe.Press(Button::Sampling);
    probe.Turn(sampling::kFrom, -1.0f);
    play(1);
    CHECK(r.source == RecordSource::LineIn && input.state == AudioInput::State::Running && !r.inputFailed);
    probe.Turn(sampling::kGain, 6.0f / float(kMaxRecordGain));
    CHECK(r.gain == 6);
    play(1);
    probe.Press(Button::Rec);
    float in[kAudioFrames * 2];
    for (float& x : in) x = 0.25f;
    for (int i = 0; i < 10; ++i) input.callback(input.user, in, kAudioFrames);
    input.state = AudioInput::State::Failed;
    play(1);
    CHECK(r.take == SamplingState::Take::Taken && r.frames == 10 * kAudioFrames && r.inputFailed);
    CHECK(std::abs(app.takeRam_->Data()[100] - 16345) < 40, "6 dB more: %d", app.takeRam_->Data()[100]);
    probe.Press(Button(int(Button::Action1) + 1));
    CHECK(r.take == SamplingState::Take::None);
    app.SetAudioInput(nullptr);
    app.inputOpen_ = false;
    app.loader_.Stop();
}

// The notes of held pads together, and a chord that is strummed.
void monad::AppProbe::TestArp(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    const NoteRepeatState& r = app.pattern_.repeat;
    const auto pad = [&](int p, float v) { app.Handle({InputEvent::Type::PadHit, uint8_t(p), v}); };
    const auto shifted = [&](Button b) {
        app.Handle({InputEvent::Type::Button, uint8_t(Button::Shift), 1.0f});
        probe.Press(b);
        app.Handle({InputEvent::Type::Button, uint8_t(Button::Shift), 0.0f});
    };
    shifted(Button::NoteRepeat);
    CHECK(r.enabled && r.arp.on && app.model_.overlay == int(Overlay::Arpeggio) && app.model_.noteRepeat);
    pad(4, 0.8f);
    const int first = r.notes[0];
    pad(0, 0.8f);
    pad(7, 0.8f);
    CHECK(r.noteCount == 3 && r.notes[0] == first && r.notes[1] == first - 4 && r.notes[2] == first + 3);
    pad(4, 0.0f);
    CHECK(r.noteCount == 2 && r.notes[0] == first - 4 && r.notes[1] == first + 3);

    // HOLD keeps what was held, until the next pad after all were let go.
    probe.Turn(2, 0.1f);
    CHECK(r.arp.hold);
    pad(0, 0.0f);
    pad(7, 0.0f);
    CHECK(r.noteCount == 2);
    pad(5, 0.8f);
    CHECK(r.noteCount == 1 && r.notes[0] == first + 1);
    pad(5, 0.0f);
    CHECK(r.noteCount == 1);
    probe.Press(Button::Stop);
    CHECK(r.noteCount == 0 && r.enabled, "STOP ends what HOLD keeps");
    pad(5, 0.8f);
    pad(5, 0.0f);
    CHECK(r.noteCount == 1);
    probe.Turn(2, -0.1f);
    CHECK(r.noteCount == 0, "HOLD off");

    // Again closes and ends it. NOTE REPEAT alone plays all the notes at once, and ends an arpeggio.
    shifted(Button::NoteRepeat);
    CHECK(!r.enabled && !r.arp.on && app.model_.overlay == int(Overlay::None));
    shifted(Button::NoteRepeat);
    probe.Press(Button::ViewSeq);
    shifted(Button::NoteRepeat);
    CHECK(r.arp.on && app.model_.overlay == int(Overlay::Arpeggio), "from another page it only comes back");
    probe.Press(Button::NoteRepeat);
    CHECK(!r.enabled && !r.arp.on);

    // A strummed chord: the first note at once, the others wait, and not longer than the pad is held.
    float out[kAudioFrames * 2];
    const auto render = [&] {
        for (int i = 0; i < 4; ++i) App::AudioCallback(&app, out, kAudioFrames);
    };
    probe.Press(Button::Chords);
    app.brain_.chord = ChordType::Triad;
    app.pattern_.repeat.arp.strumMs = kMaxStrumMs;
    pad(0, 0.8f);
    CHECK(app.padHeldCount_[0] == 3 && app.strumCount_ == 2);
    render();
    const auto wait = [&](int ms) {
        for (int i = 0; i < app.strumCount_; ++i) app.strum_[i].at -= std::chrono::milliseconds(ms);
        app.ServiceStrum();
        render();
    };
    wait(kMaxStrumMs);
    CHECK(app.strumCount_ == 1 && app.strum_[0].on.index == app.padHeldNotes_[0][2]);
    pad(0, 0.0f);
    CHECK(app.strumCount_ == 0);
    app.pattern_.repeat.arp.strumDown = true;
    pad(0, 0.8f);
    CHECK(app.strumCount_ == 2 && app.strum_[1].on.index == app.padHeldNotes_[0][0], "from the top");
    wait(2 * kMaxStrumMs);
    CHECK(app.strumCount_ == 0);
    pad(0, 0.0f);

    // A project keeps the settings, but does not start with it.
    app.pattern_.repeat.arp.on = true;
    ProjectData p = app.CollectProject();
    CHECK(!p.arp.on && p.arp.strumDown && p.arp.strumMs == kMaxStrumMs);
    app.ApplyProject(p);
    CHECK(!r.enabled && !r.arp.on && r.arp.strumDown && app.model_.arp.load() == r.arp);
}

// Tracks that follow play other notes, but their patterns keep the old ones. A new chord waits for the bar.
void monad::AppProbe::TestBrain(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Chords, 0}, folder);
    App& app = *probe.app;
    float out[kAudioFrames * 2];
    const auto playTo = [&](uint32_t step) {
        for (int i = 0; i < 4000 && app.core_.SeqStep() < step; ++i) App::AudioCallback(&app, out, kAudioFrames);
        app.ServiceBrain();
        CHECK(app.core_.SeqStep() == step);
    };
    const auto& brain = app.pattern_.brain;
    const SeqTrackPattern before = app.pattern_.tracks[0];
    app.ServiceBrain();
    CHECK(brain.tracks == 0, "off at the start, whatever FOLLOW says");

    probe.Press(Button::Chords);
    CHECK(app.model_.overlay == int(Overlay::Pad));
    app.model_.engine[2] = uint8_t(EngineId::DaisyDrum);
    app.model_.engine[4] = uint8_t(EngineId::Sampler);
    app.model_.params[4][2] = 1.0f;  // slices
    probe.Turn(5, 0.1f);
    app.ServiceBrain();
    CHECK(brain.tracks == 0xEB, "all but drums and slices: %02x", brain.tracks);
    probe.Turn(6, -0.1f);
    app.ServiceBrain();
    CHECK(brain.tracks == 0xEA, "without the selected track");

    // Stopped, a chord comes at once.
    const int keys = int(Button::Action1);
    probe.Press(Button(keys + 3));
    CHECK(app.brain_.leading && probe.Panel().keys[3].state == ActionKey::On);
    probe.Hit(3);
    app.ServiceBrain();
    CHECK(brain.key.degree == 3 && app.brain_.degree == 3 && app.brain_.cue == -1);
    CHECK(app.padHeldCount_[3] == 0, "it plays no note");
    probe.Hit(12);
    CHECK(app.brain_.cue == -1, "a minor scale has seven chords");

    // Playing, at the bar. Until then it can be taken back.
    probe.Press(Button::Play);
    playTo(5);
    probe.Hit(4);
    app.ServiceBrain();
    CHECK(brain.key.degree == 3 && brain.next.degree == 4 && brain.nextAt == 16 && app.brain_.degree == 3);
    PanelState panel = probe.Panel();
    panel.beat = false;
    CHECK(LightsFor(panel).pads[4].level == Light::Off && LightsFor(panel).pads[3].color == Light::kWhite);
    probe.Hit(3);
    app.ServiceBrain();
    CHECK(brain.nextAt == UINT32_MAX && app.brain_.cue == -1, "taken back");
    probe.Hit(5);
    probe.Turn(0, 0.1f);  // ROOT waits too
    app.ServiceBrain();
    playTo(15);
    CHECK(brain.key.degree == 3 && brain.key.root == 0);
    playTo(16);
    CHECK(brain.key.degree == 5 && brain.key.root == 1 && app.brain_.degree == 5 && app.brain_.cue == -1);
    probe.Hit(0);
    app.ServiceBrain();
    CHECK(brain.nextAt == 32);
    probe.Press(Button::Restart);
    App::AudioCallback(&app, out, kAudioFrames);
    app.ServiceBrain();
    CHECK(brain.nextAt == 16, "RESTART counts from 0: %u", brain.nextAt);
    probe.Press(Button::Stop);
    app.ServiceBrain();
    CHECK(brain.key.degree == 0 && brain.nextAt == UINT32_MAX);

    // The pads play notes again, and everything is in the project except the chord.
    probe.Press(Button(keys + 3));
    probe.Hit(3);
    CHECK(app.padHeldCount_[3] == 4 && app.brain_.degree == 0);
    probe.Release(3);
    CHECK(SamePattern(app.pattern_.tracks[0], before));
    ProjectData loaded;
    CHECK(ReadProject(WriteProject(app.CollectProject()), loaded) == LoadError::None && !loaded.fromNewer);
    CHECK(loaded.brain.on && loaded.brain.followMask == 0xFE && loaded.brain.root == 1 && !loaded.brain.leading);
    probe.Turn(5, -0.1f);
    app.ServiceBrain();
    CHECK(brain.tracks == 0 && WriteProject(app.CollectProject()).find("brain=") == std::string::npos);
}

// SHIFT + AUTO: one step is changed and one knob cleared, and every other lock stays as it is.
void monad::AppProbe::TestAutomationPage(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    SeqTrackPattern& track = app.pattern_.tracks[0];
    for (SeqStep& step : track.steps) step = {};
    track.length = 32;
    for (int i = 0; i < 20; ++i) SetLock(track.steps[i], kCutoff, 0.5f);
    for (int i = 0; i < 16; i += 2) SetLock(track.steps[i], kReso, 0.25f);
    SetLock(track.steps[3], kLockPan, 0.75f);
    track.steps[5].active = true;
    app.PublishPattern();
    app.KeepHistory(nullptr);
    app.history_[0].Clear();
    app.PublishBank();

    const auto locks = [&] {  // every lock and note of the pattern
        std::vector<int> all;
        for (const SeqStep& step : app.pattern_.tracks[0].steps) {
            all.push_back(step.active ? step.note : -1);
            for (int slot = 0; slot < kNumLockSlots; ++slot) {
                const StepLock* lock = FindLock(step, slot);
                all.push_back(lock ? int(lock->value) : -1);
            }
        }
        return all;
    };
    const auto at = [](int step, int slot) { return step * (kNumLockSlots + 1) + 1 + slot; };
    const auto overlay = [&] { return Overlay(m.overlay.load()); };
    const auto strip = [&](float pos) { probe.Send(InputEvent::Type::StripTouch, 0, pos); };
    const auto touch = [&](int knob, bool on) { probe.Send(InputEvent::Type::EncoderTouch, knob, on ? 1.0f : 0.0f); };
    const auto key = [&](int i) { probe.Press(Button(int(Button::Action1) + i)); };
    const auto open = [&] {
        probe.Press(Button::Shift);
        probe.Press(Button::Auto);
        probe.Press(Button::Shift, false);
    };

    // AUTO alone is as before.
    probe.Press(Button::Auto);
    CHECK(m.automation && overlay() == Overlay::None);
    probe.Press(Button::Auto);
    CHECK(!m.automation);
    open();
    CHECK(overlay() == Overlay::Automation && !m.automation);
    CHECK(probe.Panel().keys[0].state == ActionKey::Ready && probe.Panel().keys[2].state == ActionKey::Off);

    // A held pad and the strip change one step. The finger may rest and go on, which stays one UNDO.
    const std::vector<int> before = locks();
    probe.Hit(3);
    CHECK(locks() == before && m.selectedStep[0] == 3, "a pad only chooses");
    CHECK(LightsFor(probe.Panel()).pads[3].color == Light::kWhite && LightsFor(probe.Panel()).pads[4].color == 0);
    probe.Wait(3, 300);
    CHECK(m.stepHeld && overlay() == Overlay::Automation, "no Step page");
    strip(0.2f);
    app.history_[0].EndRecording();
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    strip(0.9f);
    CHECK(LightsFor(probe.Panel()).strip[20].level == Light::Bright && LightsFor(probe.Panel()).strip[24].level == Light::Off);
    std::vector<int> expected = before;
    expected[at(3, kCutoff)] = FindLock(track.steps[3], kCutoff)->value;
    CHECK(std::fabs(FindLock(track.steps[3], kCutoff)->Value01() - 0.9f) < 0.003f && locks() == expected);
    probe.Release(3);
    strip(0.1f);  // the finger is still there
    CHECK(locks() == expected && !m.stepHeld);
    strip(-1.0f);
    CHECK(app.history_[0].UndoCount() == 1);
    key(2);
    CHECK(locks() == before, "UNDO");
    CHECK(probe.Panel().keys[2].state == ActionKey::Off);

    // An empty step gets a value without getting a note, and a full step says so.
    probe.Press(Button::PageNext);
    probe.Hit(8);  // step 25
    probe.Wait(8, 300);
    strip(0.5f);
    strip(-1.0f);
    probe.Release(8);
    CHECK(FindLock(track.steps[24], kCutoff) && !track.steps[24].active);
    key(2);
    probe.Press(Button::PagePrev);
    for (int slot : {0, 1, 2, 3}) SetLock(track.steps[21], slot, 0.5f);
    app.PublishPattern();
    app.KeepHistory(nullptr);
    probe.Press(Button::PageNext);
    probe.Hit(5);  // step 22
    probe.Wait(5, 300);
    const std::vector<int> full = locks();
    strip(0.7f);
    CHECK(m.stepFull && locks() == full);
    strip(-1.0f);
    CHECK(!m.stepFull);
    probe.Release(5);
    app.Undo(0);
    probe.Press(Button::PagePrev);
    CHECK(locks() == before);

    // FOLLOW does not move the page away from a held step.
    m.follow.store(true);
    app.pattern_.playing = true;
    probe.Hit(2);
    const int page = m.seqPage;
    probe.Wait(2, 300);
    app.ServicePage();
    CHECK(m.seqPage == page && m.stepHeld);
    probe.Release(2);
    app.pattern_.playing = false;
    m.follow.store(false);
    probe.Press(Button::PagePrev);

    // The knobs: VALUE changes one lock, and turning it is one UNDO.
    probe.Hit(3), probe.Release(3);
    probe.Turn(2, -0.1f);
    probe.Turn(2, -0.1f);
    CHECK(app.history_[0].UndoCount() == 1 && FindLock(track.steps[3], kCutoff)->Value01() < 0.35f);
    key(2);
    CHECK(locks() == before);
    probe.Turn(0, 0.05f);
    CHECK(probe.Panel().keys[0].state == ActionKey::Ready && m.autoSlot == kReso);
    probe.Turn(1, 0.07f);
    CHECK(m.selectedStep[0] > 3 && locks() == before, "STEP only chooses");

    // ERASE + touching a knob clears the shown one, everywhere.
    expected = before;
    for (int i = 0; i < kSeqSteps; ++i) expected[at(i, kReso)] = -1;
    probe.Press(Button::Erase);
    touch(5, true), touch(5, false);
    CHECK(locks() == before, "that knob has no function here");
    touch(2, true), touch(2, false);
    probe.Turn(2, 0.2f);
    probe.Press(Button::Erase, false);
    CHECK(locks() == expected);
    key(2);
    CHECK(locks() == before);

    // ERASE + pad: the shown knob at that step. The note stays.
    m.autoSlot.store(kCutoff);
    expected = before;
    expected[at(5, kCutoff)] = -1;
    probe.Press(Button::Erase);
    probe.Hit(5), probe.Release(5);
    probe.Press(Button::Erase, false);
    CHECK(locks() == expected);
    key(2);

    // The keys clear without asking.
    expected = before;
    for (int i = 0; i < kSeqSteps; ++i) expected[at(i, kCutoff)] = -1;
    key(0);
    CHECK(locks() == expected);
    key(2);
    CHECK(locks() == before);
    key(1);
    CHECK(LockedSlots(track) == 0 && track.steps[5].active && probe.Panel().keys[0].state == ActionKey::Off);
    key(2);
    CHECK(locks() == before);
    key(3);
    CHECK(overlay() == Overlay::None);

    // Elsewhere a touch with ERASE clears too, the knob that the page has there.
    probe.Press(Button::Erase);
    touch(kReso, true), touch(kReso, false);
    CHECK(!(LockedSlots(track) >> kReso & 1) && (LockedSlots(track) >> kCutoff & 1));
    probe.Press(Button::ViewMix);
    touch(1, true), touch(1, false);
    probe.Press(Button::Erase, false);
    CHECK(LockedSlots(track) == 1u << kCutoff);

    // A mouse that only passes over a knob is not a touch.
    probe.Press(Button::ViewSound);
    const std::vector<int> kept = locks();
    probe.Press(Button::Erase);
    probe.Send(InputEvent::Type::EncoderTouch, kCutoff, kHoverTouch);
    CHECK(locks() == kept, "hover on SOUND");
    open();
    probe.Send(InputEvent::Type::EncoderTouch, 0, kHoverTouch);
    probe.Send(InputEvent::Type::EncoderTouch, 2, kHoverTouch);
    CHECK(locks() == kept, "hover on the Automation page");
    probe.Press(Button::Erase, false);

    // The arrows: < and > turn the pages, 4D up and down choose the knob, left and right stay the track.
    SetLock(track.steps[1], kLockPan, 0.5f);
    SetLock(track.steps[1], kReso, 0.5f);
    app.PublishPattern();
    app.KeepHistory(nullptr);
    m.autoSlot.store(kCutoff);
    const auto light = [&](Button b) { return int(LightsFor(probe.Panel()).buttons[int(b)].level); };
    const int octave = m.octave;
    probe.Press(Button::PageNext);
    CHECK(m.seqPage == 1 && m.octave == octave && light(Button::PagePrev) != Light::Off);
    probe.Press(Button::PagePrev);
    CHECK(m.seqPage == 0 && light(Button::OctaveUp) == Light::Off && light(Button::OctaveDown) != Light::Off, "CUTOFF is first");
    probe.Press(Button::OctaveUp);  // up in the list: RESO is before CUTOFF
    CHECK(m.autoSlot == kCutoff && m.octave == octave);
    probe.Press(Button::OctaveDown);
    CHECK(m.autoSlot == kReso && m.octave == octave && light(Button::OctaveUp) != Light::Off);
    probe.Press(Button::NextTrack);
    CHECK(m.track == 1 && overlay() == Overlay::Automation);
    probe.Press(Button::PrevTrack);
    CHECK(m.track == 0);

    // MUTE or SOLO held over the page: no step and no finger on the strip get stuck, and nothing changes unseen.
    for (const Button held : {Button::Mute, Button::Solo}) {
        m.autoSlot.store(kCutoff);
        // The step is held first, and the finger is down when the button comes.
        probe.Hit(3);
        probe.Wait(3, 300);
        strip(0.3f);
        probe.Press(held);
        const std::vector<int> under = locks();
        strip(0.8f);
        CHECK(locks() == under, "not under the other page");
        probe.Release(3);
        CHECK(!m.stepHeld && app.stepOwner_ < 0 && m.padsHeld == 0);
        strip(-1.0f);
        CHECK(!app.stripEditing_);
        probe.Press(held, false);
        // The button is down first: the pads are the tracks, and the strip is as usual.
        probe.Press(held);
        probe.Hit(3), probe.Release(3);
        strip(0.6f);
        CHECK(!app.stripEditing_ && locks() == under && app.stepOwner_ < 0);
        strip(-1.0f);
        probe.Press(held, false);
        // A step held, and let go after the button.
        probe.Hit(2);
        probe.Press(held);
        strip(0.6f);
        probe.Press(held, false);
        probe.Release(2);
        strip(-1.0f);
        CHECK(!m.stepHeld && app.stepOwner_ < 0 && m.padsHeld == 0 && !app.stripEditing_ && locks() == under);
        CHECK(overlay() == Overlay::Automation && m.holding == 0 && m.stripPos < 0.0f);
    }
    m.muted.store(0);
    m.solo.store(0);
    open();
    CHECK(overlay() == Overlay::None);
}

// Which scenes are stored. A press does something on an empty one too, so the test above cannot tell them apart.
static void TestSceneLights(const std::string& folder) {
    AppProbe probe({View::Seq, Overlay::Song, PadMode::Pad, 2}, folder);
    const auto pads = [&] {
        const PanelLights l = LightsFor(probe.Panel());
        std::string text;
        for (const Light& pad : l.pads)
            text += pad.level == Light::Off ? '.' : pad.color == Light::kRed ? 'R' : pad.color == Light::kWhite ? 'W'
                    : pad.level == Light::Bright ? 'S' : 'e';
        return text;
    };
    const auto check = [&](const char* expected) { CHECK(pads() == expected, "%s", pads().c_str()); };
    check("SWSSeeSeeeeeeeee");  // the pads after the scenes play notes
    probe.Press(Button::Erase);
    check("RRRR..R.........");
    probe.Hit(6);
    check("RRRR............");
    probe.Press(Button::Erase, false);
    probe.Press(Button::Duplicate);
    check("SWSSeeee........");
    probe.Hit(4);  // stores what plays, so it is the active scene
    check("SSSSWeee........");
}

// Mixing two patterns replaces a third, so it asks first. Anything else means no.
void monad::AppProbe::TestMix(const std::string& folder) {
    const Button key = Button::Action1;
    const auto stateOf = [](AppProbe& probe) { return int(probe.Panel().keys[0].state); };
    AppProbe probe({View::Seq, Overlay::Pattern, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    SeqTrackPattern (&bank)[kPatternSlots] = app.patternBank_[0];
    CHECK(TrackPatternHasSteps(app.pattern_.tracks[0]) && !TrackPatternHasSteps(bank[1]));
    CHECK(stateOf(probe) == ActionKey::Off, "there is nothing to mix with");
    const std::vector<int> before = probe.State();
    probe.Press(key);
    CHECK(probe.State() == before);

    bank[1].steps[0].active = true;
    for (SeqStep& step : bank[1].steps) step.note = 72;
    bank[2].steps[7].active = true;
    app.bank_.filledMask[0] = 7;
    app.bank_.dupTarget = 2;
    app.PublishPattern();
    CHECK(stateOf(probe) == ActionKey::Ready && !std::strcmp(probe.Panel().keys[0].name, "MIX 1+2 TO 3"));
    const auto mixed = [&] { return bank[2].steps[0].note == 72 || app.pattern_.tracks[0].steps[0].note == 72; };
    const InputEvent no[] = {{InputEvent::Type::PadHit, 12, 0.9f},
                             {InputEvent::Type::NavTurn, 0, 1.0f},
                             {InputEvent::Type::EncoderTurn, 7, 0.01f},
                             {InputEvent::Type::Button, uint8_t(Button::Follow), 1.0f}};
    for (const InputEvent& e : no) {
        probe.Press(key);
        CHECK(stateOf(probe) == ActionKey::Asks && !mixed());
        probe.Send(e.type, e.index, e.value);
        CHECK(stateOf(probe) == ActionKey::Ready && !mixed());
    }
    probe.Press(key);
    probe.Send(InputEvent::Type::NoteOn, 60, 0.8f);  // from a MIDI keyboard
    probe.Press(key);
    CHECK(mixed() && app.bank_.activePat[0] == 2 && stateOf(probe) != ActionKey::Asks);
    CHECK(app.pattern_.tracks[0].steps[0].active && !app.pattern_.tracks[0].steps[7].active, "the rhythm of pattern 1");

    // Into the pattern that plays: it can be undone, so there is no question.
    app.ApplyPatternSlot(0, 0);
    app.KeepHistory(nullptr);  // as after every input
    app.bank_.dupTarget = 0;
    const uint8_t note = app.pattern_.tracks[0].steps[0].note;
    probe.Press(key);
    CHECK(app.bank_.activePat[0] == 0 && app.pattern_.tracks[0].steps[0].note == 72);
    app.Undo(0);
    CHECK(app.pattern_.tracks[0].steps[0].note == note && note != 72);
}

// A step pad: a short hit adds or removes a step, and holding it is about the knobs.
void monad::AppProbe::TestStepPads(const std::string& folder) {
    AppProbe probe({View::Seq, Overlay::None, PadMode::Step, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    SeqTrackPattern& track = app.pattern_.tracks[0];
    for (SeqStep& step : track.steps) step = {};
    const auto overlay = [&] { return Overlay(m.overlay.load()); };
    const auto light = [&](int pad) { return LightsFor(probe.Panel()).pads[pad]; };

    probe.Hit(4);
    CHECK(track.steps[4].active && overlay() == Overlay::None, "heard at once, and the page does not flash");
    CHECK(light(4).color == Light::kWhite && light(4).level == Light::Bright);
    probe.Release(4);
    CHECK(track.steps[4].active && light(4).color == 0);
    probe.Hit(4);
    CHECK(track.steps[4].active, "it is not known yet what this is");
    probe.Wait(4, 200);
    probe.Release(4);
    CHECK(!track.steps[4].active && overlay() == Overlay::None);

    // A turned knob keeps it, however short that was. The first turn is already about the step.
    probe.Hit(4);
    probe.Release(4);
    probe.Hit(4);
    probe.Turn(1, -0.2f);
    CHECK(overlay() == Overlay::Step && track.steps[4].velocity < 108 && m.selectedStep[0] == 4);
    probe.Turn(5, 0.34f);
    CHECK(track.steps[4].ratchet == 2);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    probe.Press(Button::PageNext);
    CHECK(m.selectedStep[0] == 4, "the held step stays");
    probe.Release(4);
    CHECK(track.steps[4].active && overlay() == Overlay::None && !m.stepHeld);

    // So does looking at it.
    probe.Hit(4);
    probe.Wait(4, 300);
    CHECK(overlay() == Overlay::Step);
    probe.Release(4);
    CHECK(track.steps[4].active && overlay() == Overlay::None);
    probe.Hit(4);
    probe.Send(InputEvent::Type::EncoderTouch, 2, 1.0f);
    CHECK(overlay() == Overlay::Step, "a touch is enough");
    probe.Release(4);
    CHECK(track.steps[4].active);

    // Two pads. The page is about the last one that is still down.
    probe.Hit(4);
    probe.Wait(4, 300);
    probe.Hit(9);
    CHECK(m.selectedStep[0] == 9 && track.steps[9].active);
    probe.Release(9);
    CHECK(m.selectedStep[0] == 4 && overlay() == Overlay::Step && track.steps[9].active);
    probe.Release(4);
    CHECK(overlay() == Overlay::None);
    probe.Hit(4);
    probe.Hit(9);
    probe.Release(4);
    probe.Release(9);
    CHECK(!track.steps[4].active && !track.steps[9].active, "two fast hits that overlap");

    // On another page and back.
    m.overlay.store(uint8_t(Overlay::Browser));
    probe.Hit(4);
    probe.Wait(4, 300);
    CHECK(overlay() == Overlay::Step);
    probe.Release(4);
    CHECK(overlay() == Overlay::Browser);

    // In MIX / FX and SOUND the knobs of the page are locked, and the track keeps its own.
    probe.Press(Button::ViewMix);
    const float pan = m.pan[0];
    probe.Hit(4);
    probe.Turn(1, 0.25f);
    CHECK(overlay() == Overlay::None && FindLock(track.steps[4], kLockPan) && m.pan[0] == pan);
    CHECK(probe.Panel().encoders[1] > 0.7f, "the page shows what is turned");
    probe.Press(Button::ViewSound);
    probe.Turn(kCutoff, -0.2f);
    CHECK(LockCount(track.steps[4]) == 2 && track.steps[4].active);
    SetLock(track.steps[7], kLockPan, 0.1f);
    probe.Press(Button::ViewMix);
    probe.Press(Button::Erase);
    probe.Turn(1, 0.1f);
    probe.Press(Button::Erase, false);
    CHECK(!FindLock(track.steps[4], kLockPan) && FindLock(track.steps[7], kLockPan), "ERASE is about this step too");
    probe.Press(Button::ViewSeq);
    CHECK(overlay() == Overlay::Step);
    probe.Release(4);
    CHECK(overlay() == Overlay::None && track.steps[4].active);
    probe.Turn(1, 0.1f);
    CHECK(LockCount(track.steps[4]) == 1, "it is over");

    // Another track or pattern ends it, and a release that comes later must not remove anything.
    for (int round = 0; round < 2; ++round) {
        probe.Hit(4);
        probe.Turn(1, 0.01f);
        if (round == 0)
            probe.Press(Button(int(Button::Track1) + 1));
        else
            app.ApplyPatternSlot(0, 1);
        app.ServiceStepHold();
        CHECK(overlay() == Overlay::None && !m.stepHeld);
        if (round == 0)
            probe.Press(Button::Track1);
        else
            app.ApplyPatternSlot(0, 0);
        probe.Release(4);
        CHECK(track.steps[4].active);
    }
    // A mouse has no second hand: a click on a step on the screen only switches it.
    probe.Send(InputEvent::Type::StepToggle, 4, 1.0f);
    CHECK(!track.steps[4].active && app.stepOwner_ < 0);
}

// EVENTS keeps the page open, and the pads give the notes.
void monad::AppProbe::TestStepPage(const std::string& folder) {
    AppProbe probe({View::Seq, Overlay::None, PadMode::Step, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    SeqTrackPattern& track = app.pattern_.tracks[0];
    for (SeqStep& step : track.steps) step = {};
    const auto overlay = [&] { return Overlay(m.overlay.load()); };
    const auto key = [&](int i) { return int(probe.Panel().keys[i].state); };
    const auto press = [&](int i) { probe.Press(Button(int(Button::Action1) + i)); };

    // Pressed while a pad is held, it stays when the pad is let go.
    probe.Hit(2);
    probe.Press(Button::Events);
    CHECK(overlay() == Overlay::Step && key(3) == ActionKey::Off, "the pad has to be let go first");
    probe.Release(2);
    CHECK(overlay() == Overlay::Step && track.steps[2].active && key(3) == ActionKey::Ready);
    CHECK(probe.Panel().padMode == PadMode::Pad, "not the steps any more");

    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.selectedStep[0] == 3 && key(0) == ActionKey::Off && key(1) == ActionKey::Off && key(2) == ActionKey::Off);
    probe.Hit(7);
    CHECK(track.steps[3].active && track.steps[3].note == 36 + 7 && !track.steps[7].active);
    probe.Release(7);
    const PanelLights lights = LightsFor(probe.Panel());
    for (int pad = 0; pad < 16; ++pad) CHECK(lights.pads[pad].level == (pad == 7 ? Light::Bright : Light::Dim), "pad %d", pad);
    probe.Turn(0, 2.0f / 127.0f);
    probe.Turn(3, -0.25f);
    probe.Turn(4, 1.0f / 6.0f);
    CHECK(track.steps[3].note == 36 + 9 && track.steps[3].prob == 75 && track.steps[3].condB == 2);
    probe.Turn(2, 1.0f);
    CHECK(track.steps[3].gate == kMaxGate);
    m.padMode.store(uint8_t(PadMode::Chords));
    probe.Hit(0);
    CHECK(app.padHeldCount_[0] > 1 && track.steps[3].extra > 0, "a chord goes into the step");
    CHECK(LightsFor(probe.Panel()).pads[0].level == Light::Bright, "and its pad says so");
    probe.Release(0);
    TestStepNotes(probe);
    m.padMode.store(uint8_t(PadMode::Pad));
    m.selectedStep[0] = 3;

    // Copied to another step, with its locks. UNDO takes it back.
    SetLock(track.steps[3], kReso, 0.9f);
    app.PublishPattern();
    press(0);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.selectedStep[0] == 4 && !track.steps[4].active && key(1) == ActionKey::Ready);
    press(1);
    CHECK(track.steps[4].active && track.steps[4].prob == 75 && track.steps[4].gate == kMaxGate && FindLock(track.steps[4], kReso));
    press(2);
    CHECK(!StepUsed(track.steps[4]) && StepUsed(track.steps[3]) && key(2) == ActionKey::Off);
    app.Undo(0);
    CHECK(StepUsed(track.steps[4]));

    press(3);
    CHECK(overlay() == Overlay::None && !m.eventsMode);
    // It ends with the view, so no knob is locked by surprise.
    for (Button b : {Button::ViewSound, Button::ViewMix, Button::ViewSampler, Button::ViewSeq}) {
        m.view.store(int(View::Seq));
        probe.Press(Button::Events);
        CHECK(m.eventsMode && overlay() == Overlay::Step);
        probe.Press(b);
        CHECK(!m.eventsMode && overlay() == Overlay::None && m.view == int(b));
    }
    probe.Press(Button::ViewSound);
    float cutoff = m.params[0][kCutoff];
    probe.Turn(kCutoff, -0.1f);
    CHECK(m.params[0][kCutoff] < cutoff && !FindLock(track.steps[4], kCutoff));
    // Another view: hold STEP, then the pad of the step, and turn. All of it is as before afterwards.
    cutoff = m.params[0][kCutoff];
    const int padMode = m.padMode;
    CHECK(PadMode(padMode) != PadMode::Step);
    probe.Send(InputEvent::Type::Button, int(Button::StepMode), 1.0f);
    CHECK(m.view == int(View::Seq));
    probe.Hit(4);
    probe.Turn(kCutoff, -0.1f);
    CHECK(m.view == int(View::Sound) && FindLock(track.steps[4], kCutoff) && m.params[0][kCutoff] == cutoff);
    probe.Release(4);
    CHECK(m.view == int(View::Seq) && track.steps[4].active, "for the next step");
    probe.Hit(6);
    probe.Turn(kCutoff, -0.1f);
    CHECK(FindLock(track.steps[6], kCutoff));
    probe.Send(InputEvent::Type::Button, int(Button::StepMode), 0.0f);  // first
    probe.Release(6);
    CHECK(m.view == int(View::Sound) && overlay() == Overlay::None && !m.stepHeld && m.padMode == padMode);
    cutoff = m.params[0][kCutoff];
    probe.Turn(kCutoff, -0.1f);
    CHECK(m.params[0][kCutoff] < cutoff);
    probe.Press(Button::Events);
    probe.Press(Button::Events);
    CHECK(overlay() == Overlay::None && !m.eventsMode);
}

// Several notes in one step: the pads with EVENTS on, the knobs for all of them, and for the one that is picked.
void monad::AppProbe::TestStepNotes(AppProbe& probe) {
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto at = [&](int step) -> SeqStep& { return app.pattern_.tracks[0].steps[step]; };
    const SeqTrackPattern before = app.pattern_.tracks[0];
    const int view = m.view;
    const auto text = [&](int slot) {
        UiState s;
        app.ReadUi(s);
        return std::string(step::KnobOf(s, slot).text);
    };
    const auto level = [&](int pad) { return LightsFor(probe.Panel()).pads[pad].level; };
    const auto later = [&](int pad) { app.eventPads_[pad].since -= std::chrono::seconds(1); };
    m.padMode.store(uint8_t(PadMode::Pad));
    app.SelectStep(0, 8);
    at(8) = {};
    app.PublishPattern();
    CHECK(level(1) == Light::Dim && text(7) == "ON GRID");
    probe.Turn(7, 0.2f);
    CHECK(at(8).offset == 0, "there is no note to move");

    // A dark pad adds, up to four. The fifth is heard, and the screen says that the step is full.
    for (int pad : {5, 1, 9, 3}) {
        probe.Hit(pad);
        CHECK(!m.stepFull && level(pad) == Light::Bright, "pad %d", pad);
        probe.Release(pad);
        CHECK(level(pad) == Light::Bright, "it stays, pad %d", pad);
    }
    CHECK(at(8).active && NoteCount(at(8)) == 4 && level(7) == Light::Dim);
    probe.Hit(7);
    CHECK(m.stepFull && NoteCount(at(8)) == 4 && app.padHeldCount_[7] == 1);
    probe.Release(7);

    // A short hit on a lit one takes it out. A long one keeps it, and so does one whose note was changed.
    probe.Hit(9);
    probe.Release(9);
    CHECK(NoteCount(at(8)) == 3 && level(9) == Light::Dim);
    probe.Hit(5);
    later(5);
    probe.Release(5);
    CHECK(NoteCount(at(8)) == 3 && level(5) == Light::Bright && m.pickedNote == -1);

    // Held, its note is the one that the knobs change.
    probe.Hit(1);
    CHECK(m.pickedNote == 1 && NoteAt(at(8), 1).note == 36 + 1);
    probe.Turn(1, -20.0f / 127.0f);
    probe.Turn(7, 10.0f / 88.0f);
    CHECK(NoteAt(at(8), 1).velocity == 88 && at(8).velocity == 108 && at(8).more[1].velocity == 108);
    CHECK(NoteAt(at(8), 1).offset == 40 && at(8).offset == 0, "offset %d", NoteAt(at(8), 1).offset);
    CHECK(text(1) == "88" && text(7) == "16% late", "%s", text(7).c_str());
    probe.Turn(0, 2.0f / 127.0f);  // two up is the note of pad 4, which the step has already
    CHECK(NoteAt(at(8), 1).note == 36 + 4, "%d", NoteAt(at(8), 1).note);
    probe.Release(1);
    CHECK(NoteCount(at(8)) == 3 && m.pickedNote == -1);
    CHECK(text(1) == "108 mixed" && text(7) == "+16% mixed", "%s, %s", text(1).c_str(), text(7).c_str());

    // For all of them together. They stop when the first is at its limit, so that they stay as far apart.
    probe.Turn(1, 1.0f);
    CHECK(at(8).velocity == 127 && NoteAt(at(8), 1).velocity == 107);
    probe.Turn(7, 1.0f);
    CHECK(NoteAt(at(8), 1).offset == kMaxOffset && at(8).offset == kMaxOffset - 40);
    probe.Turn(7, -1.0f);
    CHECK(at(8).offset == -kMaxOffset && NoteAt(at(8), 1).offset == 40 - kMaxOffset, "%d", at(8).offset);

    // The last note that goes takes the step with it, and UNDO brings back what was there.
    for (int pad : {5, 4, 3}) {
        probe.Hit(pad);
        probe.Release(pad);
    }
    CHECK(!at(8).active);
    app.Undo(0);
    CHECK(at(8).active && NoteCount(at(8)) == 1);
    app.Undo(0);
    CHECK(NoteCount(at(8)) == 2);
    probe.Hit(3);
    app.SelectStep(0, 9);
    probe.Release(3);
    CHECK(NoteCount(at(8)) == 2, "another step was chosen in the meantime");

    // Without EVENTS: a held step pad, and the 4D encoder goes through the notes from low to high.
    probe.Press(Button::Events);
    m.padMode.store(uint8_t(PadMode::Step));
    m.view.store(int(View::Seq));
    m.seqPage = 0;
    SeqStep& chord = at(8);
    chord = {};
    chord.active = true;
    chord.note = 60;
    for (int note : {52, 64}) AddNote(chord, {uint8_t(note), 100, 8, 0});
    app.PublishPattern();
    probe.Hit(8);
    probe.Turn(3, 0.0f);  // a knob opens the page at once
    CHECK(m.stepHeld && m.pickedNote == -1);
    for (const int picked : {1, 0, 2, 2}) {
        probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
        CHECK(m.pickedNote == picked && m.selectedStep[0] == 8, "%d instead of %d", int(m.pickedNote), picked);
    }
    probe.Turn(0, 1.0f / 127.0f);
    CHECK(NoteAt(chord, 2).note == 65 && chord.note == 60);
    for (int i = 0; i < 3; ++i) probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    CHECK(m.pickedNote == -1);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    probe.Release(8);
    CHECK(m.pickedNote == -1 && chord.active);

    app.pattern_.tracks[0] = before;
    app.PublishPattern();
    m.view.store(view);
    probe.Press(Button::Events);
}

// Every word that is printed on a pad and has a function. Numbers count from 0, on the MK3 from 1.
void monad::AppProbe::TestShiftPads(const std::string& folder) {
    for (const PadMode mode : {PadMode::Pad, PadMode::Step}) {
        AppProbe probe({View::Sound, Overlay::None, mode, 0}, folder);
        App& app = *probe.app;
        SeqTrackPattern& track = app.pattern_.tracks[0];
        track = {};
        track.length = 12;
        const auto set = [&](int step, int note) {
            track.steps[step].active = true;
            track.steps[step].note = uint8_t(note);
        };
        set(0, 40);
        set(5, 52);
        set(11, 60);
        SetLock(track.steps[11], kCutoff, 0.3f);
        track.steps[5].gate = 40;
        app.PublishPattern();
        app.KeepHistory(nullptr);
        app.history_[0].Clear();
        app.PublishBank();
        const SeqTrackPattern start = track;
        const auto lit = [&](int pad) {
            probe.Press(Button::Shift);
            const int level = LightsFor(probe.Panel()).pads[pad].level;
            probe.Press(Button::Shift, false);
            CHECK((level == Light::Off) == (ShiftPadOf(pad).edit == PadEdit::None), "pad %d", pad);
            return level == Light::Bright;
        };
        // Does it, takes it back and does it again.
        const auto check = [&](int pad, auto expected) {
            CHECK(lit(pad), "pad %d", pad);
            probe.Shifted(pad);
            CHECK(expected() && !SamePattern(track, start), "pad %d", pad);
            const SeqTrackPattern after = track;
            CHECK(app.history_[0].UndoCount() == 1 && lit(0) && !lit(1), "pad %d", pad);
            probe.Shifted(0);
            CHECK(SamePattern(track, start) && !lit(0) && lit(1), "undo of pad %d", pad);
            probe.Shifted(1);
            CHECK(SamePattern(track, after) && lit(0) && !lit(1), "redo of pad %d", pad);
            probe.Shifted(0);
        };
        CHECK(!lit(0) && !lit(1) && !lit(11));
        check(6, [&] { return track.steps[11].note == 40 && track.steps[10].note == 60 && track.steps[4].gate == 40 &&
                              FindLock(track.steps[10], kCutoff) && !track.steps[0].active; });
        check(7, [&] { return track.steps[0].note == 60 && FindLock(track.steps[0], kCutoff) && track.steps[1].note == 40 &&
                              track.steps[6].gate == 40 && !track.steps[12].active; });
        check(8, [&] { return !track.steps[0].active && !track.steps[11].active && FindLock(track.steps[11], kCutoff); });
        check(9, [&] { return track.steps[11].active && LockCount(track.steps[11]) == 0; });
        check(12, [&] { return track.steps[0].note == 39 && track.steps[11].note == 59 && track.steps[1].note == start.steps[1].note; });
        check(13, [&] { return track.steps[0].note == 41 && track.steps[11].note == 61; });
        check(14, [&] { return track.steps[0].note == 28 && track.steps[11].note == 48; });
        check(15, [&] { return track.steps[0].note == 52 && track.steps[11].note == 72; });
        for (int pad = 2; pad < 6; ++pad) {
            CHECK(!lit(pad), "pads 3 and 4 have no recording, and 5 and 6 are not made: %d", pad);
            probe.Shifted(pad);
            CHECK(SamePattern(track, start) && app.padHeldCount_[pad] == 0);
        }

        // Copied to the pattern of another track.
        CHECK(lit(10));
        probe.Shifted(10);
        CHECK(!lit(11), "it is the same pattern");
        probe.Press(Button(int(Button::Track1) + 1));
        const SeqTrackPattern other = app.pattern_.tracks[1];
        CHECK(lit(11));
        probe.Shifted(11);
        CHECK(SamePattern(app.pattern_.tracks[1], start));
        probe.Shifted(0);
        CHECK(SamePattern(app.pattern_.tracks[1], other) && SamePattern(track, start));
        probe.Shifted(1);
        CHECK(SamePattern(app.pattern_.tracks[1], start));
        probe.Press(Button::Track1);

        // DOUBLE, on its button.
        const auto pressDouble = [&] {
            probe.Press(Button::Shift);
            const bool on = LightsFor(probe.Panel())[Button::Duplicate].level != Light::Off;
            probe.Press(Button::Duplicate);
            probe.Press(Button::Duplicate, false);
            probe.Press(Button::Shift, false);
            return on;
        };
        CHECK(pressDouble() && track.length == 24 && track.steps[23].note == 60 && !app.dupHeld_);
        const SeqTrackPattern doubled = track;
        probe.Shifted(0);
        CHECK(SamePattern(track, start));
        probe.Shifted(1);
        CHECK(SamePattern(track, doubled));
        CHECK(pressDouble() && track.length == 48 && !pressDouble() && track.length == 48, "no room for 96 steps");

        // One note at the end of the range stops them all, so that the intervals stay.
        track = start;
        set(2, 120);
        app.PublishPattern();
        CHECK(!lit(15) && lit(13));
        const SeqTrackPattern high = track;
        probe.Shifted(15);
        CHECK(SamePattern(track, high));
        // The knobs of a Euclidean pattern go on from where it was moved to.
        track = {};
        track.euclidK = 3;
        track.length = 8;
        ApplyEuclidean(track);
        app.PublishPattern();
        probe.Shifted(6);
        const SeqTrackPattern moved = track;
        ApplyEuclidean(track);
        CHECK(track.euclidRotate == 7 && SamePattern(track, moved));
    }

    // On the Step page COPY and PASTE are about the step.
    AppProbe probe({View::Seq, Overlay::Step, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    SeqTrackPattern& track = app.pattern_.tracks[0];
    probe.Shifted(10);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(!track.steps[1].active && !app.patternCopied_);
    probe.Shifted(11);
    CHECK(track.steps[1].active && track.steps[1].note == track.steps[0].note);
    // So are the others: step 2 moves on, and what it has goes back and forth with its neighbour.
    const int note = track.steps[1].note;
    const SeqTrackPattern was = track;
    probe.Shifted(7);
    CHECK(app.model_.selectedStep[0].load() == 2 && track.steps[2].active && track.steps[2].note == note);
    CHECK(track.steps[0].active == was.steps[0].active && track.steps[1].active == was.steps[2].active);
    probe.Shifted(6);
    CHECK(app.model_.selectedStep[0].load() == 1 && SamePattern(track, was));
    probe.Shifted(13);
    CHECK(track.steps[1].note == note + 1 && track.steps[0].note == was.steps[0].note);
    probe.Shifted(14);
    CHECK(track.steps[1].note == note - 11);
    SetLock(track.steps[1], kCutoff, 0.3f);
    SetLock(track.steps[0], kCutoff, 0.3f);
    app.PublishPattern();
    probe.Shifted(9);
    CHECK(LockCount(track.steps[1]) == 0 && LockCount(track.steps[0]) == 1);
    probe.Shifted(8);
    CHECK(!track.steps[1].active && track.steps[0].active);
    // Where the music is not on the screens, nothing can be changed unseen. On the page of the scenes it is one of them.
    const SeqTrackPattern kept = track;
    for (const Overlay page : {Overlay::File, Overlay::Settings, Overlay::Browser, Overlay::Sampling}) {
        app.model_.overlay.store(uint8_t(page));
        for (int pad = 0; pad < 16; ++pad) {
            probe.Press(Button::Shift);
            CHECK(LightsFor(probe.Panel()).pads[pad].level == Light::Off, "page %d, pad %d", int(page), pad);
            probe.Press(Button::Shift, false);
            probe.Shifted(pad);
        }
        CHECK(SamePattern(track, kept));
    }
    app.model_.overlay.store(uint8_t(Overlay::Song));
    for (int pad = 0; pad < 16; ++pad)
        if (pad != 8 && pad != 10) probe.Shifted(pad);
    CHECK(SamePattern(track, kept));
    app.StoreScene(0);
    app.bank_.editScene = 0;
    probe.Shifted(10);
    CHECK(SceneUsed(app.scenes_[1]) && app.bank_.editScene == 1, "a copy right after it, as with the key COPY");
    probe.Shifted(8);
    CHECK(SceneUsed(app.scenes_[1]), "it asks");
    probe.Shifted(8);
    CHECK(!SceneUsed(app.scenes_[1]) && SamePattern(track, kept));

    // The notes of a recording one by one, and then all of it at once.
    {
        AppProbe recorder({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
        App& a = *recorder.app;
        SeqTrackPattern& to = a.pattern_.tracks[0];
        to = {};
        a.PublishPattern();
        a.KeepHistory(nullptr);
        a.history_[0].Clear();
        a.model_.rec = true;
        a.pattern_.playing = true;
        const SeqTrackPattern empty = to;
        const InputEvent hit{InputEvent::Type::PadHit, 0, 0.9f}, release{InputEvent::Type::PadHit, 0, 0.0f};
        SeqTrackPattern after[3];
        for (int i = 0; i < 3; ++i) {
            to.steps[i * 4].active = true;
            a.PublishPattern();
            a.KeepHistory(&hit);
            to.steps[i * 4].gate = 24;
            a.PublishPattern();
            a.KeepHistory(&release);
            after[i] = to;
        }
        CHECK(a.history_[0].UndoCount() == 1 && a.bank_.noteUndoCount == 3);
        recorder.Shifted(2);
        CHECK(SamePattern(to, after[1]) && a.bank_.noteRedoCount == 1);
        recorder.Shifted(2);
        recorder.Shifted(3);
        CHECK(SamePattern(to, after[1]));
        recorder.Shifted(0);
        CHECK(SamePattern(to, empty) && a.bank_.noteUndoCount == 0 && a.bank_.noteRedoCount == 0);
        recorder.Shifted(1);
        CHECK(SamePattern(to, after[1]));
        // Something else has changed the pattern since: going back would lose that.
        to.steps[9].active = true;
        a.PublishPattern();
        a.KeepHistory(&hit);
        CHECK(a.bank_.noteUndoCount == 1);
        recorder.Send(InputEvent::Type::StepToggle, 2, 1.0f);
        CHECK(a.bank_.noteUndoCount == 0);
    }

    app.model_.overlay.store(uint8_t(Overlay::Step));
    track.steps[3].active = true;
    app.PublishPattern();
    app.KeepHistory(nullptr);
    const int changes = app.history_[0].UndoCount();
    // ERASE and DUPLICATE decide what a pad does if they are held too. PERFORM as well.
    probe.Press(Button::Shift);
    probe.Press(Button::Erase);
    probe.Hit(3);
    CHECK(!track.steps[3].active && app.history_[0].UndoCount() == changes + 1, "it erased one step");
    const bool replaces = app.model_.recReplaces;
    probe.Press(Button::Erase, false);
    CHECK(app.model_.recReplaces == replaces, "and that was all");
    probe.Press(Button::Erase);
    CHECK(app.model_.recReplaces == replaces, "it may still be for a pad");
    probe.Press(Button::Erase, false);
    CHECK(app.model_.recReplaces != replaces, "ADD or REPLACE");
}

// What counts as one change.
void monad::AppProbe::TestHistory(const std::string& folder) {
    AppProbe probe({View::Seq, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    SeqTrackPattern& track = app.pattern_.tracks[0];
    const PatternHistory& history = app.history_[0];
    const SeqTrackPattern start = track;
    for (int i = 0; i < 10; ++i) probe.Turn(1, -0.02f);
    for (int i = 0; i < 10; ++i) probe.Turn(4, 0.02f);
    CHECK(history.UndoCount() == 2, "%d changes for two knobs", history.UndoCount());
    probe.Send(InputEvent::Type::StepToggle, 1, 1.0f);
    probe.Send(InputEvent::Type::StepToggle, 2, 1.0f);
    probe.Press(Button::Variation);
    CHECK(history.UndoCount() == 5);
    probe.Press(Button::Shift);
    const SeqTrackPattern varied = track;
    probe.Press(Button::Variation);
    probe.Press(Button::Shift, false);
    CHECK(SamePattern(track, varied) && history.UndoCount() == 5, "Navigate does not exist yet");

    // The knob on the PATTERN page goes through all of it.
    probe.Press(Button::Pattern);
    probe.Turn(3, -0.2f);
    CHECK(history.UndoCount() == 4 && history.RedoCount() == 1 && track.steps[2].active);
    CHECK(!std::strcmp(probe.Panel().knobNames[3], "UNDO") && std::fabs(probe.Panel().encoders[3] - 0.8f) < 0.01f);
    probe.Turn(3, -1.0f);
    CHECK(SamePattern(track, start) && history.UndoCount() == 0);
    probe.Turn(3, 1.0f);
    CHECK(SamePattern(track, varied) && history.RedoCount() == 0);
    probe.Turn(3, -0.2f);
    probe.Turn(1, 1.0f / 63.0f);  // LENGTH
    CHECK(history.RedoCount() == 0, "a new change ends what could be done again");
    probe.Press(Button::Pattern);

    // Everything that is recorded in one go, but not a button in between.
    app.history_[0].Clear();
    m.rec = true;
    app.pattern_.playing = true;
    const SeqTrackPattern silent = track;
    for (int pad = 0; pad < 3; ++pad) {
        probe.Hit(pad);
        probe.Release(pad);
    }
    CHECK(history.UndoCount() == 1 && !SamePattern(track, silent));
    probe.Shifted(0);
    CHECK(SamePattern(track, silent));
    probe.Hit(1);
    probe.Press(Button::Rec);
    probe.Press(Button::Rec);
    probe.Hit(2);
    CHECK(history.UndoCount() == 2, "two recordings");
    probe.Press(Button::Rec);
    m.automation = true;
    probe.Press(Button::ViewMix);
    for (int i = 0; i < 5; ++i) probe.Turn(1, 0.05f);
    for (int i = 0; i < 5; ++i) probe.Turn(0, 0.05f);
    CHECK(history.UndoCount() == 3, "AUTO, %d", history.UndoCount());
    m.automation = false;
    app.pattern_.playing = false;

    // Not more than it can keep. The oldest ones go.
    for (int i = 0; i < 40; ++i) probe.Send(InputEvent::Type::StepToggle, i % 16, 1.0f);
    CHECK(history.UndoCount() == int(PatternHistory::kDepth));
}

// The scenes as a song, one audio period at a time, so that every switch can be checked to the step.
void monad::AppProbe::TestSong(const std::string& folder) {
    for (int from = 0; from < kNumScenes; ++from)
        for (int to = 0; to < kNumScenes; ++to) {
            SceneSlot scenes[kNumScenes];
            for (int i = 0; i < kNumScenes; ++i) scenes[i].bars = uint8_t(i + 1);
            std::vector<int> expected = {1, 2, 3, 4, 5, 6, 7, 8};
            expected.erase(expected.begin() + from);
            expected.insert(expected.begin() + to, from + 1);
            MoveScene(scenes, from, to);
            for (int i = 0; i < kNumScenes; ++i)
                CHECK(scenes[i].bars == expected[size_t(i)] && scenes[MovedScene(i, from, to)].bars == i + 1, "%d to %d", from, to);
        }

    // Told apart by their mutes: scenes 1 to 3 are the song, 5 is stored but not in it, and the others are empty.
    const auto setUp = [](AppProbe& probe) {
        App& app = *probe.app;
        for (SceneSlot& scene : app.scenes_) scene = EmptyScene();
        for (const int i : {0, 1, 2, 4}) app.scenes_[i] = {uint8_t(1 << i), {}, uint8_t(i == 1 ? 2 : 1), i != 4};
        app.pattern_.bpm = kSeqMaxBpm;
        app.model_.muted = 1;
        app.ScenesChanged();
        app.PublishPattern();
    };
    const auto audio = [](AppProbe& probe) {
        float out[kAudioFrames * 2];
        App::AudioCallback(probe.app.get(), out, kAudioFrames);
    };
    // Until the step. At each change of scene: the step, and the mutes that tell which one it is.
    const auto playTo = [&](AppProbe& probe, uint32_t step) {
        std::vector<std::pair<int, int>> changes;
        App& app = *probe.app;
        while (app.core_.SeqStep() < step) {
            const int muted = app.model_.muted;
            audio(probe);
            app.ServicePatternQueue();
            if (app.model_.muted == muted) continue;
            changes.push_back({int(app.core_.SeqStep()), app.model_.muted});
            CHECK(app.scenes_[app.bank_.activeScene].mutedMask == app.model_.muted);
            CHECK(app.bank_.sceneStartStep == app.core_.SeqStep(), "for the playhead on the screen");
        }
        return changes;
    };
    using Changes = std::vector<std::pair<int, int>>;
    const auto key = [](AppProbe& probe, int i) { return int(probe.Panel().keys[i].state); };
    const AppProbe::Setup setup{View::Sound, Overlay::Song, PadMode::Pad, 0};
    constexpr Button kStore = Button::Action1, kCopy = Button(int(kStore) + 1), kClear = Button(int(kStore) + 2),
                     kSong = Button::Action4;

    for (const QuantizeMode quantize : {QuantizeMode::Bar, QuantizeMode::Half, QuantizeMode::Quarter, QuantizeMode::Off}) {
        AppProbe probe(setup, folder);
        setUp(probe);
        probe.app->bank_.quantize = quantize;
        CHECK(key(probe, 3) == ActionKey::Ready);
        probe.Press(kSong);
        CHECK(key(probe, 3) == ActionKey::On);
        probe.Press(Button::Play);
        CHECK((playTo(probe, 100) == Changes{{16, 2}, {48, 4}, {64, 1}, {80, 2}}), "CHANGE AT %d", int(quantize));
    }
    {  // Moving a scene does not change what plays, and the song goes on after its new place.
        AppProbe probe(setup, folder);
        App& app = *probe.app;
        setUp(probe);
        probe.Press(kSong);
        probe.Press(Button::Play);
        CHECK((playTo(probe, 20) == Changes{{16, 2}}) && app.bank_.activeScene == 1 && app.bank_.editScene == 1);
        probe.Turn(kSceneMove, -1.0f);
        CHECK(app.bank_.activeScene == 0 && app.bank_.editScene == 0 && app.model_.muted == 2);
        CHECK((playTo(probe, 84) == Changes{{48, 1}, {64, 4}, {80, 2}}));  // 2, 1, 3
        // The audio thread has already begun the next scene when this one moves.
        playTo(probe, 108);
        while (app.core_.SeqStep() < 112) audio(probe);
        CHECK(app.model_.muted == 2);
        probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
        CHECK(app.bank_.activeScene == 1 && app.model_.muted == 1);
        playTo(probe, 124);
        while (app.core_.SeqStep() < 128) audio(probe);
        app.bank_.editScene = 2;  // scene 3, which begins now, goes to the front
        InputEvent turn{InputEvent::Type::EncoderTurn, uint8_t(kSceneMove), -1.0f};
        app.Handle(turn);
        app.ServicePatternQueue();
        CHECK(app.model_.muted == 4 && app.bank_.activeScene == 0, "%d", int(app.model_.muted));
    }
    {  // COPY
        AppProbe probe(setup, folder);
        App& app = *probe.app;
        setUp(probe);
        const auto order = [&] {
            std::string s;
            for (const SceneSlot& scene : app.scenes_) s += SceneUsed(scene) ? char('0' + scene.mutedMask) : '-';
            return s;
        };
        app.scenes_[4].mutedMask = 5;
        app.ScenesChanged();
        CHECK(order() == "124-5---");
        probe.Turn(kSceneSelect, 1.0f / 7.0f);
        probe.Press(kCopy);
        CHECK(order() == "12245---" && app.bank_.editScene == 2 && app.scenes_[2].bars == 2 && app.scenes_[2].inChain, "%s", order().c_str());
        for (int i = 0; i < 3; ++i) probe.Press(kCopy);
        CHECK(order() == "12222245" && app.bank_.editScene == 5, "%s", order().c_str());
        CHECK(key(probe, 1) == ActionKey::Off, "all are in use");
        probe.Press(kCopy);
        CHECK(order() == "12222245");
        app.bank_.activeScene = 7;
        app.scenes_[0] = EmptyScene();
        app.ScenesChanged();
        CHECK(key(probe, 1) == ActionKey::Ready);
        probe.Turn(kSceneSelect, 1.0f);
        probe.Press(kCopy);
        CHECK(order() == "22222455" && app.bank_.editScene == 7 && app.bank_.activeScene == 6, "%s", order().c_str());
        app.scenes_[3] = EmptyScene();
        app.bank_.activeScene = 3;
        app.ScenesChanged();
        CHECK(key(probe, 1) == ActionKey::Off, "the empty one plays");
        app.bank_.activeScene = 0;
        app.bank_.queuedScene = 3;
        CHECK(FreeSceneForCopy(app.bank_) < 0, "the empty one is about to play");
        app.bank_.queuedScene = -1;
        app.bank_.editScene = 3;
        app.ScenesChanged();
        CHECK(key(probe, 1) == ActionKey::Off && key(probe, 2) == ActionKey::Off && key(probe, 0) == ActionKey::Ready);
    }
    {  // STORE NOW and CLEAR ask first if the scene has something.
        AppProbe probe(setup, folder);
        App& app = *probe.app;
        setUp(probe);
        CHECK(key(probe, 0) == ActionKey::Off, "it is what plays");
        const uint32_t revision = app.scenesRevision_;
        probe.Press(kStore);
        CHECK(app.scenesRevision_ == revision && key(probe, 0) == ActionKey::Off);
        app.bank_.activePat[5] = 3;
        app.PublishBank();
        CHECK(key(probe, 0) == ActionKey::Ready, "another pattern");
        app.bank_.activePat[5] = 0;
        app.PublishBank();
        probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
        for (const Button b : {kStore, kClear}) {
            const int i = int(b) - int(Button::Action1);
            probe.Press(b);
            CHECK(key(probe, i) == ActionKey::Asks && app.scenes_[1].mutedMask == 2);
            probe.Turn(kSceneTrack, 0.2f);
            CHECK(key(probe, i) == ActionKey::Ready && app.scenes_[1].mutedMask == 2, "anything else means no");
            probe.Press(b);
            probe.Press(Button::NavPush);  // plays it
            CHECK(key(probe, i) != ActionKey::Asks && app.scenes_[1].mutedMask == 2 && app.bank_.activeScene == 1);
            probe.Hit(0);
            probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
        }
        probe.Press(kStore);
        probe.Press(kStore);
        CHECK(app.scenes_[1].mutedMask == 1 && app.scenes_[1].bars == 2 && key(probe, 0) == ActionKey::Off, "the bars stay");
        probe.Press(kClear);
        probe.Press(kClear);
        CHECK(!SceneUsed(app.scenes_[1]) && key(probe, 2) == ActionKey::Off && app.bank_.editScene == 1);
        probe.Press(kStore);
        CHECK(app.scenes_[1].mutedMask == 1 && app.scenes_[1].inChain, "nothing was there, so no question");
    }
    {  // The song moves on, and the chosen scene with it. A question about the old one is over.
        AppProbe probe(setup, folder);
        App& app = *probe.app;
        setUp(probe);
        probe.Press(kSong);
        probe.Press(Button::Play);
        playTo(probe, 10);
        probe.Press(kClear);
        CHECK(key(probe, 2) == ActionKey::Asks);
        playTo(probe, 20);
        CHECK(app.bank_.editScene == 1 && key(probe, 2) == ActionKey::Ready);
        probe.Press(kClear);
        CHECK(SceneUsed(app.scenes_[0]) && SceneUsed(app.scenes_[1]));
        // SELECT opens and closes the page, and never touches the song.
        probe.Press(Button::Select);
        CHECK(app.bank_.songChain && Overlay(app.model_.overlay.load()) == Overlay::None);
        probe.Press(Button::ViewMix);
        probe.Press(Button::Select);
        CHECK(app.bank_.songChain && Overlay(app.model_.overlay.load()) == Overlay::Song);
        probe.Press(Button(int(Button::Action1) + 3));  // SONG
        CHECK(!app.bank_.songChain);
        probe.Press(Button::Pattern);
        CHECK(Overlay(app.model_.overlay.load()) == Overlay::Pattern);
        probe.Press(Button::Scene);
        probe.Press(Button::Scene);
        CHECK(Overlay(app.model_.overlay.load()) == Overlay::None);
    }
}

// Projects with the four keys alone.
// LOCK, change anything that is a knob, LOCK: all of it is back.
void monad::AppProbe::TestLock(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto values = [&] {
        std::vector<float> v;
        for (int t = 0; t < kNumTracks; ++t) {
            for (int slot = 0; slot < kNumLockSlots; ++slot) v.push_back(app.Knob(t, slot));
            v.push_back(m.pump[t]);
        }
        for (const auto& fx : m.fx) v.push_back(fx);
        for (const Macro& macro : app.macros_.macros) {
            v.push_back(macro.value);
            for (int i = 0; i < macro.count; ++i) v.push_back(macro.targets[i].rest);
        }
        return v;
    };
    const auto same = [](const std::vector<float>& a, const std::vector<float>& b) {
        bool equal = a.size() == b.size();
        for (size_t i = 0; equal && i < a.size(); ++i) equal = std::fabs(a[i] - b[i]) < 0.0001f;
        return equal;
    };
    app.macros_.macros[0].count = 1;
    app.macros_.macros[0].targets[0] = {1, kCutoff, 0.3f, app.Knob(1, kCutoff)};
    app.PublishMacros();
    const std::vector<float> before = values();
    const auto turnAll = [&] {
        const auto turn = [&](int knob) { probe.Turn(knob, m.view == int(View::Mix) && knob >= 4 ? 0.13f : -0.13f); };
        for (int t = 0; t < 2; ++t) {
            probe.Press(Button(int(Button::Track1) + t));
            for (Button view : {Button::ViewSound, Button::ViewMix}) {
                probe.Press(view);
                for (int page = 0; page < (view == Button::ViewMix ? kNumFxPages : 1); ++page) {
                    for (int knob = 0; knob < kNumEncoders; ++knob) turn(knob);
                    if (view == Button::ViewMix) probe.Press(Button::NextTrack);
                }
            }
        }
        probe.Press(Button::Macro);
        probe.Turn(0, 0.5f);
        probe.Press(Button::Macro);
    };
    probe.Press(Button::Lock);
    CHECK(m.lockActive && same(values(), before));
    turnAll();
    const std::vector<float> turned = values();
    int changed = 0;
    for (size_t i = 0; i < before.size(); ++i) changed += std::fabs(turned[i] - before[i]) > 0.0001f;
    CHECK(changed > 30, "%d", changed);
    const auto shiftLock = [&] {
        probe.Press(Button::Shift);
        probe.Press(Button::Lock);
        probe.Press(Button::Shift, false);
    };
    const auto key = [&](int k) { probe.Press(Button(int(Button::Action1) + k)); };
    const auto page = [&] { return Overlay(int(m.overlay)); };
    probe.Press(Button::Lock);
    CHECK(m.lockActive && page() == Overlay::Snapshot && same(values(), turned), "the second press only looks");
    probe.Press(Button::Lock);
    CHECK(m.lockActive && page() == Overlay::None);
    shiftLock();
    CHECK(!m.lockActive && same(values(), before), "SHIFT + LOCK must bring every knob back");
    shiftLock();
    CHECK(!m.lockActive, "SHIFT + LOCK alone stores nothing");

    probe.Press(Button::Lock);
    turnAll();
    probe.Press(Button::Lock);
    key(0);  // RESTORE
    CHECK(!m.lockActive && page() == Overlay::None && same(values(), before), "RESTORE must bring every knob back");

    // Another engine keeps its own knobs and filter. The locked ones wait for the first engine.
    probe.Press(Button::Track1);
    probe.Press(Button::ViewSound);
    const float knob = app.Knob(0, 0);
    const EngineId engine = EngineId(int(m.engine[0]));
    probe.Press(Button::Lock);
    probe.Turn(0, knob > 0.5f ? -0.2f : 0.2f);
    probe.Turn(kCutoff, -0.2f);
    app.CycleEngine();
    const float other = app.Knob(0, 0), otherCutoff = app.Knob(0, kCutoff), cutoff = before[kCutoff];
    UiState seen = app.SnapshotNow();
    CHECK(snapshot::MovedOnTrack(seen, 0) == 0 && snapshot::Differs(seen), "no knob means the same");
    shiftLock();
    CHECK(app.Knob(0, 0) == other && app.Knob(0, kCutoff) == otherCutoff);
    CHECK(app.engineKnobs_[0][int(engine)][0] == knob);
    CHECK(app.engineKnobs_[0][int(engine)][App::EngineKnobIndex(kCutoff)] == cutoff);

    // MORE KNOBS shows the second knobs of DAISY VA, and ENGINE keeps them like the first ones.
    probe.Press(Button::Track1);
    while (int(m.engine[0]) != int(EngineId::DaisyVa)) app.CycleEngine();
    probe.Press(Button::ViewSound);
    probe.Press(Button::ViewSound);
    CHECK(m.soundPage == 0, "going home changes nothing");
    key(2);
    CHECK(m.soundPage == 1);
    probe.Press(Button::ViewSound);
    CHECK(m.soundPage == 1);
    probe.Turn(0, 0.5f);
    probe.Turn(2, 0.25f);
    CHECK(app.Knob(0, kEnvAmt) > 0.4f && app.Knob(0, kGlide) > 0.2f);
    app.CycleEngine();
    CHECK(app.Knob(0, kEnvAmt) == 0.0f && app.Knob(0, kGlide) == 0.0f);
    while (int(m.engine[0]) != int(EngineId::DaisyVa)) app.CycleEngine();
    CHECK(app.Knob(0, kEnvAmt) > 0.4f && app.Knob(0, kGlide) > 0.2f);
    key(2);
    CHECK(m.soundPage == 0);

    // What the page counts, and what its keys do.
    const auto moved = [&](int track) { return snapshot::MovedOnTrack(app.SnapshotNow(), track); };
    const auto shared = [&] { return snapshot::MovedShared(app.SnapshotNow()); };
    probe.Press(Button::Lock);
    probe.Turn(kCutoff, -0.2f);
    CHECK(moved(0) == 1);
    probe.Turn(kCutoff, 0.2f);
    CHECK(moved(0) == 0 && !snapshot::Differs(app.SnapshotNow()), "turned back is the same");
    const float level = app.Knob(1, kLockLevel), reso = app.Knob(0, kReso), size = m.fx[kFxSize];
    probe.Turn(kReso, 0.2f);
    app.SetKnob(1, kLockLevel, 0.3f);
    m.fx[kFxSize].store(0.9f);
    CHECK(moved(0) == 1 && moved(1) == 1 && shared() == 1 && snapshot::Moved(app.SnapshotNow()) == 3);
    probe.Press(Button::Lock);
    probe.Turn(0, 1.0f / 7.0f);  // TRACK
    CHECK(m.track == 1);
    key(1);  // TRACK ONLY
    CHECK(app.Knob(1, kLockLevel) == level && app.Knob(0, kReso) != reso && m.fx[kFxSize] != size);
    CHECK(m.lockActive && page() == Overlay::Snapshot && moved(1) == 0 && moved(0) == 1);
    key(2);  // NEW
    CHECK(m.lockActive && page() == Overlay::Snapshot && snapshot::Moved(app.SnapshotNow()) == 0);
    const float kept = app.Knob(0, kReso);
    app.SetKnob(0, kReso, 0.05f);
    key(0);
    CHECK(app.Knob(0, kReso) == kept && m.fx[kFxSize] != size, "NEW is what RESTORE goes back to");

    // A list that is longer than the screen.
    probe.Press(Button::Track1);
    probe.Press(Button::Lock);
    for (int slot : {int(kCutoff), int(kReso), int(kDecay), int(kFxSend)}) app.SetKnob(0, slot, 0.07f);
    m.fx[kFxSize].store(0.1f);
    probe.Press(Button::Lock);
    const auto first = [&] { return snapshot::FirstRow(app.SnapshotNow()); };
    CHECK(first() == 0);
    probe.Turn(4, 1.0f);
    CHECK(first() == 5 - snapshot::kRows, "%d", first());
    probe.Press(Button::OctaveUp);
    CHECK(first() == 4 - snapshot::kRows);
    probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    CHECK(first() == 0);
    key(3);  // KEEP
    CHECK(!m.lockActive && page() == Overlay::None && app.Knob(0, kCutoff) == 0.07f && m.fx[kFxSize] == 0.1f);

    // Mutes are no knobs: LOCK neither keeps nor restores them.
    probe.Press(Button::Lock);
    probe.Press(Button::Mute);
    probe.Press(Button::Mute, false);
    const int muted = m.muted;
    CHECK(muted != 0 && snapshot::Moved(app.SnapshotNow()) == 0 && !snapshot::Differs(app.SnapshotNow()));
    app.SetKnob(0, kReso, 0.9f);
    shiftLock();
    CHECK(!m.lockActive && m.muted == muted);

    // While MUTE or SOLO is held, the knobs of the page do nothing.
    probe.Press(Button::Lock);
    for (int slot : {int(kCutoff), int(kReso), int(kDecay), int(kFxSend)}) app.SetKnob(0, slot, 0.93f);
    probe.Press(Button::Lock);
    for (const Button held : {Button::Mute, Button::Solo}) {
        probe.Press(held);
        probe.Turn(0, 1.0f);
        probe.Turn(4, 1.0f);
        probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
        CHECK(m.track == 0 && first() == 0 && app.Knob(0, kCutoff) == 0.93f && page() == Overlay::Snapshot);
        probe.Press(held, false);
    }
    CHECK(m.lockActive);
    probe.Turn(4, 1.0f);
    CHECK(first() > 0, "and work again after it");
    shiftLock();

    // Another project drops the snapshot, and the page with it.
    probe.Press(Button::Lock);
    probe.Press(Button::Lock);
    app.ApplyProject(*std::make_unique<ProjectData>());
    CHECK(!m.lockActive && page() == Overlay::None);
}

// < and >: octave, or the pages of steps where they are seen. The 4D encoder pushed to a side: moves in lists.
void monad::AppProbe::TestArrows(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const int octave = m.octave;
    probe.Press(Button::PageNext);
    CHECK(m.octave == octave + 1);
    probe.Press(Button::PagePrev);
    CHECK(m.octave == octave);
    app.pattern_.tracks[0].length = 64;
    app.PublishPattern();
    probe.Press(Button::PageNext);
    CHECK(m.octave == octave + 1 && m.seqPage == 0, "no steps to be seen");
    probe.Press(Button::ViewSeq);
    probe.Press(Button::PageNext);
    CHECK(m.octave == octave + 1 && m.seqPage == 1);
    probe.Press(Button::Shift);
    probe.Press(Button::PagePrev);
    probe.Press(Button::Shift, false);
    CHECK(m.octave == octave && m.seqPage == 1);

    probe.Press(Button::OctaveDown);
    CHECK(m.octave == octave && m.track == 1, "the rows of SEQ");
    probe.Press(Button::OctaveUp);
    probe.Press(Button::ViewSound);
    probe.Press(Button::OctaveUp);
    probe.Press(Button::NextTrack);
    CHECK(m.octave == octave + 1 && m.track == 1, "without a list");
    probe.Press(Button::ViewSeq);
    m.overlay.store(uint8_t(Overlay::Browser));
    BrowserState& browser = app.sampler_.browser;
    app.SetSoundTab(BrowserState::Keys);
    const int tab = browser.tab;
    probe.Press(Button::PrevTrack);
    CHECK(browser.tab == tab - 1 && m.track == 1);
    probe.Press(Button::NextTrack);
    CHECK(browser.tab == tab && m.track == 1);
    probe.Press(Button::PrevTrack);
    CHECK(browser.tab == tab - 1 && m.track == 1);
    probe.Press(Button::NextTrack);
    // Up is towards the start of the list, which is the other way round than the octave.
    probe.Press(Button::OctaveUp);
    probe.Press(Button::OctaveDown);
    CHECK(m.octave == octave + 1);
    m.overlay.store(uint8_t(Overlay::File));
    for (Button b : {Button::OctaveUp, Button::OctaveDown, Button::PrevTrack, Button::NextTrack}) probe.Press(b);
    CHECK(m.octave == octave + 1 && m.track == 1);
}

// A tap on the knob that chooses the project is the same as OPEN.
void monad::AppProbe::TestKnobTap(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::File, PadMode::Pad, 1}, folder);
    App& app = *probe.app;
    app.savedProject_ = "something else";  // so that opening asks first
    const auto asks = [&] { return Action(int(app.model_.asked)) == Action::OpenProject; };
    const auto tap = [&](int knob, float turn, int ms = 0, float touch = 1.0f) {
        probe.Send(InputEvent::Type::EncoderTouch, knob, touch);
        if (turn != 0.0f) probe.Turn(knob, turn);
        app.tap_.since -= std::chrono::milliseconds(ms);
        probe.Send(InputEvent::Type::EncoderTouch, knob, 0.0f);
    };
    tap(0, 0.0f, 1000);
    CHECK(!asks() && !app.projectBusy_, "a finger that rests");
    tap(0, 0.05f);
    CHECK(!asks() && !app.projectBusy_, "turned");
    tap(1, 0.0f);
    CHECK(!asks() && !app.projectBusy_, "another knob");
    tap(0, 0.0f, 0, kHoverTouch);
    CHECK(!asks() && !app.projectBusy_, "a mouse that passes over it");
    probe.Send(InputEvent::Type::Button, int(Button::Mute), 1.0f);
    tap(0, 0.0f);
    CHECK(!asks() && !app.projectBusy_, "the knobs do nothing while MUTE is held");
    probe.Send(InputEvent::Type::Button, int(Button::Mute), 0.0f);
    tap(0, 0.0f);
    CHECK(asks() && !app.projectBusy_, "unsaved changes");
    tap(0, 0.0025f);
    CHECK(!asks() && app.projectBusy_, "the second tap opens it");

    AppProbe sound({View::Sound, Overlay::None, PadMode::Pad, 1}, folder);
    sound.app->savedProject_ = "something else";
    sound.Send(InputEvent::Type::EncoderTouch, 0, 1.0f);
    sound.Send(InputEvent::Type::EncoderTouch, 0, 0.0f);
    CHECK(sound.app->model_.asked == int(Action::None) && !sound.app->projectBusy_);
}

static void TestActionKeys() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_keys_app_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "projects");
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder((folder / "samples").u8string());
    app->SetProjectFolder((folder / "projects").u8string());
    app->SetBundleFolder((folder / "bundles").u8string());
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        // The disks of the CI for Windows sometimes take many seconds.
        CHECK(InTime(done, 30000), "timed out: %s. Page %d, keys %d %d %d %d", what, int(mk3.overlay), int(mk3.key[0]), int(mk3.key[1]),
              int(mk3.key[2]), int(mk3.key[3]));
    };
    const auto key = [&](int i) { mk3.Press(Button(int(Button::Action1) + i)); };
    const auto shifted = [&](int i) {
        mk3.Press(Button::Shift);
        key(i);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    };
    const auto keyIs = [&](int i, int state) { return [&mk3, i, state] { return mk3.key[i] == state; }; };
    const auto count = [&](const char* name) {
        std::error_code error;
        int n = 0;
        for (const auto& entry : fs::directory_iterator(folder / name, error)) n += entry.path().filename().string()[0] != '.';
        return n;
    };

    mk3.Press(Button::File);
    waitFor("the page", [&] { return mk3.overlay == int(Overlay::File) && mk3.key[3] == ActionKey::Off; });
    CHECK(mk3.key[1] == ActionKey::Ready && mk3.key[0] == ActionKey::Off && mk3.key[2] == ActionKey::Ready, "there is nothing to open");
    shifted(0);  // EXPORT
    key(3);      // and back
    key(1);
    waitFor("the first project", [&] { return count("projects") == 1 && mk3.key[0] == ActionKey::Ready; });
    CHECK(count("bundles") == 0, "it was not saved before");
    const auto written = [&] { return fs::last_write_time(folder / "projects" / "PROJECT_001.monad"); };
    // Another project, because the same one is not written again. The keys do nothing while it is saved.
    mk3.Tap(Button::Mute);
    const auto first = written();
    key(1);
    waitFor("saved again", [&] { return written() != first; });
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    waitFor("SAVE", keyIs(1, ActionKey::Ready));  // a slow disk is still busy after the file has its name
    shifted(1);
    waitFor("the second project", [&] { return count("projects") == 2 && mk3.key[1] == ActionKey::Ready; });
    waitFor("the bundle", [&] {
        if (count("bundles") == 1) return mk3.key[1] == ActionKey::Ready;
        shifted(0);  // EXPORT, and on its page BUNDLE. Again, because the file of the project is there a moment before
        key(0);      // the keys work again
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return false;
    });

    // The changed engine is not saved. One press only asks, and turning a knob means no.
    PressEngine(mk3);  // from the FILE page
    waitFor("another engine", [&] { return mk3.engine != int(EngineId::DaisyVa); });
    for (int round = 0; round < 2; ++round) {
        key(0);
        waitFor("the question", keyIs(0, ActionKey::Asks));
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        CHECK(mk3.key[0] == ActionKey::Asks && mk3.engine != int(EngineId::DaisyVa));
        if (round == 0) {
            mk3.Push(InputEvent::Type::EncoderTurn, 5, 0.01f);
            waitFor("no question", keyIs(0, ActionKey::Ready));
        }
    }
    key(0);
    waitFor("the opened project", [&] { return mk3.engine == int(EngineId::DaisyVa); });
    app->Stop();
    app.reset();
    RemoveAll(folder);
}

// What the VERSIONS page says about one change at a time.
static void TestChanges() {
    const auto now = std::make_unique<ProjectData>();
    now->tracks[2].patterns[0].steps[0].active = true;
    now->tracks[2].patterns[1].steps[0].active = true;
    now->tracks[3].engine = EngineId::Sampler;
    std::strcpy(now->tracks[3].file, "drums/amen.wav");
    now->tracks[3].check = {1000, 77, true};
    const auto check = [&](int track, const char* text, const char* song, auto change) {
        const auto then = std::make_unique<ProjectData>(*now);
        change(*then);
        VersionState v;
        DescribeChanges(*then, *now, v);
        for (int t = 0; t < kNumTracks; ++t)
            CHECK(std::string(v.tracks[t]) == (t == track ? text : ""), "track %d: %s, not %s", t + 1, v.tracks[t], text);
        CHECK(std::string(v.song) == song, "%s, not %s", v.song, song);
    };
    using P = ProjectData;
    check(0, "", "", [](P&) {});
    check(0, "1 knob", "", [](P& p) { p.tracks[0].pan = 0.1f; });
    check(0, "3 knobs", "", [](P& p) { p.tracks[0].level = p.tracks[0].params[0] = p.tracks[0].params[7] = 0.1f; });
    check(0, "other pattern", "", [](P& p) { p.tracks[0].patterns[3].steps[63].active = true; });
    check(2, "other pattern", "", [](P& p) { p.tracks[2].patterns[1].length = 12; });
    check(2, "no notes", "", [](P& p) { p.tracks[2].patterns[0] = p.tracks[2].patterns[1] = {}; });
    check(2, "plays another pattern", "", [](P& p) { p.tracks[2].activePattern = 1; });
    check(1, "1 knob, another sound: PLAITS", "", [](P& p) {
        p.tracks[1].engine = EngineId::Plaits;
        p.tracks[1].params[0] = 0.3f;  // means something else there
        p.tracks[1].params[kCutoff] = 0.3f;
    });
    check(3, "another sample: think.wav", "", [](P& p) {
        std::strcpy(p.tracks[3].file, "drums/think.wav");
        p.tracks[3].check.crc = 78;
    });
    check(3, "", "", [](P& p) { std::strcpy(p.tracks[3].file, "old place/amen.wav"); });  // the same file
    check(3, "", "", [](P& p) { p.tracks[3].check = {}; });  // from before there were checksums
    check(4, "another sound: BRASS   1", "", [](P& p) {
        p.tracks[4].engine = EngineId::MsfaDx7;
        p.tracks[4].hasPatch = true;
        std::memcpy(p.tracks[4].patch.bytes + 118, "BRASS   1 ", 10);
    });
    check(5, "trim", "", [](P& p) { p.tracks[5].trim = -3.0f; });
    check(0, "", "tempo, swing", [](P& p) { p.bpm = 90.0f, p.swing = 0.2f; });
    check(0, "", "scenes", [](P& p) { p.scenes[4].bars = 9; });
    check(0, "", "scenes", [](P& p) { p.songChain = true; });
    check(0, "", "", [](P& p) { p.activeScene = 3; });  // only where the song stands
    check(0, "", "mutes, effects", [](P& p) { p.muted = 1, p.fx[2] = 0.9f; });
    check(0, "", "key, macros, note repeat", [](P& p) {
        p.brain.root = 5, p.repeatGate = 0.2f;
        AddTarget(p.macros[1], {0, 1, 0.5f, 0.3f});
    });
}

// Restarts with the last project, and goes back to an older save.
static void TestContinue() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_continue_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder);
    const auto textOf = [&](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    WriteLevelWav(folder / "given.wav", 12000, 4800);
    int number = 0;
    const auto session = [&](auto use, bool continues = true, bool wav = false) {
        ++number;
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder(folder.u8string());
        app->SetProjectFolder(folder.u8string());
        app->SetBundleFolder((folder / "bundles").u8string());
        app->SetContinueLast(continues);
        std::string error;
        if (wav) CHECK(app->LoadFile(0, (folder / "given.wav").u8string(), false, error), "%s", error.c_str());
        std::atomic<bool> running{true};
        std::thread audio([&] {  // engines change only while it runs
            float out[kAudioFrames * 2];
            while (running) {
                App::AudioCallback(app.get(), out, kAudioFrames);
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        });
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "session %d, timed out: %s", number, what);
        };
        use(mk3, waitFor);
        app->Stop();
        running = false;
        audio.join();
    };
    const auto key = [](QueueMk3& mk3, int i) { mk3.Press(Button(int(Button::Action1) + i)); };
    const auto settle = [] { std::this_thread::sleep_for(std::chrono::milliseconds(200)); };
    const auto page = [](QueueMk3& mk3, auto& waitFor, Overlay overlay) {
        waitFor("the page", [&] { return mk3.overlay == int(overlay); });
    };
    const auto engineIs = [](QueueMk3& mk3, EngineId e) { return [&mk3, e] { return mk3.engine == int(e); }; };
    // The engine of track 1 tells the saves apart.
    const EngineId first = EngineId::DaisyVa;
    std::atomic<int> second{-1}, third{-1};

    session([&](QueueMk3& mk3, auto& waitFor) {
        settle();
        CHECK(mk3.overlay == int(Overlay::None) && mk3.engine == int(first) && mk3.steps != 0, "nothing to continue");
        mk3.Press(Button::File);
        page(mk3, waitFor, Overlay::File);
        CHECK(mk3.key[3] == ActionKey::Off, "no versions without a project");
        for (int save = 0; save < 3; ++save) {
            const std::string before = textOf(folder / "PROJECT_001.monad");
            waitFor("SAVE", [&] { return mk3.key[1] == ActionKey::Ready; });
            key(mk3, 1);
            waitFor("saved", [&] {
                const std::string text = textOf(folder / "PROJECT_001.monad");
                return !text.empty() && text != before;
            });
            waitFor("VERSIONS", [&] { return mk3.key[3] == ActionKey::Ready; });
            if (save == 2) break;
            const int engine = mk3.engine;
            PressEngine(mk3);  // from the FILE page
            waitFor("another engine", [&] { return mk3.engine != engine; });
            (save == 0 ? second : third) = mk3.engine.load();
        }
    });
    CHECK(second != third && second != int(first) && third != int(first));
    CHECK(textOf(folder / ".last") == "PROJECT_001.monad");
    const std::string saved = textOf(folder / "PROJECT_001.monad");
    const std::string oldest = textOf(folder / ".history" / "PROJECT_001.2.monad");
    CHECK(!oldest.empty());

    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the last project", engineIs(mk3, EngineId(third.load())));
        CHECK(mk3.overlay == int(Overlay::None), "that needs no page");
        mk3.Press(Button::File);
        page(mk3, waitFor, Overlay::File);
        key(mk3, 3);
        page(mk3, waitFor, Overlay::Versions);
        waitFor("the last save", [&] { return mk3.key[0] == ActionKey::Ready && mk3.knob[0] == 1.0f / 3.0f; });
        mk3.Push(InputEvent::Type::NavTurn, 0, -1.0f);
        waitFor("now", [&] { return mk3.key[0] == ActionKey::Off && mk3.knob[0] == 0.0f; });
        key(mk3, 3);
        page(mk3, waitFor, Overlay::File);
        CHECK(mk3.engine == third, "BACK opens nothing");

        // The oldest one. The change to the open project is not saved, so it asks.
        mk3.Tap(Button::Mute);
        waitFor("muted", [&] { return mk3.muted == 1; });
        key(mk3, 3);
        waitFor("the versions", [&] { return mk3.overlay == int(Overlay::Versions) && mk3.key[0] == ActionKey::Ready; });
        mk3.Push(InputEvent::Type::EncoderTurn, 0, 1.0f);
        waitFor("3 saves ago", [&] { return mk3.knob[0] == 1.0f; });
        key(mk3, 0);
        waitFor("the question", [&] { return mk3.key[0] == ActionKey::Asks; });
        std::this_thread::sleep_for(std::chrono::milliseconds(700));  // comparing again is no answer
        CHECK(mk3.key[0] == ActionKey::Asks && mk3.engine == third && mk3.muted == 1);
        key(mk3, 0);
        waitFor("the oldest version", [&] { return mk3.engine == int(first) && mk3.muted == 0; });
        page(mk3, waitFor, Overlay::None);
        CHECK(textOf(folder / "PROJECT_001.monad") == saved && !Exists(folder / "PROJECT_002.monad"));
        mk3.Press(Button::File);
        waitFor("SAVE", [&] { return mk3.overlay == int(Overlay::File) && mk3.key[1] == ActionKey::Ready; });
        key(mk3, 1);
        waitFor("a project of its own", [&] { return textOf(folder / ".last") == "PROJECT_002.monad"; });
        CHECK(textOf(folder / "PROJECT_002.monad") == oldest && textOf(folder / "PROJECT_001.monad") == saved);
    });

    // A damaged file: the page says so, and the older versions are still there.
    std::ofstream(folder / ".last", std::ios::binary) << "PROJECT_001.monad";
    std::ofstream(folder / "PROJECT_001.monad", std::ios::binary) << saved.substr(0, saved.size() / 2);
    session([&](QueueMk3& mk3, auto& waitFor) {
        page(mk3, waitFor, Overlay::File);
        waitFor("VERSIONS", [&] { return mk3.key[0] == ActionKey::Ready && mk3.key[3] == ActionKey::Ready; });
        CHECK(mk3.engine == int(first) && mk3.knob[0] == 0.0f, "it is the chosen one");
        key(mk3, 3);
        waitFor("the damaged save", [&] { return mk3.overlay == int(Overlay::Versions) && mk3.knob[0] == 1.0f / 3.0f; });
        CHECK(mk3.key[0] == ActionKey::Off);
        mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
        waitFor("a good one", [&] { return mk3.key[0] == ActionKey::Ready; });
        mk3.Press(Button::NavPush);
        waitFor("the version before", engineIs(mk3, EngineId(second.load())));
    });

    // NEW, first with something that is not saved.
    std::ofstream(folder / "PROJECT_001.monad", std::ios::binary) << saved;
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the last project", engineIs(mk3, EngineId(third.load())));
        mk3.Press(Button::ViewSeq);
        waitFor("its steps", [&] { return mk3.view == int(View::Seq) && mk3.steps != 0; });
        mk3.Tap(Button::Mute);
        mk3.Press(Button::File);
        page(mk3, waitFor, Overlay::File);
        key(mk3, 2);
        waitFor("the question", [&] { return mk3.key[2] == ActionKey::Asks; });
        CHECK(mk3.engine == third && mk3.steps != 0);
        key(mk3, 2);
        waitFor("an empty project", [&] { return mk3.engine == int(first) && mk3.steps == 0 && mk3.muted == 0; });
        page(mk3, waitFor, Overlay::None);
        mk3.Press(Button::File);
        page(mk3, waitFor, Overlay::File);
        key(mk3, 2);  // nothing to lose now, so it does not ask
        page(mk3, waitFor, Overlay::None);
        mk3.Press(Button::File);
        waitFor("SAVE", [&] { return mk3.overlay == int(Overlay::File) && mk3.key[1] == ActionKey::Ready; });
        key(mk3, 1);
        waitFor("saved", [&] { return textOf(folder / ".last") == "PROJECT_003.monad"; });
    });
    CHECK(textOf(folder / "PROJECT_001.monad") == saved);

    RemoveAll(folder / "PROJECT_003.monad");
    session([&](QueueMk3& mk3, auto& waitFor) {  // the file is gone
        page(mk3, waitFor, Overlay::File);
        CHECK(mk3.engine == int(first) && mk3.steps != 0);
    });
    std::ofstream(folder / ".last", std::ios::binary) << "PROJECT_001.monad";
    session([&](QueueMk3& mk3, auto&) {
        settle();
        CHECK(mk3.engine == int(first) && mk3.overlay == int(Overlay::None), "--new");
    }, false);
    session([&](QueueMk3& mk3, auto&) {
        settle();
        CHECK(mk3.engine == int(EngineId::Sampler) && mk3.overlay == int(Overlay::None), "--wav");
    }, true, true);
    RemoveAll(folder);
}

// Letters from the pads as on an old phone, and from the knobs. No pad plays a note or changes a step.
void monad::AppProbe::TestNamePage(const std::string& folder) {
    AppProbe probe({View::Sound, Overlay::Name, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    const NameState& name = app.sampler_.naming;
    const auto is = [&](const char* text, int place) {
        CHECK(std::strcmp(name.text, text) == 0 && name.place == place, "'%s' %d, not '%s' %d", name.text, name.place,
              text, place);
    };
    const auto tap = [&](int pad) {
        probe.Hit(pad);
        CHECK(app.model_.padsHeld == 0 && app.padHeldCount_[pad] == 0, "no note");
        probe.Release(pad);
    };
    const auto wait = [&] { app.nameTapped_ -= std::chrono::seconds(2); };
    const std::vector<int> pattern = [&] {
        std::vector<int> steps;
        for (const SeqStep& step : app.pattern_.tracks[0].steps) steps.push_back(step.active);
        return steps;
    }();
    tap(12);
    is("A", 1);
    tap(12);
    tap(12);
    is("C", 1);
    tap(12);
    is("A", 1);  // round again
    wait();
    tap(12);
    is("AA", 2);
    tap(9);  // PQRS
    for (int i = 0; i < 3; ++i) tap(9);
    is("AAS", 3);
    probe.Turn(2, 0.1f);  // CASE: the chosen letter and those to come
    is("AAs", 3);
    tap(7);
    tap(7);  // a pad with one character adds it again
    is("AAs99", 5);
    probe.Turn(2, -0.1f);
    probe.Press(Button(int(Button::Action1) + 2 - 1));  // SPACE
    tap(2);
    tap(2);
    is("AAs99 )", 7);
    probe.Press(Button(int(Button::Action1) + 3 - 1));  // DELETE
    probe.Turn(1, -0.075f);        // PLACE: three to the left
    is("AAs99 ", 3);
    probe.Press(Button(int(Button::Action1) + 3 - 1));
    is("AA99 ", 2);
    probe.Turn(0, 0.05f);  // LETTER
    is("AC99 ", 2);
    probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    is("AB99 ", 2);
    probe.Turn(1, -1.0f);
    is("AB99 ", 0);
    probe.Press(Button(int(Button::Action1) + 3 - 1));
    is("AB99 ", 0);
    probe.Turn(0, 0.025f);  // with nothing chosen it adds one
    is("AAB99 ", 1);
    const int octave = app.model_.octave;
    for (const Button side : {Button::NextTrack, Button::NextTrack, Button::PrevTrack, Button::OctaveUp}) probe.Press(side);
    is("AAB99 ", 2);  // the sides of the 4D encoder move the cursor, and nothing unseen
    CHECK(app.model_.track == 0 && app.model_.octave == octave);
    probe.Press(Button::PrevTrack);

    // The pads do nothing else here, also with a button held.
    for (const Button held : {Button::Shift, Button::Erase, Button::Duplicate}) {
        probe.Press(held);
        tap(12);
        probe.Press(held, false);
    }
    is("AAB99 ", 1);
    for (int i = 0; i < 40; ++i) wait(), tap(3);
    CHECK(NameLength(name) == kNameChars);
    for (size_t i = 0; i < pattern.size(); ++i) CHECK(app.pattern_.tracks[0].steps[i].active == (pattern[i] != 0));

    probe.Press(Button(int(Button::Action1) + 4 - 1));  // CANCEL
    CHECK(app.model_.overlay == uint8_t(Overlay::File) && !app.projectBusy_);
}

// RENAME and DELETE with the keys, on the open project and on another one.
static void TestNames() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_names_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder);
    const auto textOf = [&](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder((folder / "samples").u8string());
    app->SetProjectFolder(folder.u8string());
    app->SetBundleFolder((folder / "bundles").u8string());
    app->Start();
    const auto waitFor = [&](const char* what, auto done) {
        CHECK(InTime(done, 4000), "timed out: %s", what);
    };
    const auto settle = [] { std::this_thread::sleep_for(std::chrono::milliseconds(200)); };
    const auto key = [&](int i) { mk3.Press(Button(int(Button::Action1) + i)); };
    const auto shift = [&](bool down) { mk3.Push(InputEvent::Type::Button, int(Button::Shift), down ? 1.0f : 0.0f); };
    const auto page = [&](Overlay overlay) { waitFor("the page", [&] { return mk3.overlay == int(overlay); }); };
    const auto hit = [&](int pad) {
        mk3.Push(InputEvent::Type::PadHit, pad, 0.9f);
        mk3.Push(InputEvent::Type::PadHit, pad, 0.0f);
    };
    // RENAME the chosen project, and type B and D.
    const auto renameToBd = [&] {
        shift(true);
        key(2);
        shift(false);
        page(Overlay::Name);
        for (int i = 0; i < 16; ++i) key(2);  // DELETE
        hit(12);
        hit(12);
        hit(13);
        waitFor("a name", [&] { return mk3.key[0] == ActionKey::On; });
        key(0);
    };

    mk3.Press(Button::File);
    page(Overlay::File);
    waitFor("SAVE", [&] { return mk3.key[1] == ActionKey::Ready; });
    key(1);
    // SAVE ignores a press until the save before it is over, which can be after the files are written.
    waitFor("saved", [&] {
        return textOf(folder / ".last") == "PROJECT_001.monad" && mk3.key[0] == ActionKey::Ready &&
               mk3.key[1] == ActionKey::Ready;
    });
    mk3.Tap(Button::Mute);
    waitFor("muted", [&] { return mk3.muted == 1; });
    key(1);
    waitFor("a save before it", [&] { return Exists(folder / ".history" / "PROJECT_001.1.monad"); });
    settle();  // until then the screen may show SAVE as it was before the key
    waitFor("the end of the save", [&] { return mk3.key[1] == ActionKey::Ready; });
    const std::string first = textOf(folder / "PROJECT_001.monad");

    renameToBd();  // the open one
    page(Overlay::File);
    CHECK(textOf(folder / "BD.monad") == first && !Exists(folder / "PROJECT_001.monad"));
    CHECK(Exists(folder / ".history" / "BD.1.monad") && textOf(folder / ".last") == "BD.monad");
    mk3.Tap(Button::Mute);
    waitFor("unmuted", [&] { return mk3.muted == 0; });
    waitFor("SAVE", [&] { return mk3.key[1] == ActionKey::Ready; });
    // Windows does not replace a file that is open, so waiting must not read what is being saved.
    const auto written = fs::last_write_time(folder / "BD.monad");
    key(1);
    waitFor("saved under its new name", [&] {
        std::error_code error;
        const auto now = fs::last_write_time(folder / "BD.monad", error);
        return !error && now != written;
    });
    CHECK(!Exists(folder / "PROJECT_001.monad"));

    waitFor("SAVE AS NEW", [&] { return mk3.key[1] == ActionKey::Ready; });
    settle();
    CHECK(textOf(folder / "BD.monad") != first);
    shift(true);
    key(1);
    shift(false);
    waitFor("a second one", [&] { return Exists(folder / "PROJECT_001.monad"); });
    settle();
    waitFor("done", [&] { return mk3.key[0] == ActionKey::Ready; });
    CHECK(textOf(folder / ".last") == "PROJECT_001.monad");

    renameToBd();  // a name that exists: the page stays, and nothing changes
    settle();
    CHECK(mk3.overlay == int(Overlay::Name) && Exists(folder / "PROJECT_001.monad"));
    key(3);  // CANCEL
    page(Overlay::File);

    // DELETE the open one. One press only asks, and turning a knob means no.
    shift(true);
    settle();
    waitFor("DELETE", [&] { return mk3.key[3] == ActionKey::Ready; });  // no key works until the name was looked at
    for (int round = 0; round < 2; ++round) {
        key(3);
        waitFor("the question of DELETE", [&] { return mk3.key[3] == ActionKey::Asks; });
        settle();
        CHECK(Exists(folder / "PROJECT_001.monad"));
        if (round == 0) {
            mk3.Push(InputEvent::Type::EncoderTurn, 5, 0.01f);
            waitFor("no question", [&] { return mk3.key[3] == ActionKey::Ready; });
        }
    }
    key(3);
    waitFor("deleted", [&] { return !Exists(folder / "PROJECT_001.monad") && !Exists(folder / ".last"); });
    shift(false);
    CHECK(Exists(folder / "BD.monad") && Exists(folder / ".history" / "BD.1.monad"));
    // What was open is in no file now, so OPEN asks.
    waitFor("OPEN", [&] { return mk3.key[0] == ActionKey::Ready; });
    settle();
    key(0);
    waitFor("the question of OPEN", [&] { return mk3.key[0] == ActionKey::Asks; });
    app->Stop();
    app.reset();
    RemoveAll(folder);
}

// Unsaved work comes back after the program ended without SAVE, in whatever way it ended.
static void TestRecovery() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_recovery_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder);
    const fs::path copy = folder / ".recovery";
    const auto textOf = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto settle = [] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); };
    int number = 0;
    // powerCut: afterwards the folder is as it was while the program ran, without what Stop does.
    const auto session = [&](auto use, bool powerCut = false) {
        ++number;
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder(folder.u8string());
        app->SetProjectFolder(folder.u8string());
        app->SetBundleFolder((folder / "bundles").u8string());
        app->SetContinueLast(true);
        AppProbe::KeepUnsavedFast(*app);
        std::atomic<bool> running{true};
        std::thread audio([&] {
            float out[kAudioFrames * 2];
            while (running) {
                App::AudioCallback(app.get(), out, kAudioFrames);
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        });
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "session %d, timed out: %s", number, what);
        };
        use(mk3, waitFor);
        const fs::path asItWas = folder.u8string() + "_cut";
        if (powerCut) settle();  // the loader must not rename anything meanwhile
        if (powerCut) fs::copy(folder, asItWas, fs::copy_options::recursive);
        app->Stop();
        running = false;
        audio.join();
        if (powerCut) {
            RemoveAll(folder);
            fs::rename(asItWas, folder);
        }
    };
    const auto key = [](QueueMk3& mk3, int i) { mk3.Press(Button(int(Button::Action1) + i)); };
    const auto openFiles = [](QueueMk3& mk3, auto& waitFor) {
        mk3.Press(Button::File);
        waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File) && mk3.key[1] == ActionKey::Ready; });
    };
    const auto nothingKept = [&] {
        for (const char* name : {".recovery", ".recovery.1", ".recovery.2", ".recovery.bad"})
            if (Exists(folder / name)) return false;
        return true;
    };

    // Nothing was changed, so there is nothing to keep.
    session([&](QueueMk3&, auto&) { settle(); });
    CHECK(nothingKept());

    // A new project that was never saved, and a normal end that comes before the copy.
    // Not before the start has looked for a project: until then there is only the greeting, which Stop does not keep.
    session([&](QueueMk3& mk3, auto& waitFor) {
        openFiles(mk3, waitFor);
        mk3.Press(Button::File);
        mk3.Tap(Button::Mute);
        waitFor("muted", [&] { return mk3.muted == 1; });
    });
    CHECK(textOf(copy).rfind("monad-recovery 1 same  \n", 0) == 0);
    // It is back, SAVE gives it a name, and the copy goes.
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the unsaved work", [&] { return mk3.muted == 1; });
        CHECK(mk3.overlay == int(Overlay::None), "that needs no page");
        openFiles(mk3, waitFor);
        key(mk3, 1);
        waitFor("saved", [&] { return textOf(folder / ".last") == "PROJECT_001.monad" && nothingKept(); });
        settle();
        CHECK(nothingKept());
    });
    CHECK(nothingKept());
    const std::string saved = textOf(folder / "PROJECT_001.monad");

    // The power fails after a change of a saved project.
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the project", [&] { return mk3.muted == 1; });
        mk3.Press(Button(int(Button::Track1) + 2));
        mk3.Tap(Button::Mute);
        waitFor("a copy", [&] { return mk3.muted == 5 && Exists(copy); });
    }, true);
    CHECK(textOf(folder / "PROJECT_001.monad") == saved, "never over a project");
    CHECK(textOf(copy).rfind("monad-recovery 1 same  PROJECT_001.monad\n", 0) == 0);
    const std::string kept = textOf(copy);

    // Opening it keeps it until there is a new copy, also if the power fails again.
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the unsaved work", [&] { return mk3.muted == 5; });
        waitFor("a new copy", [&] { return textOf(copy) == kept && !Exists(folder / ".recovery.1"); });
    }, true);
    // It counts as changed, and SAVE goes where it would have gone.
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the unsaved work", [&] { return mk3.muted == 5; });
        openFiles(mk3, waitFor);
        key(mk3, 2);
        waitFor("the question", [&] { return mk3.key[2] == ActionKey::Asks; });
    });
    CHECK(Exists(copy));
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the unsaved work", [&] { return mk3.muted == 5; });
        openFiles(mk3, waitFor);
        key(mk3, 1);
        waitFor("saved", [&] { return textOf(folder / "PROJECT_001.monad") != saved && nothingKept(); });
    });
    CHECK(nothingKept() && !Exists(folder / "PROJECT_002.monad"));
    CHECK(textOf(folder / ".history" / "PROJECT_001.1.monad") == saved);
    const std::string second = textOf(folder / "PROJECT_001.monad");
    CHECK(kept.substr(kept.find('\n') + 1) == second);

    // Changes that were given up, and one that was taken back.
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the project", [&] { return mk3.muted == 5; });
        mk3.Tap(Button::Mute);
        waitFor("a copy", [&] { return mk3.muted == 4 && Exists(copy); });
        mk3.Tap(Button::Mute);
        waitFor("no copy", [&] { return mk3.muted == 5 && nothingKept(); });
        mk3.Tap(Button::Mute);
        waitFor("a copy", [&] { return mk3.muted == 4 && Exists(copy); });
        openFiles(mk3, waitFor);
        key(mk3, 0);
        waitFor("the question", [&] { return mk3.key[0] == ActionKey::Asks; });
        key(mk3, 0);
        waitFor("the project again", [&] { return mk3.muted == 5 && nothingKept(); });
    });
    CHECK(nothingKept());

    // A copy that cannot be read is put aside, and the last project opens as usual.
    std::ofstream(copy, std::ios::binary) << kept.substr(0, kept.size() / 2);
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the last project", [&] { return mk3.muted == 5; });
        settle();
    });
    CHECK(!Exists(copy) && Exists(folder / ".recovery.bad"));
    RemoveAll(folder / ".recovery.bad");

    // One that makes the program fail each time, before it writes a new copy, is left out after three tries.
    const std::string other = "monad-recovery 1 same  ../PROJECT_001.monad\n" + kept.substr(kept.find('\n') + 1);
    std::ofstream(folder / ".recovery.2", std::ios::binary) << other;
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the last try", [&] { return Exists(folder / ".recovery.bad"); });
        waitFor("the work", [&] { return mk3.muted == 5; });
    }, true);
    for (const char* name : {".recovery", ".recovery.1", ".recovery.2"}) RemoveAll(folder / name);
    session([&](QueueMk3& mk3, auto& waitFor) { waitFor("the last project", [&] { return mk3.muted == 5; }); });
    CHECK(textOf(folder / ".recovery.bad") == other && textOf(folder / "PROJECT_001.monad") == second);
    RemoveAll(folder);
}

// The folder for projects is not on a card: a page says so, and nothing is written.
static void TestNoCard() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_no_card_test_" + std::to_string(std::random_device()()));
    for (const bool card : {false, true}) {
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder(folder.u8string());
        app->SetProjectFolder((folder / "projects").u8string());
        app->SetBundleFolder((folder / "bundles").u8string());
        app->SetContinueLast(true);
        AppProbe::KeepUnsavedFast(*app);
        app->SetCardCheck(card ? +[](const std::string&) { return true; } : +[](const std::string&) { return false; });
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "timed out: %s", what);
        };
        if (!card) {
            waitFor("the message", [&] { return mk3.overlay == int(Overlay::NoCard); });
            mk3.Press(Button::File);  // only PLAY goes on
            mk3.Press(Button::Play);
            waitFor("the page below", [&] { return mk3.overlay == int(Overlay::None); });
            CHECK(!mk3.playing);
        }
        mk3.Tap(Button::Mute);
        waitFor("muted", [&] { return mk3.muted == 1; });
        mk3.Press(Button::File);
        waitFor("SAVE", [&] { return mk3.overlay == int(Overlay::File) && mk3.key[1] == ActionKey::Ready; });
        mk3.Press(Button(int(Button::Action1) + 1));
        mk3.Tap(Button::Mute);  // when this is seen, SAVE was handled. It may be too fast to be seen busy
        waitFor("not muted", [&] { return mk3.muted == 0; });
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        waitFor("done", [&] { return mk3.key[1] == ActionKey::Ready; });
        app->Stop();
        CHECK(AppProbe::StatusOf(*app) == (card ? ProjectState::Status::Saved : ProjectState::Status::Error));
        CHECK(Exists(folder) == card, "nothing may be written without a card");
    }
    RemoveAll(folder);
}

// SETTINGS: the knobs, what the main thread sees of them, and the file.
static void TestSettings() {
    namespace fs = std::filesystem;
    DeviceSettings s, read;
    s.periods = 3, s.backlight = 40, s.sensitivity = 20, s.fixedVelocity = 64;
    s.click = 2, s.clickLevel = 35, s.countIn = 0, s.recReplaces = 1, s.noteLength = 128;
    const std::string text = WriteDeviceSettings(s);
    CHECK(ReadDeviceSettings(text, read) && read == s);
    CHECK(ReadDeviceSettings("monad-settings 1\nbuffer 2\nfrom_later 7\nend\n", read) && read.periods == 2 && read.backlight == -1);
    for (const std::string& bad : {std::string(), text.substr(0, text.size() / 2), text.substr(0, text.size() - 4),
                                   std::string("monad-settings 1\nbuffer 9\nend\n"), std::string("monad-settings 1\nbuffer\nend\n"),
                                   std::string("monad-settings 1\nbuffer 2 3\nend\n"), std::string("something else\nend\n")}) {
        read = s;
        CHECK(!ReadDeviceSettings(bad, read) && read == DeviceSettings{}, "%s", bad.c_str());
    }

    const fs::path folder = fs::temp_directory_path() / ("monad_settings_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder);
    const std::string file = (folder / "picosynth.conf").u8string();
    const int action = int(Button::Action1);
    {
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        CHECK(!app->SetSettingsFile(file), "there is none yet");
        app->SetProjectFolder((folder / "projects").u8string());
        app->SetCardCheck([](const std::string&) { return false; });  // the settings are not on the card
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "timed out: %s", what);
        };
        waitFor("the message", [&] { return mk3.overlay == int(Overlay::NoCard); });
        mk3.Press(Button::Play);
        CHECK(!app->DeviceShown());
        mk3.Press(Button::Settings);
        waitFor("the page", [&] { return app->DeviceShown() && mk3.overlay == int(Overlay::Settings); });
        waitFor("DEFAULTS has nothing to do", [&] { return mk3.key[1] == ActionKey::Off; });

        // Without a sound card or backlight that can be set, their knobs do nothing.
        mk3.Turn(4, 0.5f);
        mk3.Tap(Button::OctaveDown);
        mk3.Turn(4, 0.5f);
        mk3.Turn(0, -0.05f);
        mk3.Press(Button(int(Button::Track1) + 1));
        waitFor("all of that", [&] { return mk3.track == 1; });
        DeviceStatus device;
        device.setsBuffer = true;
        device.backlight = 70;
        app->SetDevice(device);
        CHECK(app->WantedPeriods() == 0 && app->WantedBacklight() == -1);
        mk3.Turn(4, 0.1f);
        waitFor("the buffer", [&] { return app->WantedPeriods() == 2; });
        mk3.Turn(4, 0.9f);
        waitFor("the longest", [&] { return app->WantedPeriods() == kMaxPeriods; });
        mk3.Turn(0, 0.05f);
        mk3.Turn(4, -0.105f);
        waitFor("the backlight goes on from where it is", [&] { return app->WantedBacklight() == 60; });
        mk3.Turn(4, -1.0f);
        waitFor("never dark", [&] { return app->WantedBacklight() == kMinBacklight; });
        waitFor("DEFAULTS", [&] { return mk3.key[1] == ActionKey::Ready; });
        app->Stop();
    }
    CHECK(LoadDeviceSettings(file, read) && read.periods == kMaxPeriods && read.backlight == kMinBacklight);
    CHECK(!Exists(folder / "projects"));
    {
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        CHECK(app->SetSettingsFile(file) && app->WantedPeriods() == kMaxPeriods && app->WantedBacklight() == kMinBacklight);
        app->SetProjectFolder((folder / "projects").u8string());
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "timed out: %s", what);
        };
        mk3.Press(Button::Settings);
        waitFor("DEFAULTS", [&] { return mk3.overlay == int(Overlay::Settings) && mk3.key[1] == ActionKey::Ready; });
        mk3.Press(Button(action + 1));
        waitFor("the defaults", [&] { return app->WantedPeriods() == 0 && app->WantedBacklight() == -1; });
        // Written while it runs, not only at the end.
        waitFor("the file", [&] { return LoadDeviceSettings(file, read) && read == DeviceSettings{}; });
        mk3.Press(Button(action + 3));
        waitFor("DONE", [&] { return mk3.overlay == int(Overlay::None); });
        app->Stop();
    }
    RemoveAll(folder);
}

// The log of what is done, and SHIFT + SETTINGS, which keeps a picture of the screens and changes nothing else.
static void TestUseLog() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_log_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "marks");
    std::ofstream(folder / "marks" / "mark_007.mark") << "an older one";
    const auto read = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto mark = [&](QueueMk3& mk3) {
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 1.0f);
        mk3.Press(Button::Settings);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    };
    for (const bool card : {true, false}) {
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetProjectFolder((folder / "projects").u8string());
        if (!card) app->SetCardCheck([](const std::string&) { return false; });
        app->SetUseLog((folder / "use.log").u8string(), (folder / "marks").u8string(), "start of the test");
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "timed out: %s", what);
        };
        if (!card) {
            waitFor("the message", [&] { return mk3.overlay == int(Overlay::NoCard); });
            mk3.Press(Button::Play);
        }
        waitFor("the first page", [&] { return mk3.overlay == int(Overlay::None); });
        mk3.Press(Button::ViewSeq);
        mk3.Press(Button(int(Button::Track1) + 2));
        waitFor("the track", [&] { return mk3.track == 2; });
        mk3.Turn(1, -0.25f);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));  // a hand is not faster than a few frames
        mk3.Press(Button::File);
        waitFor("FILE", [&] { return mk3.overlay == int(Overlay::File); });
        const fs::path file = card ? folder / "marks" / "mark_008.mark" : folder / "mark_001.mark";
        // The number goes on from the last one, which the loader has to look up first. Without a card there is none.
        waitFor("the marks", [&] { return Exists(folder / "use.log"); });
        mark(mk3);
        waitFor("the mark", [&] { return Exists(file); });
        CHECK(mk3.overlay == int(Overlay::File), "nothing else has changed");
        const std::string text = read(file);
        CHECK(text.rfind(card ? "picosynth mark 8\n" : "picosynth mark 1\n", 0) == 0);
        const size_t picture = text.find("picture 480 272\n");
        CHECK(picture != std::string::npos);
        for (const char* line : {" group C\n", " knob 2 VELOCITY ", " = SEQ/file, track C ", " MARK "})
            CHECK(text.substr(0, picture).find(line) != std::string::npos, "%s is not in\n%s", line, text.substr(0, picture).c_str());
        size_t pixels = 0;
        for (size_t i = picture + 16; i + 2 < text.size(); i += 3) pixels += size_t(uint8_t(text[i])) + 1;
        CHECK(pixels == 2 * 480 * 272 && (text.size() - picture - 16) % 3 == 0 && text.size() < 200000, "%d bytes", int(text.size()));
        mk3.Press(Button::Settings);  // without SHIFT it is the page
        waitFor("SETTINGS", [&] { return mk3.overlay == int(Overlay::Settings); });
        app->Stop();
        const std::string log = read(folder / "use.log");
        CHECK(log.find("start of the test") != std::string::npos && log.rfind("SETTINGS") != std::string::npos, "%s", log.c_str());
    }
    CHECK(read(folder / "marks" / "mark_007.mark") == "an older one");
    RemoveAll(folder);
}

// SETTINGS with the 4D encoder alone: a push chooses a setting, turning changes it, and a push goes on.
void AppProbe::TestSettingsEncoder() {
    AppProbe probe;
    App& app = *probe.app;
    const auto turn = [&](int by) { probe.Send(InputEvent::Type::NavTurn, 0, float(by)); };
    const auto page = [&] { return DevicePage(app.model_.settingsPage.load()); };
    const auto turning = [&] { return app.model_.settingsTurning.load(); };
    probe.Press(Button::Settings);
    probe.Press(Button::NavPush);
    CHECK(turning() == -1, "there is no sound card whose buffer can be set");
    turn(1), turn(1);
    CHECK(page() == DevicePage::Pads);
    const DeviceSettings before = app.SettingsNow();
    probe.Press(Button::NavPush);
    UiState s;
    app.ReadUi(s);
    CHECK(turning() == 4 && s.touchedEncoder == 4 && s.device.turning == 4);
    turn(1), turn(1), turn(-1);
    CHECK(page() == DevicePage::Pads && app.SettingsNow().sensitivity == before.sensitivity + 5);
    probe.Press(Button::Shift);
    turn(1);
    probe.Press(Button::Shift, false);
    CHECK(app.SettingsNow().sensitivity == before.sensitivity + 6 && turning() == 4);
    probe.Press(Button::NavPush);
    turn(-1);
    CHECK(turning() == 5 && app.SettingsNow().fixedVelocity == before.fixedVelocity - 5);
    probe.Press(Button::NavPush);
    turn(1);
    CHECK(turning() == -1 && page() == DevicePage::Midi && app.SettingsNow().fixedVelocity == before.fixedVelocity - 5);
    probe.Press(Button::NavPush);
    turn(1);
    CHECK(app.SettingsNow().midiChannel == before.midiChannel + 1);
    probe.Turn(0, 0.05f);  // the knob for the pages
    CHECK(page() == DevicePage::Memory && turning() == -1);
    probe.Press(Button::NavPush);
    CHECK(turning() == -1, "nothing can be set there");
    probe.Turn(0, -0.05f);
    probe.Press(Button::NavPush);
    probe.Press(Button::Settings);
    probe.Press(Button::Settings);
    CHECK(turning() == -1, "it opens with the pages");
}

// MIDI from a computer: which channel plays which track, and that every note ends.
static void TestMidi() {
    struct Log {
        std::vector<AudioEvent> events;
        std::string Take() {
            std::string text;
            for (const AudioEvent& e : events) {
                char one[48];
                const char* const type = e.type == AudioEvent::Type::NoteOn ? "on" : e.type == AudioEvent::Type::NoteOff ? "off" : "bend";
                if (e.type == AudioEvent::Type::PitchBend)
                    std::snprintf(one, sizeof one, "%s %d %.1f, ", type, e.track, double(e.value));
                else
                    std::snprintf(one, sizeof one, "%s %d %d, ", type, e.track, e.index);
                text += one;
            }
            events.clear();
            return text;
        }
    } log;
    MidiInput midi([](void* user, const AudioEvent& e) { static_cast<Log*>(user)->events.push_back(e); }, &log);
    const auto feed = [&](std::initializer_list<int> bytes, int first = 1) {
        for (const int b : bytes) {  // one at a time, as they may come
            const uint8_t byte = uint8_t(b);
            midi.Feed(&byte, 1, first);
        }
        return log.Take();
    };
    const auto expect = [](const std::string& got, const char* want) { CHECK(got == want, "got '%s', not '%s'", got.c_str(), want); };
    expect(feed({0x90, 60, 100, 0x97, 61, 100, 0x98, 62, 100}), "on 0 60, on 7 61, ");  // channel 9 is no track
    expect(feed({0x80, 60, 0, 0x97, 61, 0}), "off 0 60, off 7 61, ");
    expect(feed({0x92, 60, 100}, 3), "on 0 60, ");
    expect(feed({0x91, 60, 100}, 3), "");
    expect(feed({0x82, 60, 0}, 1), "off 0 60, ");  // on the track where it began, although the setting changed
    expect(feed({0x9F, 60, 100, 0x8F, 60, 0}, 9), "on 7 60, off 7 60, ");
    // Without repeated status, with a clock in between, after a SysEx message, and with others that mean nothing here.
    expect(feed({0x90, 60, 0xF8, 100, 62, 100, 60, 0, 62, 0}), "on 0 60, on 0 62, off 0 60, off 0 62, ");
    expect(feed({0xF0, 1, 60, 100, 0xF7, 60, 100, 0xC0, 5, 6, 0xD0, 7, 0xA0, 60, 1, 0xB0, 1, 64, 0x90, 60, 1, 0x80, 60, 0}),
           "on 0 60, off 0 60, ");
    // The pedal holds what was let go, and a key that is hit again must not leave a second note.
    expect(feed({0xB0, 64, 127, 0x90, 60, 100, 0x80, 60, 0, 0x90, 62, 100}), "on 0 60, on 0 62, ");
    expect(feed({0x90, 60, 90}), "off 0 60, on 0 60, ");
    expect(feed({0x80, 60, 0, 0xB0, 64, 0}), "off 0 60, ");
    expect(feed({0xB0, 123, 0}), "off 0 62, ");
    expect(feed({0xE1, 0, 0, 0xE1, 0, 64, 0xE1, 0x7F, 0x7F, 0xEF, 0, 0}), "bend 1 -2.0, bend 1 0.0, bend 1 2.0, ");
    expect(feed({0x93, 60, 100}), "on 3 60, ");
    midi.ReleaseAll();
    expect(log.Take(), "off 3 60, bend 1 0.0, ");

    // Any bytes: only our tracks, notes and values in range, and in the end everything is off.
    std::mt19937 rng(7);
    int sounding[kNumTracks][128] = {};
    const auto count = [&] {
        for (const AudioEvent& e : log.events) {
            CHECK(e.track < kNumTracks && e.index < 128 && e.value >= -2.0f && e.value <= 2.0f);
            if (e.type == AudioEvent::Type::NoteOn) CHECK(e.value > 0.0f && e.value <= 1.0f), ++sounding[e.track][e.index];
            if (e.type == AudioEvent::Type::NoteOff) --sounding[e.track][e.index];
        }
        log.events.clear();
    };
    for (int i = 0; i < 100000; ++i) {
        const uint8_t byte = uint8_t(rng() % 3 ? rng() % 128 : rng() % 256);
        midi.Feed(&byte, 1, 1 + i / 1000 % kMaxMidiChannel);
        count();
    }
    midi.ReleaseAll();
    count();
    for (const auto& track : sounding)
        for (const int n : track) CHECK(n == 0, "%d", n);

    // Through the App, from another thread, on a track that is not the selected one.
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->Start();
    const auto peak = [&](int periods) {
        float most = 0.0f, out[kAudioFrames * 2];
        for (int i = 0; i < periods; ++i) {
            App::AudioCallback(app.get(), out, kAudioFrames);
            for (const float v : out) most = std::max(most, std::fabs(v));
        }
        return most;
    };
    CHECK(peak(50) < 0.001f);
    std::thread([&] {
        const uint8_t note[] = {0x91, 60, 110};
        app->Midi(note, sizeof note);
    }).join();
    CHECK(peak(50) > 0.01f, "no sound");
    std::thread([&] { app->Midi(nullptr, 0); }).join();
    peak(3000);
    CHECK(peak(50) < 0.001f, "it does not end");
    app->Stop();
}

// SHUT DOWN: asks once, then the main thread stops the program and the screen says what became of the work.
static void TestShutDown() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_shut_down_test_" + std::to_string(std::random_device()()));
    enum Case { Unchanged, Changed, NoCard, Saving };
    for (const Case what : {Unchanged, Changed, NoCard, Saving}) {
        RemoveAll(folder);
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetProjectFolder(folder.u8string());
        app->SetContinueLast(true);
        app->SetKeepUnsaved(true);
        if (what == NoCard) app->SetCardCheck([](const std::string&) { return false; });
        app->Start();
        const auto waitFor = [&](const char* step, auto done) {
            CHECK(InTime(done, 4000), "timed out: %s, case %d", step, int(what));
        };
        if (what == NoCard) {
            waitFor("the message", [&] { return mk3.overlay == int(Overlay::NoCard); });
            mk3.Press(Button::Play);
        }
        mk3.Press(Button::File);  // SAVE is there once the last project has been looked for
        waitFor("the start", [&] { return mk3.overlay == int(Overlay::File) && mk3.key[1] == ActionKey::Ready; });
        if (what != Unchanged) mk3.Tap(Button::Mute);
        if (what != Unchanged) waitFor("muted", [&] { return mk3.muted == 1; });
        mk3.Press(Button::Play);
        mk3.Press(Button::Settings);
        const Button key = Button(int(Button::Action1) + 2);
        mk3.Press(key);
        waitFor("the question", [&] { return mk3.key[2] == ActionKey::Asks; });
        mk3.Press(Button::OctaveDown);  // no
        waitFor("no", [&] { return mk3.key[2] == ActionKey::Ready; });
        CHECK(!app->ShutDownAsked());
        if (what == Saving) {  // it is still waiting when the program stops
            mk3.Press(Button::File);
            mk3.Press(Button(int(Button::Action1) + 1));
            mk3.Press(Button::Settings);
        }
        mk3.Press(key);
        mk3.Press(key);
        waitFor("shut down", [&] { return app->ShutDownAsked(); });
        waitFor("the page", [&] { return mk3.overlay == int(Overlay::Goodbye); });
        mk3.Press(Button::Play);  // nothing works any more
        app->Stop();
        CHECK(!mk3.playing);
        const Goodbye says = AppProbe::GoodbyeOf(*app);
        CHECK(what == Saving || says == (what == Unchanged ? Goodbye::Saved : what == Changed ? Goodbye::Kept : Goodbye::Lost));
        CHECK(Exists(folder / ".recovery") == (what == Changed), "case %d", int(what));
        CHECK(Exists(folder / "PROJECT_001.monad") == (what == Saving));
        CHECK(says != Goodbye::Lost || what == NoCard);
        app->SayGoodbye();
        CHECK(mk3.overlay == int(Overlay::Goodbye));
    }
    RemoveAll(folder);
}

// The demo songs of the image: each is copied once, and nothing that is there is touched.
static void TestDemoCopy() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_demo_copy_test_" + std::to_string(std::random_device()()));
    const std::string from = (folder / "image").u8string(), to = (folder / "card").u8string();
    const auto write = [](const fs::path& path, const std::string& text) {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    };
    const auto read = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto song = [&](const std::string& name) {
        write(fs::u8path(from + "/" + name + "/" + name + ".monad"), "song " + name);
        write(fs::u8path(from + "/" + name + "/samples/deep/a.wav"), "sample " + name);
    };
    const auto whole = [&](const std::string& name) {
        return read(fs::u8path(to + "/" + name + "/" + name + ".monad")) == "song " + name &&
               read(fs::u8path(to + "/" + name + "/samples/deep/a.wav")) == "sample " + name;
    };
    // How many songs it added. most: steps before the power fails.
    const auto copy = [&](int most) {
        DemoCopy demos(from, to, nullptr);
        for (int step = 0; step < most && demos.Step(); ++step) {}
        return demos.Added();
    };
    CHECK(copy(1000) == 0, "without demos");
    for (const char* name : {"Alpha", "Beta", "Gamma"}) song(name);
    write(fs::u8path(to + "/Beta/mine.monad"), "my own");

    // After any number of steps a song is whole or not in the list, and the next start finishes the rest.
    for (int steps = 0; steps < 14; ++steps) {
        copy(steps);
        for (const char* name : {"Alpha", "Gamma"}) CHECK(!Exists(fs::u8path(to + "/" + name)) || whole(name));
        copy(1000);
        CHECK(whole("Alpha") && whole("Gamma"), "%d steps", steps);
        CHECK(read(fs::u8path(to + "/Beta/mine.monad")) == "my own" && !Exists(fs::u8path(to + "/Beta/Beta.monad")));
        CHECK(!Exists(fs::u8path(to + "/.Alpha.demo")) && !Exists(fs::u8path(to + "/.Gamma.demo")));
        if (steps < 13)
            for (const char* name : {"/Alpha", "/Gamma", "/.demos"}) RemoveAll(fs::u8path(to + name));
    }
    // Deleted stays deleted, and a newer image adds what is new.
    for (const char* name : {"/Alpha", "/Beta"}) RemoveAll(fs::u8path(to + name));
    song("Delta");
    CHECK(copy(1000) == 1 && whole("Delta") && !Exists(fs::u8path(to + "/Alpha")) && !Exists(fs::u8path(to + "/Beta")));
    CHECK(copy(1000) == 0);

    // The card cannot be written: nothing is left, and the next start tries again.
    RemoveAll(fs::u8path(to));
    write(fs::u8path(to), "a file where the folder should be");
    CHECK(copy(1000) == 0);
    RemoveAll(fs::u8path(to));

    // In the program: they appear in the list by themselves.
    QueueMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetProjectFolder((folder / "projects").u8string());
    app->SetBundleFolder(to);
    app->SetDemoFolder(from);
    app->Start();
    for (int i = 0; i < 4000 && !(whole("Gamma") && Exists(fs::u8path(to + "/.demos"))); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    mk3.Press(Button::File);
    for (int i = 0; i < 4000 && mk3.listDown == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(mk3.listDown == 1);
    app->Stop();
    RemoveAll(folder);
}

static void TestLights() {
    std::vector<AppProbe::Setup> setups;
    for (int variant = 0; variant < 3; ++variant) {
        for (int v = 0; v < 4; ++v) setups.push_back({View(v), Overlay::None, PadMode((v + variant) % 4), variant});
        for (int o = 1; o < kNumOverlays; ++o)
            setups.push_back({View((o + variant) % 4), Overlay(o), PadMode((o + variant) % 4), variant});
        setups.push_back({View::Seq, Overlay::None, PadMode::Step, variant});
        setups.push_back({View::Sound, Overlay::Pattern, PadMode::Step, variant});
    }
    setups.push_back({View::Seq, Overlay::None, PadMode::Step, 3});
    setups.push_back({View::Mix, Overlay::None, PadMode::Step, 3});
    setups.push_back({View::Seq, Overlay::Automation, PadMode::Pad, 3});
    size_t every = 1;
#ifdef __SANITIZE_THREAD__
    every = 12;  // an App takes 50 ms there, and none of these share anything
#endif
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_lights_" + std::to_string(std::random_device()()));
    constexpr size_t kThreads = 4;
    std::thread threads[kThreads];
    Seen seen[kThreads];
    for (size_t i = 0; i < kThreads; ++i)
        threads[i] = std::thread([&, i] {
            const std::string own = (folder / std::to_string(i)).u8string();
            for (size_t n = i; n * every < setups.size(); n += kThreads) TestLightsOf(setups[n * every], own, seen[i]);
        });
    for (std::thread& thread : threads) thread.join();
    TestSceneLights(folder.u8string());
    AppProbe::TestMix(folder.u8string());
    AppProbe::TestMissingPage(folder.u8string());
    AppProbe::TestStepPads(folder.u8string());
    AppProbe::TestStepPage(folder.u8string());
    AppProbe::TestShiftPads(folder.u8string());
    AppProbe::TestHistory(folder.u8string());
    AppProbe::TestSong(folder.u8string());
    AppProbe::TestMuteHold(folder.u8string());
    AppProbe::TestCopyHold(folder.u8string());
    AppProbe::TestEraseHold(folder.u8string());
    AppProbe::TestNamePage(folder.u8string());
    AppProbe::TestLock(folder.u8string());
    AppProbe::TestArrows(folder.u8string());
    AppProbe::TestKnobTap(folder.u8string());
    AppProbe::TestAutomationPage(folder.u8string());
    AppProbe::TestShiftPage(folder.u8string());
    AppProbe::TestBrain(folder.u8string());
    AppProbe::TestArp(folder.u8string());
    AppProbe::TestSampling(folder.u8string());
    AppProbe::TestThrowLane(folder.u8string());
    RemoveAll(folder);
    // What is bright because it is on does not have to change anything, but has to do so somewhere.
    for (int b = 0; b < kButtons && every == 1; ++b) {
        bool lit = false, works = false;
        for (const Seen& s : seen) lit |= s.lit[b], works |= s.works[b];
        CHECK(lit == works, "button %d", b);
    }
    std::printf("  %d presses\n", g_presses.load());
}

// A controller that can be unplugged. Counts the pixels that arrive.
struct LoosePlugMk3 final : Mk3Backend {
    std::atomic<int> connection{1}, pixels[2]{}, frames{0};

    bool ReadInput(InputEvent&, int) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return false;
    }
    bool Blit(int screen, const Rect& r, const uint16_t*, int) override {
        if (connection == 0) return false;
        pixels[screen] += r.Area();
        return true;
    }
    void ShowPanel(const PanelState&) override { ++frames; }
    int Connection() const override { return connection; }
    void WaitFrames(int count) {
        const int until = frames + count;
        while (frames < until) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
};

static void TestReconnectedScreens() {
    constexpr int kAll = kScreenW * kScreenH;
    LoosePlugMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->Start();
    mk3.WaitFrames(5);
    CHECK(mk3.pixels[0] >= kAll && mk3.pixels[1] >= kAll);
    // Nothing plays or moves, so nothing is sent. That is why the UI has to be told about a new connection.
    mk3.pixels[0] = mk3.pixels[1] = 0;
    mk3.WaitFrames(5);
    CHECK(mk3.pixels[0] < kAll && mk3.pixels[1] < kAll);

    mk3.connection = 0;
    mk3.WaitFrames(3);
    mk3.pixels[0] = mk3.pixels[1] = 0;
    mk3.connection = 2;
    mk3.WaitFrames(3);
    CHECK(mk3.pixels[0] >= kAll && mk3.pixels[1] >= kAll);

    // Unplugged and back between two frames.
    mk3.pixels[0] = mk3.pixels[1] = 0;
    mk3.connection = 3;
    mk3.WaitFrames(3);
    CHECK(mk3.pixels[0] >= kAll && mk3.pixels[1] >= kAll);
    app->Stop();
}

static void TestAudioFallback() {
    static int running;  // never two at once
    running = 0;
    struct Fake final : AudioBackend {
        bool opens = true, lost = false, present = true, on = false;
        int starts = 0;
        bool Start(Callback, void*) override {
            CHECK(running == 0);
            ++starts;
            on = opens;
            lost = false;
            running += on;
            return on;
        }
        void Stop() override {
            running -= on;
            on = false;
        }
        const char* Error() const override { return ""; }
        const char* Description() const override { return "fake"; }
        bool Lost() const override { return lost; }
        bool Present() const override { return present; }
    };
    const auto callback = [](void*, float*, size_t) {};
    {
        Fake card, silent;
        AudioFallback audio(card, silent);
        CHECK(audio.Start(callback, nullptr) && audio.OnCard() && card.on && !silent.on);
        CHECK(!audio.Service() && card.starts == 1);

        card.lost = true;
        card.present = false;
        CHECK(audio.Service() && !audio.OnCard() && silent.on && !card.on);
        CHECK(!audio.Service() && card.starts == 1 && silent.starts == 1);

        card.present = true;  // found, but not ready yet
        card.opens = false;
        CHECK(!audio.Service() && !audio.OnCard() && silent.on);
        card.opens = true;
        CHECK(audio.Service() && audio.OnCard() && card.on && !silent.on);
        // With other settings. If those do not open, the song goes on silently.
        const int starts = card.starts;
        audio.Reopen();
        CHECK(audio.OnCard() && card.on && card.starts == starts + 1);
        card.opens = false;
        audio.Reopen();
        CHECK(!audio.OnCard() && silent.on && !card.on);
        audio.Reopen();
        CHECK(card.starts == starts + 2 && silent.on);
        card.opens = true;
        CHECK(audio.Service() && audio.OnCard());
        audio.Stop();
        CHECK(running == 0);
    }
    // Without a card at the start it stays silent.
    Fake card, silent;
    card.opens = false;
    AudioFallback audio(card, silent);
    CHECK(audio.Start(callback, nullptr) && !audio.OnCard() && silent.on);
    CHECK(!audio.Service() && card.starts == 1);
    audio.Stop();
    silent.opens = false;
    CHECK(!audio.Start(callback, nullptr) && running == 0);
}

// What is tapped stays, and what is held or used is gone when the button is let go.
// While the pads are the steps of a kit, knob 5 of SEQ is the drum that new steps get.
void AppProbe::TestDrumKnob() {
    AppProbe probe;
    App& app = *probe.app;
    UiState s;
    const auto drum = [&] {
        app.ReadUi(s);
        return std::string(seq::KnobOf(s, 4).name) == "DRUM" ? std::string(seq::KnobOf(s, 4).text) : std::string("-");
    };
    for (const EngineId engine : {EngineId::DaisyDrum, EngineId::Kit}) {
        app.SetEngine(0, engine);
        SeqTrackPattern& track = app.pattern_.tracks[0];
        for (SeqStep& step : track.steps) step = {};
        app.model_.newNote[0] = App::kNoNewNote;
        app.PublishPattern();
        probe.Press(Button::ViewSeq);
        CHECK(drum() == "-", "the pads are drums themselves");
        if (PadMode(app.model_.padMode.load()) != PadMode::Step) probe.Press(Button::StepMode);
        CHECK(drum() == "KICK", "%s", drum().c_str());
        const uint32_t revision = app.pattern_.revision;
        const int gate = track.steps[app.model_.selectedStep[0]].gate;
        std::vector<int> pads;
        for (int i = 0; i < 60; ++i) {  // to the last one, and every one on the way
            probe.Turn(4, 0.03f);
            app.ReadUi(s);
            const int pad = seq::NewDrumPad(s);
            if (pads.empty() ? pad != 0 : pad != pads.back()) {
                CHECK(pad == (pads.empty() ? 1 : pads.back() + 1), "pad %d", pad + 1);
                CHECK(app.drum_.on && app.drum_.notes[0] == app.NewNote(0), "it is heard");
                pads.push_back(pad);
            }
        }
        CHECK(pads.size() == 15 && pads.back() == 15);
        CHECK(app.pattern_.revision == revision && track.steps[app.model_.selectedStep[0]].gate == gate, "no step has changed");
        app.drum_.off = {};
        app.Service();
        CHECK(!app.drum_.on);
        for (int i = 0; i < 200 && drum() != "SNARE"; ++i) probe.Turn(4, -0.02f);
        CHECK(drum() == "SNARE", "%s", drum().c_str());
        probe.Hit(4);
        probe.Release(4);
        char note[16];
        FormatNoteName(track.steps[4].note, engine, note, sizeof note);
        CHECK(track.steps[4].active && std::string(note) == "SNARE", "%s", note);
        probe.Press(Button::StepMode);  // back to the notes
        CHECK(drum() == "-");
    }
    // A note has a length, and no drum.
    app.SetEngine(0, EngineId::DaisyVa);
    probe.Press(Button::StepMode);
    CHECK(PadMode(app.model_.padMode.load()) == PadMode::Step && drum() == "-");
}

void AppProbe::TestTapAndHold() {
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, "");
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto page = [&] { return Overlay(m.overlay.load()); };
    const auto pads = [&] { return PadMode(m.padMode.load()); };
    const auto view = [&] { return View(m.view.load()); };
    const auto down = [&](Button b) { probe.Send(InputEvent::Type::Button, int(b), 1.0f); };
    const auto up = [&](Button b) { probe.Send(InputEvent::Type::Button, int(b), 0.0f); };
    const auto tap = [&](Button b) { down(b), up(b); };
    const auto wait = [&] {  // as if it had been down for longer than a tap
        app.pageHold_.since -= std::chrono::milliseconds(300);
        app.ServicePageHold();
    };
    const auto turn = [&] { probe.Send(InputEvent::Type::NavTurn, 0, 1.0f); };
    const auto hit = [&](int pad) {
        probe.Send(InputEvent::Type::PadHit, pad, 0.8f);
        probe.Send(InputEvent::Type::PadHit, pad, 0.0f);
    };

    struct { Button button; Overlay page; } const kPages[] = {
        {Button::Pattern, Overlay::Pattern}, {Button::Scene, Overlay::Song},       {Button::Tempo, Overlay::Transport},
        {Button::Swing, Overlay::Transport}, {Button::Volume, Overlay::Transport}, {Button::PadMode, Overlay::Pad}};
    for (const auto& [button, its] : kPages) {
        tap(button);
        CHECK(page() == its, "button %d: a tap opens", int(button));
        tap(button);
        CHECK(page() == Overlay::None, "button %d: and closes", int(button));
        down(button);
        CHECK(page() == its, "button %d: at once", int(button));
        wait();
        up(button);
        CHECK(page() == Overlay::None, "button %d: held", int(button));
        down(button);
        turn();
        up(button);
        CHECK(page() == Overlay::None, "button %d: used", int(button));
        tap(button);
        down(button);
        wait();
        up(button);
        CHECK(page() == Overlay::None, "button %d: held while it was open", int(button));
    }
    tap(Button::Tempo);
    tap(Button::Volume);
    CHECK(page() == Overlay::Transport && m.transportFocus == 2, "another one of the same page");
    const float bpm = app.pattern_.bpm;
    down(Button::Tempo);
    turn();
    up(Button::Tempo);
    CHECK(app.pattern_.bpm == bpm + 1.0f && page() == Overlay::None);

    // Another mode changes only the pads. Its page comes when the button stays down, or for the first knob.
    tap(Button::Keyboard);
    CHECK(pads() == PadMode::Keyboard && page() == Overlay::None && Notice(m.notice.load()) == Notice::Pads);
    app.ServicePageHold();
    CHECK(page() == Overlay::None);
    down(Button::Chords);
    CHECK(pads() == PadMode::Chords && page() == Overlay::None);
    wait();
    CHECK(page() == Overlay::Pad);
    up(Button::Chords);
    CHECK(pads() == PadMode::Chords && page() == Overlay::None);
    const auto scale = app.brain_.scale;
    down(Button::Keyboard);
    turn();
    CHECK(page() == Overlay::Pad && app.brain_.scale != scale);
    up(Button::Keyboard);
    CHECK(pads() == PadMode::Keyboard && page() == Overlay::None);
    // Where the pads are something of their own, that page goes.
    tap(Button::Scene);
    tap(Button::PadMode);
    CHECK(pads() == PadMode::Pad && page() == Overlay::None);

    // STEP: tapped it stays, and once more brings the notes back. Held, everything is as before when it is let go.
    tap(Button::StepMode);
    CHECK(pads() == PadMode::Step && view() == View::Seq);
    tap(Button::StepMode);
    CHECK(pads() == PadMode::Pad && view() == View::Seq);
    probe.Press(Button::ViewSound);
    const auto active = [&](int step) { return app.pattern_.tracks[0].steps[step].active; };
    for (SeqStep& step : app.pattern_.tracks[0].steps) step.active = false;
    app.PublishPattern();
    down(Button::StepMode);
    hit(4);
    hit(12);
    up(Button::StepMode);
    CHECK(active(4) && active(12) && pads() == PadMode::Pad && view() == View::Sound && page() == Overlay::None);
    down(Button::StepMode);
    probe.Send(InputEvent::Type::PadHit, 6, 0.8f);  // the pad is let go last
    up(Button::StepMode);
    probe.Send(InputEvent::Type::PadHit, 6, 0.0f);
    CHECK(active(6) && pads() == PadMode::Pad && m.padsHeld == 0 && app.stepOwner_ < 0);
    tap(Button::StepMode);
    down(Button::StepMode);
    hit(8);
    up(Button::StepMode);
    CHECK(active(8) && pads() == PadMode::Step, "it was on before");
    tap(Button::Tempo);
    tap(Button::StepMode);
    CHECK(pads() == PadMode::Step && page() == Overlay::None, "from a page it comes back first");
    tap(Button::PadMode);

    // The pads of the Pattern page: the choice closes it, but not while PATTERN is held.
    app.pattern_.playing = false;
    tap(Button::Pattern);
    hit(1);
    CHECK(page() == Overlay::None && app.bank_.activePat[0] == 1);
    down(Button::Pattern);
    hit(0);
    CHECK(page() == Overlay::Pattern && app.bank_.activePat[0] == 0);
    hit(1);
    CHECK(page() == Overlay::Pattern && app.bank_.activePat[0] == 1);
    up(Button::Pattern);
    CHECK(page() == Overlay::None);

    // Only borrowed: the page from before is there again. With two held, the last one counts.
    tap(Button::PadMode);
    down(Button::Tempo);
    turn();
    up(Button::Tempo);
    CHECK(page() == Overlay::Pad);
    tap(Button::PadMode);
    down(Button::Pattern);
    down(Button::Tempo);
    CHECK(page() == Overlay::Transport);
    up(Button::Pattern);
    CHECK(page() == Overlay::Transport, "it has gone already");
    wait();
    up(Button::Tempo);
    CHECK(page() == Overlay::None && app.pageHold_.button < 0);
    down(Button::StepMode);
    down(Button::Keyboard);
    up(Button::StepMode);
    up(Button::Keyboard);
    CHECK(pads() == PadMode::Keyboard, "the last one decides");
    // A page opened meanwhile stays.
    down(Button::Scene);
    probe.Press(Button::Settings);
    up(Button::Scene);
    CHECK(page() == Overlay::Settings);
    probe.Press(Button::Settings);
}

// The keys of the four views, and UNDO for sounds.
void AppProbe::TestViewKeys() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_vkeys_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    app.NewProject();
    if (m.asked != uint8_t(Action::None)) app.NewProject();
    probe.Press(Button::ViewSound);
    const auto key = [&](int i) { probe.Press(Button(int(Button::Action1) + i)); };
    const auto redo = [&] {
        probe.Press(Button::Shift);
        key(3);
        probe.Press(Button::Shift, false);
    };
    const auto names = [&] {
        UiState s;
        app.ReadUi(s);
        std::string all;
        for (int i = 0; i < kActionKeys; ++i) all += std::string(ActionKeyOf(s, i).name) + "|";
        return all;
    };
    const auto state = [&](int i) { return probe.Panel().keys[i].state; };

    // SOUND. The turn of a knob is one step, another knob is another.
    CHECK(names() == "SOUNDS|ENGINE|MORE KNOBS|UNDO|", "%s", names().c_str());
    CHECK(state(3) == ActionKey::Off, "a new song has nothing to undo");
    const float cutoff = app.Knob(0, kCutoff), reso = app.Knob(0, kReso), send = app.Knob(0, kFxSend);
    for (int i = 0; i < 5; ++i) probe.Turn(kCutoff, -0.05f);
    const float turned = app.Knob(0, kCutoff);
    probe.Turn(kReso, 0.2f);
    probe.Turn(kFxSend, 0.3f);
    CHECK(state(3) == ActionKey::Ready && app.soundHistory_[0].UndoCount() == 3);
    key(3);
    CHECK(app.Knob(0, kFxSend) == send && app.Knob(0, kReso) != reso);
    key(3);
    CHECK(app.Knob(0, kReso) == reso && app.Knob(0, kCutoff) == turned);
    key(3);
    CHECK(app.Knob(0, kCutoff) == cutoff && state(3) == ActionKey::Off);
    redo();
    CHECK(app.Knob(0, kCutoff) == turned && app.Knob(0, kReso) == reso);

    // An engine comes back with its knobs, and the one that goes keeps its own.
    key(1);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    probe.Press(Button::NavPush);
    const int next = m.engine[0];
    CHECK(next != int(EngineId::DaisyVa) && names() == "SOUNDS|ENGINE|MORE KNOBS|UNDO|", "%s", names().c_str());
    probe.Turn(0, 0.3f);
    const float knob = app.Knob(0, 0);
    key(3);
    key(3);
    CHECK(m.engine[0] == int(EngineId::DaisyVa) && app.Knob(0, kCutoff) == turned);
    redo();
    redo();
    CHECK(m.engine[0] == next && app.Knob(0, 0) == knob);
    key(3);
    key(3);

    // A sound that is only tried is no step, one that is taken is.
    const int steps = app.soundHistory_[0].UndoCount();
    const float before = app.Knob(0, kCutoff);
    const std::string name = app.soundName_[0];
    const auto trySound = [&] {
        key(0);
        CHECK(m.overlay == uint8_t(Overlay::Browser));
        probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
        app.AuditionNow();
        app.KeepSounds(nullptr);
        CHECK(app.audition_.pending && app.soundHistory_[0].UndoCount() == steps);
    };
    trySound();
    probe.Press(Button::ViewSound);
    CHECK(app.soundHistory_[0].UndoCount() == steps && app.Knob(0, kCutoff) == before);
    trySound();
    probe.Press(Button::NavPush);
    probe.Press(Button::ViewSound);
    const std::string taken = app.soundName_[0];
    CHECK(app.soundHistory_[0].UndoCount() == steps + 1 && taken != name);
    key(3);
    CHECK(app.soundName_[0] == name && app.Knob(0, kCutoff) == before);
    redo();
    CHECK(app.soundName_[0] == taken);

    // Each track has its own steps. A copied sound is one of the track that got it. Macros are none.
    probe.Press(Button(int(Button::Track1) + 1));
    CHECK(state(3) == ActionKey::Off);
    app.CopySoundTo(0, 1);
    app.KeepSounds(nullptr);
    CHECK(app.soundHistory_[1].UndoCount() == 1 && app.soundName_[1] == taken);
    app.macros_.macros[0].count = 1;
    app.macros_.macros[0].targets[0] = {1, kCutoff, 1.0f, app.Knob(1, kCutoff)};
    probe.Press(Button::Macro);
    probe.Turn(0, 0.3f);
    CHECK(app.soundHistory_[1].UndoCount() == 1);
    probe.Press(Button::ViewSound);
    key(3);
    CHECK(app.soundName_[1][0] == 0);

    // SEQ
    probe.Press(Button::ViewSeq);
    CHECK(names() == "DOUBLE|CLEAR|REDO|UNDO|", "%s", names().c_str());
    SeqTrackPattern& track = app.pattern_.tracks[1];
    CHECK(state(1) == ActionKey::Off && state(2) == ActionKey::Off, "nothing to clear, and nothing to do again");
    app.ToggleStep(1, 2);
    app.KeepHistory(nullptr);
    key(0);
    CHECK(track.length == 32 && track.steps[18].active);
    key(0);
    CHECK(track.length == 64 && state(0) == ActionKey::Off);
    key(1);
    CHECK(!track.steps[2].active && !track.steps[18].active);
    key(3);
    CHECK(track.steps[2].active && track.length == 64);
    key(3);
    key(3);
    CHECK(track.length == 16);
    key(2);
    CHECK(track.length == 32);
    CHECK(app.soundHistory_[1].RedoCount() > 0, "the sound is not touched by that");

    // SAMPLER, and MIX / FX: a page on each key, and CLOUDS has two.
    probe.Press(Button::ViewSampler);
    CHECK(names() == "RECORD|||UNDO|", "%s", names().c_str());
    key(0);
    CHECK(m.overlay == uint8_t(Overlay::Sampling));
    probe.Press(Button::ViewMix);
    const struct { int key, page; const char* names; } pages[] = {
        {1, mix::kDelayPage, "CLOUDS|DELAY|MASTER|PUMP|"}, {2, mix::kReturnsPage, "CLOUDS|DELAY|MASTER|PUMP|"},
        {3, mix::kPumpPage, "CLOUDS|DELAY|MASTER|PUMP|"},  {0, 0, "CLOUDS 1|DELAY|MASTER|PUMP|"},
        {0, 1, "CLOUDS 2|DELAY|MASTER|PUMP|"},             {0, 0, "CLOUDS 1|DELAY|MASTER|PUMP|"}};
    for (const auto& page : pages) {
        key(page.key);
        CHECK(m.fxPage == page.page && names() == page.names && state(page.key) == ActionKey::On, "%s", names().c_str());
    }
}

// CLEAR held on SEQ asks what to empty, and UNDO brings all of it back in one step.
void AppProbe::TestClearAll() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_clear_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Seq, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    const auto send = [&](int i, bool down) {
        probe.Send(InputEvent::Type::Button, int(Button::Action1) + i, down ? 1.0f : 0.0f);
    };
    const auto key = [&](int i) { send(i, true), send(i, false); };
    const auto hold = [&] {
        send(1, true);
        app.clearSince_ -= std::chrono::milliseconds(600);
        app.ServiceClearKey();
        send(1, false);
    };
    const auto asks = [&] { return Action(int(app.model_.asked)) == Action::AskClear; };
    const auto filled = [&](int track) { return int(app.bank_.filledMask[track]); };
    const auto ready = [&](int i) { return probe.Panel().keys[i].state == ActionKey::Ready; };
    // Patterns 1 and 3 of track A and 2 of track C have notes, and a knob of track D has moved.
    for (int t = 0; t < kNumTracks; ++t)
        for (int slot = 0; slot < kPatternSlots; ++slot) app.patternBank_[t][slot] = SeqTrackPattern{};
    for (int t = 0; t < kNumTracks; ++t) app.pattern_.tracks[t] = app.patternBank_[t][0], app.bank_.filledMask[t] = 0;
    app.PublishPattern();
    app.ToggleStep(0, 4);
    app.patternBank_[0][2].steps[7].active = true, app.bank_.filledMask[0] |= 4;
    app.patternBank_[2][1].steps[1].active = true, app.bank_.filledMask[2] |= 2;
    SetLock(app.pattern_.tracks[3].steps[0], kCutoff, 0.5f);
    app.PublishPattern();
    app.KeepHistory(nullptr);
    const auto before = [&] { return filled(0) == 5 && filled(2) == 2 && filled(3) == 1; };
    CHECK(before() && !asks());

    hold();
    CHECK(asks() && before(), "it only asks");
    CHECK(ready(0) && ready(1) && ready(3), "THIS TRACK, ALL TRACKS, CANCEL");
    key(3);
    CHECK(!asks() && before(), "CANCEL");
    hold();
    probe.Turn(1, 0.01f);
    CHECK(!asks(), "anything else is a no as well");

    hold();
    key(0);
    CHECK(!asks() && filled(0) == 0 && filled(2) == 2 && filled(3) == 1, "THIS TRACK");
    key(3);
    CHECK(before() && app.pattern_.tracks[0].steps[4].active, "UNDO");
    key(2);
    CHECK(filled(0) == 0 && filled(2) == 2, "REDO");
    key(3);
    CHECK(before());

    // All of them. The song would only go round through empty patterns.
    app.bank_.songChain = true;
    hold();
    key(1);
    for (int t = 0; t < kNumTracks; ++t) CHECK(filled(t) == 0, "track %d", t);
    CHECK(!app.bank_.songChain && Notice(int(app.model_.notice)) == Notice::SongOff);
    CHECK(!ready(1), "there is nothing left to clear");
    probe.Press(Button(int(Button::Track1) + 2));
    CHECK(app.bank_.undoCount == 1, "from any track");
    key(3);
    CHECK(before() && app.bank_.songChain, "one step for all of it");

    // What is new since then comes first, and stays when the rest comes back.
    app.bank_.songChain = false;
    probe.Press(Button::Track1);
    hold();
    key(1);
    app.ToggleStep(0, 9);
    app.KeepHistory(nullptr);
    CHECK(filled(0) == 1);
    probe.Press(Button(int(Button::Track1) + 2));
    key(3);
    CHECK(filled(2) == 2 && filled(3) == 1 && filled(0) == 5, "the third pattern of track A too");
    CHECK(app.pattern_.tracks[0].steps[9].active && !app.pattern_.tracks[0].steps[4].active, "but not over the new notes");

    // A tap is about the pattern of the track. Without notes there, it asks about the others.
    probe.Press(Button::Track1);
    key(1);
    CHECK(!asks() && filled(0) == 4);
    key(1);
    CHECK(asks() && filled(0) == 4);
}

// An engine with one voice lights the pad whose note sounds, and not all that are held.
void AppProbe::TestPadThatSounds() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_voice_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    const auto lit = [&] {
        float out[kAudioFrames * 2];
        for (int i = 0; i < 40; ++i) App::AudioCallback(&app, out, kAudioFrames);
        const PanelLights lights = LightsFor(probe.Panel());
        int pads = 0;
        for (int p = 0; p < 16; ++p) pads |= (lights.pads[p].level == Light::Bright) << p;
        return pads;
    };
    app.SetEngine(0, EngineId::DaisyVa);
    CHECK(lit() == 0);
    probe.Hit(3);
    CHECK(lit() == 1 << 3);
    probe.Hit(5);
    probe.Hit(1);
    CHECK(lit() == 1 << 1, "%x", lit());
    probe.Release(5);
    CHECK(lit() == 1 << 1);
    probe.Release(1);
    CHECK(lit() == 1 << 3, "back to the one that is still held");
    app.model_.noteRepeat.store(true);
    probe.Hit(1);
    CHECK(lit() == (1 << 1 | 1 << 3), "NOTE REPEAT plays them in turns");
    app.model_.noteRepeat.store(false);
    probe.Release(1);
    probe.Release(3);
    CHECK(lit() == 0);
    app.SetEngine(0, EngineId::MsfaDx7);
    for (int p : {2, 4, 9}) probe.Hit(p);
    CHECK(lit() == (1 << 2 | 1 << 4 | 1 << 9), "one with more voices lights them all: %x", lit());
    for (int p : {2, 4, 9}) probe.Release(p);
}

// A tap on PERFORM opens the effects of the touch strip.
void AppProbe::TestStripEffects() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_strip_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Seq, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto page = [&] { return Overlay(m.overlay.load()); };
    const auto tap = [&] { probe.Press(Button::StripPerform); probe.Press(Button::StripPerform, false); };
    const auto touch = [&](float at) { probe.Send(InputEvent::Type::StripTouch, 0, at); };
    tap();
    CHECK(page() == Overlay::StripEffects && m.stripMode == int(StripMode::Perform) && m.stripEffect == 0);
    touch(0.9f);
    CHECK(m.throwHeld == 0, "ALL FILTERS is as it always was");
    touch(-1.0f);

    probe.Turn(0, 0.02f);
    CHECK(m.stripEffect == 0);
    probe.Turn(0, 0.05f);
    CHECK(m.stripEffect == 1 && kStripEffects[1] == kLowPassThrow);
    touch(0.25f);
    CHECK(m.throwHeld == 1u << kLowPassThrow && std::fabs(m.throwAmount - 0.25f) < 0.001f);
    touch(0.5f);
    CHECK(m.throwHeld == 1u << kLowPassThrow && std::fabs(m.throwAmount - 0.5f) < 0.001f);
    const PanelLights lights = LightsFor(probe.Panel());
    CHECK(lights.strip[0].level == Light::Bright && lights.strip[12].level == Light::Bright &&
          lights.strip[24].level == Light::Off, "from the left");
    touch(-1.0f);
    CHECK(m.throwHeld == 0);

    // Another choice, or PITCH, while the finger is there ends what sounds.
    touch(0.5f);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.stripEffect == 2 && m.throwHeld == 0);
    touch(0.6f);
    CHECK(m.throwHeld == 1u << kHighPassThrow);
    probe.Press(Button::StripPitch);
    CHECK(m.throwHeld == 0 && page() == Overlay::None && m.stripMode == int(StripMode::Pitch));
    touch(-1.0f);

    // The arrows: down the column, and across.
    tap();
    probe.Press(Button::NextTrack);
    CHECK(m.stripEffect == 7 && m.track == 0);
    probe.Press(Button::OctaveUp);
    CHECK(m.stripEffect == 6);
    for (int i = 0; i < 12; ++i) probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.stripEffect == kNumStripEffects - 1, "it has an end");
    tap();
    CHECK(page() == Overlay::None && m.stripMode == int(StripMode::Perform), "the second tap closes the page only");

    // A pad that holds the same effect keeps it when the finger goes.
    m.stripEffect.store(3);
    touch(0.8f);
    app.StartThrow(5, kBitcrush);
    touch(-1.0f);
    CHECK(m.throwHeld == 1u << kBitcrush);
    app.EndThrow(5);
    CHECK(m.throwHeld == 0);

    // REC records it like the effects of the pads.
    app.pattern_.playing = true;
    m.rec.store(true);
    touch(0.4f);
    CHECK(app.pattern_.lane.Any() == 1u << kBitcrush);
    touch(-1.0f);
    m.rec.store(false);
}

// Knobs of lists wait for a real movement, and in MIX / FX the 4D encoder goes along the tracks.
void AppProbe::TestListKnobs() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_lists_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Mix, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.track == 1 && m.fxPage == 0);
    probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    CHECK(m.track == kNumTracks - 1);
    probe.Press(Button::NextTrack);
    CHECK(m.track == kNumTracks - 1 && m.fxPage == 1);
    probe.Press(Button::PrevTrack);
    probe.Press(Button::PrevTrack);
    CHECK(m.fxPage == kNumFxPages - 1);
    probe.Press(Button::ViewSound);
    probe.Press(Button::NextTrack);
    CHECK(m.track == 0, "elsewhere the sides are the tracks");

    // The smallest report of the MK3 is 0.0025. RATE used to move with each one.
    const auto reports = [&](int knob, int count, float way) {
        for (int i = 0; i < count; ++i) probe.Turn(knob, 0.0025f * way);
    };
    m.overlay.store(uint8_t(Overlay::Transport));
    app.pattern_.repeat.rate = RepeatRate(2);
    reports(4, 20, 1.0f);
    CHECK(int(app.pattern_.repeat.rate) == 2);
    reports(4, 8, 1.0f);
    CHECK(int(app.pattern_.repeat.rate) == 3);
    reports(4, 10, -1.0f);
    CHECK(int(app.pattern_.repeat.rate) == 3, "back begins anew");
    reports(4, 18, -1.0f);
    CHECK(int(app.pattern_.repeat.rate) == 2);
    probe.Turn(4, 0.05f);
    probe.Turn(7, 0.02f);
    CHECK(int(app.pattern_.repeat.rate) == 2 && m.stripMode == int(StripMode::Pitch), "each knob has its own way to go");
    m.overlay.store(uint8_t(Overlay::Pad));
    for (int knob : {0, 1, 2, 4}) {
        const auto value = [&] {
            return knob == 0 ? int(app.brain_.root) : knob == 1 ? int(app.brain_.scale) : knob == 2 ? int(app.brain_.chord) : int(m.octave);
        };
        const int before = value();
        reports(knob, 10, 1.0f);
        CHECK(value() == before, "knob %d", knob);
        reports(knob, 18, 1.0f);
        CHECK(value() == before + 1, "knob %d: %d", knob, value());
    }
    const auto engine = [&] { return int(m.engine[0]); };
    const int first = engine();
    probe.Turn(7, 0.07f);
    CHECK(engine() != first);
    probe.Turn(7, -0.07f);
    CHECK(engine() == first, "and back");
}

// The 4D encoder on SEQ: up and down are the rows, held it opens the sounds, and one hears the step one comes to.
void AppProbe::TestSeqEncoder() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_rows_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Seq, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const int octave = m.octave;
    probe.Press(Button::OctaveDown);
    CHECK(m.track == 1 && m.octave == octave);
    probe.Press(Button::OctaveUp);
    probe.Press(Button::OctaveUp);
    CHECK(m.track == kNumTracks - 1 && m.octave == octave, "round");
    probe.Press(Button::OctaveDown);
    CHECK(m.track == 0);
    probe.Press(Button::PageNext);
    CHECK(m.octave == octave + 1 && Notice(int(m.notice)) == Notice::Octave);
    probe.Press(Button::PagePrev);
    probe.Press(Button::ViewSound);
    probe.Press(Button::OctaveUp);
    CHECK(m.track == 0 && m.octave == octave + 1, "elsewhere they are the octave");
    probe.Press(Button::OctaveDown);
    probe.Press(Button::ViewSeq);

    probe.HoldEncoder(400);
    CHECK(Overlay(int(m.overlay)) == Overlay::Browser && !app.pick_.open, "held: the sounds");
    probe.Press(Button::NavPush, false);
    CHECK(Overlay(int(m.overlay)) == Overlay::Browser, "and they stay");
    probe.Press(Button::ViewSeq);

    SeqTrackPattern& track = app.pattern_.tracks[0];
    track = SeqTrackPattern{};
    track.steps[1].active = true;
    track.steps[1].note = 40;
    track.steps[1].gate = kGateUnits * 2;
    app.PublishPattern();
    app.SelectStep(0, 0);
    app.EndDrum();
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.selectedStep[0] == 1 && app.drum_.on && app.drum_.notes[0] == 40 && app.drum_.track == 0);
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(app.drum_.off - std::chrono::steady_clock::now());
    CHECK(left.count() > 100 && left.count() < 1000, "for as long as it sounds in the pattern: %d ms", int(left.count()));
    CHECK(app.drum_.count == 1);
    StepNote fifth;
    fifth.note = 47;
    fifth.gate = kGateUnits / 4;
    CHECK(AddNote(track.steps[1], fifth));
    app.SelectStep(0, 0);
    app.EndDrum();
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(app.drum_.count == 2 && app.drum_.notes[0] == 40 && app.drum_.notes[1] == 47, "the whole chord");
    CHECK(app.drum_.off - std::chrono::steady_clock::now() > std::chrono::milliseconds(100), "as long as the longest note");
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.selectedStep[0] == 2 && !app.drum_.on, "an empty step");
    m.notice.store(uint8_t(Notice::None));
    probe.Turn(4, 0.1f);
    CHECK(Notice(int(m.notice)) == Notice::NoNote, "NOTE LENGTH does nothing one could hear");
    app.SelectStep(0, 1);
    m.notice.store(uint8_t(Notice::None));
    probe.Turn(4, -0.1f);
    CHECK(Notice(int(m.notice)) == Notice::None && track.steps[1].gate != kGateUnits * 2);
    app.SelectStep(0, 2);
    app.pattern_.playing = true;
    app.PublishPattern();
    probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    CHECK(m.selectedStep[0] == 1 && !app.drum_.on, "the pattern plays it already");

    // Four pages: the arrows turn them, and say where one is.
    app.pattern_.playing = false;
    track.length = 60;
    app.PublishPattern();
    for (int i = 0; i < 3; ++i) probe.Press(Button::PageNext);
    CHECK(m.seqPage == 3 && Notice(int(m.notice)) == Notice::Steps && m.octave == octave);
}

// The 4D encoder and the pads stop at LENGTH.
void AppProbe::TestAfterEnd() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_end_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Seq, Overlay::None, PadMode::Step, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    SeqTrackPattern& track = app.pattern_.tracks[0];
    track = SeqTrackPattern{};
    track.length = 8;
    app.PublishPattern();
    app.SelectStep(0, 0);
    for (int i = 0; i < 7; ++i) probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.selectedStep[0] == 7);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.selectedStep[0] == 0, "round again");
    probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    CHECK(m.selectedStep[0] == 7);
    probe.Turn(0, 1.0f);
    CHECK(m.selectedStep[0] == 7, "the knob");
    CHECK(Notice(int(m.notice)) != Notice::AfterEnd);
    const int revision = int(app.pattern_.revision);
    probe.Hit(8);
    probe.Release(8);
    probe.Send(InputEvent::Type::StepToggle, 12, 1.0f);
    CHECK(!track.steps[8].active && !track.steps[12].active && m.selectedStep[0] == 7 && int(app.pattern_.revision) == revision);
    CHECK(Notice(int(m.notice)) == Notice::AfterEnd);
    probe.Hit(6);
    probe.Release(6);
    CHECK(track.steps[6].active && m.selectedStep[0] == 6);
    track.length = 1;
    app.PublishPattern();
    app.ServicePage();
    CHECK(m.selectedStep[0] == 0);
    probe.Turn(0, 0.5f);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(m.selectedStep[0] == 0, "a pattern of one step");
}

// The page of the engines: held with the 4D encoder, or opened with ENGINE and PLUG-IN.
void AppProbe::TestEnginePopup() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_engines_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Sound, Overlay::None, PadMode::Step, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto page = [&] { return Overlay(m.overlay.load()); };
    const auto engine = [&] { return EngineId(m.engine[0].load()); };
    const auto turn = [&](float by) { probe.Send(InputEvent::Type::NavTurn, 0, by); };
    const auto letGo = [&] { probe.Press(Button::NavPush, false); };
    const auto key = [&](int i) { probe.Press(Button(int(Button::Action1) + i)); };
    const auto undos = [&] { return app.soundHistory_[0].UndoCount(); };
    CHECK(engine() == EngineId::DaisyVa);

    // Too short, and a turn that slips in does nothing.
    const float shape = app.Knob(0, 0);
    probe.HoldEncoder(300);
    CHECK(page() == Overlay::None);
    turn(1.0f);
    CHECK(app.Knob(0, 0) == shape);
    letGo();
    CHECK(page() == Overlay::Browser, "a short push on SOUND opens the sounds");
    probe.Press(Button::Browser);

    // Held: hear one, and let go to take it. That is one step for UNDO.
    probe.HoldEncoder(400);
    CHECK(page() == Overlay::Engines && m.pickHeld);
    turn(1.0f);
    CHECK(engine() == EngineId::Plaits && undos() == 0);
    CHECK(app.CollectProject().tracks[0].engine == EngineId::DaisyVa, "only tried, so not in the project");
    const uint32_t revision = app.pattern_.revision;
    probe.Hit(3);
    probe.Release(3);
    CHECK(app.pattern_.revision == revision, "the pads play, although they are steps");
    probe.Press(Button::Play);
    CHECK(page() == Overlay::Engines && app.pattern_.playing);
    probe.Press(Button::Stop);
    turn(1.0f);
    letGo();
    CHECK(page() == Overlay::None && engine() == EngineId::MsfaDx7 && undos() == 1);
    key(3);
    CHECK(engine() == EngineId::DaisyVa && undos() == 0);

    // CANCEL and any other button leave the track as it was, with its knobs.
    probe.Turn(0, 0.2f);
    const float knob = app.Knob(0, 0), cutoff = app.Knob(0, kCutoff);
    const int before = undos();
    const auto same = [&] {
        return engine() == EngineId::DaisyVa && app.Knob(0, 0) == knob && app.Knob(0, kCutoff) == cutoff && undos() == before;
    };
    probe.Press(Button::Engine);
    CHECK(page() == Overlay::Engines && !m.pickHeld);
    probe.Turn(4, 0.3f);
    CHECK(app.Knob(0, 0) != knob, "knob 5 is the first of the engine");
    probe.Turn(0, 0.3f);
    turn(1.0f);
    probe.Turn(4, 0.3f);
    key(3);
    CHECK(page() == Overlay::None && same());
    probe.HoldEncoder(400);
    turn(1.0f);
    probe.Press(Button(int(Button::Track1) + 1));
    CHECK(page() == Overlay::None && m.track == 1 && same(), "and the button does what it does");
    letGo();
    CHECK(page() == Overlay::None && m.engine[1] == uint8_t(app.seenSound_[1].engine));
    probe.Press(Button::Track1);
    key(1);
    turn(1.0f);
    probe.Press(Button::Engine);
    CHECK(page() == Overlay::None && same(), "PLUG-IN closes what it opens");
    key(1);
    turn(1.0f);
    key(0);
    CHECK(page() == Overlay::Browser && same());
    probe.Press(Button::Engine);
    CHECK(page() == Overlay::Engines, "from one to the other");
    probe.Press(Button::Browser);
    CHECK(page() == Overlay::Browser);
    probe.Press(Button::Browser);

    // Back to the one from before is no change. The encoder also moves to the sides.
    key(1);
    turn(1.0f);
    turn(-1.0f);
    probe.Press(Button::NavPush);
    CHECK(page() == Overlay::None && same());
    key(1);
    probe.Press(Button::OctaveDown);
    CHECK(EngineId(m.pickChoice.load()) == EngineId::Sampler && same(), "it has no file, so the old one stays");
    probe.Press(Button::NextTrack);
    CHECK(EngineId(m.pickChoice.load()) == EngineId::Sampler && m.track == 0, "DRUM is only for old songs");
    probe.Press(Button::OctaveUp);
    probe.Press(Button::PrevTrack);
    CHECK(engine() == EngineId::Poly);
    probe.Press(Button::OctaveUp);
    CHECK(engine() == EngineId::Poly, "nothing above it");

    // Taking SF2 without a file leads to its sounds, which bring one.
    probe.Press(Button::OctaveDown);
    CHECK(EngineId(m.pickChoice.load()) == EngineId::SoundFont && same());
    probe.Press(Button::NavPush);
    const BrowserState& sounds = app.sampler_.browser;
    CHECK(page() == Overlay::Browser && sounds.tab == BrowserState::All &&
          browser::FilterEngine(sounds.filter) == EngineId::SoundFont && sounds.count > 0 && same());
    CHECK(app.audition_.wanted, "its first sound is heard at once");
    probe.Press(Button::Browser);

    // A track of an old song shows its DRUM, and keeps it when that is taken.
    app.SetEngine(0, EngineId::DaisyDrum);
    app.KeepSounds(nullptr);
    key(1);
    CHECK(engines::Offered(EngineId(m.pickBefore.load())) == kNumEngines);
    probe.Press(Button::NavPush);
    CHECK(page() == Overlay::None && engine() == EngineId::DaisyDrum);
    key(3);
    CHECK(same());

    // In SEQ a push is a step, when it is let go. A held one is not.
    probe.Press(Button::ViewSeq);
    const int step = m.selectedStep[0];
    const bool active = app.pattern_.tracks[0].steps[step].active;
    probe.HoldEncoder(400);
    CHECK(page() == Overlay::Browser, "the way to the sounds, see TestSeqEncoder");
    letGo();
    CHECK(page() == Overlay::Browser && app.pattern_.tracks[0].steps[step].active == active && same());
    probe.Press(Button::ViewSeq);
    probe.Press(Button::NavPush);
    CHECK(app.pattern_.tracks[0].steps[step].active != active);
    // Another button during the push calls it off.
    probe.HoldEncoder(100);
    probe.Press(Button::ViewSound);
    letGo();
    CHECK(page() == Overlay::None && m.view == int(View::Sound));
    // Over the page of the pads it goes back there.
    probe.Press(Button::PadMode);  // the first tap only changes the pads
    probe.Press(Button::PadMode);
    CHECK(page() == Overlay::Pad);
    probe.HoldEncoder(400);
    CHECK(page() == Overlay::Engines);
    letGo();
    CHECK(page() == Overlay::Pad);
}

// UNDO loads the file again that was on the track. There is room for one of them only.
static void TestUndoFiles() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_undo_files_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(folder);
    constexpr uint32_t kFrames = 100000;
    WriteLevelWav(folder / "1_up.wav", 12000, kFrames);
    WriteLevelWav(folder / "2_down.wav", -12000, kFrames);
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
        CHECK(InTime(done, 6000), "timed out: %s", what);
    };
    const auto hear = [&](const char* what, float sign) {
        for (int i = 0; i < 200; ++i) {
            mk3.Push(InputEvent::Type::NoteOn, 48, 1.0f);
            for (int k = 0; k < 40; ++k) {
                if (last * sign > 0.1f) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }
        CHECK(false, "never heard: %s", what);
    };
    const auto key = [&](bool redo) {
        if (redo) mk3.Press(Button::Shift);
        mk3.Press(Button::Action4);
        if (redo) mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    };
    mk3.Press(Button::ViewSampler);
    waitFor("the first file", [&] {
        if (mk3.engine == int(EngineId::Sampler)) return true;
        mk3.Press(Button::NavPush);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        return false;
    });
    hear("the first file", 1.0f);
    waitFor("one step", [&] { return mk3.key[3] == ActionKey::Ready; });
    mk3.Push(InputEvent::Type::NavTurn, 0, 1.0f);
    mk3.Press(Button::NavPush);
    hear("the second file", -1.0f);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    key(false);
    hear("the first file again", 1.0f);
    key(false);
    waitFor("the engine from before", [&] { return mk3.engine == int(EngineId::DaisyVa) && mk3.key[3] == ActionKey::Off; });
    key(true);
    waitFor("the sampler", [&] { return mk3.engine == int(EngineId::Sampler); });
    hear("the first file, done again", 1.0f);
    key(true);
    hear("the second file, done again", -1.0f);
    key(false);  // back and forth, faster than a file loads
    key(false);
    key(true);
    hear("the first file at last", 1.0f);
    app->Stop();
    running = false;
    audio.join();
    app.reset();
    RemoveAll(folder);
}

// A new step gets the note that was played last on its track.
void AppProbe::TestNewSteps() {
    const std::string folder =
        (std::filesystem::temp_directory_path() / ("monad_steps_" + std::to_string(std::random_device()()))).u8string();
    AppProbe probe({View::Seq, Overlay::None, PadMode::Step, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    app.NewProject();
    if (m.asked != uint8_t(Action::None)) app.NewProject();
    probe.Press(Button::ViewSeq);
    if (PadMode(m.padMode.load()) != PadMode::Step) probe.Press(Button::StepMode);  // or it would bring the notes back
    app.SetEngine(0, EngineId::DaisyDrum);
    app.KeepHistory(nullptr);
    SeqTrackPattern& track = app.pattern_.tracks[0];
    const auto tap = [&](int step) {
        probe.Hit(step);
        probe.Release(step);
    };
    const auto play = [&](int pad) {  // PAD MODE, a pad, and STEP again
        probe.Press(Button::PadMode);
        tap(pad);
        probe.Press(Button::StepMode);
    };
    const auto title = [&] {
        UiState s;
        app.ReadUi(s);
        return std::string(seq::TitleOf(s, 0).detail);
    };
    enum { kKick = 36, kSnare = 38, kHat = 41 };

    // Before anything was played: as the step is. That is a kick.
    CHECK(title() == "new steps: KICK", "%s", title().c_str());
    tap(0);
    CHECK(track.steps[0].active && track.steps[0].note == 48);
    CHECK(title() == "KICK", "%s", title().c_str());
    play(0);
    CHECK(app.NewNote(0) == kKick && title() == "KICK", "the same drum in another octave: %s", title().c_str());

    play(2);
    CHECK(title() == "KICK   new steps: SNARE", "the chosen step, and what comes: %s", title().c_str());
    tap(4);
    tap(12);
    CHECK(track.steps[4].note == kSnare && track.steps[12].note == kSnare && track.steps[0].note == 48);
    CHECK(title() == "SNARE", "%s", title().c_str());
    play(5);
    tap(4);  // removes it
    CHECK(!track.steps[4].active && title() == "new steps: CH HAT", "%s", title().c_str());
    tap(4);
    CHECK(track.steps[4].active && track.steps[4].note == kHat, "a removed step is a new one too");
    app.Undo(0);
    app.Undo(0);
    CHECK(track.steps[4].active && track.steps[4].note == kSnare, "undo knows the note from before");

    // The push of the 4D encoder and the keys of a computer follow the same rule.
    app.SelectStep(0, 6);
    probe.Press(Button::NavPush);
    CHECK(track.steps[6].active && track.steps[6].note == kHat);
    probe.Send(InputEvent::Type::NoteOn, 60, 0.8f);
    app.SelectStep(0, 7);
    probe.Press(Button::NavPush);
    CHECK(track.steps[7].note == 60);

    // On the Step page an empty step shows the note it would get, and the NOTE knob chooses another one for it.
    app.SelectStep(0, 9);
    probe.Press(Button::Events);
    UiState s;
    app.ReadUi(s);
    CHECK(s.overlay == Overlay::Step && std::string(step::KnobOf(s, 0).text) == "KICK", "%s", step::KnobOf(s, 0).text);
    CHECK(probe.Panel().seqStepNote == 60, "and so does the light of its pad");
    probe.Turn(0, 0.05f);
    const int chosen = track.steps[9].note;
    CHECK(chosen > 60 && !track.steps[9].active, "from what was shown, not from the old note: %d", chosen);
    probe.Press(Button::NavPush);
    CHECK(track.steps[9].active && track.steps[9].note == chosen);
    probe.Turn(0, 0.05f);
    CHECK(track.steps[9].note > chosen && app.NewNote(0) == chosen, "a step that exists is only corrected");
    probe.Press(Button::Events);

    // Every track has its own, and a drum is no note for another engine.
    probe.Press(Button(int(Button::Track1) + 1));
    CHECK(app.NewNote(1) == -1);
    tap(3);
    CHECK(app.pattern_.tracks[1].steps[3].note == 48);
    probe.Press(Button::Track1);
    play(2);
    CHECK(app.NewNote(0) == kSnare);
    while (m.engine[0] != uint8_t(EngineId::DaisyVa)) app.CycleEngine();
    CHECK(app.NewNote(0) == -1);
    app.SetEngine(0, EngineId::DaisyDrum);
    CHECK(app.NewNote(0) == kSnare, "it comes back with the drums");

    // EUCLID: what was there keeps its notes, also after turning up and back.
    for (SeqStep& step : track.steps) step = {};
    for (const int i : {0, 4, 8, 12}) track.steps[i].active = true, track.steps[i].note = uint8_t(60 + i);
    track.length = 16;
    track.euclidK = 4;
    track.euclidRotate = 0;
    app.PublishPattern();
    app.KeepHistory(nullptr);
    probe.Press(Button::ViewSeq);
    play(5);
    const SeqTrackPattern melody = track;
    while (track.euclidK < 8) probe.Turn(6, 0.03f);
    for (int i = 0; i < 16; ++i) {
        const SeqStep& step = track.steps[i];
        CHECK(step.active == (i % 2 == 0), "step %d", i);
        CHECK(!step.active || step.note == (melody.steps[i].active ? 60 + i : kHat), "step %d: %d", i, step.note);
    }
    while (track.euclidK > 3) probe.Turn(6, -0.03f);
    while (track.euclidK < 4) probe.Turn(6, 0.03f);
    CHECK(SamePattern(track, melody), "nothing is lost on the way");
    while (track.euclidK < 8) probe.Turn(6, 0.03f);
    play(2);  // another drum: what EUCLID has made with the hi-hat stays
    while (track.euclidK < 16) probe.Turn(6, 0.03f);
    CHECK(track.steps[2].note == kHat && track.steps[4].note == 64 && track.steps[1].note == kSnare);

    // VARIATION
    int added = 0;
    for (int i = 0; i < 40; ++i) {
        const SeqTrackPattern before = track;
        probe.Press(Button::Variation);
        for (int n = 0; n < 16; ++n) {
            const bool isNew = track.steps[n].active && !before.steps[n].active;
            added += isNew;
            CHECK(track.steps[n].note == (isNew ? int(kSnare) : int(before.steps[n].note)), "step %d", n);
        }
    }
    CHECK(added > 0);

    app.ApplyProject(app.CollectProject());
    CHECK(app.NewNote(0) == -1, "another song starts afresh");

    // A kit starts with its kick, and then takes the drum of the pad, whatever the octave is.
    probe.Press(Button(int(Button::Track1) + 3));
    app.SetEngine(3, EngineId::Kit);
    SeqTrackPattern& kit = app.pattern_.tracks[3];
    for (SeqStep& step : kit.steps) step = {};
    probe.Press(Button::StepMode);
    if (PadMode(m.padMode.load()) != PadMode::Step) probe.Press(Button::StepMode);
    tap(1);
    CHECK(kit.steps[1].active && kit.steps[1].note == 36, "%d", kit.steps[1].note);
    play(6);
    tap(2);
    CHECK(kit.steps[2].active && kit.steps[2].note == 42, "%d", kit.steps[2].note);
}

// Presses that once left a beginner somewhere else than expected, see docs/WORKFLOWS.md.
void AppProbe::TestTraps() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_traps_" + std::to_string(std::random_device()()));
    const auto relaxed = std::memory_order_relaxed;
    const auto shown = [](AppProbe& probe) {
        UiState s;
        probe.app->ReadUi(s);
        return s;
    };
    {
        AppProbe probe({View::Sound, Overlay::None, PadMode::Pad, 0}, folder.u8string());
        App& app = *probe.app;
        App::Model& m = app.model_;
        const auto page = [&] { return Overlay(m.overlay.load(relaxed)); };

        // Each engine has its own filter. DRUM starts with an open one, whatever the bass before it had.
        app.SetKnob(0, kCutoff, 0.2f);
        const int first = m.engine[0];
        while (m.engine[0] != uint8_t(EngineId::Kit)) app.CycleEngine();
        for (const int slot : {int(kCutoff), int(kReso), int(kDecay)})
            CHECK(app.Knob(0, slot) == app.EngineDefault(0, EngineId::Kit, slot), "knob %d", slot);
        const float send = app.Knob(0, kFxSend);
        app.SetKnob(0, kCutoff, 0.7f);
        while (m.engine[0] != first) app.CycleEngine();
        CHECK(app.Knob(0, kCutoff) == 0.2f && app.Knob(0, kFxSend) == send);
        while (m.engine[0] != uint8_t(EngineId::Kit)) app.CycleEngine();
        CHECK(app.Knob(0, kCutoff) == 0.7f);

        // NOTE REPEAT closes the page that it opened, and no other.
        probe.Press(Button::NoteRepeat);
        CHECK(page() == Overlay::Transport && app.pattern_.repeat.enabled);
        probe.Press(Button::NoteRepeat);
        CHECK(page() == Overlay::None && !app.pattern_.repeat.enabled);
        probe.Press(Button::NoteRepeat);
        probe.Press(Button::Tempo);
        probe.Press(Button::NoteRepeat);
        CHECK(page() == Overlay::Transport && !app.pattern_.repeat.enabled, "TEMPO was opened by its own button");
        probe.Press(Button::Tempo);

        // Keys play. They write only where a step was chosen on purpose.
        const auto note = [&](int n) { probe.Send(InputEvent::Type::NoteOn, n, 0.8f); };
        probe.Press(Button::ViewSeq);
        app.SelectStep(0, 5);
        const uint32_t revision = app.pattern_.revision;
        note(70);
        CHECK(app.pattern_.revision == revision, "playing along changes nothing");
        probe.Press(Button::Rec);
        note(71);
        CHECK(app.pattern_.revision == revision, "REC is for the pads");
        app.pattern_.playing = true;
        note(72);
        CHECK(app.pattern_.revision == revision, "also while it plays");
        app.pattern_.playing = false;
        probe.Press(Button::Rec);

        // COPY of a scene copies no patterns, and says so until the time is over.
        probe.Press(Button::Select);
        for (int i = 1; i < kNumScenes; ++i) app.ClearScene(i);  // so that there is room
        app.StoreScene(0);
        app.CopyScene();
        const UiState s = shown(probe);
        CHECK(s.notice == Notice::SamePatterns && s.noticeScene == 0);
        app.noticeEnds_ = {};
        app.ServiceNotice();
        CHECK(shown(probe).notice == Notice::None);
        probe.Press(Button::Select);
        CHECK(page() == Overlay::None);

        // SHIFT + FILE saves and stays. The title says how it went.
        app.loader_.Start();
        const auto save = [&] {
            probe.Press(Button::Shift);
            probe.Press(Button::File);
            probe.Press(Button::Shift, false);
        };
        const auto wait = [&] {
            for (int i = 0; i < 4000 && app.projectBusy_; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                app.ServiceProjects();
            }
            CHECK(!app.projectBusy_, "timed out: saving");
        };
        save();
        CHECK(page() == Overlay::None && shown(probe).notice == Notice::Saving);
        wait();
        CHECK(page() == Overlay::None && shown(probe).notice == Notice::Saved && app.projectName_[0]);
        probe.Press(Button::File);
        save();
        CHECK(page() == Overlay::File && shown(probe).notice != Notice::Saving, "that page says it itself");
        wait();

        // NEW starts where its first notes go.
        probe.Press(Button(int(Button::Track1) + 6));
        app.NewProject();
        if (m.asked != uint8_t(Action::None)) app.NewProject();
        CHECK(m.track == 0 && !TrackPatternHasSteps(app.pattern_.tracks[6]));
        app.loader_.Stop();
    }
    {  // A card that cannot be written: only then the page opens, because it says why.
        std::ofstream(folder / "file") << "not a folder";
        AppProbe probe({View::Mix, Overlay::None, PadMode::Pad, 0}, (folder / "file").u8string());
        App& app = *probe.app;
        app.loader_.Start();
        probe.Press(Button::Shift);
        probe.Press(Button::File);
        CHECK(app.model_.overlay == uint8_t(Overlay::None));
        for (int i = 0; i < 4000 && app.projectBusy_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            app.ServiceProjects();
        }
        CHECK(app.model_.overlay == uint8_t(Overlay::File) && app.sampler_.project.status == ProjectState::Status::Error);
        CHECK(shown(probe).notice == Notice::None);
        app.loader_.Stop();
    }
    std::filesystem::remove_all(folder);
}

// With names of tests, only those run.
// The sound page: a sound is put on the track to be heard, and only USE IT keeps it.
// The 4D encoder on SOUND: turning brings up the sounds, and to a side the right screen shows which track it is now.
void AppProbe::TestSoundEncoder() {
    AppProbe probe;
    App& app = *probe.app;
    const auto shown = [&] {
        UiState s;
        app.ReadUi(s);
        return s.tracksShown;
    };
    const auto overlay = [&] { return Overlay(app.model_.overlay.load()); };
    const auto knobs = [&] {
        std::vector<float> v{float(app.model_.engine[0].load())};
        for (int p = 0; p < kNumParams; ++p) v.push_back(app.model_.params[0][p].load());
        return v;
    };
    const auto rest = [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        app.ServiceSounds();
    };
    probe.Press(Button::ViewSound);
    CHECK(!shown());
    probe.Press(Button::NextTrack);
    CHECK(app.model_.track == 1 && shown());
    probe.Press(Button::PrevTrack);
    probe.Press(Button::PrevTrack);
    CHECK(app.model_.track == kNumTracks - 1 && shown(), "round the end");
    app.ServiceNotice();
    CHECK(shown(), "for a while");
    app.tracksEnd_ = {};
    app.ServiceNotice();
    CHECK(!shown() && app.model_.track == kNumTracks - 1);

    // Knobs 5 to 8 and their keys are about the picture of the sound. Knobs 1 to 4 are on the other screen.
    probe.Press(Button::NextTrack);
    probe.Send(InputEvent::Type::EncoderTouch, 0, 1.0f);
    CHECK(app.model_.track == 0 && shown());
    probe.Send(InputEvent::Type::EncoderTouch, 0, 0.0f);
    probe.Send(InputEvent::Type::EncoderTouch, 4, 1.0f);
    CHECK(!shown());
    probe.Send(InputEvent::Type::EncoderTouch, 4, 0.0f);
    probe.Press(Button::ViewSeq);
    probe.Press(Button::NextTrack);
    CHECK(app.model_.track == 1 && !shown(), "SEQ shows them anyway");
    probe.Press(Button::PrevTrack);
    probe.Press(Button::ViewSound);

    // Turning opens the page and changes no knob.
    const std::vector<float> before = knobs();
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(overlay() == Overlay::Browser && knobs() == before);
    rest();
    CHECK(app.audition_.pending && knobs() != before, "the marked sound is heard");
    probe.Press(Button::Browser);
    CHECK(overlay() == Overlay::None && knobs() == before, "closing brings the old one back");

    // Once the track has a sound with a name, the first click is the next one in the list.
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    rest();
    probe.Press(Button::NavPush);
    const int at = app.SelectedEntry();
    const std::vector<float> taken = knobs();
    if (overlay() == Overlay::Browser) probe.Press(Button::Browser);
    CHECK(app.soundName_[0][0] && knobs() == taken);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(overlay() == Overlay::Browser && app.SelectedEntry() == at + 1);
    probe.Send(InputEvent::Type::NavTurn, 0, -1.0f);
    CHECK(app.SelectedEntry() == at);
    rest();
    probe.Press(Button::Browser);
    CHECK(knobs() == taken);

    // A page without anything to turn stays, and so does what is under it.
    for (const Button view : {Button::ViewSound, Button::ViewSeq, Button::ViewMix}) {
        probe.Press(view);
        probe.Press(Button::Pattern);
        const int step = app.model_.selectedStep[0], fx = app.model_.fxPage;
        probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
        CHECK(overlay() == Overlay::Pattern && knobs() == taken && app.model_.selectedStep[0] == step && app.model_.fxPage == fx);
        probe.Press(Button::Pattern);
    }
}

void AppProbe::TestSoundPage() {
    AppProbe probe;
    App& app = *probe.app;
    const auto knobs = [&] {
        std::vector<float> v{float(app.model_.engine[0].load())};
        for (int p = 0; p < kNumParams; ++p) v.push_back(app.model_.params[0][p].load());
        return v;
    };
    const auto turn = [&](float direction) {  // and wait until it has rested
        probe.Send(InputEvent::Type::NavTurn, 0, direction);
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        app.ServiceSounds();
    };
    const auto key = [&](int i) { probe.Press(Button(int(Button::Action1) + i)); };
    const std::vector<float> before = knobs();
    probe.Press(Button::Browser);
    CHECK(app.sampler_.browser.tab == BrowserState::All, "the track has none of the sounds");
    turn(1.0f);
    const std::vector<float> first = knobs();
    CHECK(app.audition_.pending && first != before, "tried out");
    ProjectData saved = app.CollectProject();
    CHECK(saved.tracks[0].sound[0] == 0, "a sound that is only tried out is not saved");
    key(2);  // UNDO
    CHECK(!app.audition_.pending && knobs() == before);

    turn(1.0f);
    probe.Press(Button::Browser);
    CHECK(knobs() == before, "leaving brings the old sound back");

    probe.Press(Button::Browser);
    turn(-1.0f);
    probe.Press(Button(int(Button::Track1) + 1));
    CHECK(knobs() == before, "so does another track");
    probe.Press(Button::Track1);

    turn(1.0f);
    const std::vector<float> chosen = knobs();
    key(0);  // USE IT, which closes the page
    CHECK(app.model_.overlay == uint8_t(Overlay::None) && knobs() == chosen && app.soundName_[0][0]);
    saved = app.CollectProject();
    CHECK(std::strcmp(saved.tracks[0].sound, app.soundName_[0]) == 0);

    // SAVE MINE asks for a name, FAVOURITE and DELETE work on the MINE tab, and it all comes back.
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_sounds_test_" + std::to_string(std::random_device()()));
    const std::string where = folder.u8string();
    const std::vector<float> mine = knobs();
    const auto onCard = [&](AppProbe& other) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        other.app->SetSoundFolder(where);
        return other.app->mine_.sounds.size();
    };
    app.loader_.SetSoundFolder(where);
    app.loader_.Start();
    probe.Press(Button::Browser);
    key(1);  // SAVE MINE
    CHECK(app.model_.overlay == uint8_t(Overlay::Name) && app.sampler_.naming.saving);
    key(0);  // OK: the name of a factory sound is taken
    CHECK(app.model_.overlay == uint8_t(Overlay::Name) && app.sampler_.naming.message[0]);
    StartName(app.sampler_.naming, "Night One", "");
    app.sampler_.naming.saving = true;
    key(0);
    CHECK(app.model_.overlay == uint8_t(Overlay::Browser) && app.sampler_.browser.tab == BrowserState::Mine);
    CHECK(app.mine_.sounds.size() == 1 && app.mine_.sounds[0].name == "Night One" && knobs() == mine);
    {
        AppProbe other;
        CHECK(onCard(other) == 1 && other.app->mine_.sounds[0].engine == app.mine_.sounds[0].engine);
        CHECK(WriteSounds(other.app->mine_) == WriteSounds(app.mine_));
    }
    probe.Press(Button::PrevTrack);
    while (app.sampler_.browser.tab != BrowserState::Kits) probe.Press(Button::PrevTrack);
    turn(-1.0f);
    probe.Press(Button::Shift);
    key(0);  // FAVOURITE
    probe.Press(Button::Shift, false);
    CHECK(app.favourites_.size() == 1 && app.SoundCount(BrowserState::Mine) == 2);
    while (app.sampler_.browser.tab != BrowserState::Mine) probe.Press(Button::NextTrack);
    for (int i = 0; i < 4; ++i) turn(-1.0f);
    probe.Press(Button::Shift);
    key(1);  // DELETE asks first
    CHECK(app.mine_.sounds.size() == 1);
    key(1);
    probe.Press(Button::Shift, false);
    CHECK(app.mine_.sounds.empty() && app.SoundCount(BrowserState::Mine) == 1);
    CHECK(app.audition_.wanted, "the next one is highlighted now");
    {
        AppProbe other;
        CHECK(onCard(other) == 0 && other.app->favourites_ == app.favourites_);
    }
    app.loader_.Stop();
    std::filesystem::remove_all(folder);
}

// KIND and ENGINE choose together, and the page opens on what the track has.
void AppProbe::TestSoundKinds() {
    AppProbe probe;
    App& app = *probe.app;
    BrowserState& b = app.sampler_.browser;
    size_t inKinds = 0;
    for (int tab = BrowserState::Kits; tab <= BrowserState::Start; ++tab) {
        CHECK(browser::TabOfCategory(browser::TabName(tab)) < 0, "a category is in small letters");
        inKinds += app.SoundsOfTab(tab).size();
        CHECK(app.SoundCount(tab) > 0, "%s is empty", browser::TabName(tab));
    }
    CHECK(inKinds == app.factory_.sounds.size() && app.SoundsOfTab(BrowserState::All).size() == inKinds);
    CHECK(browser::TabOfCategory("bass") == BrowserState::Bass && browser::TabOfCategory("bas") < 0 &&
          browser::TabOfCategory("basses") < 0 && browser::TabOfCategory("") < 0);

    probe.Press(Button::Browser);
    app.SetSoundTab(BrowserState::Bass);
    const auto isOf = [&](EngineId engine) {
        for (const Sound* s : app.SoundsOfTab(b.tab))
            if (s->engine != engine || s->category != "bass") return false;
        return app.SoundCount(b.tab) > 0;
    };
    CHECK(!isOf(EngineId::Poly));
    const auto turn = [&](int slot, float change) { probe.Send(InputEvent::Type::EncoderTurn, uint8_t(slot), change); };
    while (browser::FilterEngine(b.filter) != EngineId::Poly) turn(browser::kEngine, 0.026f);
    CHECK(b.tab == BrowserState::Bass && isOf(EngineId::Poly) && b.count == app.SoundCount(b.tab));
    // A sound of this engine stays highlighted when the others come back.
    app.SelectSound(2);
    const Sound* const chosen = app.SoundsOfTab(b.tab)[size_t(app.SelectedEntry())];
    app.SetSoundFilter(0);
    CHECK(app.SoundsOfTab(b.tab)[size_t(app.SelectedEntry())] == chosen);
    // Only the kinds that the engine has.
    while (browser::FilterEngine(b.filter) != EngineId::Kit) app.SetSoundFilter(b.filter + 1);
    CHECK(app.SoundCount(b.tab) == 0 && b.rowCount == 0 && b.name[0] == 0 && !(b.filled >> BrowserState::Bass & 1));
    probe.Press(Button::PrevTrack);
    CHECK(b.tab == BrowserState::Kits && app.SoundCount(b.tab) > 30);
    probe.Press(Button::NextTrack);
    CHECK(b.tab == BrowserState::Start);
    probe.Press(Button::Browser);

    // Another list was open: the page goes to the one of the sound.
    app.ApplySound(0, app.WithSound(app.CaptureSound(0), *chosen));
    probe.Press(Button::Browser);
    CHECK(b.tab == BrowserState::Bass && b.filter == 0 && b.name == chosen->name && b.rows[b.selectedRow].mark);
    probe.Press(Button::Browser);
    // This list has it, so it stays open.
    probe.Press(Button::Browser);
    app.SetSoundTab(BrowserState::All);
    probe.Press(Button::Browser);
    probe.Press(Button::Browser);
    CHECK(b.tab == BrowserState::All && b.name == chosen->name);

    // The first sound of a tab is highlighted when it opens. A push takes it, without waiting until it is heard.
    const auto onTrack = [&](const Sound* s) { return app.soundName_[0] == s->name && EngineId(app.model_.engine[0].load()) == s->engine; };
    const auto use = [&] {
        UiState s;
        app.ReadUi(s);
        return ActionKeyOf(s, 0).state;
    };
    app.SetSoundTab(BrowserState::Kits);
    const Sound* const kit = app.SoundsOfTab(b.tab)[size_t(app.SelectedEntry())];
    CHECK(app.SelectedEntry() == 0 && !onTrack(kit) && !app.audition_.pending, "it has to rest first");
    CHECK(use() == ActionKey::Ready);
    const auto closed = [&] { return Overlay(app.model_.overlay.load()) == Overlay::None; };
    probe.Press(Button::NavPush);
    CHECK(onTrack(kit) && !app.audition_.pending && closed(), "taken, so the page closes");
    probe.Press(Button::Browser);
    CHECK(onTrack(kit) && use() == ActionKey::Off);
    // SHIFT + BROWSER lets it be heard first.
    app.SetSoundTab(BrowserState::Bells);
    const Sound* const bell = app.SoundsOfTab(b.tab)[size_t(app.SelectedEntry())];
    probe.Press(Button::Shift);
    probe.Press(Button::Browser);
    probe.Press(Button::Shift, false);
    CHECK(onTrack(bell) && app.audition_.pending && app.audition_.hear);
    // Kept, and then USE IT on another tab.
    app.KeepSound();
    CHECK(onTrack(bell) && !app.audition_.pending);
    app.SetSoundTab(BrowserState::Organ);
    probe.Press(Button::Action1);
    CHECK(onTrack(app.SoundsOfTab(b.tab)[size_t(app.SelectedEntry())]) && !app.audition_.pending && closed());
    app.ApplySound(0, app.WithSound(app.CaptureSound(0), *chosen));
    probe.Press(Button::Browser);
    CHECK(onTrack(chosen));

    // What is highlighted is heard, whatever has moved the highlight. First KIND, past other lists.
    const auto highlighted = [&] { return app.SoundsOfTab(b.tab)[size_t(app.SelectedEntry())]; };
    const auto rest = [&] {
        CHECK(app.audition_.wanted);
        std::this_thread::sleep_for(app.audition_.due - std::chrono::steady_clock::now());
        app.ServiceSounds();
        return !app.audition_.wanted && onTrack(highlighted());
    };
    app.SetSoundTab(BrowserState::Bells);
    app.ServiceSounds();
    CHECK(onTrack(chosen), "turning past a list is quiet");
    app.SetSoundTab(BrowserState::Lead);
    CHECK(rest() && app.audition_.pending && (app.audition_.hear || app.audition_.noteOn));
    // ENGINE: only if the highlight had to move.
    const Sound* const lead = highlighted();
    int same = 1;
    while (browser::FilterEngine(same) != lead->engine) ++same;
    app.SetSoundFilter(same);
    CHECK(highlighted() == lead && !app.audition_.wanted && onTrack(lead));
    int other = 1;
    const auto has = [&](int filter) {
        for (const Sound& s : app.factory_.sounds)
            if (s.engine == browser::FilterEngine(filter) && browser::TabOfCategory(s.category.c_str()) == b.tab) return true;
        return false;
    };
    while (!has(other) || browser::FilterEngine(other) == lead->engine) ++other;
    app.SetSoundFilter(other);
    CHECK(rest() && highlighted()->engine == browser::FilterEngine(other));
    app.SetSoundFilter(0);
    // A sound that the track has already keeps the knobs that were turned.
    app.KeepSound();
    const Sound* const mine = highlighted();
    app.SetKnob(0, 0, app.Knob(0, 0) > 0.5f ? 0.1f : 0.9f);
    const float knob = app.Knob(0, 0);
    app.SetSoundTab(BrowserState::Mine);
    CHECK(app.SoundCount(b.tab) == 0 && !app.audition_.wanted, "nothing to hear");
    app.SetSoundTab(BrowserState::Lead);
    CHECK(highlighted() == mine && rest() && app.Knob(0, 0) == knob && !app.audition_.pending);
    // Leaving before it was heard, and after.
    app.SetSoundTab(BrowserState::Organ);
    probe.Press(Button::Browser);
    app.ServiceSounds();
    CHECK(onTrack(mine) && !app.audition_.wanted);
    probe.Press(Button::Browser);
    CHECK(!app.audition_.wanted && onTrack(mine), "opening the page changes nothing");
    app.SetSoundTab(BrowserState::Organ);
    CHECK(rest() && !onTrack(mine));
    probe.Press(Button::Browser);
    CHECK(onTrack(mine) && app.Knob(0, 0) == knob);
}

// Factory sounds that bring a file: from the program's own folder, or from the card if that has one of the name.
void AppProbe::TestSoundFiles() {
    const std::filesystem::path card =
        std::filesystem::temp_directory_path() / ("monad_sound_files_test_" + std::to_string(std::random_device()()));
    std::filesystem::create_directories(card / "FACTORY");
    AppProbe probe;
    App& app = *probe.app;
    BrowserState& b = app.sampler_.browser;
    app.SetSampleFolder(card.u8string());
    app.SetFactoryFolder(MONAD_FACTORY_SAMPLES);
    app.loader_.Start();
    float out[kAudioFrames * 2];
    float loudest = 0.0f;
    const auto settle = [&] {  // until the file is there and its engine plays
        for (int i = 0; i < 4000; ++i) {
            App::AudioCallback(&app, out, kAudioFrames);
            for (const float x : out) loudest = std::max(loudest, std::fabs(x));
            app.ServiceEngineSwaps();
            app.ServiceLoader();
            app.ServiceSounds();
            if (!app.loads_[0].wanted && app.loadingTrack_ < 0 && app.pendingEngine_[0] < 0 && !app.core_.SwapInFlight(0) &&
                !app.audition_.wanted && !app.audition_.hear && !app.audition_.noteOn)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    const auto engine = [&] { return EngineId(app.model_.engine[0].load()); };
    const EngineId before = engine();

    probe.Press(Button::Browser);
    app.SetSoundTab(BrowserState::Strings);
    while (browser::FilterEngine(b.filter) != EngineId::SoundFont) app.SetSoundFilter(b.filter + 1);
    CHECK(app.SoundCount(b.tab) >= 5);
    app.SelectSound(1);
    CHECK(settle() && engine() == EngineId::SoundFont && app.trackFile_[0].font && loudest > 0.01f, "it does not play");
    const std::string first = app.sources_[0].file;
    CHECK(first.compare(0, std::strlen(kFactoryPrefix), kFactoryPrefix) == 0 && app.audition_.pending);
    // Quickly through the list, and back: the file of the last one counts.
    for (int i : {1, 1, -1, 1, -1, -1}) app.SelectSound(i), app.AuditionNow(), app.ServiceLoader();
    CHECK(settle() && app.sources_[0].file == first && app.trackFile_[0].font && app.trackFile_[0].font->name.find("FACTORY") == std::string::npos);

    app.UndoSound();
    CHECK(settle() && engine() == before && !app.trackFile_[0] && !app.sources_[0].file[0]);
    app.SelectSound(1);
    CHECK(settle());
    app.UseSound();
    CHECK(settle() && !app.audition_.pending && app.sources_[0].check.known);
    probe.Press(Button::Browser);
    const std::string kept = app.sources_[0].file;
    // A synth on top of it, and back again without a file on its way.
    app.SetSoundFilter(0);
    while (browser::FilterEngine(b.filter) != EngineId::Poly) app.SetSoundFilter(b.filter + 1);
    app.SelectSound(1);
    CHECK(settle() && engine() == EngineId::Poly);
    app.UndoSound();
    CHECK(settle());
    app.SetSoundFilter(0);
    while (browser::FilterEngine(b.filter) != EngineId::SoundFont) app.SetSoundFilter(b.filter + 1);
    app.SelectSound(1);
    CHECK(settle());
    app.UseSound();
    CHECK(settle() && engine() == EngineId::SoundFont && app.trackFile_[0].font);
    CHECK(Overlay(app.model_.overlay.load()) == Overlay::None);

    // UNDO goes back to the synth from before, and REDO loads the file again. The steps do not hold it in RAM.
    app.KeepSounds(nullptr);
    const std::string last = app.sources_[0].file;
    CHECK(app.soundHistory_[0].UndoCount() > 0 && !app.seenSound_[0].loaded);
    while (app.soundHistory_[0].UndoCount() > 0) app.UndoTrackSound(false);
    CHECK(settle() && engine() == before && !app.trackFile_[0] && !app.sources_[0].file[0]);
    while (app.soundHistory_[0].RedoCount() > 0) app.UndoTrackSound(true);
    CHECK(settle() && engine() == EngineId::SoundFont && app.trackFile_[0].font && app.sources_[0].file == last);
    // The file comes while another sound is tried: that is no step, and nothing of it is saved.
    app.UndoTrackSound(false);
    app.UndoTrackSound(true);
    const int steps = app.soundHistory_[0].UndoCount();
    probe.Press(Button::Browser);
    app.SelectSound(1);
    CHECK(settle() && app.audition_.pending && app.sources_[0].file != last);
    app.KeepSounds(nullptr);
    CHECK(app.CollectProject().tracks[0].file == last, "%s", app.CollectProject().tracks[0].file);
    probe.Press(Button::Browser);
    app.KeepSounds(nullptr);
    CHECK(settle() && app.sources_[0].file == last && app.soundHistory_[0].UndoCount() == steps);

    // A project has the name and the checksum, and finds the file again.
    ProjectData project = app.CollectProject();
    const ProjectTrack& saved = project.tracks[0];
    CHECK(saved.engine == EngineId::SoundFont && saved.check.known && saved.sound[0] &&
          std::string(saved.file).compare(0, std::strlen(kFactoryPrefix), kFactoryPrefix) == 0);
    probe.Press(Button::Browser);
    CHECK(b.tab == BrowserState::Strings && b.rows[b.selectedRow].mark, "the page opens on the sound");
    // It can be saved as a sound of one's own.
    CHECK(app.CanSaveSound(0));
    Sound mine;
    mine.engine = saved.engine, mine.name = "Mine", mine.file = saved.file, mine.mono = true;
    SoundList list, again;
    list.sounds.push_back(mine);
    CHECK(ReadSounds(WriteSounds(list), again) == LoadError::None && again.sounds[0].file == mine.file && again.sounds[0].mono);
    CHECK(ReadSounds("monad-sounds 1\nsound engine=soundfont name=\"x\"\nend\n", again) == LoadError::BadProject);
    CHECK(ReadSounds("monad-sounds 1\nsound engine=soundfont name=\"x\" file=\"../x.sf2\"\nend\n", again) == LoadError::BadProject);

    // The card comes first.
    CHECK(app.loader_.PlaceOf(saved.file).path.find(MONAD_FACTORY_SAMPLES) == 0);
    std::filesystem::copy_file(std::filesystem::u8path(app.loader_.PlaceOf(saved.file).path), card / std::filesystem::u8path(saved.file));
    CHECK(app.loader_.PlaceOf(saved.file).path.find(card.u8string()) == 0);
    // A project keeps the version it was made with, also when the card has got another one since then.
    std::ofstream(card / std::filesystem::u8path(saved.file), std::ios::binary) << "another version";
    SampleLoader::Place place = app.loader_.PlaceOf(saved.file);
    CHECK(app.loader_.FindMoved(saved.file, saved.check, place) && place.path.find(MONAD_FACTORY_SAMPLES) == 0);
    // They are not in the list of files.
    app.loader_.RequestList();
    for (int i = 0; i < 1000 && app.loader_.Files().revision < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(app.loader_.Files().count == 0);

    // A file closes the page when it is on the track. The page stays for one that cannot be read, to say why.
    WriteLevelWav(card / "a_good.wav", 12000, 4800);
    std::ofstream(card / "b_bad.wav", std::ios::binary) << "not a sound";
    const auto page = [&] { return Overlay(app.model_.overlay.load()); };
    const auto files = [&] {
        for (int i = 0; i < 2000 && app.loader_.Files().count != 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        app.SetSoundTab(BrowserState::Files);
        app.RefreshFileList();
    };
    if (page() != Overlay::Browser) probe.Press(Button::Browser);
    app.loader_.RequestList();
    files();
    while (std::string(app.BrowserFile()) != "b_bad.wav") app.SelectBrowserFile(1);
    app.UseSound();
    CHECK(settle() && page() == Overlay::Browser && app.sampler_.status == SamplerState::Status::Error);
    app.SelectBrowserFile(-1);
    CHECK(std::string(app.BrowserFile()) == "a_good.wav");
    app.UseSound();
    CHECK(settle() && page() == Overlay::None && engine() == EngineId::Sampler && app.trackFile_[0].sample);
    app.loader_.Stop();
    std::filesystem::remove_all(card);
}

// MIDI export, and a pattern to a file and back into another track.
void AppProbe::TestFiles() {
    ProjectData project;
    SeqTrackPattern& pattern = project.tracks[0].patterns[0];
    pattern.steps[0].active = true;
    pattern.steps[1].active = true;
    pattern.steps[1].ratchet = 2;
    pattern.steps[2].active = true;
    pattern.steps[2].condB = 2;
    project.swing = 0.5f;
    project.bpm = 120.0f;
    CHECK(ExportParts(project).size() == 1 && ExportParts(project)[0].bars == 4);
    const std::string midi = WriteMidi(project);
    CHECK(midi.compare(0, 4, "MThd") == 0 && uint8_t(midi[11]) == 1 + kNumTracks && uint8_t(midi[13]) == 96);
    const size_t count = [&] {
        size_t n = 0;
        for (size_t at = 14; at + 8 <= midi.size(); ++n) {
            CHECK(midi.compare(at, 4, "MTrk") == 0);
            const size_t length = (size_t(uint8_t(midi[at + 6])) << 8) | uint8_t(midi[at + 7]);
            CHECK(midi.compare(at + 8 + length - 3, 3, std::string("\xFF\x2F\x00", 3)) == 0);
            at += 8 + length;
        }
        return n;
    }();
    CHECK(count == 1 + kNumTracks);
    // A chord starts at once. A later note ends the same one, and with OVERLAP no other.
    ProjectData chords;
    chords.tracks[0].engine = EngineId::Poly;
    SeqTrackPattern& held = chords.tracks[0].patterns[0];
    held.steps[0].active = held.steps[1].active = true;
    held.steps[0].gate = 64;
    AddNote(held.steps[0], {55, 90, 64, 0});
    held.steps[1].note = 55, held.steps[1].gate = 16;
    const auto has = [&](const std::string& bytes) { return WriteMidi(chords).find(bytes) != std::string::npos; };
    CHECK(has(std::string("\x00\x90\x30\x6C\x00\x90\x37\x5A\x18\x80\x37\x00\x00\x90\x37\x6C\x18\x80\x37\x00\x30\x80\x30\x00", 24)));
    held.steps[1].offset = -64;  // a quarter of a step, six ticks
    CHECK(has(std::string("\x00\x90\x37\x5A\x12\x80\x37\x00\x00\x90\x37\x6C", 12)));
    held.tight = 50;
    CHECK(has(std::string("\x00\x90\x37\x5A\x15\x80\x37\x00\x00\x90\x37\x6C", 12)));
    held.steps[1].offset = 0;
    held.overlap = false;
    CHECK(has(std::string("\x00\x90\x30\x6C\x00\x90\x37\x5A\x18\x80\x30\x00\x00\x80\x37\x00\x00\x90\x37\x6C\x18\x80\x37\x00", 24)));
    project.songChain = true;
    for (int i = 0; i < kNumScenes; ++i) project.scenes[i].inChain = i < 4;
    CHECK(ExportParts(project).size() == 4, "the four scenes of the song");

    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("monad_files_test_" + std::to_string(std::random_device()()));
    AppProbe probe;
    App& app = *probe.app;
    app.SetPatternFolder((folder / "patterns").u8string());
    app.SetExportFolder((folder / "export").u8string());
    app.loader_.Start();
    const auto settle = [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        app.ServiceFiles();
    };
    app.pattern_.tracks[0] = project.tracks[0].patterns[0];
    app.PublishPattern();
    app.SavePatternFile();
    settle();
    CHECK(std::filesystem::exists(folder / "patterns" / "PATTERN_001.pattern"));
    probe.Press(Button(int(Button::Track1) + 1));
    app.patternFile_[0] = 0;
    app.LoadPatternFile();
    settle();
    CHECK(SamePattern(app.pattern_.tracks[1], project.tracks[0].patterns[0]));
    app.Undo(1, false);
    CHECK(!SamePattern(app.pattern_.tracks[1], project.tracks[0].patterns[0]), "UNDO takes it back");
    app.ExportMidi();
    settle();
    CHECK(std::filesystem::exists(folder / "export" / "UNTITLED" / "UNTITLED.mid"));
    CHECK(app.sampler_.project.status == ProjectState::Status::Exported);

    // Stems: a file for each track with notes, as long as the song and its tail. Silent tracks get none.
    app.ExportStems();
    for (int i = 0; i < 1200 && app.stems_; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        app.ServiceFiles();
    }
    CHECK(!app.stems_ && app.sampler_.project.status == ProjectState::Status::Exported);
    const std::filesystem::path stem = folder / "export" / "UNTITLED" / "track1.wav";
    CHECK(std::filesystem::exists(stem) && std::filesystem::file_size(stem) > 44 + 48000 * 4);
    std::ifstream wav(stem, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(wav)), {});
    CHECK(bytes.compare(0, 4, "RIFF") == 0 && std::count(bytes.begin() + 44, bytes.end(), '\0') < std::ptrdiff_t(bytes.size() * 9 / 10),
          "it is not silent");
    wav.close();
    app.loader_.Stop();
    std::filesystem::remove_all(folder);
}

// FILE: holding the 4D encoder plays what it opens, and turning goes on to the next one while something plays.
void AppProbe::TestListening() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_listening_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "projects");
    WriteLevelWav(folder / "up.wav", 12000, 48000);
    const auto project = [&](const char* name, int bpm, const std::string& track) {
        std::ofstream(folder / "projects" / name, std::ios::binary)
            << "monad-project 2\ntempo bpm=" << bpm << " swing=0\n" << track << "end\n";
    };
    project("A.monad", 100, "track 1 engine=drum\nstep 1 1 1 note=36\n");
    project("B.monad", 110, "track 1 engine=sampler\nfile 1 path=\"up.wav\" mono=off\nstep 1 1 1 note=48\n");
    project("C.monad", 120, "track 1 engine=sampler\nfile 1 path=\"gone.wav\" mono=off\ntrack 2 engine=drum\nstep 1 1 1 note=36\n");
    project("D.monad", 130, "track 1 engine=poly\nstep 1 1 1 note=48\n");
    std::ofstream(folder / "projects" / "E.monad", std::ios::binary) << "this is no project\n";

    AppProbe probe;
    App& app = *probe.app;
    app.SetSampleFolder(folder.u8string());
    app.SetProjectFolder((folder / "projects").u8string());
    app.savedProject_ = WriteProject(app.CollectProject());  // as Start does
    app.loader_.Start();
    float out[kAudioFrames * 2];
    const auto service = [&] {
        App::AudioCallback(&app, out, kAudioFrames);
        app.ServiceHold();
        app.ServiceEngineSwaps();
        app.ServiceLoader();
        app.ServiceProjects();
        app.ServiceListening();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    const auto until = [&](const char* what, auto done) {
        for (int i = 0; i < 4000 && !done(); ++i) service();
        CHECK(done(), "timed out: %s. Open %s, highlighted %s, status %d, busy %d", what, app.projectName_,
              app.selectedProjectName_, int(app.sampler_.project.status), int(app.projectBusy_));
    };
    const auto during = [&](int ms) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < end) service();
    };
    const auto open = [&](const char* name) { return std::strcmp(app.projectName_, name) == 0; };
    const auto playing = [&] { return app.pattern_.playing; };
    const auto page = [&] { return Overlay(app.model_.overlay.load()); };
    const auto turn = [&](int by) { probe.Send(InputEvent::Type::NavTurn, 0, by > 0 ? 1.0f : -1.0f); };
    const auto push = [&](bool down) { probe.Send(InputEvent::Type::Button, int(Button::NavPush), down ? 1.0f : 0.0f); };

    probe.Press(Button::File);
    until("the list", [&] { return app.sampler_.project.count == 5 && app.selectedProjectName_[0]; });
    // A push opens, and is quiet. Turning is quiet as well then.
    push(true);
    push(false);
    until("A", [&] { return open("A.monad") && !app.projectBusy_; });
    during(500);
    CHECK(!playing() && page() == Overlay::None, "a short push has chosen");
    probe.Press(Button::File);
    turn(1);
    during(600);
    CHECK(open("A.monad") && !playing() && !app.MusicOn());
    // Held, it opens and plays, but only once the sample is there.
    push(true);
    turn(1);  // the push has slipped
    CHECK(std::strcmp(app.selectedProjectName_, "B.monad") == 0);
    until("B plays", playing);
    CHECK(open("B.monad") && app.trackFile_[0].sample && app.pattern_.bpm == 110.0f);
    push(false);
    CHECK(playing() && page() == Overlay::File);
    // Another push takes it as it is.
    const auto starts = app.pattern_.restartCounter;
    probe.Press(Button::NavPush);
    during(100);
    CHECK(playing() && !app.projectBusy_ && app.pattern_.restartCounter == starts && page() == Overlay::None);
    probe.Press(Button::File);

    // Turning: the next one, although a sample is missing. The page for that does not come in between.
    turn(1);
    CHECK(app.listen_.wanted && open("B.monad") && playing(), "it rests first");
    until("C plays", [&] { return open("C.monad") && playing(); });
    during(100);
    CHECK(page() == Overlay::File && app.sampler_.project.missing == 1);
    // Past it and back: nothing starts again.
    const auto again = app.pattern_.restartCounter;
    turn(1);
    turn(-1);
    during(600);
    CHECK(open("C.monad") && playing() && app.pattern_.restartCounter == again);
    // On while the project is still being read: the highlight stays, and that one plays in the end.
    turn(-1);
    app.listen_.due = {};
    app.ServiceListening();
    CHECK(app.ReadingProject());
    turn(1);
    turn(1);
    until("D plays", [&] { return open("D.monad") && playing(); });
    CHECK(std::strcmp(app.selectedProjectName_, "D.monad") == 0);
    // One that cannot be read: the music goes on.
    turn(1);
    until("an error", [&] { return app.sampler_.project.status == ProjectState::Status::Error; });
    during(50);
    CHECK(open("D.monad") && playing() && !app.listen_.next && !app.listen_.plays);

    // Changes that are not saved stay, and the page says so. A push asks, and then the next one plays too.
    app.SetKnob(0, 0, app.Knob(0, 0) > 0.5f ? 0.1f : 0.9f);
    turn(-1);
    turn(-1);
    during(600);
    CHECK(open("D.monad") && playing() && app.sampler_.project.stays && app.Unsaved());
    probe.Press(Button::NavPush);
    during(50);
    CHECK(open("D.monad") && playing() && !app.projectBusy_);
    probe.Press(Button::NavPush);
    until("C again", [&] { return open("C.monad") && playing(); });
    during(50);
    CHECK(!app.sampler_.project.stays && page() == Overlay::None);
    probe.Press(Button::File);

    // STOP before it has started, and NEW, end it.
    turn(-1);
    app.listen_.due = {};
    app.ServiceListening();
    CHECK(app.ReadingProject() && app.listen_.next);
    probe.Press(Button::Stop);
    until("B", [&] { return open("B.monad") && app.missingState_ == App::MissingCheck::Known; });
    during(100);
    CHECK(!playing() && !app.MusicOn());
    // Closing the page in time leaves everything as it is.
    probe.Press(Button::Play);
    turn(1);
    probe.Press(Button::File);
    during(600);
    CHECK(open("B.monad") && playing() && !app.listen_.wanted);
    app.loader_.Stop();
    RemoveAll(folder);
}

static unsigned lessonSeed = 20261227u;  // app_test "lessons in a mess" 7 is another mess

// LEARN, played by somebody who does nothing but what blinks. how: 0 = just that, 1 = and presses all kinds of things in
// between, 2 = lets SHOW ME do everything. All ten lessons, and then the song from before has to be there again.
void AppProbe::TestLessons(int how) {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_learn_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "projects");
    fs::create_directories(folder / "bundles");
    fs::copy(fs::u8path(MONAD_DEMOS) / "Tidal Shelf", folder / "bundles" / "Tidal Shelf", fs::copy_options::recursive);
    std::ofstream(folder / "projects" / "Mine.monad", std::ios::binary)
        << "monad-project 2\ntempo bpm=93 swing=0\ntrack 1 engine=drum\nstep 1 1 1 note=36\nstep 1 1 7 note=38\n"
           "track 3 engine=poly\nstep 3 1 1 note=48\nend\n";

    AppProbe probe;
    App& app = *probe.app;
    App::Learning& learn = app.learn_;
    App::Model& m = app.model_;
    app.SetSampleFolder(folder.u8string());
    app.SetProjectFolder((folder / "projects").u8string());
    app.SetBundleFolder((folder / "bundles").u8string());
    app.savedProject_ = WriteProject(app.CollectProject());  // as Start does
    app.loader_.Start();
    app.loader_.RequestProjectList();
    float out[kAudioFrames * 2];
    // The clocks of the lesson run faster than the music.
    const auto tick = [&] {
        App::AudioCallback(&app, out, kAudioFrames);
        const auto faster = std::chrono::milliseconds(how == 2 ? 40 : 60);
        for (auto* time : {&learn.doneAt, &learn.turnedAt, &learn.show.next, &learn.show.up}) *time -= faster;
        app.Service();
        if (app.projectBusy_ || app.sampler_.project.count == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    const auto page = [&] { return Overlay(m.overlay.load()); };
    const auto until = [&](const char* what, auto done) {
        for (int i = 0; i < 4000 && !done(); ++i) tick();
        CHECK(done(), "timed out: %s. Page %d, lesson %d, step %d", what, int(page()), learn.lesson + 1, learn.step + 1);
    };
    const auto tap = [&](Button b) {
        probe.Send(InputEvent::Type::Button, int(b), 1.0f);
        tick();
        probe.Send(InputEvent::Type::Button, int(b), 0.0f);
        tick();
    };

    // A song that is saved, and then changed.
    until("the list", [&] { return app.sampler_.project.count == 2; });
    std::snprintf(app.selectedProjectName_, sizeof app.selectedProjectName_, "Mine.monad");
    app.LoadSelectedProject();
    until("the song", [&] { return std::strcmp(app.projectName_, "Mine.monad") == 0 && !app.projectBusy_; });
    app.SelectTrack(2);
    probe.Turn(4, -0.2f);
    tap(Button::ViewSeq);
    until("the knob", [&] { return app.Unsaved(); });
    const auto fileOf = [&](const char* name) {
        std::ifstream in(folder / "projects" / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    // The loader notes the last song after it has handed it over.
    for (int i = 0; i < 4000 && fileOf(".last") != "Mine.monad"; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(fileOf(".last") == "Mine.monad");
    const std::string before = WriteProject(app.CollectProject()), file = fileOf("Mine.monad");
    const std::string last = fileOf(".last");

    // SHIFT + SELECT opens the page. Only that: SELECT alone means something else.
    probe.Press(Button::Shift);
    tap(Button::Select);
    probe.Press(Button::Shift, false);
    CHECK(page() == Overlay::Learn && learn.phase == LearnState::Phase::Choose && !learn.kept);
    probe.Send(InputEvent::Type::NavTurn, 0, 1.0f);
    CHECK(learn.lesson == 1);
    tap(Button::OctaveUp);
    CHECK(learn.lesson == 0 && m.octave == 2, "the arrows choose here");
    CHECK(WriteProject(app.CollectProject()) == before, "the page alone changes nothing");

    int button = -1, pad = -1, wave = 0;  // what the hands hold
    std::mt19937 random(lessonSeed);
    const auto below = [&](int n) { return int(random() % unsigned(n)); };
    // What blinks, and nothing else. Returns what it was.
    const auto follow = [&] {
        PanelState panel = probe.Panel();
        CHECK(panel.learning);
        const LearnTarget t = panel.learnTarget;
        using Kind = LearnTarget::Kind;
        const App::LearnHint hint = app.HintNow(app.LearnNow());
        CHECK(TextWidth(kFontTitle, hint.say) <= learn::kWordsWidth, "too wide: %s", hint.say);
        for (bool lit : {true, false}) {
            panel.learnBlink = lit;
            const PanelLights lights = LightsFor(panel);
            const Light want{Light::kWhite, lit ? Light::Bright : Light::Off};
            const auto shows = [&](const Light& l) { return l.color == want.color && l.level == want.level; };
            if (t.kind == Kind::Press || t.kind == Kind::Hold || t.kind == Kind::LetGo)
                CHECK(shows(lights[t.button]), "button %d, lesson %d, step %d", int(t.button), learn.lesson + 1, learn.step + 1);
            for (int i = 0; i < 16; ++i)
                if ((t.pads >> i & 1) != 0) CHECK(shows(lights.pads[i]));
        }
        int first = 0;
        while (first < 15 && (t.pads >> first & 1) == 0) ++first;
        const bool pads = t.kind == Kind::Hit || t.kind == Kind::HoldPad || t.kind == Kind::LetGoPad;
        CHECK(pads == (t.pads != 0), "a pad to hit, lesson %d, step %d", learn.lesson + 1, learn.step + 1);
        switch (t.kind) {
            case Kind::None: break;
            case Kind::Press: tap(t.button); break;
            case Kind::Hold:
                probe.Send(InputEvent::Type::Button, int(t.button), 1.0f);  // Press lets go of some at once
                if (HasTapAndHold(t.button)) std::this_thread::sleep_for(std::chrono::milliseconds(260));  // more than a tap
                button = int(t.button);
                break;
            case Kind::LetGo:
                probe.Press(t.button, false);
                button = -1;
                break;
            case Kind::Hit:
                probe.Hit(first);
                tick();
                probe.Release(first);
                break;
            case Kind::HoldPad:
                probe.Hit(first);
                pad = first;
                break;
            case Kind::LetGoPad:
                probe.Release(first);
                pad = -1;
                break;
            case Kind::Turn: probe.Turn(t.knob, 0.03f * float(t.way ? t.way : wave++ / 12 % 2 ? -1 : 1)); break;
            case Kind::TurnNav: probe.Send(InputEvent::Type::NavTurn, 0, t.way < 0 ? -1.0f : 1.0f); break;
            case Kind::PushNav: tap(Button::NavPush); break;
        }
        return t;
    };
    const auto wander = [&] {
        for (int n = 1 + below(12); n > 0 && app.InLesson(); --n) {
            const int b = below(kButtons), p = below(16);
            switch (below(6)) {
                case 0:
                case 1:
                case 2:
                    if (Button(b) == Button::Select || page() == Overlay::Settings) break;  // its own test
                    probe.Press(Button(b));
                    tick();
                    if (below(8) != 0 || button >= 0) probe.Press(Button(b), false);
                    else button = b;
                    break;
                case 3:
                    probe.Hit(p);
                    tick();
                    probe.Release(p);
                    break;
                case 4: probe.Turn(below(kNumEncoders), float(below(9) - 4) * 0.05f); break;
                case 5: probe.Send(InputEvent::Type::NavTurn, 0, below(2) ? 1.0f : -1.0f); break;
            }
            tick();
        }
        if (page() == Overlay::Settings) tap(Button::Settings);
    };

    for (int lesson = 0; lesson < kNumLessons; ++lesson) {
        CHECK(page() == Overlay::Learn && learn.lesson == lesson, "lesson %d, but it is %d", lesson + 1, learn.lesson + 1);
        tap(lesson % 2 ? Button::NavPush : Button::Action1);
        CHECK(app.InLesson() && learn.lesson == lesson && page() != Overlay::Learn);
        const int steps = int(LessonAt(lesson).steps.size());
        int seen = -1, actions = 0, ticks = 0, again = 0, holds = 0;
        std::string trail;
        while (app.InLesson()) {
            if (learn.step != seen) {
                if (how == 1 && learn.step == 0) CHECK(++again < 7, "START OVER, again and again");
                else CHECK(learn.step > seen && learn.step < steps);
                seen = learn.step;
                actions = ticks = holds = 0;
                trail.clear();
                if (how == 1 && learn.phase == LearnState::Phase::Do && again < 5) wander();
                // The song waits while REC is on, so the lesson about songs has to ask for it.
                if (how == 0 && lesson == 8 && seen == steps - 1 && !m.rec) tap(Button::Rec);
                if (how == 2) {
                    tap(Button::Select);
                    CHECK(learn.keys);
                    tap(Button::Action1);
                    CHECK(!learn.keys);
                }
            } else if (how != 2 && learn.phase == LearnState::Phase::Do && ticks % 40 < 20) {
                const LearnTarget t = follow();
                ++actions;
                if (t.kind == LearnTarget::Kind::Hold)
                    CHECK(++holds < 20, "lesson %d, step %d asks again and again to hold %d. Page %d, did %s", lesson + 1, seen + 1,
                          int(t.button), int(page()), trail.substr(0, 200).c_str());
                trail += std::to_string(int(t.kind)) + ":" + std::to_string(int(t.button)) + "/" + std::to_string(t.pads) + " ";
            }
            tick();
            const char* const says = learn.phase == LearnState::Phase::Do ? app.HintNow(app.LearnNow()).say : "";
            if (++ticks >= 9000) {
                const int t = m.track.load();
                std::printf("  sound page %d, events %d, step held %d, assigning %d, perform %d, automation %d, rec %d, playing %d, "
                            "pads %d, length %d, sampler %d, tab %d, filter %d, solo %d, lock %d, note %d, engine %d, fx page %d, "
                            "A plays %d, comes %d, has %x, bpm %.0f, scenes %x, chain %d, B plays %d, has %x, undo %d, redo %d\n",
                            m.soundPage.load(), int(m.eventsMode.load()), int(m.stepHeld.load()), int(app.macros_.assigning),
                            int(app.PerformActive()), int(m.automation.load()), int(m.rec.load()), int(app.pattern_.playing),
                            int(m.padMode.load()), int(app.pattern_.tracks[t].length), int(app.sampler_.browser.count),
                            int(app.sampler_.browser.tab), int(app.sampler_.browser.filter), int(m.solo.load()),
                            int(app.lockActive_), app.NewNote(t), int(m.engine[t].load()), m.fxPage.load(),
                            int(app.bank_.activePat[0]), int(app.bank_.queuedPat[0]), unsigned(app.bank_.filledMask[0]),
                            double(app.pattern_.bpm), unsigned(app.bank_.sceneFilledMask), int(app.bank_.songChain),
                            int(app.bank_.activePat[1]), unsigned(app.bank_.filledMask[1]), int(app.history_[1].UndoCount()),
                            int(app.history_[1].RedoCount()));
                CHECK(false, "lesson %d stays at step %d: %s. Page %d, view %d, holds %d, did %s", lesson + 1, seen + 1, says,
                      int(page()), m.view.load(), button, trail.substr(0, 40).c_str());
            }
            if (how == 0)
                CHECK(actions < 3000, "lesson %d stays at step %d: %s. Page %d, holds %d, did %s", lesson + 1, seen + 1, says, int(page()),
                      button, trail.substr(0, 60).c_str());
        }
        // Only what the last step needs, such as SHIFT.
        if (how == 0) CHECK(button == LessonAt(lesson).steps.back().held && pad < 0, "lesson %d ends with %d", lesson + 1, button);
        if (button >= 0) probe.Press(Button(button), false);
        button = -1;
        CHECK((m.lessonsDone.load() >> lesson & 1) != 0 && page() == Overlay::Learn && learn.kept);
        CHECK(fileOf("Mine.monad") == file && fileOf(".last") == last, "lesson %d touched the files of the user", lesson + 1);
        std::printf("  %d. %s, %d steps\n", lesson + 1, kLessonInfo[lesson].title, steps);
    }
    CHECK(m.lessonsDone == (1 << kNumLessons) - 1);
    // Lesson 1 can open a song of the user. SAVE does not go there, also not after the lesson has made a file of its own,
    // and also not from the list.
    const auto idle = [&] { return !app.projectBusy_; };
    app.StartLesson(0);
    app.SaveProject(false);
    until("a file of its own", idle);
    CHECK(learn.ownFile && std::strcmp(app.projectName_, "Mine.monad") != 0);
    for (const bool list : {false, true}) {
        std::strcpy(app.selectedProjectName_, "Mine.monad");
        app.LoadSelectedProject();
        until("opening", idle);
        CHECK(std::strcmp(app.projectName_, "Mine.monad") == 0 && app.InLesson());
        app.SetKnob(0, kCutoff, list ? 0.11f : 0.22f);
        if (list) app.FinishLesson(false);
        app.SaveProject(false);
        until("saving in a lesson", idle);
        CHECK(std::strcmp(app.projectName_, "Mine.monad") != 0 && fileOf("Mine.monad") == file && fileOf(".last") == last);
    }
    tap(Button::Action4);  // DONE
    until("the song comes back", [&] { return learn.phase == LearnState::Phase::Off; });
    CHECK(page() == Overlay::None && !learn.kept);
    CHECK(WriteProject(app.CollectProject()) == before, "the song from before");
    CHECK(std::strcmp(app.projectName_, "Mine.monad") == 0 && app.Unsaved() && m.track == 2 && m.view == int(View::Seq));
    app.SaveProject(false);
    until("saving", [&] { return !app.projectBusy_; });
    CHECK(fileOf("Mine.monad") == before, "SAVE goes to its own file again");
    app.loader_.Stop();
    RemoveAll(folder);
}

// AUTO writes over the bar before, so a knob that is turned slowly and then held leaves a filter that stands still. The
// lesson has to notice that, because one hears nothing.
void AppProbe::TestAutoLesson() {
    AppProbe probe;
    App& app = *probe.app;
    app.StartLesson(6);
    CHECK(app.InLesson() && app.learn_.lesson == 6);
    const std::vector<LearnStep>& steps = LessonAt(6).steps;
    const LearnStep &turn = steps[3], &off = steps[4];
    CHECK(turn.target.kind == LearnTarget::Kind::Turn && off.target.button == Button::Auto);
    app.SelectTrack(1);
    app.pattern_.playing = true;
    app.model_.automation.store(true);
    SeqStep* const bass = app.pattern_.tracks[1].steps;
    const auto done = [&](const LearnStep& step) {
        const LearnFacts now = app.LearnNow();
        return step.done(now, now);
    };
    const auto wants = [&] {
        app.learn_.step = 4;
        return app.HintNow(app.LearnNow()).target;
    };
    CHECK(!done(turn));
    // Away from SOUND, two buttons lead back and both blink. The card says that they do the same.
    app.learn_.step = 3;
    for (const View view : {View::Seq, View::Sound}) {
        app.model_.view.store(int(view));
        const auto hint = app.HintNow(app.LearnNow());
        const bool away = view != View::Sound;
        CHECK((hint.target.kind == LearnTarget::Kind::Press && hint.target.button == Button::ViewSound) == away);
        CHECK((std::string(hint.why).find("CHANNEL") == 0) == away, "%s", hint.why);
    }
    for (int i = 0; i < 16; ++i) SetLock(bass[i], kCutoff, 1.0f);
    CHECK(app.LearnNow().bassMoves == 16 && !done(turn), "held at the top");
    for (int i = 0; i < 16; ++i) SetLock(bass[i], kCutoff, 0.45f + float(i) / 30.0f);
    CHECK(!done(turn), "only up, where a bass has little");
    CHECK(wants().kind == LearnTarget::Kind::Turn && wants().knob == kCutoff && wants().way == -1);
    for (int i = 0; i < 16; ++i) SetLock(bass[i], kCutoff, 0.2f);
    CHECK(!done(turn) && wants().way == 1);
    app.model_.automation.store(false);
    CHECK(!done(off) && wants().button == Button::Auto, "off, but nothing moves");
    for (int i = 0; i < 16; ++i) SetLock(bass[i], kCutoff, 0.25f + float(i < 8 ? i : 16 - i) / 16.0f);
    CHECK(done(turn) && done(off));
    app.model_.automation.store(true);
    CHECK(done(turn) && !done(off) && wants().button == Button::Auto);
}

// LEARN with all threads: it opens at the very first start, and a song that was never saved survives the lessons, also when
// the power goes in the middle of one.
static void TestLearnSessions() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("monad_welcome_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder);
    const auto settle = [] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); };
    int number = 0;
    const auto session = [&](auto use, bool powerCut = false) {
        ++number;
        QueueMk3 mk3;
        auto app = std::make_unique<App>(mk3);
        app->SetSampleFolder(folder.u8string());
        app->SetProjectFolder(folder.u8string());
        app->SetBundleFolder((folder / "bundles").u8string());
        app->SetContinueLast(true);
        app->SetSettingsFile((folder / "settings.txt").u8string());
        app->SetWelcome(true);
        AppProbe::KeepUnsavedFast(*app);
        app->Start();
        const auto waitFor = [&](const char* what, auto done) {
            CHECK(InTime(done, 4000), "session %d, timed out: %s, page %d, muted %d", number, what, mk3.overlay.load(), mk3.muted.load());
        };
        use(mk3, waitFor);
        const fs::path asItWas = folder.u8string() + "_cut";
        if (powerCut) {
            settle();  // the loader must not rename anything meanwhile
            fs::copy(folder, asItWas, fs::copy_options::recursive);
        }
        app->Stop();
        if (powerCut) {
            RemoveAll(folder);
            fs::rename(asItWas, folder);
        }
    };
    const auto key = [](QueueMk3& mk3, int i) { mk3.Press(Button(int(Button::Action1) + i)); };
    const auto shiftSelect = [](QueueMk3& mk3) {
        mk3.Press(Button::Shift);
        mk3.Press(Button::Select);
        mk3.Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    };
    const auto intoLesson = [&](QueueMk3& mk3, auto& waitFor) {
        shiftSelect(mk3);
        waitFor("the page", [&] { return mk3.overlay == int(Overlay::Learn); });
        key(mk3, 0);
        waitFor("the song of the lesson", [&] { return mk3.overlay == int(Overlay::None) && mk3.muted == 0; });
    };

    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the page, by itself", [&] { return mk3.overlay == int(Overlay::Learn); });
        key(mk3, 3);
        waitFor("closed", [&] { return mk3.overlay == int(Overlay::None); });
    });
    session([&](QueueMk3& mk3, auto& waitFor) {
        settle();
        CHECK(mk3.overlay == int(Overlay::None), "only once");
        mk3.Tap(Button::Mute);
        waitFor("muted", [&] { return mk3.muted == 1; });
        intoLesson(mk3, waitFor);
    }, true);
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the song after a power cut", [&] { return mk3.muted == 1; });
        intoLesson(mk3, waitFor);
    });
    session([&](QueueMk3& mk3, auto& waitFor) {
        waitFor("the song after the end", [&] { return mk3.muted == 1; });
        intoLesson(mk3, waitFor);
        shiftSelect(mk3);
        waitFor("the end of the lesson", [&] { return mk3.overlay == int(Overlay::Learn) && mk3.muted == 0; });
        key(mk3, 3);
        waitFor("the song after the page", [&] { return mk3.overlay == int(Overlay::None) && mk3.muted == 1; });
    });
    RemoveAll(folder);
}

// REC with a clock of the test: the sound card asks for a period when its time has come, and a pad is hit at an exact
// moment. A second sequencer plays the same patterns, to see which notes are heard.
struct AppProbe::RecordingTake {
    using Clock = SeqTime::Clock;
    static constexpr double kStep = 6000.0;  // samples at 120 BPM
    struct Heard {
        double step;
        int track, note;
    };
    AppProbe probe;
    App& app = *probe.app;
    std::unique_ptr<Sequencer> beside = std::make_unique<Sequencer>();
    std::vector<Heard> heard;
    std::vector<float> out;
    Clock::time_point zero = Clock::now();
    size_t frames;
    double now = 0.0;       // samples
    double nextCall = 0.0;  // of the sound card
    double started = -1.0;  // the call that computed step 1

    explicit RecordingTake(const std::string& folder, View view = View::Seq, size_t frames = kAudioFrames)
        : probe({view, Overlay::None, PadMode::Pad, 0}, folder), out(frames * 2), frames(frames) {
        for (SeqTrackPattern& track : app.pattern_.tracks) track = {}, track.length = 16;
        app.pattern_.bpm = 120.0f, app.pattern_.swing = 0.0f;
        app.devicePeriods_ = 3;
        probe.ownTime = true;
        app.eventAt_ = zero;
        app.PublishPattern();
        nextCall = 77.0;  // not when a pad is hit
        Until(1000.0);
    }
    Clock::time_point At(double samples) const {
        return zero + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(samples / kSampleRate));
    }
    void Until(double samples) {
        for (; nextCall <= samples; nextCall += double(frames)) {
            app.eventAt_ = At(nextCall);
            app.ServiceRecording();
            app.ServicePatternQueue();
            for (size_t i = 0; i < frames; i += kControlFrames) {
                const double at = beside->Position();  // the end of the block before is the start of this one
                beside->AdvanceBlock(app.pattern_, app.nextSwitch_, kControlFrames, [&](const Sequencer::Trigger& t) {
                    if (t.noteOn) heard.push_back({at, t.track, t.note});
                });
            }
            app.core_.Process(out.data(), frames, At(nextCall));
            if (started < 0.0 && beside->Playing()) started = nextCall;
            app.ServicePatternQueue();
        }
        now = samples;
        app.eventAt_ = At(now);
    }
    // When one hears a position of the pattern.
    double Sounds(double step) {
        if (started < 0.0) Until(now + 2.0 * double(frames));
        CHECK(started >= 0.0, "nothing plays");
        return started + step * kStep + double(3 * kAudioFrames + Limiter::kLatency) - double(frames);
    }
    void Pad(int pad, bool down) { down ? probe.Hit(pad) : probe.Release(pad); }
    SeqStep& Step(int step, int track = 0) { return app.pattern_.tracks[track].steps[step]; }
    int Count(int track = 0) const {
        int n = 0;
        for (const SeqStep& s : app.pattern_.tracks[track].steps) n += s.active;
        return n;
    }
    int TimesHeard(int note, double from, double to) const {
        return int(std::count_if(heard.begin(), heard.end(), [&](const Heard& h) {
            return h.note == note && h.step >= from && h.step < to;
        }));
    }
};

// SHIFT + REC, TAP and ERASE, and the page.
void AppProbe::TestRecordingPage(const std::string& folder) {
    AppProbe probe({View::Seq, Overlay::None, PadMode::Pad, 0}, folder);
    App& app = *probe.app;
    App::Model& m = app.model_;
    const auto shifted = [&](Button b) {
        probe.Press(Button::Shift);
        probe.Press(b);
        if (!HasTapAndHold(b)) probe.Press(b, false);
        probe.Press(Button::Shift, false);
    };
    const auto key = [](int n) { return Button(int(Button::Action1) + n); };
    const DeviceSettings before = app.SettingsNow();
    CHECK(before.click == 1 && before.clickLevel == 60 && before.countIn == 1 && !before.recReplaces && before.noteLength == 0);
    const float bpm = app.pattern_.bpm;
    shifted(Button::Tap);
    CHECK(m.click == 2 && m.notice == uint8_t(Notice::Click) && app.pattern_.bpm == bpm);
    app.ServiceClick();
    CHECK(app.clickSent_ == 60 * 2 + 1);
    shifted(Button::Tap);
    app.ServiceClick();
    CHECK(m.click == 1 && app.clickSent_ == 60 * 2, "only the count-in is heard while nothing is recorded");
    m.rec = true;
    app.ServiceClick();
    CHECK(app.clickSent_ == 60 * 2 + 1);
    m.rec = false;
    const PatternState notes = app.pattern_;
    shifted(Button::Erase);
    CHECK(m.recReplaces && m.notice == uint8_t(Notice::RecMode) && !app.eraseHeld_ && m.overlay == uint8_t(Overlay::None));
    CHECK(SamePattern(notes.tracks[0], app.pattern_.tracks[0]));
    shifted(Button::Erase);
    CHECK(!m.recReplaces);

    shifted(Button::Rec);
    CHECK(m.overlay == uint8_t(Overlay::Recording) && !m.rec);
    probe.Press(key(1));
    CHECK(m.recReplaces);
    probe.Press(key(0));
    CHECK(!m.recReplaces);
    SeqTrackPattern& track = app.pattern_.tracks[0];
    track.tight = 0, track.overlap = true;
    for (int knob = 0; knob < 7; ++knob) probe.Turn(knob, knob == 6 ? -1.0f : 1.0f);
    CHECK(m.click == 2 && m.clickLevel == 100 && m.countIn == 2 && app.pattern_.bpm == kSeqMaxBpm);
    CHECK(track.tight == 100 && m.noteLength == 16 * kGateUnits && !track.overlap);
    for (int knob = 0; knob < 7; ++knob) probe.Turn(knob, knob == 6 ? 1.0f : -1.0f);
    CHECK(m.click == 0 && m.clickLevel == 0 && m.countIn == 0 && app.pattern_.bpm == kSeqMinBpm);
    CHECK(track.tight == 0 && m.noteLength == 0 && track.overlap);
    probe.Turn(7, 1.0f);
    probe.Turn(1, 0.25f);
    CHECK(app.SettingsNow().clickLevel == 25 && !app.SettingsNow().Same({}) == !before.Same({}));
    CHECK(!(app.SettingsNow() == before), "so it is saved");
    probe.Press(key(3));
    CHECK(m.overlay == uint8_t(Overlay::None));
    shifted(Button::Rec);
    shifted(Button::Rec);
    CHECK(m.overlay == uint8_t(Overlay::None) && !m.rec);
    // With SHIFT it has no page of its own. A pad or a knob is still erased, see TestShiftPads.
    probe.Press(Button::Shift);
    probe.Send(InputEvent::Type::Button, int(Button::Erase), 1.0f);
    app.ServiceHold();
    CHECK(app.eraseHeld_ && m.overlay == uint8_t(Overlay::None));
    probe.Send(InputEvent::Type::Button, int(Button::Erase), 0.0f);
    CHECK(!app.eraseHeld_ && m.overlay == uint8_t(Overlay::None));
    probe.Press(Button::Shift, false);
}

void AppProbe::TestRecording() {
    const std::string folder = (std::filesystem::temp_directory_path() / "picosynth-recording").string();
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    // The first pad starts it, in all views and with all buffers. Its note is on step 1, exactly, and is heard once.
    for (View view : {View::Sound, View::Seq, View::Sampler, View::Mix})
        for (size_t frames : {size_t(64), size_t(128), size_t(256), size_t(480)}) {
            RecordingTake take(folder, view, frames);
            take.app.ShowNotice(Notice::Pads, std::chrono::seconds(5));
            take.probe.Press(Button::Rec);
            CHECK(take.app.model_.rec && !take.app.pattern_.playing && take.Count() == 0);
            CHECK(take.app.model_.notice == uint8_t(Notice::None), "it would cover what REC waits for");
            take.Until(3000.0);
            take.Pad(0, true);
            CHECK(take.app.pattern_.playing && take.Count() == 1 && take.Step(0).active && take.Step(0).offset == 0);
            const int note = take.Step(0).note;
            take.Until(3000.0 + 8 * 6000.0);
            CHECK(take.TimesHeard(note, 0.0, 15.5) == 0, "the pad has played it");
            take.Until(3000.0 + 20 * 6000.0);
            CHECK(take.TimesHeard(note, 15.5, 17.0) == 1, "from the second round on the pattern plays it, %d",
                  take.TimesHeard(note, 15.5, 17.0));
        }

    // REC twice, or STOP: nothing. PLAY starts without a note. Pads that are steps, and pads with SHIFT, start nothing.
    {
        RecordingTake take(folder);
        for (Button end : {Button::Rec, Button::Stop}) {
            take.probe.Press(Button::Rec);
            take.probe.Press(end);
            CHECK(!take.app.model_.rec);
            take.Pad(2, true), take.Pad(2, false);
            CHECK(!take.app.pattern_.playing && take.Count() == 0);
        }
        take.probe.Press(Button::Rec);
        take.app.model_.selectedStep[0] = 5;
        take.probe.Send(InputEvent::Type::NoteOn, 60, 0.8f);
        take.probe.Send(InputEvent::Type::NoteOff, 60, 0.0f);
        CHECK(!take.app.pattern_.playing && take.Count() == 0, "a key of the computer is not recorded");
        take.app.model_.padMode = uint8_t(PadMode::Step);
        take.Pad(3, true), take.Pad(3, false);
        CHECK(!take.app.pattern_.playing && take.Count() == 1, "it sets a step, and nothing starts");
        take.app.model_.padMode = uint8_t(PadMode::Pad);
        take.probe.Shifted(12);
        CHECK(!take.app.pattern_.playing);
        take.probe.Press(Button::Play);
        CHECK(take.app.pattern_.playing && take.app.model_.rec && take.Count() == 1);
        // REC and EVENTS end each other.
        take.probe.Press(Button::Events);
        CHECK(take.app.model_.eventsMode && !take.app.model_.rec);
        take.probe.Press(Button::Rec);
        CHECK(!take.app.model_.eventsMode && take.app.model_.rec);
    }

    // Pads that are hit together are a chord, also before the sound card has asked for the first period.
    {
        RecordingTake take(folder);
        take.probe.Press(Button::Rec);
        take.Until(3000.0);
        for (int pad = 0; pad < 3; ++pad) take.Until(3000.0 + pad * 480.0), take.Pad(pad, true);
        CHECK(take.Count() == 1 && NoteCount(take.Step(0)) == 3, "20 ms from the first to the last");
        for (int i = 0; i < 3; ++i) CHECK(NoteAt(take.Step(0), i).offset >= -40 && NoteAt(take.Step(0), i).offset <= 41, "%d", NoteAt(take.Step(0), i).offset);
        // Four notes fit. The fifth is heard, and the title says that the step is full.
        take.Pad(3, true);
        CHECK(NoteCount(take.Step(0)) == 4 && !take.app.model_.stepFull);
        take.Pad(4, true);
        CHECK(NoteCount(take.Step(0)) == 4 && take.app.model_.stepFull);
    }

    // REC and then PLAY counts in. What is played along with the count is not written, and starts nothing. A little too
    // early is step 1.
    for (int bars : {1, 2}) {
        RecordingTake take(folder);
        App& app = take.app;
        app.model_.countIn = bars;
        app.model_.automation = true;
        take.probe.Press(Button::Rec);
        const double call = take.nextCall;
        take.probe.Press(Button::Play);
        CHECK(app.pattern_.playing && app.pattern_.countIn == bars * 16 && app.CountingIn());
        const auto heardAt = [&](double step) {
            return call + (bars * 16 + step) * RecordingTake::kStep + double(3 * kAudioFrames + Limiter::kLatency) -
                   double(take.frames);
        };
        take.Until(heardAt(-6.0));
        take.Pad(0, true), take.Pad(0, false);
        take.probe.Turn(0, 0.2f);
        CHECK(app.CountingIn() && take.Count() == 0 && LockCount(take.Step(0)) == 0, "it only counts");
        CHECK(app.core_.SeqStep() == 0);
        take.Until(heardAt(-0.3));
        take.Pad(1, true);
        CHECK(take.Count() == 1 && take.Step(0).active && std::abs(take.Step(0).offset + 0.3 * 256.0) <= 1.0, "%d",
              take.Step(0).offset);
        const int note = take.Step(0).note;
        take.Until(heardAt(1.7));
        take.Pad(1, false);
        CHECK(std::abs(take.Step(0).gate - 2.0 * kGateUnits) <= 1.0, "%d", take.Step(0).gate);
        take.Until(heardAt(20.0));
        CHECK(!app.CountingIn() && take.TimesHeard(note, 0.0, 14.0) == 0 && take.TimesHeard(note, 14.0, 19.0) == 1);
    }
    // Nothing is counted without REC, after a first pad, with COUNT IN off, or when it only starts again.
    {
        RecordingTake take(folder);
        App& app = take.app;
        take.probe.Press(Button::Play);
        CHECK(app.pattern_.playing && app.pattern_.countIn == 0);
        take.probe.Press(Button::Play);
        take.probe.Press(Button::Rec);
        take.Until(3000.0);
        take.Pad(0, true);
        CHECK(app.pattern_.playing && app.pattern_.countIn == 0);
        take.probe.Press(Button::Stop);
        app.model_.countIn = 0;
        take.probe.Press(Button::Rec);
        take.probe.Press(Button::Play);
        CHECK(app.pattern_.playing && app.pattern_.countIn == 0);
    }
    // NOTE LENGTH: all notes are as long as it says, however long the pad is held.
    {
        RecordingTake take(folder);
        take.app.model_.noteLength = 4 * kGateUnits;
        take.probe.Press(Button::Play);
        take.probe.Press(Button::Rec);
        take.Until(take.Sounds(2.0));
        take.Pad(1, true);
        CHECK(take.Step(2).active && take.Step(2).gate == 4 * kGateUnits);
        take.Until(take.Sounds(3.0));
        take.Pad(1, false);
        CHECK(take.Step(2).gate == 4 * kGateUnits);
    }
    TestRecordingPage(folder);

    // The time of a hit, and the length. One plays to what one hears, which is later than it is computed.
    for (float swing : {0.0f, 0.5f})
        for (double off : {-0.35, -0.1, 0.0, 0.1, 0.35})  // swing 0.5 leaves 0.75 between two steps
            for (int step : {4, 7}) {
                RecordingTake take(folder);
                take.app.pattern_.swing = swing;
                take.probe.Press(Button::Play);
                take.probe.Press(Button::Rec);
                take.Until(2000.0);
                const double at = step + (step & 1 ? double(swing) * 0.5 : 0.0) + off;
                take.Until(take.Sounds(at));
                take.Pad(1, true);
                CHECK(take.Count() == 1 && take.Step(step).active, "swing %g, step %d, %g", double(swing), step, off);
                CHECK(std::abs(take.Step(step).offset - off * 256.0) <= 1.0, "%d for %g", take.Step(step).offset, off * 256.0);
                const int note = take.Step(step).note;
                take.Until(take.Sounds(at + 2.5));
                take.Pad(1, false);
                CHECK(std::abs(take.Step(step).gate - 2.5 * kGateUnits) <= 1.0, "%d", take.Step(step).gate);
                take.Until(take.Sounds(15.0));
                CHECK(take.TimesHeard(note, 0.0, 14.0) == 0, "an early hit does not play again, step %d, %g", step, off);
                take.Until(take.Sounds(31.0));
                CHECK(take.TimesHeard(note, 14.0, 31.0) == 1);
            }

    // Swing moves the border between two steps. Step 3 plays at 3.25, so it is nearer than step 4.
    {
        RecordingTake take(folder);
        take.app.pattern_.swing = 0.5f;
        take.probe.Press(Button::Play);
        take.probe.Press(Button::Rec);
        take.Until(take.Sounds(3.6));
        take.Pad(1, true);
        CHECK(take.Count() == 1 && take.Step(3).active && std::abs(take.Step(3).offset - 0.35 * 256.0) <= 1.0);
    }

    // The song waits while REC is on, and goes on after that.
    {
        RecordingTake take(folder);
        App& app = take.app;
        for (int i = 0; i < kNumScenes; ++i) app.scenes_[i].inChain = i < 2, app.scenes_[i].bars = 1;
        app.scenes_[1].patternIdx[0] = 1;
        app.bank_.songChain = true;
        app.PublishBank();
        take.probe.Press(Button::Rec);
        take.Until(3000.0);
        take.Pad(0, true), take.Pad(0, false);
        take.Until(take.Sounds(37.0));
        take.Pad(1, true), take.Pad(1, false);
        CHECK(app.bank_.activeScene == 0 && app.bank_.activePat[0] == 0 && take.Count() == 2);
        take.probe.Press(Button::Rec);
        take.Until(take.Sounds(62.0));
        CHECK(app.bank_.activeScene == 0, "a whole scene from the next bar line");
        take.Until(take.Sounds(66.0));
        CHECK(app.bank_.activeScene == 1 && app.bank_.activePat[0] == 1);
    }

    // A pattern that was chosen by hand still comes at its bar. A hit just before that is for its first step.
    {
        RecordingTake take(folder);
        take.probe.Press(Button::Play);
        take.probe.Press(Button::Rec);
        take.Until(take.Sounds(9.0));
        take.app.RequestPatternSlot(0, 1);
        take.Until(take.Sounds(15.8));
        CHECK(take.app.bank_.activePat[0] == 0);
        take.Pad(1, true);
        CHECK(take.Count() == 0 && take.app.patternBank_[0][1].steps[0].active);
        take.Until(take.Sounds(17.8));
        take.Pad(1, false);
        CHECK(take.app.bank_.activePat[0] == 1 && take.Count() == 1 && std::abs(take.Step(0).gate - 2 * kGateUnits) <= 1);
        CHECK(take.TimesHeard(take.Step(0).note, 0.0, 18.0) == 0);
    }

    // REPLACE empties the steps for one round. ADD joins them.
    for (bool replaces : {false, true}) {
        RecordingTake take(folder);
        for (int s = 0; s < 16; ++s) take.Step(s).active = true, take.Step(s).note = 90;
        take.Step(6).trick = StepTrick::Octave;
        take.app.PublishPattern();
        take.app.model_.recReplaces = replaces;
        take.probe.Press(Button::Play);
        take.probe.Press(Button::Rec);
        take.Until(take.Sounds(4.1));
        CHECK(take.Count() == 16, "not before the first hit");
        take.Pad(0, true), take.Pad(0, false);
        const int first = replaces ? take.Step(4).note : 0;
        take.Until(take.Sounds(7.9));
        take.Pad(1, true), take.Pad(1, false);
        take.Until(take.Sounds(20.5));
        CHECK(take.Count() == (replaces ? 2 : 16), "%d", take.Count());
        CHECK(NoteCount(take.Step(4)) == (replaces ? 1 : 2) && NoteCount(take.Step(8)) == (replaces ? 1 : 2));
        CHECK(take.TimesHeard(90, 9.5, 19.5) == (replaces ? 0 : 10), "%d", take.TimesHeard(90, 9.5, 19.5));
        take.Until(take.Sounds(22.0));
        take.Pad(2, true), take.Pad(2, false);
        take.Until(take.Sounds(40.0));
        CHECK(take.Count() == (replaces ? 3 : 16), "the second round adds");
        if (replaces) CHECK(take.Step(4).note == first);
        // All of it is one step of UNDO.
        take.probe.Press(Button::Rec);
        take.probe.Shifted(0);
        CHECK(take.Count() == 16 && NoteCount(take.Step(4)) == 1 && take.Step(4).note == 90);
    }
    std::filesystem::remove_all(folder);
}

int main(int argc, char** argv) {
    std::set_terminate(WhatEnded);
    const std::pair<const char*, void (*)()> tests[] = {
        {"reconnected screens", TestReconnectedScreens}, {"audio fallback", TestAudioFallback},
        {"lights", TestLights}, {"perform", TestPerform}, {"automation", TestAutomation}, {"lock after engine", TestLockAfterEngine}, {"macros", TestMacros},
        {"sampler", TestSampler}, {"browser", TestBrowser}, {"sound page", AppProbe::TestSoundPage}, {"sound encoder", AppProbe::TestSoundEncoder}, {"sound kinds", AppProbe::TestSoundKinds}, {"sound files", AppProbe::TestSoundFiles},
        {"files", AppProbe::TestFiles}, {"projects", TestProjects}, {"names", TestNames},
        {"newer project", TestNewerProject}, {"trim", TestTrim},
        {"missing files", TestMissingFiles}, {"project samples", TestProjectSamples}, {"bundle", TestBundle}, {"scene chain", TestSceneChain},
        {"traps", AppProbe::TestTraps}, {"new steps", AppProbe::TestNewSteps}, {"view keys", AppProbe::TestViewKeys}, {"tap and hold", AppProbe::TestTapAndHold}, {"drum knob", AppProbe::TestDrumKnob}, {"engine popup", AppProbe::TestEnginePopup}, {"undo files", TestUndoFiles}, {"listening", AppProbe::TestListening},
        {"settings encoder", AppProbe::TestSettingsEncoder}, {"use log", TestUseLog},
        {"clear all", AppProbe::TestClearAll}, {"after the end", AppProbe::TestAfterEnd}, {"SEQ encoder", AppProbe::TestSeqEncoder}, {"list knobs", AppProbe::TestListKnobs}, {"pad that sounds", AppProbe::TestPadThatSounds}, {"strip effects", AppProbe::TestStripEffects},
        {"lessons", [] { AppProbe::TestLessons(0); }}, {"lessons in a mess", [] { AppProbe::TestLessons(1); }},
        {"lessons shown", [] { AppProbe::TestLessons(2); }}, {"lesson about AUTO", AppProbe::TestAutoLesson}, {"lessons and starts", TestLearnSessions},
        {"note length", TestNoteLength}, {"pages", TestPages}, {"record and double", TestRecordAndDouble}, {"recording", AppProbe::TestRecording},
        {"undo", TestUndo}, {"action keys", TestActionKeys}, {"changes", TestChanges}, {"continue and versions", TestContinue}, {"store scenes", TestStoreScenes},
        {"settings", TestSettings}, {"midi", TestMidi}, {"shut down", TestShutDown}, {"demo copy", TestDemoCopy}, {"recovery", TestRecovery}, {"no card", TestNoCard}};
    if (argc > 2 && std::atoi(argv[2]) > 0) lessonSeed = unsigned(std::atoi(argv[2]));
    for (const auto& test : tests) {
        if (argc > 1 && std::find(argv + 1, argv + argc, std::string(test.first)) == argv + argc) continue;
        const auto start = std::chrono::steady_clock::now();
        std::printf("%s\n", test.first);
        std::fflush(stdout);  // so that a crash shows where it happened
        test.second();
        std::printf("  %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    if (argc > 1) return 0;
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
