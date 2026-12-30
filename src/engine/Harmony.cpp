#include "Harmony.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/Config.h"
#include "engine/Kit.h"
#include "engine/Sequencer.h"

namespace monad {

namespace {

struct ScaleTable {
    int intervals[12];
    int count;
};

constexpr int kNumScales = int(ScaleId::Count);
constexpr int kNumChords = int(ChordType::Count);
constexpr int kNumPadModes = 4;

const ScaleTable kScales[kNumScales] = {
    {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, 12},  // Chromatic
    {{0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0}, 7},    // Major
    {{0, 2, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0}, 7},    // Minor
    {{0, 2, 3, 5, 7, 9, 10, 0, 0, 0, 0, 0}, 7},    // Dorian
    {{0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0}, 5},    // PentatonicMinor
    {{0, 2, 4, 7, 9, 0, 0, 0, 0, 0, 0, 0}, 5},     // PentatonicMajor
    {{0, 2, 3, 5, 7, 8, 11, 0, 0, 0, 0, 0}, 7},    // HarmonicMinor
};

int ClampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(hi, v));
}

float Clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

int ScaleIndex(ScaleId s) {
    const int i = int(s);
    return (i >= 0 && i < kNumScales) ? i : 0;
}

int ChordIndex(ChordType c) {
    const int i = int(c);
    return (i >= 0 && i < kNumChords) ? i : 0;
}

void FormatMidiNote(uint8_t note, char* out, size_t size) {
    const int n = ClampInt(int(note), 0, 127);
    const int oct = n / 12 - 1;
    std::snprintf(out, size, "%s%d", RootName(uint8_t(n % 12)), oct);
}

const char* ChordSuffix(const uint8_t notes[4], int count) {
    if (count <= 1) return "";
    const int i1 = int(notes[1]) - int(notes[0]);
    if (count == 2) {
        switch (i1) {
            case 7:
                return "5";
            case 6:
                return "b5";
            case 8:
                return "+5";
            case 9:
                return "6";
            case 10:
                return "7";
            default:
                return "5";
        }
    }

    const int i2 = int(notes[2]) - int(notes[0]);
    if (count == 3) {
        if (i1 == 4 && i2 == 7) return "maj";
        if (i1 == 3 && i2 == 7) return "m";
        if (i1 == 3 && i2 == 6) return "dim";
        if (i1 == 4 && i2 == 8) return "aug";
        if (i1 == 2 && i2 == 7) return "sus2";
        if (i1 == 5 && i2 == 7) return "sus4";
        if (i1 == 5 && i2 == 10) return "7sus4";
        if (i1 == 4 && i2 == 9) return "6";
        if (i1 == 3 && i2 == 9) return "m6";
        if (i1 == 2 && i2 == 6) return "sus2b5";
        if (i1 == 5 && i2 == 6) return "sus4b5";
        if (i1 == 5 && i2 == 8) return "sus4+";
        if (i1 == 6 && i2 == 7) return "#4";
        if (i1 == 1 && i2 == 7) return "b2";
        if (i1 == 1 && i2 == 6) return "b2b5";
        if (i1 == 2 && i2 == 9) return "6sus2";
        if (i1 == 2 && i2 == 10) return "7sus2";
        if (i1 == 4 && i2 == 10) return "7";
        if (i1 == 3 && i2 == 10) return "m7";
        if (i1 == 5 && i2 == 9) return "6sus4";
        if (i1 == 3) return "m";
        if (i1 == 4) return "maj";
        if (i1 <= 2) return "sus2";
        return "sus4";
    }

    const int i3 = int(notes[3]) - int(notes[0]);
    if (i1 == 4 && i2 == 7 && i3 == 11) return "maj7";
    if (i1 == 4 && i2 == 7 && i3 == 10) return "7";
    if (i1 == 3 && i2 == 7 && i3 == 10) return "m7";
    if (i1 == 3 && i2 == 7 && i3 == 11) return "mM7";
    if (i1 == 3 && i2 == 6 && i3 == 10) return "m7b5";
    if (i1 == 3 && i2 == 6 && i3 == 9) return "dim7";
    if (i1 == 4 && i2 == 8 && i3 == 11) return "+M7";
    if (i1 == 4 && i2 == 8 && i3 == 10) return "+7";
    if (i1 == 5 && i2 == 10 && i3 == 15) return "m11";
    if ((i1 == 4 || i1 == 5) && i2 == 9 && i3 == 14) return "6/9";
    if (i1 == 5 && i2 == 10 && i3 == 14) return "9sus4";
    if (i1 == 3 && i2 == 6) return "dim7";
    if (i1 == 3) return "m7";
    if (i1 == 4 && i3 == 11) return "maj7";
    if (i1 == 4) return "7";
    if (i1 <= 2) return "9sus2";
    return "7sus4";
}

}  // namespace

