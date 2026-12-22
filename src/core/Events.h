#pragma once
#include <cstdint>

namespace monad {

// Hardware -> input thread.
struct InputEvent {
    enum class Type : uint8_t { EncoderTurn, EncoderTouch, Button, NoteOn, NoteOff, StepToggle, PadHit, NavTurn };
    Type type;
    uint8_t index;  // encoder 0..7, Button value, MIDI note, step 0..15, or pad 0..15
    float value;    // turn: change in 0..1 units. touch: 1 or 0. note/pad: velocity 0..1 (0 = release)
};

enum class Button : uint8_t {
    ViewSound,
    ViewSeq,
    ViewSampler,
    ViewMix,
    Mute,
    Engine,
    Track1, /* ..Track8 = Track1 + 7 */
    Play = 14,
    Solo = 15,
    PadMode = 16,
    Keyboard = 17,
    Chords = 18,
    StepMode = 19,
    FixedVel = 20,
    PrevTrack = 21,
    NextTrack = 22,
    OctaveDown = 23,
    OctaveUp = 24,
    NavPush = 25,
    Shift = 26
};

// Input thread -> audio thread.
struct AudioEvent {
    enum class Type : uint8_t { NoteOn, NoteOff, Param, Mute, ScopeTrack, SwapEngine };
    Type type;
    uint8_t track;
    uint8_t index;  // note, parameter slot, or engine slot bank (0 or 1)
    float value;
};

}  // namespace monad
