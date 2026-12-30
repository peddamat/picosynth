// What the SETTINGS page shows: the settings of the device, and how it is doing.
#pragma once
#include <cstdint>

#include "core/Config.h"
#include "engine/Harmony.h"

namespace monad {

// They belong to the device and not to a project. app/DeviceSettings.h keeps them in a file.
struct DeviceSettings {
    int periods = 0;     // of 128 frames in the buffer of the sound card, 0 = the shortest that opens
    int backlight = -1;  // percent, -1 = as the controller has it
    int sensitivity = int(kDefaultPadSensitivity * 100.0f + 0.5f);  // of the pads, percent
    int fixedVelocity = 110;                                        // MIDI
    int midiChannel = 1;  // of track 1. Tracks 2 to 8 follow
    // Of the Recording page: when the click is heard (never, while recording, always), how loud in percent, the bars that
    // are counted, REPLACE instead of ADD, and the length of a note (kGateUnits per step, 0 as it is held).
    int click = 1, clickLevel = 60, countIn = 1, recReplaces = 0, noteLength = 0;
    // Not on the page: which lessons of LEARN are done, a bit for each, and whether it has opened by itself.
    int lessonsDone = 0, learnShown = 0;

    bool operator==(const DeviceSettings& o) const {
        return Same(o) && lessonsDone == o.lessonsDone && learnShown == o.learnShown && click == o.click &&
               clickLevel == o.clickLevel && countIn == o.countIn && recReplaces == o.recReplaces && noteLength == o.noteLength;
    }
    bool operator!=(const DeviceSettings& o) const { return !(*this == o); }
    // What the page shows, and what DEFAULTS puts back.
    bool Same(const DeviceSettings& o) const {
        return periods == o.periods && backlight == o.backlight && sensitivity == o.sensitivity &&
               fixedVelocity == o.fixedVelocity && midiChannel == o.midiChannel;
    }
};
constexpr int kMinPeriods = 2, kMaxPeriods = 4;
constexpr int kMinBacklight = 10;  // the page must stay legible
constexpr int kMinFixedVelocity = 13;
constexpr int kAllLessons = 0xFFFF;
constexpr int kMaxMidiChannel = 16 - kNumTracks + 1;

// From the main thread, which has the sound card and the controller. -1: not known here.
struct DeviceStatus {
    char sound[32] = {};       // the sound card, empty without one
    int periods = -1;          // that its buffer has now
    bool setsBuffer = false;   // the buffer can be changed
    int dropouts = -1;
    int backlight = -1;        // percent, or the controller has none that can be changed
    int freeMb = -1;           // RAM
    int midi = -1;             // the port to a computer: 1 it is there, 0 it is not
    int64_t cardFree = -1, cardSize = -1;  // bytes
    char version[16] = {}, commit[16] = {};
    char program[64] = {};     // where it was started from
};

enum class DevicePage : uint8_t { Audio, Screens, Pads, Midi, Memory, About, Count };

struct DeviceState {
    DevicePage page = DevicePage::Audio;
    DeviceSettings settings;
    DeviceStatus status;
    int load = 0;  // percent of the time for the sound
    int turning = -1;  // the knob that the 4D encoder turns, after a push
};

}  // namespace monad
