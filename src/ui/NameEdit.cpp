#include "ui/NameEdit.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace monad {

namespace {

constexpr const char* kPads[16] = {"-",   "_",    "()",  "&",    "012", "345", "678", "9",
                                   "MNO", "PQRS", "TUV", "WXYZ", "ABC", "DEF", "GHI", "JKL"};

char Upper(char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }
char InCase(char c, bool lower) { return lower && c >= 'A' && c <= 'Z' ? char(c + 32) : Upper(c); }
bool Follows(char c) { return (uint8_t(c) & 0xC0) == 0x80; }  // a later byte of a UTF-8 character

// Puts c after the cursor, and it is the chosen one.
void Insert(NameState& s, char c) {
    const size_t bytes = std::strlen(s.text);
    if (NameLength(s) >= kNameChars || bytes + 1 >= size_t(kNameBytes)) return;
    const int at = NameOffset(s, s.place);
    std::memmove(s.text + at + 1, s.text + at, bytes - size_t(at) + 1);
    s.text[at] = c;
    ++s.place;
}

void Replace(NameState& s, char c) {
    const int from = NameOffset(s, s.place - 1), to = NameOffset(s, s.place);
    s.text[from] = c;
    std::memmove(s.text + from + 1, s.text + to, std::strlen(s.text + to) + 1);
}

}  // namespace

const char* NamePadLetters(int pad) { return kPads[pad & 15]; }

void StartName(NameState& s, const char* text, const char* of) {
    s = {};
    std::snprintf(s.text, sizeof s.text, "%s", text);
    std::snprintf(s.of, sizeof s.of, "%s", of);
    s.place = NameLength(s);
    const char last = NameChosen(s);
    s.lower = last >= 'a' && last <= 'z';
}

int NameLength(const NameState& s) {
    int length = 0;
    for (const char* c = s.text; *c; ++c) length += !Follows(*c);
    return length;
}

int NameOffset(const NameState& s, int index) {
    int at = 0;
    for (int i = 0; i < index && s.text[at]; ++i)
        for (++at; Follows(s.text[at]); ++at) {}
    return at;
}

char NameChosen(const NameState& s) {
    if (s.place <= 0) return 0;
    const char c = s.text[NameOffset(s, s.place - 1)];
    return uint8_t(c) < 128 ? c : char(0);
}

int NamePadOf(const NameState& s) {
    const char c = Upper(NameChosen(s));
    for (int pad = 0; c != 0 && pad < 16; ++pad)
        if (std::strchr(kPads[pad], c)) return pad;
    return -1;
}

void TapName(NameState& s, int pad, bool again) {
    const char* const letters = kPads[pad & 15];
    const char chosen = Upper(NameChosen(s));
    const char* const at = chosen ? std::strchr(letters, chosen) : nullptr;
    // A pad with one character adds it again, or 99 would need a pause.
    if (again && at && letters[1])
        Replace(s, InCase(at[1] ? at[1] : letters[0], s.lower));
    else
        Insert(s, InCase(letters[0], s.lower));
}

void TurnLetter(NameState& s, int steps) {
    if (steps == 0) return;
    if (s.place <= 0) {
        Insert(s, InCase(kNameSet[0], s.lower));
        return;
    }
    const char chosen = Upper(NameChosen(s));
    const char* const at = chosen ? std::strchr(kNameSet, chosen) : nullptr;
    const int now = at ? int(at - kNameSet) : 0;
    Replace(s, InCase(kNameSet[std::min(kNameSetSize - 1, std::max(0, now + steps))], s.lower));
}

void MovePlace(NameState& s, int steps) { s.place = std::min(NameLength(s), std::max(0, s.place + steps)); }

void SetLower(NameState& s, bool lower) {
    s.lower = lower;
    const char chosen = NameChosen(s);
    if (chosen) Replace(s, InCase(chosen, lower));
}

void AddSpace(NameState& s) { Insert(s, ' '); }

void EraseChosen(NameState& s) {
    if (s.place <= 0) return;
    const int from = NameOffset(s, s.place - 1), to = NameOffset(s, s.place);
    std::memmove(s.text + from, s.text + to, std::strlen(s.text + to) + 1);
    --s.place;
}

}  // namespace monad
