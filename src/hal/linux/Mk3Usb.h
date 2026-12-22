// Direct Linux kernel backend for the Maschine MK3: hidraw for controls/LEDs, usbdevfs for screens.
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "hal/Mk3Backend.h"
#include "hal/linux/Mk3Protocol.h"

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

    bool Open(std::string& error);
    void Close();

    bool ReadInput(InputEvent& event, int timeoutMs) override;
    bool Blit(int screen, const Rect& area, const uint16_t* pixels, int stride) override;
    void ShowPanel(const PanelState& state) override;

private:
    Options options_;
    int hidFd_ = -1;
    int usbFd_ = -1;
    bool ifaceClaimed_ = false;
    Mk3HidDecoder decoder_;
    std::deque<InputEvent> pending_;
    std::atomic<bool> seqView_{false};
    std::mutex usbMutex_;
    std::vector<uint8_t> packet_;
    uint8_t lastLed_[42] = {};
    bool hasLastLed_ = false;
    uint8_t lastBtnLed_[63] = {};
    bool hasLastBtnLed_ = false;
};

}  // namespace monad
