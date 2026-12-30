#include "ui/SettingsView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SamplerView.h"

namespace monad {
namespace settings {

using namespace theme;

namespace {

constexpr int kPages = int(DevicePage::Count);
constexpr const char* kNames[kPages] = {"Audio", "Screens and lights", "Pads", "MIDI", "Card and memory", "About"};
constexpr const char* kTitles[kPages] = {"AUDIO", "SCREENS", "PADS", "MIDI", "MEMORY", "ABOUT"};

int BacklightOf(const DeviceState& d) { return d.settings.backlight >= 0 ? d.settings.backlight : d.status.backlight; }

void Bytes(char* text, size_t size, int64_t bytes) {
    const double mb = double(bytes) / 1e6;  // as it is printed on cards
    if (mb >= 1000.0)
        std::snprintf(text, size, mb >= 100000.0 ? "%.0f GB" : "%.1f GB", mb / 1000.0);
    else
        std::snprintf(text, size, "%.0f MB", mb);
}

Card MakeCard(const char* heading) {
    Card c;
    std::snprintf(c.heading, sizeof c.heading, "%s", heading);
    std::snprintf(c.text, sizeof c.text, "-");
    return c;
}

Card AudioCard(const DeviceState& d, int card) {
    static constexpr const char* kHeadings[kCards] = {"AUDIO LOAD", "DROPOUTS", "DELAY", "MEMORY FREE"};
    Card c = MakeCard(kHeadings[card]);
    if (card == 0) {
        std::snprintf(c.text, sizeof c.text, "%d%%", d.load);
        c.bar = float(d.load) / 100.0f;
    } else if (card == 1 && d.status.dropouts >= 0) {
        std::snprintf(c.text, sizeof c.text, "%d", d.status.dropouts);
        std::snprintf(c.detail, sizeof c.detail, "since the start");
    } else if (card == 2 && d.status.periods > 0) {
        std::snprintf(c.text, sizeof c.text, "%.1f ms", double(d.status.periods * int(kAudioFrames)) * 1000.0 / kSampleRate);
    } else if (card == 3 && d.status.freeMb >= 0) {
        std::snprintf(c.text, sizeof c.text, "%d MB", d.status.freeMb);
    }
    return c;
}

Card MemoryCard(const UiState& s, int card) {
    const DeviceStatus& d = s.device.status;
    if (card == 0) {
        Card c = MakeCard("CARD FREE");
        if (d.cardSize <= 0) {
            std::snprintf(c.text, sizeof c.text, "No card");
            return c;
        }
        char size[16];
        Bytes(c.text, sizeof c.text, d.cardFree);
        Bytes(size, sizeof size, d.cardSize);
        std::snprintf(c.detail, sizeof c.detail, "of %s", size);
        c.bar = float(1.0 - double(d.cardFree) / double(d.cardSize));
        return c;
    }
    if (card == 1) {
        const SamplerState& p = sampler::StateOf(s);
        Card c = MakeCard("SAMPLES IN MEMORY");
        std::snprintf(c.text, sizeof c.text, "%.1f MB", double(p.poolUsed) / (1024.0 * 1024.0));
        std::snprintf(c.detail, sizeof c.detail, "of %.0f MB", double(p.poolLimit) / (1024.0 * 1024.0));
        c.bar = p.poolLimit > 0 ? float(double(p.poolUsed) / double(p.poolLimit)) : 0.0f;
        return c;
    }
    return card == 2 ? AudioCard(s.device, 3) : Card{};
}

}  // namespace

Card CardOf(const UiState& s, int card) {
    const DeviceState& d = s.device;
    switch (d.page) {
        case DevicePage::Audio: return AudioCard(d, card);
        case DevicePage::Memory: return MemoryCard(s, card);
        case DevicePage::Screens: {
            if (card != 0) return {};
            Card c = MakeCard("BACKLIGHT");
            if (BacklightOf(d) < 0) {
                std::snprintf(c.text, sizeof c.text, "This controller has none to set.");
                c.small = true;
                return c;
            }
            std::snprintf(c.text, sizeof c.text, "%d%%", BacklightOf(d));
            c.bar = float(BacklightOf(d)) / 100.0f;
            return c;
        }
        case DevicePage::Pads: {
            if (card > 1) return {};
            Card c = MakeCard(card == 0 ? "SENSITIVITY" : "WITH FIXED VEL");
            const int value = card == 0 ? d.settings.sensitivity : d.settings.fixedVelocity;
            std::snprintf(c.text, sizeof c.text, card == 0 ? "%d%%" : "%d", value);
            c.bar = float(value) / (card == 0 ? 100.0f : 127.0f);
            return c;
        }
        case DevicePage::Midi: {
            static constexpr const char* kHeadings[] = {"TRACK A", "TRACK H", "FROM A COMPUTER"};
            if (card > 2) return {};
            Card c = MakeCard(kHeadings[card]);
            if (card < 2) std::snprintf(c.text, sizeof c.text, "Channel %d", d.settings.midiChannel + card * (kNumTracks - 1));
            else if (d.status.midi >= 0) std::snprintf(c.text, sizeof c.text, d.status.midi ? "Ready" : "Not connected");
            return c;
        }
        case DevicePage::About: {
            static constexpr const char* kHeadings[kCards] = {"VERSION", "COMMIT", "PROGRAM", "SOUND CARD"};
            const char* const texts[kCards] = {d.status.version, d.status.commit, d.status.program, d.status.sound};
            Card c = MakeCard(kHeadings[card]);
            if (texts[card][0]) std::snprintf(c.text, sizeof c.text, "%s", texts[card]);
            c.small = card >= 2;
            return c;
        }
        case DevicePage::Count: break;
    }
    return {};
}

void Summary(const UiState& s, DevicePage page, char* text, size_t size) {
    const DeviceState& d = s.device;
    text[0] = 0;
    switch (page) {
        case DevicePage::Audio: std::snprintf(text, size, "%s", d.status.sound[0] ? d.status.sound : "no sound card"); break;
        case DevicePage::Screens:
            if (BacklightOf(d) >= 0) std::snprintf(text, size, "%d%%", BacklightOf(d));
            break;
        case DevicePage::Pads: std::snprintf(text, size, "%d%%", d.settings.sensitivity); break;
        case DevicePage::Midi:
            std::snprintf(text, size, "channels %d-%d", d.settings.midiChannel, d.settings.midiChannel + kNumTracks - 1);
            break;
        case DevicePage::Memory: {
            if (d.status.cardSize <= 0) {
                std::snprintf(text, size, "no card");
                break;
            }
            char free[16];
            Bytes(free, sizeof free, d.status.cardFree);
            std::snprintf(text, size, "%s free", free);
            break;
        }
        case DevicePage::About:
            if (d.status.version[0]) std::snprintf(text, size, "version %s", d.status.version);
            break;
        case DevicePage::Count: break;
    }
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    std::snprintf(t.text, sizeof t.text, "%s", screen == 0 ? "SETTINGS" : kTitles[int(s.device.page) % kPages]);
    if (screen == 1 && s.asked == Action::ShutDown)
        std::snprintf(t.detail, sizeof t.detail, "Press again to shut down."), t.color = kNotice;
    else if (screen == 1 && s.device.turning >= 0)
        std::snprintf(t.detail, sizeof t.detail, "turn the 4D encoder, push it when done");
    else if (screen == 0 && s.device.turning < 0 && KnobOf(s, 4).name[0])
        std::snprintf(t.detail, sizeof t.detail, "push the 4D encoder to change it");
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const DeviceState& d = s.device;
    if (slot == 0) {
        Knob k = MakeKnob("PAGE", float(d.page) / float(kPages - 1), kPages);
        std::snprintf(k.text, sizeof k.text, "%s", kTitles[int(d.page) % kPages]);
        return k;
    }
    if (d.page == DevicePage::Audio && slot == 4 && d.status.setsBuffer) {
        const int choice = d.settings.periods < kMinPeriods ? 0 : d.settings.periods - kMinPeriods + 1;
        Knob k = MakeKnob("BUFFER", float(choice) / 3.0f, 4);
        if (choice == 0)
            std::snprintf(k.text, sizeof k.text, "AUTO");
        else
            std::snprintf(k.text, sizeof k.text, "%d", d.settings.periods * int(kAudioFrames));
        return k;
    }
    if (d.page == DevicePage::Screens && slot == 4 && BacklightOf(d) >= 0) {
        Knob k = MakeKnob("BACKLIGHT", float(BacklightOf(d) - kMinBacklight) / float(100 - kMinBacklight));
        std::snprintf(k.text, sizeof k.text, "%d%%", BacklightOf(d));
        return k;
    }
    if (d.page == DevicePage::Pads && slot == 4) {
        Knob k = MakeKnob("SENSITIVITY", float(d.settings.sensitivity) / 100.0f);
        std::snprintf(k.text, sizeof k.text, "%d%%", d.settings.sensitivity);
        return k;
    }
    if (d.page == DevicePage::Pads && slot == 5) {
        Knob k = MakeKnob("FIXED VEL",
                          float(d.settings.fixedVelocity - kMinFixedVelocity) / float(127 - kMinFixedVelocity));
        std::snprintf(k.text, sizeof k.text, "%d", d.settings.fixedVelocity);
        return k;
    }
    if (d.page == DevicePage::Midi && slot == 4) {
        Knob k = MakeKnob("CHANNEL", float(d.settings.midiChannel - 1) / float(kMaxMidiChannel - 1), kMaxMidiChannel);
        std::snprintf(k.text, sizeof k.text, "%d", d.settings.midiChannel);
        return k;
    }
    return {};
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    constexpr int kStep = 21;
    fb.Fill(kList, kBlack);
    for (int i = 0; i < kPages; ++i) {
        char text[48];
        Summary(s, DevicePage(i), text, sizeof text);
        ListRow(fb, {kList.x, kList.y + i * kStep, kList.w, kStep - 2}, i == int(s.device.page), kNames[i], text, Accent(s));
    }
}

void DrawCard(Framebuffer& fb, const UiState& s, int card) {
    const Rect r = CardRect(card);
    const Card c = CardOf(s, card);
    fb.Fill(r, kBlack);
    if (!c.heading[0]) return;
    Panel(fb, r, c.heading);
    const int base = r.y + (c.small ? 38 : 41);
    fb.TextFit(c.small ? kFontBody : kFontValue, r.x + 8, base, r.w - 16, c.text, kText);
    fb.TextRight(kFontSmall, r.x + r.w - 8, base, c.detail, kFaint);
    if (c.bar < 0.0f) return;
    const Rect bar{r.x + 8, r.y + r.h - 10, r.w - 16, 4};
    const float value = std::min(1.0f, c.bar);
    fb.Fill(bar, kRaised);
    fb.Fill({bar.x, bar.y, int(value * float(bar.w) + 0.5f), bar.h}, value > 0.85f && s.device.page == DevicePage::Audio
                                                                         ? kNotice
                                                                         : Accent(s));
}

}  // namespace settings
}  // namespace monad
