#include "hal/linux/Mk3Usb.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <linux/usbdevice_fs.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace monad {

namespace {

constexpr size_t kUsbBulkChunkBytes = 16384u;
constexpr unsigned int kUsbBulkTimeoutMs = 2000u;

std::string ReadTrimmed(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "r");
    if (!f) {
        return {};
    }
    char buf[128];
    const bool ok = std::fgets(buf, sizeof(buf), f) != nullptr;
    std::fclose(f);
    if (!ok) {
        return {};
    }
    std::string out(buf);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' ||
                            out.back() == ' ' || out.back() == '\t')) {
        out.pop_back();
    }
    return out;
}

bool EqualsIgnoreCase(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i] != '\0'; ++i) {
        auto ca = static_cast<unsigned char>(a[i]);
        auto cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z') {
            ca = static_cast<unsigned char>(ca + ('a' - 'A'));
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb = static_cast<unsigned char>(cb + ('a' - 'A'));
        }
        if (ca != cb) {
            return false;
        }
    }
    return i == a.size() && b[i] == '\0';
}

bool ParsePositiveInt(const std::string& s, int& out) {
    if (s.empty()) {
        return false;
    }
    char* end = nullptr;
    const long val = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0' || val <= 0 || val > 255) {
        return false;
    }
    out = static_cast<int>(val);
    return true;
}

bool FindUsbDevPath(std::string& outPath) {
    DIR* dir = ::opendir("/sys/bus/usb/devices");
    if (!dir) {
        return false;
    }
    while (const dirent* ent = ::readdir(dir)) {
        const char* name = ent->d_name;
        if (name[0] == '.' || std::strchr(name, ':') != nullptr ||
            std::strncmp(name, "usb", 3) == 0) {
            continue;
        }
        const std::string base = std::string("/sys/bus/usb/devices/") + name;
        const std::string vendor = ReadTrimmed(base + "/idVendor");
        const std::string product = ReadTrimmed(base + "/idProduct");
        if (!EqualsIgnoreCase(vendor, "17cc") || !EqualsIgnoreCase(product, "1600")) {
            continue;
        }
        int busnum = 0;
        int devnum = 0;
        if (!ParsePositiveInt(ReadTrimmed(base + "/busnum"), busnum) ||
            !ParsePositiveInt(ReadTrimmed(base + "/devnum"), devnum)) {
            continue;
        }
        char path[64];
        std::snprintf(path, sizeof(path), "/dev/bus/usb/%03d/%03d", busnum, devnum);
        outPath = path;
        ::closedir(dir);
        return true;
    }
    ::closedir(dir);
    return false;
}

bool FindHidrawPath(std::string& outPath) {
    DIR* dir = ::opendir("/dev");
    if (!dir) {
        return false;
    }
    while (const dirent* ent = ::readdir(dir)) {
        const char* name = ent->d_name;
        if (std::strncmp(name, "hidraw", 6) != 0) {
            continue;
        }
        const std::string path = std::string("/dev/") + name;
        const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK);
        if (fd < 0) {
            continue;
        }
        hidraw_devinfo info{};
        const int rc = ::ioctl(fd, HIDIOCGRAWINFO, &info);
        ::close(fd);
        if (rc >= 0 &&
            static_cast<uint16_t>(info.vendor) == kMk3VendorId &&
            static_cast<uint16_t>(info.product) == kMk3ProductId) {
            outPath = path;
            ::closedir(dir);
            return true;
        }
    }
    ::closedir(dir);
    return false;
}

}  // namespace

bool Mk3Usb::FindHidraw(std::string& path) {
    return FindHidrawPath(path);
}

Mk3Usb::Mk3Usb() = default;

Mk3Usb::Mk3Usb(const Options& options) : options_(options) {}

Mk3Usb::~Mk3Usb() {
    Close();
}

bool Mk3Usb::IsConnected() {
    std::string path;
    return FindUsbDevPath(path);
}

