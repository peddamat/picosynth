#include "engine/Dx7Bank.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace monad {

namespace {
constexpr size_t kBankBytes = size_t(kDx7PatchBytes) * kDx7BankVoices;
constexpr size_t kMaxFileBytes = 1 << 20;  // a dump of a whole instrument is far smaller
constexpr int kOperatorBytes = 17;
constexpr int kNameAt = 118;

void Limit(uint8_t& value, int highest) { value = uint8_t(std::min(int(value & 127), highest)); }

// F0 43 0n 09 20 00: Yamaha, any channel, 32 voices, 4096 bytes.
bool IsBankHeader(const uint8_t* p) {
    return p[0] == 0xF0 && p[1] == 0x43 && (p[2] & 0xF0) == 0 && p[3] == 0x09 && p[4] == 0x20 && p[5] == 0x00;
}
}  // namespace

bool ReadDx7Bank(std::istream& in, Dx7Bank& bank) {
    std::string file;
    char part[1024];
    while (file.size() <= kMaxFileBytes && (in.read(part, sizeof part), in.gcount() > 0))
        file.append(part, size_t(in.gcount()));
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(file.data());

    size_t at = 0;
    if (file.size() != kBankBytes || bytes[0] == 0xF0) {
        while (at + 6 + kBankBytes <= file.size() && !IsBankHeader(bytes + at)) ++at;
        at += 6;
        if (at + kBankBytes > file.size()) return false;
    }
    for (int v = 0; v < kDx7BankVoices; ++v) {
        std::memcpy(bank.voices[v].bytes, bytes + at + size_t(v) * kDx7PatchBytes, kDx7PatchBytes);
        LimitDx7Patch(bank.voices[v]);
    }
    return true;
}

void LimitDx7Patch(Dx7Patch& patch) {
    uint8_t* p = patch.bytes;
    for (int i = 0; i < kDx7PatchBytes; ++i) p[i] &= 127;
    for (int op = 0; op < 6; ++op) {
        uint8_t* o = p + op * kOperatorBytes;
        for (int i = 0; i < 11; ++i) Limit(o[i], 99);       // rates, levels, break point, depths
        o[11] &= 15;                                        // curves
        if ((o[12] >> 3) > 14) o[12] = uint8_t(14 << 3 | (o[12] & 7));  // detune
        o[13] &= 31;
        Limit(o[14], 99);  // output level
        Limit(o[16], 99);  // fine frequency
    }
    for (int i = 102; i < 110; ++i) Limit(p[i], 99);  // pitch envelope
    p[110] &= 31;                                     // algorithm
    p[111] &= 15;                                     // feedback, key sync
    for (int i = 112; i < 116; ++i) Limit(p[i], 99);  // LFO
    if ((p[116] >> 1 & 7) > 5) p[116] &= 0x71;        // LFO wave: there are only six
    Limit(p[117], 48);                                // transpose
}

void Dx7PatchName(const Dx7Patch& patch, char name[11]) {
    int length = 0;
    for (int i = 0; i < 10; ++i) {
        const char c = char(patch.bytes[kNameAt + i]);
        name[i] = c >= 32 && c < 127 ? c : ' ';
        if (name[i] != ' ') length = i + 1;
    }
    name[length] = 0;
}

float Dx7PatchParam(const Dx7Patch& patch, int slot) {
    if (slot == 0) return float(patch.bytes[110] & 31) / 31.0f;
    if (slot == 3) return float(patch.bytes[111] & 7) / 7.0f;
    return 0.5f;
}

}  // namespace monad
