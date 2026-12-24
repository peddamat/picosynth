#include "engine/Macros.h"

namespace monad {

int FindTarget(const Macro& macro, int track, int slot) {
    for (int i = 0; i < macro.count; ++i)
        if (macro.targets[i].track == track && macro.targets[i].slot == slot) return i;
    return -1;
}

bool AddTarget(Macro& macro, const MacroTarget& target) {
    int i = FindTarget(macro, target.track, target.slot);
    if (i < 0) {
        if (macro.count >= kMacroTargets) return false;
        i = macro.count++;
    }
    macro.targets[i] = target;
    return true;
}

void RemoveTarget(Macro& macro, int index) {
    if (index < 0 || index >= macro.count) return;
    for (int i = index; i + 1 < macro.count; ++i) macro.targets[i] = macro.targets[i + 1];
    macro.targets[--macro.count] = {};
}

float MacroOffset(const Macro (&macros)[kNumMacros], int track, int slot) {
    float offset = 0.0f;
    for (const Macro& macro : macros) {
        const int i = FindTarget(macro, track, slot);
        if (i >= 0) offset += macro.value * macro.targets[i].depth;
    }
    return offset;
}

}  // namespace monad
