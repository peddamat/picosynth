// Changes the USB port between host and device while running, over and over, and times how long each side needs to
// answer. The groovebox can only find out what is on its port if this works. See part 4 of boardtest/README.md.
#include <fcntl.h>
#include <signal.h>
#include <sys/klog.h>
#include <sys/mount.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "Report.h"
#include "hal/linux/Mk3Usb.h"

namespace {

constexpr const char* kOtgMode = "/sys/devices/platform/ff3e0000.usb2-phy/otg_mode";
constexpr const char* kDrMode = "/proc/device-tree/usbdrd/usb@ffb00000/dr_mode";
constexpr const char* kDebugMode = "/sys/kernel/debug/usb/ffb00000.usb/mode";
constexpr const char* kGadget = "/sys/kernel/config/usb_gadget/rockchip/";
constexpr const char* kSaved = "/root/boardtest-role.txt";

volatile sig_atomic_t g_stop = 0;

double Milliseconds() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return double(t.tv_sec) * 1000.0 + double(t.tv_nsec) / 1e6;
}

// Waits until done() is true. Returns the time since start in ms, or -1 if it took longer than limitMs from now.
int WaitFor(const std::function<bool()>& done, double start, int limitMs) {
    const double end = Milliseconds() + limitMs;
    while (!done()) {
        if (Milliseconds() > end) return -1;
        usleep(10000);
    }
    return int(Milliseconds() - start);
}

// /tmp is gone after a restart, and a test that hangs the board has to leave a trace.
void Save() {
    FILE* in = std::fopen("/tmp/boardtest.txt", "rb");
    FILE* out = in ? std::fopen(kSaved, "wb") : nullptr;
    char buffer[4096];
    if (out) {
        for (size_t n; (n = std::fread(buffer, 1, sizeof buffer, in)) > 0;) std::fwrite(buffer, 1, n, out);
        std::fflush(out);
        fsync(fileno(out));
        std::fclose(out);
    }
    if (in) std::fclose(in);
}

std::vector<int> FindPrograms(const char* name) {
    std::vector<int> pids;
    for (const auto& pid : List("/proc")) {
        if (pid[0] < '0' || pid[0] > '9' || ReadText("/proc/" + pid + "/comm") != name) continue;
        pids.push_back(std::atoi(pid.c_str()));
    }
    return pids;
}

std::string KernelLog() {
    const int size = klogctl(10, nullptr, 0);
    if (size <= 0) return "";
    std::string text(size_t(size), '\0');
    const int n = klogctl(3, text.data(), size);
    text.resize(size_t(std::max(n, 0)));
    return text;
}

// Shows the kernel's complaints since the mark, or all lines about the USB port if everything is wanted.
int ShowKernelLog(const std::string& mark, bool everything) {
    std::string log = KernelLog();
    const size_t from = mark.empty() ? std::string::npos : log.rfind(mark);
    if (from != std::string::npos) log.erase(0, from);
    int bad = 0, shown = 0;
    for (size_t at = 0; at < log.size();) {
        const size_t end = std::min(log.find('\n', at), log.size());
        const std::string line = log.substr(at, end - at);
        at = end + 1;
        const auto has = [&line](const char* word) { return line.find(word) != std::string::npos; };
        const bool serious = has("Oops") || has("BUG") || has("WARNING") || has("Unable to handle") ||
                             has("Call trace") || has("dr_mode forced") || has("failed to initialize");
        bad += serious;
        if ((serious || (everything && (has("dwc3") || has("usb2-phy") || has("usb2phy")))) && ++shown <= 30)
            Say("  %s\n", line.c_str());
    }
    return bad;
}

class Port {
public:
    // Two ways lead to the same switch in the kernel. The first is the documented one.
    enum class Way { OtgMode, Debug };
    Way way = Way::OtgMode;

    Port() {
        const auto controllers = List("/sys/class/udc");
        if (!controllers.empty()) controller_ = controllers[0];
    }

    bool Set(bool host) const {
        if (way == Way::Debug) return WriteText(kDebugMode, host ? "host" : "device");
        return WriteText(kOtgMode, host ? "host" : "peripheral");
    }
    bool IsHost() const { return Exists("/sys/bus/usb/devices/usb1"); }
    bool IsDevice() const { return !List("/sys/class/udc").empty(); }
    bool ComputerAnswered() const { return ReadText("/sys/class/udc/" + controller_ + "/state") == "configured"; }

