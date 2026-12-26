// What a sound of the POLY engine holds beside its 11 knobs. tools/factory_sounds/poly.py reads the names from here.
#pragma once
#include "engine/EnginePatch.h"

namespace monad {

// Bytes of the patch. "middle" means that 128 is none, otherwise 0 is. Projects hold them by number: add at the end.
enum PolyField : uint8_t {
    kPolyMode,       // PolyMode
    kPolyWave1,      // PolyWave
    kPolyWave2,
    kPolyInterval,   // of oscillator 2: semitones, middle
    kPolyFine,       // of oscillator 2: half cents, middle
    kPolyWidth1,     // of a pulse: 50 % .. 2 %
    kPolyWidth2,
    kPolyPwm,        // a slow swing of both widths
    kPolyPwmRate,
    kPolySync,       // oscillator 2 starts again with every wave of 1, and the pitch envelope only moves 2
    kPolyFm,         // oscillator 2 moves the pitch of 1
    kPolyRing,       // 1 times 2
    kPolyFade2,      // oscillator 2 dies away: how fast, 0 = it does not
    kPolySub,
    kPolySubWave,    // PolySub
    kPolyNoise,
    kPolyNoiseTone,  // dark .. white
    kPolyClick,      // noise at the start of a note
    kPolyFold,
    kPolyFilter,     // PolyFilter
    kPolyDrive,
    kPolyKeyTrack,   // how far the filter follows the note
    kPolySustain,    // where DECAY ends
    kPolyFilterAttack,
    kPolyFilterSustain,
    kPolyPitch,      // the pitch envelope starts this far away: half semitones, middle
    kPolyPitchDecay,
    kPolyLfoWave,    // PolyLfo
    kPolyLfoRate,
    kPolyLfoDelay,
    kPolyLfoPitch,
    kPolyLfoCutoff,
    kPolyLfoAmp,
    kPolyDrift,      // tuning and brightness of the voices wander
    kPolyChord1,     // notes that a key plays as well: semitones, middle
    kPolyChord2,
    kPolyChord3,
    kPolyTranspose,  // semitones, middle
    kPolyVelAmp,     // how much quieter soft notes are
    kPolyPan,        // the voices stand apart
    kPolyEffect,     // PolyEffect
    kPolyEffectMix,
    kPolyEffectRate,
    kPolyVowel,      // place in the row of mouths and bodies, see kBodies
    kPolyVowelMix,
    kPolyVowelMove,  // how far it moves along the row while ENV DECAY lasts: middle
    kPolyHighPass,
    kPolyHeat,
    kPolyCrush,
    kNumPolyFields,
    // The waves Table1 and Table2: the levels of 16 harmonics, 4 bits each, 3 dB per step.
    kPolyTable1 = 96,
    kPolyTable2 = 104,
};
constexpr int kPolyHarmonics = 16;

enum class PolyMode : uint8_t { Poly, Mono, Legato, Count };
enum class PolyWave : uint8_t { Saw, Pulse, Triangle, Sine, Saws, Table1, Table2, Noise, Count };
enum class PolySub : uint8_t { Sine, Square, Sine2, Square2, Count };  // one octave down, or two
enum class PolyFilter : uint8_t { Low24, Low12, Band, High, Acid, Notch, Off, Count };
enum class PolyLfo : uint8_t { Sine, Triangle, Fall, Square, Steps, Wander, Count };
enum class PolyEffect : uint8_t { None, Chorus, Chorus2, Ensemble, Rotary, Phaser, Flanger, AutoPan, Count };

void LimitPoly(EnginePatch& patch);
const EnginePatch& DefaultPoly();

float PolyAttackSeconds(float value01);   // 1 ms .. 4 s
float PolyDecaySeconds(float value01);    // 20 ms .. 12 s, time to fall by 60 dB
float PolyReleaseSeconds(float value01);  // 10 ms .. 10 s

}  // namespace monad
