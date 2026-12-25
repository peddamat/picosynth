#pragma once

#include <string>
#include <vector>

// Prints to the screen and to /tmp/boardtest.txt.
void Say(const char* format, ...) __attribute__((format(printf, 1, 2)));

// System.cpp
void ShowSystem();
void ShowMemory();
void ShowUsb();
// Finds the first USB sound card. Returns its ALSA number, or -1.
int FindUsbSoundCard();
// Asks for full CPU speed while it exists, then restores the old setting.
class FullSpeed {
public:
    FullSpeed();
    ~FullSpeed();

private:
    char before_[32] = {};
};

// Small files, like those in /sys. Without the line break at the end.
std::string ReadText(const std::string& path);
bool WriteText(const char* path, const char* text);
bool Exists(const char* path);
std::vector<std::string> List(const char* folder);

// AudioOut.cpp
int PlaySound(int seconds);
// Gives the calling thread real-time priority. False without root rights.
bool RealTime(int priority);

// Mk3Test.cpp
int TestMk3();
// The same with a simulated MK3 that does what it is asked. Writes the screens as PPM pictures if folder is not empty.
int TestMk3Fake(const char* folder);

// RoleTest.cpp
int TestRole(int rounds);
