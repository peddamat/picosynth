// Pure C++17 Maschine MK3 USB/HID protocol codec (no kernel or libusb headers).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/Events.h"
#include "hal/Lights.h"
#include "ui/Rect.h"

namespace monad {

constexpr uint16_t kMk3VendorId = 0x17CC;
constexpr uint16_t kMk3ProductId = 0x1600;
constexpr int kMk3ScreenInterface = 5;
constexpr uint8_t kMk3ScreenEndpointOut = 0x04;

class Mk3HidDecoder {
public:
    Mk3HidDecoder() { Reset(); }

    void Reset();
    void Feed(const uint8_t* data, size_t len, bool seqView, std::vector<InputEvent>& out);
    void Feed(const uint8_t* data, size_t len, std::vector<InputEvent>& out) { Feed(data, len, false, out); }
    // The controller is gone: lets go of everything that is held, and starts over.
    void ReleaseAll(std::vector<InputEvent>& out);
    int Octave() const { return octave_; }

private:
    void DecodeControls(const uint8_t* data, std::vector<InputEvent>& out);
    void DecodePads(const uint8_t* half, bool seqView, std::vector<InputEvent>& out);

    bool hasBaseline_ = false;
    std::array<uint8_t, 10> prevButtons_{};
    uint8_t prevTouch_ = 0;
    uint8_t prevNav_ = 0;
    uint16_t prevStrip_ = 0;
    std::array<uint16_t, 8> prevEnc_{};
    int octave_ = 2;
    std::array<int, 16> heldPadNote_{};
};

uint16_t SwapRgbBgr565(uint16_t p);

void EncodeMk3ScreenPacket(int screen, const Rect& area, const uint16_t* pixels, int stride, bool useRle, bool bgr565,
                           std::vector<uint8_t>& out);

void BuildMk3PadLedReport(const PanelLights& lights, uint8_t out[42]);  // and the touch strip
void BuildMk3ButtonLedReport(const PanelLights& lights, uint8_t out[63]);

// The backlight of the screens, in percent. report is feature report 0xF8 as it was read. -1 if it does not look as in
// docs/HARDWARE.md, and then nothing may be written.
constexpr size_t kBacklightByte = 8;
int Mk3Backlight(const uint8_t* report, size_t size);
// Makes it into report 0xF9, to be written back. Everything else in it stays as it was read.
bool SetMk3Backlight(uint8_t* report, size_t size, int percent);

}  // namespace monad
