// Is a folder on a memory card, or would it be in the flash because nothing is mounted there?
#pragma once
#include <sys/stat.h>

#include <string>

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

}  // namespace monad
