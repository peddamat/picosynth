// The SETTINGS page and the settings of the device.
//
// The sound card and the controller belong to the main thread. It asks here what the settings are (Wanted...), and says
// how the device is doing with SetDevice. The settings are written by the loader thread.
#include <algorithm>

#include "app/App.h"
#include "app/DeviceSettings.h"

namespace monad {

namespace {
constexpr auto kSettled = std::chrono::seconds(2);  // before the file is written, because a knob is still turning
constexpr float kChoice = 0.045f;                   // of a knob, for the next one in a list
constexpr float kToneSeconds = 2.0f;
}  // namespace

bool App::SetSettingsFile(const std::string& utf8) {
    DeviceSettings read;
    const bool good = LoadDeviceSettings(utf8, read);
    settingsKept_ = read;
    settingsSeen_ = read;
    ApplySettings(read);
    loader_.SetSettingsFile(utf8);
    keepSettings_ = true;
    return good;
}

DeviceSettings App::SettingsNow() const {
    const auto relaxed = std::memory_order_relaxed;
    DeviceSettings s;
    s.periods = model_.periods.load(relaxed);
    s.backlight = model_.backlight.load(relaxed);
    s.sensitivity = int(model_.padSensitivity.load(relaxed) * 100.0f + 0.5f);
    s.fixedVelocity = std::max(kMinFixedVelocity, int(model_.fixedVelocity.load(relaxed) * 127.0f + 0.5f));
    s.midiChannel = model_.midiChannel.load(relaxed);
    return s;
}

void App::ApplySettings(const DeviceSettings& s) {
    const auto relaxed = std::memory_order_relaxed;
    model_.periods.store(s.periods, relaxed);
    model_.backlight.store(s.backlight, relaxed);
    model_.padSensitivity.store(float(s.sensitivity) / 100.0f, relaxed);
    model_.fixedVelocity.store(float(s.fixedVelocity) / 127.0f, relaxed);
    model_.midiChannel.store(s.midiChannel, relaxed);
}

void App::SetDevice(const DeviceStatus& status) {
    model_.deviceBacklight.store(status.backlight, std::memory_order_relaxed);
    model_.setsBuffer.store(status.setsBuffer, std::memory_order_relaxed);
    uiDevice_.Back() = status;
    uiDevice_.Publish();
}

bool App::DeviceShown() const {
    return Overlay(model_.overlay.load(std::memory_order_relaxed)) == Overlay::Settings;
}

void App::ServiceSettings() {
    if (!keepSettings_) return;
    const auto now = std::chrono::steady_clock::now();
    const DeviceSettings settings = SettingsNow();
    if (settings != settingsSeen_) {
        settingsSeen_ = settings;
        settingsChanged_ = now;
    }
    if (settings == settingsKept_ || now - settingsChanged_ < kSettled) return;
    if (loader_.RequestSaveSettings(WriteDeviceSettings(settings))) settingsKept_ = settings;
}

void App::SelectSettingsPage(int direction) {
    const auto relaxed = std::memory_order_relaxed;
    const int page = std::min(int(DevicePage::Count) - 1, std::max(0, model_.settingsPage.load(relaxed) + direction));
    model_.settingsPage.store(page, relaxed);
}

void App::TurnSettingsKnob(int slot, float change) {
    const auto relaxed = std::memory_order_relaxed;
    const DevicePage page = DevicePage(model_.settingsPage.load(relaxed));
    settingsTurn_ = slot == settingsTurnSlot_ ? settingsTurn_ + change : change;
    settingsTurnSlot_ = slot;
    // How many times it went on by so much.
    const auto steps = [this](float size) {
        const int count = int(settingsTurn_ / size);
        settingsTurn_ -= float(count) * size;
        return count;
    };
    DeviceSettings s = SettingsNow();
    if (slot == 0) {
        SelectSettingsPage(steps(kChoice));
        return;
    }
    if (page == DevicePage::Audio && slot == 4 && model_.setsBuffer.load(relaxed)) {
        const int before = s.periods < kMinPeriods ? 0 : s.periods - kMinPeriods + 1;  // the first is AUTO
        const int choice = std::min(kMaxPeriods - kMinPeriods + 1, std::max(0, before + steps(2.0f * kChoice)));
        s.periods = choice == 0 ? 0 : choice + kMinPeriods - 1;
    } else if (page == DevicePage::Screens && slot == 4 && model_.deviceBacklight.load(relaxed) >= 0) {
        const int count = steps(0.01f);
        if (count == 0) return;
        const int before = s.backlight >= 0 ? s.backlight : model_.deviceBacklight.load(relaxed);
        s.backlight = std::min(100, std::max(kMinBacklight, before + count));
    } else if (page == DevicePage::Pads && slot == 4) {
        s.sensitivity = std::min(100, std::max(0, s.sensitivity + steps(0.01f)));
    } else if (page == DevicePage::Pads && slot == 5) {
        s.fixedVelocity = std::min(127, std::max(kMinFixedVelocity, s.fixedVelocity + steps(1.0f / 127.0f)));
    } else if (page == DevicePage::Midi && slot == 4) {
        s.midiChannel = std::min(kMaxMidiChannel, std::max(1, s.midiChannel + steps(kChoice)));
    }
    ApplySettings(s);
}

void App::Midi(const uint8_t* bytes, size_t count) {
    if (count == 0)
        midi_.ReleaseAll();
    else
        midi_.Feed(bytes, count, model_.midiChannel.load(std::memory_order_relaxed));
}

void App::SendMidi(void* user, const AudioEvent& event) {
    App& app = *static_cast<App*>(user);
    while (!app.core_.SendMidi(event) && app.running_) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

void App::SettingsAction(Action action) {
    if (action == Action::ShutDown) {
        if (!Confirmed(action)) return;
        pattern_.playing = false;
        PublishPattern();
        SendToAudio({AudioEvent::Type::Panic, 0, 0, 0.0f});
        model_.holdShown.store(false, std::memory_order_relaxed);
        model_.overlay.store(uint8_t(Overlay::Goodbye), std::memory_order_relaxed);
        model_.shutDown.store(true, std::memory_order_release);  // the main thread does the rest
    } else if (action == Action::CloseSettings) {
        model_.overlay.store(uint8_t(Overlay::None), std::memory_order_relaxed);
    } else if (action == Action::DefaultSettings) {
        ApplySettings({});
    } else if (action == Action::TestTone && Overlay(model_.overlay.load()) == Overlay::Settings) {
        ++tones_;
        SendToAudio({AudioEvent::Type::TestTone, 0, 0, kToneSeconds});
    }
}

void App::SayGoodbye() {
    UiState s;
    ReadUi(s);
    s.overlay = Overlay::Goodbye;
    s.goodbye = goodbye_;
    if (mk3_.Connection() == 0) return;
    ui_.Render(s, mk3_);
    mk3_.ShowPanel(PanelFor(s));
}

}  // namespace monad
