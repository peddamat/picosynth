// The older saves of a project, and what is different in them.
#pragma once
#include <memory>

#include "app/Project.h"
#include "ui/SamplerState.h"

namespace monad {

// What the loader read for the VERSIONS page.
struct ProjectVersions {
    char name[kMaxFileName] = {};  // of the project file
    // 0 is the project file itself, and n the save n before it.
    struct Save {
        LoadError error = LoadError::CannotOpen;  // of a file that is not there
        std::unique_ptr<ProjectData> project;     // null on error
    };
    Save saves[kProjectVersions + 1];
};

// Says for each track, and for the rest of the song, what is different in `then`. Both have to come from
// ReadProject, because the text of a project rounds its numbers.
void DescribeChanges(const ProjectData& then, const ProjectData& now, VersionState& to);

}  // namespace monad