    // What a computer sees goes away in an orderly way before the port becomes a host, and comes back after it.
    void Hide() const { WriteText((std::string(kGadget) + "UDC").c_str(), "none"); }
    bool Show() const { return WriteText((std::string(kGadget) + "UDC").c_str(), controller_.c_str()); }

    // adbd takes the whole gadget down whenever it loses the port, which has nothing to do with this test.
    void RemoveAdb() const {
        Hide();
        const std::string config = std::string(kGadget) + "configs/b.1/";
        for (const auto& name : List(config.c_str())) {
            char target[256] = {};
            const std::string link = config + name;
            const bool isLink = readlink(link.c_str(), target, sizeof target - 1) > 0;
            if (isLink && std::strstr(target, "ffs.adb")) unlink(link.c_str());
        }
        for (const int pid : FindPrograms("adbd")) kill(pid, SIGKILL);
    }

private:
    std::string controller_ = "ffb00000.usb";
};

bool Mk3Ready() {
    std::string path;
    if (!monad::Mk3Usb::IsConnected() || !monad::Mk3Usb::FindHidraw(path)) return false;
    const int card = FindUsbSoundCard();
    return card >= 0 && ReadText("/proc/asound/card" + std::to_string(card) + "/usbid") == "17cc:1600";
}

struct Times {
    std::vector<int> ms;
    int failed = 0;
    void Add(int value) { value < 0 ? void(++failed) : ms.push_back(value); }
    void Print(const char* what) const {
        if (ms.empty()) return Say("%-22s never\n", what);
        Say("%-22s %zu of %zu times, %d to %d ms\n", what, ms.size(), ms.size() + size_t(failed),
            *std::min_element(ms.begin(), ms.end()), *std::max_element(ms.begin(), ms.end()));
    }
};

// What the image does for a computer. With "otg", S50usbdevice has to be told that the port is a device. The last two
// scripts are in images from before 25 December 2026.
bool StartGadget() {
    const int status = std::system("(export PICOSYNTH_PORT=device; "
                                   "/etc/init.d/S50usbdevice stop; /etc/init.d/S50usbdevice start; "
                                   "for f in /etc/init.d/S55uac2 /etc/init.d/S90usb0; do "
                                   "[ ! -x $f ] || $f start; done) >/dev/null 2>&1");
    return status == 0 && Exists(kGadget);
}

int Finish(int result) {
    Save();
    std::printf("Report saved in %s\n", kSaved);
    return result;
}

}  // namespace

