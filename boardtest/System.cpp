#include <dirent.h>
#include <pthread.h>
#include <sched.h>
#include <malloc.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Report.h"

void Say(const char* format, ...) {
    static FILE* file = std::fopen("/tmp/boardtest.txt", "w");
    va_list args;
    va_start(args, format);
    std::vprintf(format, args);
    va_end(args);
    std::fflush(stdout);
    if (!file) return;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fflush(file);
}

bool RealTime(int priority) {
    sched_param p{};
    p.sched_priority = priority;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &p) == 0;
}

static std::string ReadText(const std::string& path) {
    std::string text;
    if (FILE* f = std::fopen(path.c_str(), "r")) {
        char buffer[512];
        size_t n;
        while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0 && text.size() < 65536) text.append(buffer, n);
        std::fclose(f);
    }
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    return text;
}

void UseSmallThreadStacks() {
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 512 * 1024);
    pthread_setattr_default_np(&attributes);
    pthread_attr_destroy(&attributes);
    // One heap for all threads. Otherwise glibc maps a new heap per thread, and locking memory
    // locks those too.
    mallopt(M_ARENA_MAX, 1);
}

double LockMemory() {
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0) return -1.0;
    const std::string status = ReadText("/proc/self/status");
    // Locking loads every page into RAM, so resident memory is what it really costs.
    const size_t at = status.find("VmRSS:");
    return at == std::string::npos ? 0.0 : std::atoi(status.c_str() + at + 6) / 1024.0;
}

void UnlockMemory() { munlockall(); }

static bool Exists(const char* path) { return access(path, F_OK) == 0; }

static std::vector<std::string> List(const char* folder) {
    std::vector<std::string> names;
    if (DIR* d = opendir(folder)) {
        while (dirent* e = readdir(d))
            if (e->d_name[0] != '.') names.push_back(e->d_name);
        closedir(d);
    }
    std::sort(names.begin(), names.end());
    return names;
}

static const char* const kGovernor = "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor";

static bool WriteText(const char* path, const char* text) {
    FILE* f = std::fopen(path, "w");
    if (!f) return false;
    const bool ok = std::fputs(text, f) >= 0;
    return std::fclose(f) == 0 && ok;
}

FullSpeed::FullSpeed() {
    std::snprintf(before_, sizeof before_, "%s", ReadText(kGovernor).c_str());
    if (before_[0] && !WriteText(kGovernor, "performance")) Say("(could not set full CPU speed, results may be low)\n");
}
FullSpeed::~FullSpeed() {
    if (before_[0]) WriteText(kGovernor, before_);
}

void ShowSystem() {
    utsname u{};
    uname(&u);
    Say("\n== SYSTEM\n");
    Say("board     %s\n", ReadText("/proc/device-tree/model").c_str());
    Say("kernel    %s %s\n", u.release, u.version);
    Say("preempt   %s\n", std::strstr(u.version, "PREEMPT") ? "yes" : "no");
    const std::string mhz = ReadText("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq");
    const std::string most = ReadText("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq");
    Say("cpu       %d core(s), now %d MHz, max %d MHz, governor was %s\n", int(sysconf(_SC_NPROCESSORS_ONLN)),
        std::atoi(mhz.c_str()) / 1000, std::atoi(most.c_str()) / 1000, ReadText(kGovernor).c_str());
    Say("drivers   hid %s, usb sound %s, usb host %s\n", Exists("/sys/bus/hid") ? "yes" : "NO",
        Exists("/sys/bus/usb/drivers/snd-usb-audio") ? "yes" : "NO",
        Exists("/sys/bus/platform/drivers/xhci-hcd") ? "yes" : "NO");
    std::string usbDrivers;
    for (const auto& name : List("/sys/bus/usb/drivers")) usbDrivers += " " + name;
    Say("usb drivers%s\n", usbDrivers.c_str());
    std::string modules;
    const std::string loaded = ReadText("/proc/modules");
    for (size_t at = 0; at < loaded.size();) {
        const size_t end = loaded.find('\n', at);
        modules += " " + loaded.substr(at, loaded.find(' ', at) - at);
        if (end == std::string::npos) break;
        at = end + 1;
    }
    Say("modules  %s\n", modules.empty() ? " none" : modules.c_str());
    Say("load      %s\n", ReadText("/proc/loadavg").c_str());
    std::string busy;
    for (const auto& pid : List("/proc")) {
        if (pid[0] < '0' || pid[0] > '9') continue;
        const std::string status = ReadText("/proc/" + pid + "/status");
        const size_t rss = status.find("VmRSS:");
        if (rss == std::string::npos || std::atoi(status.c_str() + rss + 6) < 1500) continue;
        busy += " " + ReadText("/proc/" + pid + "/comm") + "(" + std::to_string(std::atoi(status.c_str() + rss + 6) / 1024) + "MB)";
    }
    Say("programs %s\n", busy.empty() ? " none above 1.5 MB" : busy.c_str());
}

void ShowMemory() {
    const std::string info = ReadText("/proc/meminfo");
    const auto mb = [&info](const char* name) {
        const size_t at = info.find(name);
        return at == std::string::npos ? 0.0 : std::atoi(info.c_str() + at + std::strlen(name)) / 1024.0;
    };
    Say("\n== MEMORY\n");
    Say("total %.1f MB, available now %.1f MB\n", mb("MemTotal:"), mb("MemAvailable:"));
    Say("reserved for the camera (CMA) %.1f MB, of which free %.1f MB\n", mb("CmaTotal:"), mb("CmaFree:"));
    Say("free %.1f MB, cached %.1f MB, kernel slab %.1f MB, page tables %.1f MB\n", mb("MemFree:"), mb("Cached:"),
        mb("Slab:"), mb("PageTables:"));
    Say("boot options: %s\n", ReadText("/proc/cmdline").c_str());
    Say("the groovebox wants about 34 MB: 28 samples, 4 engines and effects, 2 screens and program\n");
}

void ShowUsb() {
    Say("\n== USB\n");
    const std::string mode = ReadText("/sys/devices/platform/ff3e0000.usb2-phy/otg_mode");
    Say("port mode %s\n", mode.empty() ? "unknown" : mode.c_str());
    int count = 0;
    for (const auto& name : List("/sys/bus/usb/devices")) {
        const std::string path = "/sys/bus/usb/devices/" + name + "/";
        if (name.find(':') != std::string::npos || name.compare(0, 3, "usb") == 0) continue;
        ++count;
        Say("%-6s %s:%s %s Mbit/s, asks for %s  %s %s\n", name.c_str(), ReadText(path + "idVendor").c_str(),
            ReadText(path + "idProduct").c_str(), ReadText(path + "speed").c_str(), ReadText(path + "bMaxPower").c_str(),
            ReadText(path + "manufacturer").c_str(), ReadText(path + "product").c_str());
    }
    if (!count) Say("no USB devices connected\n");
    Say("sound cards:\n%s\n", ReadText("/proc/asound/cards").c_str());
    const int card = FindUsbSoundCard();
    if (card >= 0) Say("formats of card %d:\n%s\n", card, ReadText("/proc/asound/card" + std::to_string(card) + "/stream0").c_str());
}

int FindUsbSoundCard() {
    for (int card = 0; card < 8; ++card)
        if (Exists(("/proc/asound/card" + std::to_string(card) + "/usbid").c_str())) return card;
    return -1;
}
