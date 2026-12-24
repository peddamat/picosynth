// The four MACRO knobs. Each moves up to four knobs of the tracks at once. A macro really moves them: a knob is
// at its rest position plus, for every macro that has it as a target, macro value times depth.
#pragma once
#include <cstdint>

#include "core/Config.h"

namespace monad {

constexpr int kNumMacros = 4, kMacroTargets = 4;
constexpr float kNewMacroDepth = 0.5f;

struct MacroTarget {
    uint8_t track = 0, slot = 0;  // slot: a ParamSlot or LockSlot, the same knobs that steps can lock
    float depth = 0.0f;           // -1..1, how far the knob goes when the macro is fully up
    // Where the knob is with all macros at 0. Outside 0..1 if the knob was turned by hand while a macro held it
    // up or down. The same in every macro that moves this knob.
    float rest = 0.0f;
};
constexpr float kMinMacroRest = -float(kNumMacros), kMaxMacroRest = 1.0f + float(kNumMacros);

struct Macro {
    float value = 0.0f;  // 0..1
    uint8_t count = 0;
    MacroTarget targets[kMacroTargets];
};

int FindTarget(const Macro& macro, int track, int slot);  // -1 if there is none
bool AddTarget(Macro& macro, const MacroTarget& target);  // replaces one for the same knob. False if full
void RemoveTarget(Macro& macro, int index);
float MacroOffset(const Macro (&macros)[kNumMacros], int track, int slot);  // of all macros together

// What the screens show.
struct MacroState {
    enum class Note : uint8_t { None, Added, Full, NoTrackKnob };  // about the last knob while assigning
    Macro macros[kNumMacros];
    uint8_t selected = 0;
    bool assigning = false;  // the next track knob that is turned becomes a target of the selected macro
    Note note = Note::None;
};

}  // namespace monad
