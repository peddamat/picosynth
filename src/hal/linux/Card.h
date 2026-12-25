// Is a folder on a memory card, or would it be in the flash because nothing is mounted there?
#pragma once
#include <mntent.h>
#include <sys/mount.h>
#include <sys/stat.h>

#include <cstdio>

#include <string>
#include <vector>

namespace monad {

// True if the folder, or the nearest one above it that exists, is on another file system than /. The start script makes
// the mount point in any case, so its folder being there says nothing.
inline bool OnMountedCard(const std::string& folder) {
    struct stat root {}, here {};
    if (::stat("/", &root) != 0) return false;
    std::string path = folder;
    while (::stat(path.empty() ? "/" : path.c_str(), &here) != 0) {
        const size_t slash = path.rfind('/');
        if (slash == std::string::npos) return false;
        path.resize(slash);
    }
    return here.st_dev != root.st_dev;
}

// Takes the card off all the places where it is mounted, because the image of the board mounts it twice. False if a file
// on it is still open somewhere. What was written is safe then too, after sync, but the card stays marked as in use.
inline bool UnmountCard(const std::string& folder) {
    if (!OnMountedCard(folder)) return true;
    struct stat card {}, here {};
    std::string path = folder;
    while (::stat(path.c_str(), &card) != 0) path.resize(path.rfind('/'));
    bool good = true;
    std::FILE* mounts = ::setmntent("/proc/self/mounts", "r");
    if (!mounts) return false;
    std::vector<std::string> places;
    while (const mntent* m = ::getmntent(mounts))
        if (::stat(m->mnt_dir, &here) == 0 && here.st_dev == card.st_dev) places.push_back(m->mnt_dir);
    ::endmntent(mounts);
    for (const std::string& place : places) good = ::umount(place.c_str()) == 0 && good;
    return good && !places.empty();
}

}  // namespace monad
