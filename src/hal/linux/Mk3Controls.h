// Every button and touch sensor of the Maschine MK3 with its bit in input report 0x01 and its light in output
// report 0x80, from the tables in docs/HARDWARE.md. The board test checks them one by one on a real MK3.
#pragma once
#include <cstdint>

namespace monad {

struct Mk3Control {
    const char* name;
    uint8_t byte, bit;  // in report 0x01
    uint8_t light;      // byte in report 0x80, 0 without a light
    bool Touch() const { return byte == 10 || (byte == 9 && bit == 0x80); }  // also changes when a hand is near
};

// SAMPLING, the groups and the 4D encoder have a colour. The other lights are 0, 16 (dim) or 127 (bright).
constexpr bool Mk3LightHasColor(int light) { return light == 6 || (light >= 30 && light <= 37) || light >= 59; }

constexpr Mk3Control kMk3Controls[] = {
    {"CHANNEL", 8, 0x01, 1}, {"PLUG-IN", 7, 0x20, 2}, {"ARRANGER", 8, 0x02, 3}, {"MIXER", 7, 0x10, 4},
    {"BROWSER", 8, 0x04, 5}, {"SAMPLING", 7, 0x08, 6}, {"ARROW LEFT", 8, 0x08, 7}, {"ARROW RIGHT", 7, 0x04, 8},
    {"FILE", 8, 0x10, 9}, {"SETTINGS", 7, 0x02, 10}, {"AUTO", 8, 0x20, 11}, {"MACRO", 7, 0x01, 12},
    {"SCREEN KEY 1", 9, 0x01, 13}, {"SCREEN KEY 2", 9, 0x02, 14}, {"SCREEN KEY 3", 9, 0x04, 15},
    {"SCREEN KEY 4", 9, 0x08, 16}, {"SCREEN KEY 5", 9, 0x10, 17}, {"SCREEN KEY 6", 9, 0x20, 18},
    {"SCREEN KEY 7", 9, 0x40, 19}, {"SCREEN KEY 8", 1, 0x80, 20},
    {"VOLUME", 3, 0x02, 21}, {"SWING", 3, 0x04, 22}, {"NOTE REPEAT", 3, 0x10, 23}, {"TEMPO", 3, 0x08, 24},
    {"LOCK", 3, 0x20, 25}, {"PITCH", 5, 0x40, 26}, {"MOD", 5, 0x80, 27}, {"PERFORM", 6, 0x01, 28},
    {"NOTES", 3, 0x01, 29},
    {"GROUP A", 2, 0x01, 30}, {"GROUP B", 2, 0x02, 31}, {"GROUP C", 2, 0x04, 32}, {"GROUP D", 2, 0x08, 33},
    {"GROUP E", 2, 0x10, 34}, {"GROUP F", 2, 0x20, 35}, {"GROUP G", 2, 0x40, 36}, {"GROUP H", 2, 0x80, 37},
    {"RESTART", 6, 0x02, 38}, {"ERASE", 6, 0x04, 39}, {"TAP", 6, 0x08, 40}, {"FOLLOW", 6, 0x10, 41},
    {"PLAY", 6, 0x20, 42}, {"REC", 6, 0x40, 43}, {"STOP", 6, 0x80, 44}, {"SHIFT", 1, 0x40, 45},
    {"FIXED VEL", 4, 0x10, 46}, {"PAD MODE", 4, 0x01, 47}, {"KEYBOARD", 4, 0x02, 48}, {"CHORDS", 4, 0x04, 49},
    {"STEP", 4, 0x08, 50}, {"SCENE", 4, 0x20, 51}, {"PATTERN", 4, 0x40, 52}, {"EVENTS", 4, 0x80, 53},
    {"VARIATION", 5, 0x02, 54}, {"DUPLICATE", 5, 0x04, 55}, {"SELECT", 5, 0x08, 56}, {"SOLO", 5, 0x10, 57},
    {"MUTE", 5, 0x20, 58},
    {"4D UP", 1, 0x04, 59}, {"4D LEFT", 1, 0x20, 60}, {"4D RIGHT", 1, 0x08, 61}, {"4D DOWN", 1, 0x10, 62},
    {"4D PUSH", 1, 0x01, 0}, {"4D TOUCH", 9, 0x80, 0},
    {"KNOB 1 TOUCH", 10, 0x80, 0}, {"KNOB 2 TOUCH", 10, 0x40, 0}, {"KNOB 3 TOUCH", 10, 0x20, 0},
    {"KNOB 4 TOUCH", 10, 0x10, 0}, {"KNOB 5 TOUCH", 10, 0x08, 0}, {"KNOB 6 TOUCH", 10, 0x04, 0},
    {"KNOB 7 TOUCH", 10, 0x02, 0}, {"KNOB 8 TOUCH", 10, 0x01, 0},
};

}  // namespace monad