const char* PadModeName(PadMode m) {
    static const char* const names[kNumPadModes] = {"PAD", "KEY", "CHORD", "STEP"};
    const int i = int(m);
    return (i >= 0 && i < kNumPadModes) ? names[i] : names[0];
}

const char* ScaleName(ScaleId s) {
    static const char* const names[kNumScales] = {"CHROM", "MAJOR", "MINOR", "DORIAN", "MIN PNT", "MAJ PNT", "HARM MN"};
    return names[ScaleIndex(s)];
}

const char* ChordTypeName(ChordType c) {
    static const char* const names[kNumChords] = {"TRIAD", "7TH", "SUS2", "SUS4", "POWER"};
    return names[ChordIndex(c)];
}

const char* RootName(uint8_t root) {
    static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[root % 12];
}

uint8_t PadScaleNote(int pad0to15, int octave, uint8_t root, ScaleId scale) {
    const int deg = ClampInt(pad0to15, 0, 15);
    const int base = (octave + 1) * 12 + int(root % 12);
    const ScaleTable& tbl = kScales[ScaleIndex(scale)];
    const int note = base + (deg / tbl.count) * 12 + tbl.intervals[deg % tbl.count];
    return uint8_t(ClampInt(note, 0, 127));
}

int PadChordNotes(int pad0to15, int octave, uint8_t root, ScaleId scale, ChordType chord, uint8_t outNotes[4]) {
    if (!outNotes) return 0;
    const int pad = ClampInt(pad0to15, 0, 15);
    const int cIdx = ChordIndex(chord);
    const int sIdx = ScaleIndex(scale);
    const int base = (octave + 1) * 12 + int(root % 12);

    static const int kChromaticOffsets[kNumChords][4] = {
        {0, 4, 7, 0},   // Triad
        {0, 4, 7, 10},  // Seventh
        {0, 2, 7, 0},   // Sus2
        {0, 5, 7, 0},   // Sus4
        {0, 7, 0, 0},   // Power
    };
    static const int kDiatonicOffsets[kNumChords][4] = {
        {0, 2, 4, 0},  // Triad
        {0, 2, 4, 6},  // Seventh
        {0, 1, 4, 0},  // Sus2
        {0, 3, 4, 0},  // Sus4
        {0, 4, 0, 0},  // Power
    };
    static const int kCounts[kNumChords] = {3, 4, 3, 3, 2};

    const int count = kCounts[cIdx];
    const ScaleTable& tbl = kScales[sIdx];
    for (int i = 0; i < count; ++i) {
        int note = 0;
        if (sIdx == int(ScaleId::Chromatic)) {
            note = base + pad + kChromaticOffsets[cIdx][i];
        } else {
            const int deg = pad + kDiatonicOffsets[cIdx][i];
            note = base + (deg / tbl.count) * 12 + tbl.intervals[deg % tbl.count];
        }
        outNotes[i] = uint8_t(ClampInt(note, 0, 127));
    }
    return count;
}

