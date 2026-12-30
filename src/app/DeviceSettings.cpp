#include "app/DeviceSettings.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#include "engine/Sequencer.h"

namespace monad {

namespace {

constexpr char kFirstLine[] = "monad-settings 1";

struct Entry {
    const char* name;
    int DeviceSettings::*value;
    int least, most;
    int other;  // allowed besides that range
};
constexpr Entry kEntries[] = {
    {"buffer", &DeviceSettings::periods, kMinPeriods, kMaxPeriods, 0},
    {"backlight", &DeviceSettings::backlight, kMinBacklight, 100, -1},
    {"pad_sensitivity", &DeviceSettings::sensitivity, 0, 100, 0},
    {"midi_channel", &DeviceSettings::midiChannel, 1, kMaxMidiChannel, 1},
    {"fixed_velocity", &DeviceSettings::fixedVelocity, kMinFixedVelocity, 127, 127},
    {"click", &DeviceSettings::click, 0, 2, 1},
    {"click_level", &DeviceSettings::clickLevel, 0, 100, 60},
    {"count_in", &DeviceSettings::countIn, 0, 2, 1},
    {"rec_replaces", &DeviceSettings::recReplaces, 0, 1, 0},
    {"note_length", &DeviceSettings::noteLength, 0, kMaxGate, 0},
    {"lessons_done", &DeviceSettings::lessonsDone, 0, kAllLessons, 0},
    {"learn_shown", &DeviceSettings::learnShown, 0, 1, 0},
};

}  // namespace

std::string WriteDeviceSettings(const DeviceSettings& settings) {
    std::string text = std::string(kFirstLine) + "\n";
    for (const Entry& e : kEntries) text += std::string(e.name) + " " + std::to_string(settings.*e.value) + "\n";
    return text + "end\n";
}

bool ReadDeviceSettings(const std::string& text, DeviceSettings& settings) {
    settings = {};
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != kFirstLine) return false;
    DeviceSettings read;
    while (std::getline(in, line)) {
        if (line == "end") {  // so nothing is cut off
            settings = read;
            return true;
        }
        std::istringstream words(line);
        std::string name, rest;
        int value = 0;
        if (!(words >> name >> value) || (words >> rest)) return false;
        for (const Entry& e : kEntries) {
            if (name != e.name) continue;
            if ((value < e.least || value > e.most) && value != e.other) return false;
            read.*e.value = value;
        }
    }
    return false;
}

bool LoadDeviceSettings(const std::string& utf8, DeviceSettings& settings) {
    settings = {};
    std::ifstream in(std::filesystem::u8path(utf8), std::ios::binary);
    char text[4096];
    in.read(text, sizeof text);
    return in.gcount() > 0 && ReadDeviceSettings(std::string(text, size_t(in.gcount())), settings);
}

}  // namespace monad