int TestRole(int rounds) {
    // The network goes away with each change, and the SSH connection with it. That must not end the test.
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, [](int) { g_stop = 1; });
    signal(SIGTERM, [](int) { g_stop = 1; });

    ShowSystem();
    ShowUsb();
    Say("\n== USB ROLE, %d rounds\n", rounds);

    // The MK3 locks its screens if the port changes in the middle of a transfer.
    if (!FindPrograms("monad-pico").empty()) {
        Say("PROBLEM: monad-pico is running. Stop it first.\n");
        return Finish(1);
    }
    const std::string fixed = ReadText(kDrMode).c_str();  // ends with a zero byte
    Say("dr_mode %s\n", fixed.empty() ? "unknown" : fixed.c_str());
    if (fixed != "otg") {
        Say("PROBLEM: the port cannot change its role in this mode. Run \"bash usb-mode.sh otg\" and restart.\n");
        return Finish(1);
    }
    if (!Exists(kOtgMode)) {
        Say("PROBLEM: %s is missing\n", kOtgMode);
        return Finish(1);
    }

    // It changes the port until it finds something, also without the groovebox.
    for (const int pid : FindPrograms("usb-port")) kill(pid, SIGTERM);
    Port port;
    const std::string mark = "boardtest role " + std::to_string(getpid());
    WriteText("/dev/kmsg", (mark + "\n").c_str());
    if (!port.IsDevice()) {  // S50usbdevice sets the network up only for a device
        port.Set(false);
        WaitFor([&] { return port.IsDevice(); }, Milliseconds(), 3000);
    }
    if (!Exists(kGadget) && !StartGadget()) Say("S50usbdevice did not make a network device\n");
    port.RemoveAdb();

    Times toHost, toDevice, mk3, computer;
    bool hasMk3 = false, hasComputer = false;
    for (int round = 1; round <= rounds && !g_stop; ++round) {
        Say("round %d: ", round);
        Save();
        port.Hide();
        double start = Milliseconds();
        port.Set(true);
        int ms = WaitFor([&] { return port.IsHost(); }, start, 3000);
        if (ms < 0 && round == 1) {
            Say("otg_mode did not make it a host, trying debugfs: ");
            if (!Exists("/sys/kernel/debug/usb")) mount("none", "/sys/kernel/debug", "debugfs", 0, nullptr);
            port.way = Port::Way::Debug;
            start = Milliseconds();
            port.Set(true);
            ms = WaitFor([&] { return port.IsHost(); }, start, 3000);
        }
        toHost.Add(ms);
        if (ms < 0) {
            Say("did not become a host\n");
            break;
        }
        Say("host after %d ms, ", ms);
        // The first round finds out what is connected. After that only what is there gets the time to answer.
        ms = WaitFor(Mk3Ready, start, round == 1 || hasMk3 ? 8000 : 300);
        hasMk3 = hasMk3 || ms >= 0;
        if (hasMk3) mk3.Add(ms);
        if (hasMk3) Say(ms < 0 ? "MK3 MISSING, " : "MK3 after %d ms, ", ms);

        Save();
        start = Milliseconds();
        port.Set(false);
        ms = WaitFor([&] { return port.IsDevice(); }, start, 3000);
        toDevice.Add(ms);
        if (ms < 0) {
            Say("did not become a device\n");
            break;
        }
        Say("device after %d ms", ms);
        const bool shown = port.Show();
        const int patience = (round == 1 && !hasMk3) || hasComputer ? 15000 : 300;
        ms = shown ? WaitFor([&] { return port.ComputerAnswered(); }, start, patience) : -1;
        hasComputer = hasComputer || ms >= 0;
        if (hasComputer) computer.Add(ms);
        if (hasComputer) Say(ms < 0 ? ", computer MISSING" : ", computer after %d ms", ms);
        Say(shown ? "\n" : ", COULD NOT SHOW THE NETWORK DEVICE\n");
    }

    Say("\n");
    toHost.Print("became a host");
    toDevice.Print("became a device");
    if (hasMk3) mk3.Print("MK3 answered");
    if (hasComputer) computer.Print("computer answered");
    if (port.way == Port::Way::Debug && !toHost.ms.empty()) Say("only debugfs works, otg_mode does not\n");
    const size_t wanted = size_t(rounds);
    const bool changes = toHost.ms.size() == wanted && toDevice.ms.size() == wanted;
    const bool answers = (hasMk3 || hasComputer) && mk3.failed + computer.failed == 0;
    Say("kernel messages:\n");
    const int bad = ShowKernelLog(mark, !changes);
    if (!bad && changes) Say("  no complaints\n");
    if (!changes) {
        Say("what it said at the start:\n");
        ShowKernelLog("", true);
    }
    if (g_stop) Say("RESULT: stopped early\n");
    else if (!changes) Say("RESULT: the role can NOT be changed reliably\n");
    else if (!hasMk3 && !hasComputer) Say("RESULT: the role changes, but nothing answered. Is a PC or the MK3 there?\n");
    else if (!answers || bad) Say("RESULT: the role changes, but with the problems above\n");
    else Say("RESULT: the role can be changed while running\n");

    if (hasMk3) {
        port.Hide();
        port.Set(true);
        Say("The port is a host now, for the MK3.\n");
    } else {
        // Both ways, in case the first one only looked as if it did nothing.
        WriteText(kDebugMode, "device");
        WriteText(kOtgMode, "peripheral");
        const bool device = WaitFor([&] { return port.IsDevice(); }, Milliseconds(), 3000) >= 0;
        StartGadget();  // brings ADB, sound and the usual address back
        Say(device ? "The port is a device again, for the PC.\n"
                   : "The port did NOT come back for the PC. Restart the board.\n");
    }
    return Finish(changes && answers && !bad && !g_stop ? 0 : 1);
}
