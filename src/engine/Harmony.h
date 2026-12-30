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
    uint8_t followMask = 0xFF;  // the tracks that follow while it is on. Drums never do, see FollowsKey
    bool on = false;            // off, no pattern plays other notes than it has
    bool leading = false;       // on the pad mode page the pads choose the chord. Not saved, like the next two
    uint8_t degree = 0;         // the chord of the scale that leads now, 0 = the one on the root
    int8_t cue = -1;            // the one that waits for its bar

    bool operator==(const BrainState& o) const {
        return root == o.root && scale == o.scale && chord == o.chord && followMask == o.followMask && on == o.on &&
               leading == o.leading && degree == o.degree && cue == o.cue;
    }
    bool operator!=(const BrainState& o) const { return !(*this == o); }
};

// What the following tracks are played in. degree moves their notes to another chord of the scale.
struct BrainKey {
    uint8_t root = 0;
    ScaleId scale = ScaleId::Minor;
    uint8_t degree = 0;

    bool operator==(const BrainKey& o) const { return root == o.root && scale == o.scale && degree == o.degree; }
    bool operator!=(const BrainKey& o) const { return !(*this == o); }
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
int PadNotes(PadMode mode, int pad0to15, int octave, const BrainState& brain, uint8_t outNotes[4],
             EngineId engine = EngineId::DaisyVa);
// The pad of a kit that plays this drum, or -1. The same drum is there in every octave, and some are on two pads: the one
// with exactly this note, or without `exact` the first one.
int DrumPadOf(EngineId engine, int octave, int note, bool exact);
uint8_t QuantizeToScale(uint8_t note, uint8_t root, ScaleId scale);
int ScaleSize(ScaleId scale);
// Puts a note into the key and moves it by scale steps: up for the lower half of the degrees, down for the others, so
// that a line stays where it was played. Audio thread.
uint8_t FollowNote(uint8_t note, const BrainKey& key);
void FormatPadLabel(PadMode mode, int pad0to15, int octave, EngineId engine, const BrainState& brain, char* out,
                    size_t size, int page = 0);  // the page counts for the steps only

// Note velocity for how hard a pad was hit, both 0..1. The MK3 sends 0.02-0.1 for a soft hit, 0.05-0.4 in normal playing
// and 0.75 or more only for hard hits, so a straight line (sensitivity 0) leaves most playing almost silent.
constexpr float kDefaultPadSensitivity = 0.75f;
float PadVelocity(float strength, float sensitivity);

// Knob 4 is the velocity of all hits with FIXED VEL, and otherwise the sensitivity of the pads.
const char* PadOverlayParamName(int slot, bool fixedVel);
float PadOverlayEncoderValue(int slot, const BrainState& brain, int track, int octave, bool fixedVel,
                             float fixedVelocity, float sensitivity, EngineId engine);
void FormatPadOverlayParam(int slot, const BrainState& brain, int track, int octave, bool fixedVel, float fixedVelocity,
                           float sensitivity, EngineId engine, char* text, size_t size);

}  // namespace monad
