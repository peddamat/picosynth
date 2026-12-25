// Musical scales, chord generation, quantization, and pad overlay parameter helpers.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "engine/Params.h"

namespace monad {

enum class PadMode : uint8_t { Pad = 0, Keyboard, Chords, Step };
enum class ScaleId : uint8_t {
    Chromatic = 0,
    Major,
    Minor,
    Dorian,
    PentatonicMinor,
    PentatonicMajor,
    HarmonicMinor,
    Count
};
enum class ChordType : uint8_t { Triad = 0, Seventh, Sus2, Sus4, Power, Count };

struct BrainState {
    uint8_t root = 0;
    ScaleId scale = ScaleId::Minor;
    ChordType chord = ChordType::Seventh;
    uint8_t followMask = 0xFF;
};

const char* PadModeName(PadMode m);
const char* ScaleName(ScaleId s);
const char* ChordTypeName(ChordType c);
const char* RootName(uint8_t root);

uint8_t PadScaleNote(int pad0to15, int octave, uint8_t root, ScaleId scale);
// Which of the notes PadChordNotes gives the touch strip plays at pos, 0..1.
inline int StripZone(float pos, int count) { return std::min(count - 1, std::max(0, int(pos * 3.99f))); }
int PadChordNotes(int pad0to15, int octave, uint8_t root, ScaleId scale, ChordType chord, uint8_t outNotes[4]);
// What a pad plays, up to 4 notes. In PadMode::Step it plays none.
int PadNotes(PadMode mode, int pad0to15, int octave, const BrainState& brain, uint8_t outNotes[4]);
uint8_t QuantizeToScale(uint8_t note, uint8_t root, ScaleId scale);
void FormatPadLabel(PadMode mode, int pad0to15, int octave, EngineId engine, const BrainState& brain, char* out,
                    size_t size, int page = 0);  // the page counts for the steps only

const char* PadOverlayParamName(int slot);
float PadOverlayEncoderValue(int slot, const BrainState& brain, int track, int octave, bool fixedVel,
                             float fixedVelocity, EngineId engine);
void FormatPadOverlayParam(int slot, const BrainState& brain, int track, int octave, bool fixedVel, float fixedVelocity,
                           EngineId engine, char* text, size_t size);

}  // namespace monad
