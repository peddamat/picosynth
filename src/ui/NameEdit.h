// The editor of a name, on the Name page. It only changes text: what the name is for, and whether it is taken, is up
// to whoever opened the page. So saved sounds and recorded samples can use it too.
#pragma once
#include <cstdint>

namespace monad {

constexpr int kNameChars = 32;   // as long as a name can get
constexpr int kNameBytes = 128;  // of UTF-8 with the closing zero. A name from a PC can be longer than kNameChars
// What the LETTER knob goes through.
constexpr const char kNameSet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_()& ";
constexpr int kNameSetSize = int(sizeof kNameSet) - 1;

struct NameState {
    char text[kNameBytes] = {};
    char of[64] = {};       // what has the name, after "of"
    char message[48] = {};  // why the name was not taken
    int place = 0;          // characters before the cursor. The one in front of it is the chosen one, 0 = none
    bool lower = false;
    bool busy = false;      // the name is being used
    bool saving = false;    // it names something that is being saved, not a project that exists
};

// The letters of a pad, 0 is bottom left.
const char* NamePadLetters(int pad);

void StartName(NameState& s, const char* text, const char* of);
int NameLength(const NameState& s);  // in characters
// Where a character starts, in bytes. index may be NameLength.
int NameOffset(const NameState& s, int index);
char NameChosen(const NameState& s);  // 0 if there is none, or it is not ASCII
// The pad with the chosen letter, -1 if none has it.
int NamePadOf(const NameState& s);

// again: the same pad as the last time, soon after it. Then it gives its next letter in place of the chosen one.
void TapName(NameState& s, int pad, bool again);
void TurnLetter(NameState& s, int steps);  // changes the chosen character, or adds one if there is none
void MovePlace(NameState& s, int steps);
void SetLower(NameState& s, bool lower);  // of the chosen letter and those to come
void AddSpace(NameState& s);
void EraseChosen(NameState& s);

}  // namespace monad
