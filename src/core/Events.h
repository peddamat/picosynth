#pragma once
#include <cstdint>

namespace monad {

// Hardware -> input thread.
struct InputEvent {
    enum class Type : uint8_t {
        EncoderTurn,
        EncoderTouch,
        Button,
        NoteOn,
        NoteOff,
        StepToggle,
        PadHit,
        NavTurn,
        StripTouch
    };
    Type type;
    uint8_t index;  // encoder 0..7, Button value, MIDI note, step 0..15, or pad 0..15
    float value;    // turn: change in 0..1. touch: 1/0, or kHoverTouch. note/pad: vel 0..1. strip: 0..1 (-1 lift)
};

// A mouse over a knob of the web page or the simulator. It shows the knob like a finger does, but is never a tap.
constexpr float kHoverTouch = 0.75f;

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
    Shift = 26,
    Restart = 27,
    Stop = 28,
    Rec = 29,
    Erase = 30,
    Tap = 31,
    Follow = 32,
    Tempo = 33,
    Swing = 34,
    Volume = 35,
    NoteRepeat = 36,
    StripPitch = 37,
    StripMod = 38,
    StripPerform = 39,
    StripNotes = 40,
    Scene = 41,
    Pattern = 42,
    Events = 43,
    Variation = 44,
    Duplicate = 45,
    Select = 46,
    Lock = 47,
    Browser = 48,
    File = 49,
    Auto = 50,
    Macro = 51,
    PagePrev = 52,
    PageNext = 53,
    Action1 = 54, /* ..Action4 = Action1 + 3, the keys above the right screen. See ui/Actions.h */
    Action4 = 57,
    Settings = 58,
    Sampling = 59,  // the page. The SAMPLER view has a key above the left screen
    Last = Sampling  // WebMk3 accepts numbers up to here
};

// Input thread -> audio thread.
struct AudioEvent {
    enum class Type : uint8_t {
        NoteOn,
        NoteOff,
        Param,
        Mute,
        TrackLevel,  // value: 0..1, see LevelGain
        TrackPan,    // value: 0..1, see PanGains
        TrackSendB,
        TrackPump,  // value: how far the pump takes the track down, 0..1
        TrackTrim,  // value: the level trim of the track's sound in dB, see TrimGain
        Fx,  // index: FxSlot. value: 0..1
        Throw,  // index: ThrowId. value: -1 ends it, otherwise a bit per track it is for
        ThrowAmount,
        ScopeTrack,
        SwapEngine,
        Panic,
        MasterVolume,
        PitchBend,
        ModOffset,   // value: added to the cutoff, -1..1
        ModVibrato,  // value: 0..1
        PreviewStart,  // index: note. value: seconds until its NoteOff
        PreviewStop,
        PreviewLevel,
        HearStep,  // the next note is the one of a step, while nothing plays. Its locks follow, and then the note
        HearLock,  // index: slot. value: 0..1
        TestTone,  // value: seconds, the first half on the left and the second on the right
        Click      // on every beat. index: 0 only while counting in, 1 always. value: how loud, 0..1
    };
    Type type;
    uint8_t track;
    uint8_t index;  // note, parameter slot, or engine slot bank (0 or 1)
    float value;
};

}  // namespace monad
