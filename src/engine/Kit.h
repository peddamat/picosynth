// A kit: which drum is on each of the 16 pads, and how it is set. Both the engine and the screens read it.
#pragma once
#include <cstdint>

#include "engine/EnginePatch.h"

namespace monad {

constexpr int kKitPads = 16;
constexpr int kKitFirstNote = 36;  // pad 1, as in General MIDI. The notes above and below repeat the 16 pads

enum class KitGroup : uint8_t { Kick, Snare, Hats, Perc };  // what the second page of knobs sets the level of

// One pad is 8 bytes of the patch, in this order.
struct KitPad {
    uint8_t model;                      // a DrumModel
    uint8_t tune;                       // 128 = as designed, a quarter of a semitone per step
    uint8_t decay, tone, punch;         // 128 = as designed
    uint8_t level;                      // 192 = 0 dB, a quarter of a dB per step, 0 = off
    uint8_t pan;                        // 128 = middle
    uint8_t mode;                       // bits 0-1: choke group, 0 = none. Bits 4-7: drive
};
static_assert(sizeof(KitPad) * kKitPads == kPatchBytes, "a kit fills a patch");

KitPad PadOf(const EnginePatch& kit, int pad);
int KitPadOf(int note);
KitGroup KitGroupOf(int pad);
const char* KitPadName(int pad);       // what the pad is for, such as CLOSED HAT
const char* KitPadShortName(int pad);  // two or three letters

void LimitKit(EnginePatch& kit);
const EnginePatch& DefaultKit();

}  // namespace monad