bool Mk3Usb::Open(std::string& error) {
    Close();

    std::string hidPath, usbPath;
    if (!FindUsbDevPath(usbPath)) {
        error = "No Maschine MK3 on USB";
        return false;
    }
    if (!FindHidrawPath(hidPath)) {
        error = "The Maschine MK3 is on USB, but there is no hidraw device for its controls";
        return false;
    }
    const int hid = ::open(hidPath.c_str(), O_RDWR | O_NONBLOCK);
    if (hid < 0) {
        error = "Failed to open " + hidPath + ": " + std::strerror(errno);
        return false;
    }
    const int usb = ::open(usbPath.c_str(), O_RDWR);
    if (usb < 0) {
        error = "Failed to open " + usbPath + ": " + std::strerror(errno);
        ::close(hid);
        return false;
    }

    // Claim only the screen bulk interface; never touch interface 6 (DFU).
    int iface = kMk3ScreenInterface;
    if (::ioctl(usb, USBDEVFS_CLAIMINTERFACE, &iface) < 0) {
        error = "Failed to claim MK3 screen interface " + std::to_string(iface) +
                ": " + std::strerror(errno);
        ::close(usb);
        ::close(hid);
        return false;
    }

    decoder_ = Mk3HidDecoder{};
    gone_ = false;
    std::lock_guard<std::mutex> lock(usbMutex_);
    hidFd_ = hid;
    usbFd_ = usb;
    ifaceClaimed_ = true;
    blitFailed_ = false;
    std::memset(lastLed_, 0, sizeof(lastLed_));
    hasLastLed_ = false;
    std::memset(lastBtnLed_, 0, sizeof(lastBtnLed_));
    hasLastBtnLed_ = false;
    connection_.store(++connections_, std::memory_order_release);
    return true;
}

void Mk3Usb::Close() {
    std::lock_guard<std::mutex> lock(usbMutex_);
    connection_.store(0, std::memory_order_release);
    if (usbFd_ >= 0) {
        if (ifaceClaimed_) {
            int iface = kMk3ScreenInterface;
            ::ioctl(usbFd_, USBDEVFS_RELEASEINTERFACE, &iface);
            ifaceClaimed_ = false;
        }
        ::close(usbFd_);
        usbFd_ = -1;
    }
    if (hidFd_ >= 0) {
        ::close(hidFd_);
        hidFd_ = -1;
    }
}

bool Mk3Usb::TryOpen() {
    std::string error;
    if (Open(error)) {
        watch_.Opened();
        openError_.clear();
        return true;
    }
    std::string usbPath, hidPath;
    const bool onUsb = FindUsbDevPath(usbPath);
    const bool hasHidraw = onUsb && FindHidrawPath(hidPath);
    const Mk3Watch::Advice advice = watch_.Look(onUsb, hasHidraw, std::chrono::steady_clock::now());
    if (advice.say) {
        std::fprintf(stderr, "%s\n", advice.say);
    } else if (hasHidraw && error != openError_) {
        std::fprintf(stderr, "%s\n", error.c_str());
        openError_ = error;
    }
    if (advice.reset) {
        const int usb = ::open(usbPath.c_str(), O_RDWR);
        if (usb < 0 || ::ioctl(usb, USBDEVFS_RESET, nullptr) < 0) {
            std::fprintf(stderr, "The reset failed: %s\n", std::strerror(errno));
        }
        if (usb >= 0) ::close(usb);
    }
    std::fflush(stderr);
    return false;
}

int Mk3Usb::ReadReport(uint8_t* data, size_t size, int timeoutMs) {
    if (hidFd_ < 0 || gone_) {
        // Wait as if nothing was pressed. Otherwise the input thread would take the whole CPU.
        ::usleep(useconds_t(std::max(timeoutMs, 0)) * 1000u);
        return 0;
    }

    pollfd pfd{};
    pfd.fd = hidFd_;
    pfd.events = POLLIN;
    const int ready = ::poll(&pfd, 1, timeoutMs);
    if (ready <= 0) {
        return 0;
    }
    ssize_t n = -1;
    if ((pfd.revents & POLLIN) != 0) {
        n = ::read(hidFd_, data, size);
        if (n > 0) {
            return int(n);
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
            return 0;
        }
    }
    gone_ = true;
    std::fprintf(stderr, "MK3 disconnected.\n");
    return 0;
}

void Mk3Usb::Reconnect() {
    const auto now = std::chrono::steady_clock::now();
    if (hidFd_ >= 0) {
        Close();  // now, because the kernel frees the old device only then
        std::vector<InputEvent> released;
        decoder_.ReleaseAll(released);
        pending_.insert(pending_.end(), released.begin(), released.end());
    } else if (now < nextTry_) {
        return;
    } else if (TryOpen()) {
        std::fprintf(stderr, "MK3 connected again.\n");
    }
    nextTry_ = now + std::chrono::milliseconds(300);
}

bool Mk3Usb::SendReport(const uint8_t* data, size_t size) {
    if (hidFd_ < 0 || size == 0 || (data[0] != 0x80 && data[0] != 0x81)) {
        return false;
    }
    return ::write(hidFd_, data, size) == static_cast<ssize_t>(size);
}

