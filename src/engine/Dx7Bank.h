// DX7 voices from .syx files: the 32-voice bulk dump that every DX7 librarian writes.
#pragma once
#include <cstdint>
#include <istream>

#include "engine/EnginePatch.h"
#include "engine/Sample.h"

namespace monad {

constexpr int kDx7PatchBytes = kPatchBytes;
constexpr int kDx7BankVoices = 32;

using Dx7Patch = EnginePatch;  // in the packed layout of the bulk dump
struct Dx7Bank {
    Dx7Patch voices[kDx7BankVoices];
};

// Never call this from the audio thread. Also takes a bare 4096-byte bank without a header. The checksum
// is not compared, because many banks in circulation have a wrong one, and every value is limited anyway.
bool ReadDx7Bank(std::istream& in, Dx7Bank& bank);

// Forces every value into the DX7's range. MSFA uses some of them as indexes without checking.
void LimitDx7Patch(Dx7Patch& patch);

void Dx7PatchName(const Dx7Patch& patch, char name[11]);
// Knob position at which slot 0..3 leaves the patch as it is. ALGO and FEEDBACK follow the patch.
float Dx7PatchParam(const Dx7Patch& patch, int slot);

}  // namespace monad