int DrumPadOf(EngineId engine, int octave, int note, bool exact) {
    char want[16], name[16];
    FormatNoteName(uint8_t(note & 127), engine, want, sizeof want);
    int same = -1;
    for (int pad = 15; pad >= 0; --pad) {
        uint8_t notes[4] = {};
        PadNotes(PadMode::Pad, pad, octave, BrainState{}, notes, engine);
        if (exact && notes[0] == note) return pad;
        FormatNoteName(notes[0], engine, name, sizeof name);
        if (std::strcmp(want, name) == 0) same = pad;
    }
    return same;
}

uint8_t QuantizeToScale(uint8_t note, uint8_t root, ScaleId scale) {
    const int clamped = ClampInt(int(note), 0, 127);
    const ScaleTable& tbl = kScales[ScaleIndex(scale)];
    const int rootPc = int(root % 12);
    bool inScale[12] = {};
    for (int i = 0; i < tbl.count; ++i) {
        inScale[(rootPc + tbl.intervals[i]) % 12] = true;
    }

    // Prefer the lower candidate on equidistant ties.
    for (int d = 0; d < 12; ++d) {
        const int lo = clamped - d;
        if (lo >= 0 && inScale[lo % 12]) return uint8_t(lo);
        const int hi = clamped + d;
        if (hi <= 127 && inScale[hi % 12]) return uint8_t(hi);
    }
    return uint8_t(clamped);
}

int ScaleSize(ScaleId scale) { return kScales[ScaleIndex(scale)].count; }

uint8_t FollowNote(uint8_t note, const BrainKey& key) {
    const int in = QuantizeToScale(note, key.root, key.scale), root = key.root % 12;
    const ScaleTable& scale = kScales[ScaleIndex(key.scale)];
    int move = key.degree % scale.count;
    if (move == 0) return uint8_t(in);
    if (move > scale.count / 2) move -= scale.count;
    // Counted from two octaves below the lowest root, so that nothing is negative after the move either.
    const int above = in + 24 - root;
    int step = 0;
    while (step + 1 < scale.count && scale.intervals[step + 1] <= above % 12) ++step;
    step += above / 12 * scale.count + move;
    int out = step / scale.count * 12 + scale.intervals[step % scale.count] - 24 + root;
    while (out < 0) out += 12;
    while (out > 127) out -= 12;
    return uint8_t(out);
}

int PadNotes(PadMode mode, int pad0to15, int octave, const BrainState& brain, uint8_t outNotes[4], EngineId engine) {
    if (mode == PadMode::Pad && engine == EngineId::Kit) {  // each pad is a drum, whatever the octave is
        outNotes[0] = uint8_t(kKitFirstNote + (pad0to15 & 15));
        return 1;
    }
    switch (mode) {
        case PadMode::Pad: outNotes[0] = uint8_t(ClampInt((octave + 1) * 12 + pad0to15, 0, 127)); return 1;
        case PadMode::Keyboard: outNotes[0] = PadScaleNote(pad0to15, octave, brain.root, brain.scale); return 1;
        case PadMode::Chords: return PadChordNotes(pad0to15, octave, brain.root, brain.scale, brain.chord, outNotes);
        case PadMode::Step: break;
    }
    return 0;
}

void FormatPadLabel(PadMode mode, int pad0to15, int octave, EngineId engine, const BrainState& brain, char* out,
                    size_t size, int page) {
    if (!out || size == 0) return;
    const int pad = ClampInt(pad0to15, 0, 15);

    switch (mode) {
        case PadMode::Step:
            std::snprintf(out, size, "S%d", page * kPageSteps + pad + 1);
            return;
        case PadMode::Pad: {
            const uint8_t note = PadScaleNote(pad, octave, 0, ScaleId::Chromatic);
            if (engine == EngineId::Kit) {
                std::snprintf(out, size, "%s", KitPadName(pad));
            } else if (engine == EngineId::DaisyDrum) {
                static const char* const drumNames[12] = {
                    "KICK", "KICK+", "SNARE", "SNARE+", "SNR2", "CH1", "CH2", "CH3", "CH4", "OH1", "OH2", "OH3",
                };
                std::snprintf(out, size, "%s", drumNames[note % 12]);
            } else {
                FormatMidiNote(note, out, size);
            }
            return;
        }
        case PadMode::Keyboard: {
            const uint8_t note = PadScaleNote(pad, octave, brain.root, brain.scale);
            FormatMidiNote(note, out, size);
            return;
        }
        case PadMode::Chords: {
            uint8_t notes[4] = {};
            const int count = PadChordNotes(pad, octave, brain.root, brain.scale, brain.chord, notes);
            std::snprintf(out, size, "%s%s", RootName(notes[0] % 12), ChordSuffix(notes, count));
            return;
        }
        default:
            out[0] = '\0';
            return;
    }
}