bool Mk3Usb::ReadInput(InputEvent& event, int timeoutMs) {
    if (gone_) Reconnect();
    if (!pending_.empty()) {
        event = pending_.front();
        pending_.pop_front();
        return true;
    }

    uint8_t buf[128];
    const int n = ReadReport(buf, sizeof(buf), timeoutMs);
    if (n <= 0) {
        return false;
    }

    if (options_.dumpHid) {
        std::printf("MK3 HID (%d B):", n);
        for (int i = 0; i < n; ++i) {
            std::printf(" %02x", buf[i]);
        }
        std::printf("\n");
        std::fflush(stdout);
    }

    std::vector<InputEvent> events;
    decoder_.Feed(buf, static_cast<size_t>(n),
                  seqView_.load(std::memory_order_relaxed), events);
    for (const InputEvent& ev : events) {
        pending_.push_back(ev);
    }
    if (!pending_.empty()) {
        event = pending_.front();
        pending_.pop_front();
        return true;
    }
    return false;
}

bool Mk3Usb::Blit(int screen, const Rect& area, const uint16_t* pixels, int stride) {
    if ((screen != 0 && screen != 1) || pixels == nullptr || stride <= 0 || area.Empty()) {
        return false;
    }

    std::lock_guard<std::mutex> lock(usbMutex_);
    if (usbFd_ < 0 || !ifaceClaimed_) {
        return false;
    }

    EncodeMk3ScreenPacket(screen, area, pixels, stride,
                          options_.useRle, options_.bgr565, packet_);
    if (packet_.empty()) {
        return false;
    }

    // Transmit the complete packet without cutting it short; partial transfers lock the MK3 screens.
    size_t offset = 0;
    while (offset < packet_.size()) {
        const size_t chunk = std::min<size_t>(kUsbBulkChunkBytes, packet_.size() - offset);
        usbdevfs_bulktransfer bt{};
        bt.ep = kMk3ScreenEndpointOut;
        bt.len = static_cast<unsigned int>(chunk);
        bt.timeout = kUsbBulkTimeoutMs;
        bt.data = packet_.data() + offset;

        const int sent = ::ioctl(usbFd_, USBDEVFS_BULK, &bt);
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent <= 0) {
            if (!blitFailed_) {
                std::fprintf(stderr, "MK3 screen transfer failed at byte %zu of %zu: %s. If a screen stays frozen, "
                                     "power-cycle the MK3.\n",
                             offset, packet_.size(), sent < 0 ? std::strerror(errno) : "nothing sent");
                blitFailed_ = true;
            }
            return false;
        }
        offset += static_cast<size_t>(sent);
    }
    return true;
}

void Mk3Usb::SetBacklight(int percent) {
    const int connection = Connection();
    if (connection == 0 || (connection == backlightConnection_ && percent == backlightAsked_)) return;
    std::lock_guard<std::mutex> lock(usbMutex_);
    if (hidFd_ < 0) return;
    const bool first = connection != backlightConnection_;
    backlightConnection_ = connection;
    backlightAsked_ = percent;

    uint8_t report[64] = {0xF8};
    const int size = ::ioctl(hidFd_, HIDIOCGFEATURE(sizeof report), report);
    backlight_ = size > 0 ? Mk3Backlight(report, size_t(size)) : -1;
    if (backlight_ < 0) {
        if (first) std::fprintf(stderr, "The backlight of the MK3 cannot be set: report 0xF8 is not as expected.\n");
        return;
    }
    if (firstBacklight_ < 0) firstBacklight_ = backlight_;
    const int wanted = percent >= 0 ? percent : firstBacklight_;
    if (wanted == backlight_ || !SetMk3Backlight(report, size_t(size), wanted)) return;
    if (::ioctl(hidFd_, HIDIOCSFEATURE(size), report) < 0)
        std::fprintf(stderr, "Setting the backlight failed: %s\n", std::strerror(errno));
    else
        backlight_ = wanted;
}

void Mk3Usb::ShowPanel(const PanelState& state) {
    seqView_.store(state.view == 1, std::memory_order_relaxed);

    std::lock_guard<std::mutex> lock(usbMutex_);
    if (hidFd_ < 0) {
        return;
    }

    // Each report goes out when it has changed. One that did not get through is sent again with the next frame.
    const auto send = [this](const uint8_t* report, uint8_t* last, size_t size, bool& hasLast) {
        if (hasLast && std::memcmp(last, report, size) == 0) {
            return;
        }
        hasLast = ::write(hidFd_, report, size) == static_cast<ssize_t>(size);
        std::memcpy(last, report, size);
    };
    const PanelLights lights = LightsFor(state);
    uint8_t pads[42];
    BuildMk3PadLedReport(lights, pads);
    send(pads, lastLed_, sizeof(pads), hasLastLed_);
    if (options_.buttonLeds) {
        uint8_t buttons[63];
        BuildMk3ButtonLedReport(lights, buttons);
        send(buttons, lastBtnLed_, sizeof(buttons), hasLastBtnLed_);
    }
}

}  // namespace monad
