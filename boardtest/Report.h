#pragma once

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

// AudioOut.cpp
int PlaySound(int seconds);
// Gives the calling thread real-time priority. False without root rights.
bool RealTime(int priority);