float PadVelocity(float strength, float sensitivity) {
    return std::max(0.05f, std::pow(Clamp01(strength), 1.0f - 0.8f * Clamp01(sensitivity)));
}

const char* PadOverlayParamName(int slot, bool fixedVel) {
    static const char* const names[kNumEncoders] = {
        "ROOT", "SCALE", "CHORD", "FIX VEL", "OCTAVE", "CHORD LINK", "THIS TRACK", "ENGINE",
    };
    if (slot == 3 && !fixedVel) return "SENSITIVITY";
    return (slot >= 0 && slot < kNumEncoders) ? names[slot] : "";
}

float PadOverlayEncoderValue(int slot, const BrainState& brain, int track, int octave, bool fixedVel,
                             float fixedVelocity, float sensitivity, EngineId engine) {
    switch (slot) {
        case 0:
            return Clamp01(float(brain.root % 12) / 11.0f);
        case 1:
            return Clamp01(float(ScaleIndex(brain.scale)) / float(kNumScales - 1));
        case 2:
            return Clamp01(float(ChordIndex(brain.chord)) / float(kNumChords - 1));
        case 3:
            return Clamp01(fixedVel ? fixedVelocity : sensitivity);
        case 4:
            return Clamp01(float(octave) / 7.0f);
        case 5:
            return brain.on ? 1.0f : 0.0f;
        case 6: {
            const int t = ClampInt(track, 0, kNumTracks - 1);
            return ((brain.followMask >> t) & 1u) != 0 ? 1.0f : 0.0f;
        }
        case 7: {
            int place = 0;
            while (place < kNumEngines - 1 && kEngineOrder[place] != engine) ++place;
            return float(place) / float(kNumEngines - 1);
        }
        default:
            return 0.0f;
    }
}

void FormatPadOverlayParam(int slot, const BrainState& brain, int track, int octave, bool fixedVel, float fixedVelocity,
                           float sensitivity, EngineId engine, char* text, size_t size) {
    if (!text || size == 0) return;

    switch (slot) {
        case 0:
            std::snprintf(text, size, "%s", RootName(brain.root));
            return;
        case 1:
            std::snprintf(text, size, "%s", ScaleName(brain.scale));
            return;
        case 2:
            std::snprintf(text, size, "%s", ChordTypeName(brain.chord));
            return;
        case 3:
            if (!fixedVel) {
                std::snprintf(text, size, "%d %%", int(Clamp01(sensitivity) * 100.0f + 0.5f));
            } else {
                const int vel = ClampInt(int(Clamp01(fixedVelocity) * 127.0f + 0.5f), 1, 127);
                std::snprintf(text, size, "%d", vel);
            }
            return;
        case 4:
            std::snprintf(text, size, "OCT %d", octave);
            return;
        case 5:
            std::snprintf(text, size, "%s", brain.on ? "ON" : "OFF");
            return;
        case 6: {
            const int t = ClampInt(track, 0, kNumTracks - 1);
            const bool follows = ((brain.followMask >> t) & 1u) != 0;
            std::snprintf(text, size, "%s", follows ? "TRK ON" : "OFF");
            return;
        }
        case 7:
            std::snprintf(text, size, "%s", EngineName(engine));
            return;
        default:
            text[0] = '\0';
            return;
    }
}

}  // namespace monad
