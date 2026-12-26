#include "engine/EnginePatch.h"

#include <cstring>

#include "engine/Dx7Bank.h"
#include "engine/Kit.h"
#include "engine/Poly.h"
#include "engine/Tone.h"

namespace monad {

bool operator==(const EnginePatch& a, const EnginePatch& b) {
    return a.engine == b.engine && std::memcmp(a.bytes, b.bytes, sizeof a.bytes) == 0;
}

void LimitPatch(EnginePatch& patch) {
    if (patch.engine == EngineId::Kit) LimitKit(patch);
    else if (patch.engine == EngineId::Poly) LimitPoly(patch);
    else if (patch.engine == EngineId::MsfaDx7) LimitDx7Patch(patch);
    else LimitTone(patch);
}

float PatchParam(const EnginePatch& patch, int slot) {
    return patch.engine == EngineId::MsfaDx7 ? Dx7PatchParam(patch, slot) : DefaultParam(patch.engine, 0, slot);
}

}  // namespace monad
