// What the SETTINGS page shows about the board.
#pragma once
#include <sys/statvfs.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <string>

#include "hal/linux/Card.h"

namespace monad {

// That programs can still get, without swapping anything out. -1 if Linux does not say.
inline int FreeMemoryMb() {
    std::FILE* f = std::fopen("/proc/meminfo", "r");
    if (!f) return -1;
    char line[128];
    long kb = -1;
    while (kb < 0 && std::fgets(line, sizeof line, f))
        if (std::sscanf(line, "MemAvailable: %ld kB", &kb) != 1) kb = -1;
    std::fclose(f);
    return kb < 0 ? -1 : int(kb / 1024);
}

// Both -1 if the folder is not on a card.
inline void CardSpace(const std::string& folder, int64_t& free, int64_t& size) {
    free = size = -1;
    if (!OnMountedCard(folder)) return;
    std::string path = folder;
    struct statvfs info {};
    while (::statvfs(path.empty() ? "/" : path.c_str(), &info) != 0) {
        const size_t slash = path.rfind('/');
        if (slash == std::string::npos) return;
        path.resize(slash);
    }
    free = int64_t(info.f_bavail) * int64_t(info.f_frsize);
    size = int64_t(info.f_blocks) * int64_t(info.f_frsize);
}

// A copy in /root goes before the one of the image, so it matters which one runs.
inline void ProgramPath(char* text, size_t size) {
    const ssize_t length = ::readlink("/proc/self/exe", text, size - 1);
    text[length > 0 ? length : 0] = 0;
}

}  // namespace monad
