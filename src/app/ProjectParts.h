// What the readers of both project versions share. Only for Project.cpp and ProjectV1.cpp.
#pragma once
#include <string>

#include "app/Project.h"

namespace monad {

bool ReadPatchHex(const std::string& hex, EngineId engine, EnginePatch& patch);

// One line after the first. False if it is damaged.
bool ReadProjectV1Line(const std::string& line, ProjectData& project, bool& hasEffects);

}  // namespace monad
