// Direct Linux kernel backend for the Maschine MK3: hidraw for controls/LEDs, usbdevfs for screens.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "hal/Mk3Backend.h"
#include "hal/linux/Mk3Protocol.h"
#include "hal/linux/Mk3Watch.h"

namespace monad {

class Mk3Usb final : public Mk3Backend {
public:
    struct Options {
        bool useRle = true;
        bool bgr565 = false;
        bool buttonLeds = true;
        bool dumpHid = false;
    };

    Mk3Usb();
    explicit Mk3Usb(const Options& options);
    ~Mk3Usb() override;

    static bool IsConnected();
    static bool FindHidraw(std::string& path);

    bool Open(std::string& error);
    void Close();
    // Tries once to open it. Call it a few times a second until it returns true. It logs what is missing, and resets the
    // USB port if the MK3 is there but Linux cannot talk to it.
    bool TryOpen();

    // After the MK3 was unplugged, this also looks for it and opens it again.
    bool ReadInput(InputEvent& event, int timeoutMs) override;
    bool Blit(int screen, const Rect& area, const uint16_t* pixels, int stride) override;
    void ShowPanel(const PanelState& state) override;
    int Connection() const override { return connection_.load(std::memory_order_acquire); }

    // Main thread, a few times a second: the backlight of the screens in percent, -1 for what it was at first. It is set
    // again after each connection. Backlight() is what it is now, -1 if it is not known or cannot be set.
    void SetBacklight(int percent);
    int Backlight() const { return backlight_; }

    // For the board test. ReadReport waits up to timeoutMs and returns the size of the report, or 0. SendReport is
    // only for the light reports 0x80 and 0x81: unknown ones may change settings or touch the firmware.
    int ReadReport(uint8_t* data, size_t size, int timeoutMs);
    bool SendReport(const uint8_t* data, size_t size);
    void UseRle(bool on) { options_.useRle = on; }  // UI thread
    bool Gone() const { return gone_; }             // input thread: unplugged

private:
    void Reconnect();

    Options options_;
    // The input thread opens and closes them, with usbMutex_ held because the UI thread uses them too.
    int hidFd_ = -1;
    int usbFd_ = -1;
    bool gone_ = false;
    bool blitFailed_ = false;  // said so already
    bool ifaceClaimed_ = false;
    Mk3Watch watch_;
    std::string openError_;  // the last one that was logged
    Mk3HidDecoder decoder_;
    std::deque<InputEvent> pending_;
    std::atomic<int> connection_{0};
    int connections_ = 0;
    int backlight_ = -1, firstBacklight_ = -1;             // main thread, as the next line
    int backlightAsked_ = -1, backlightConnection_ = 0;  // when it was last set
    std::chrono::steady_clock::time_point nextTry_{};
    std::atomic<bool> seqView_{false};
    std::mutex usbMutex_;
    std::vector<uint8_t> packet_;
    uint8_t lastLed_[42] = {};
    bool hasLastLed_ = false;
    uint8_t lastBtnLed_[63] = {};
    bool hasLastBtnLed_ = false;
};

}  // namespace monad
