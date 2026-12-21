#pragma once
#include <cstdint>

namespace monad {

// Hardware -> input thread.
struct InputEvent {
    enum class Type : uint8_t { EncoderTurn, EncoderTouch, Button, NoteOn, NoteOff };
    Type type;
    uint8_t index;  // encoder 0..7, Button value or MIDI note
    float value;    // turn: change in 0..1 units. touch: 1 or 0. note: velocity 0..1
};

enum class Button : uint8_t { ViewSound, ViewSeq, ViewSampler, ViewMix, Mute, Track1 /* ..Track8 = Track1 + 7 */ };

// Input thread -> audio thread.
struct AudioEvent {
    enum class Type : uint8_t { NoteOn, NoteOff, Param, Mute, ScopeTrack };
    Type type;
    uint8_t track;
    uint8_t index;  // note or parameter slot
    float value;
};

}  // namespace monad
