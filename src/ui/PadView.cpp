#include "ui/PadView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SeqView.h"

namespace monad {
namespace pad {

using namespace theme;

namespace {
const char* LongScaleName(ScaleId scale) {
    static const char* const names[int(ScaleId::Count)] = {"CHROMATIC",  "MAJOR",      "MINOR",      "DORIAN",
                                                           "MINOR PENTA", "MAJOR PENTA", "HARMONIC MINOR"};
    return names[int(scale) < int(ScaleId::Count) ? int(scale) : 0];
}

// In KEYBOARD and CHORDS the pads follow the key. In PAD they are plain semitones, or drums.
bool UsesKey(const UiState& s) { return s.padMode == PadMode::Keyboard || s.padMode == PadMode::Chords; }
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "PAD MODE");
        return t;
    }
    if (s.brain.leading) {
        std::snprintf(t.text, sizeof t.text, "LEAD THE TRACKS");
        std::snprintf(t.detail, sizeof t.detail, s.brain.cue >= 0 ? "waits for the bar" : "choose a chord");
        if (s.brain.cue >= 0) t.color = kNotice;
        return t;
    }
    static const char* const what[4] = {"NOTES", "NOTES IN KEY", "CHORDS", "STEPS"};
    std::snprintf(t.text, sizeof t.text, "%s",
                  s.padMode == PadMode::Pad && IsKit(s.engine) ? "DRUMS" : what[int(s.padMode) & 3]);
    const bool drums = s.padMode == PadMode::Pad && s.engine == EngineId::Kit;  // the octave does not move them
    if (s.padMode != PadMode::Step && !drums) std::snprintf(t.detail, sizeof t.detail, "octave %d", s.octave);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    static constexpr int steps[kNumEncoders] = {12, int(ScaleId::Count), int(ChordType::Count), 0, 8, 2, 2, kNumEngines};
    Knob k = MakeKnob(PadOverlayParamName(slot, s.fixedVel),
                      PadOverlayEncoderValue(slot, s.brain, s.track, s.octave, s.fixedVel, s.fixedVelocity,
                                             s.padSensitivity, s.engine),
                      steps[slot]);
    FormatPadOverlayParam(slot, s.brain, s.track, s.octave, s.fixedVel, s.fixedVelocity, s.padSensitivity, s.engine,
                          k.text, sizeof k.text);
    if (slot == 4) std::snprintf(k.text, sizeof k.text, "%d", s.octave);
    if (slot == 6) std::snprintf(k.text, sizeof k.text, "%s", !FollowsKey(s.engine, s.params)               ? "DRUMS"
                                              : (s.brain.followMask >> s.track & 1) != 0 ? "ON"
                                                                                         : "OFF");
    if (slot == 7) std::snprintf(k.text, sizeof k.text, "%s", EngineLabel(s.engine));
    return k;
}

void DrawModes(Framebuffer& fb, const UiState& s, int) {
    static const char* const names[4] = {"PAD", "KEYBOARD", "CHORDS", "STEP"};
    fb.Fill(kModes, kBlack);
    Segments(fb, kModes, names, 4, int(s.padMode), Accent(s));
}

void DrawKey(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kKey, kBlack);
    const Color accent = UsesKey(s) ? Accent(s) : kFaint;
    const char* const root = RootName(s.brain.root);
    fb.Text(kFontDisplay, kKey.x, kKey.y + 26, root, UsesKey(s) ? kText : kDim);
    fb.Text(kFontTitle, kKey.x + TextWidth(kFontDisplay, root) + 8, kKey.y + 26, LongScaleName(s.brain.scale),
            UsesKey(s) ? kText : kDim);

    // Two octaves from C. The keys of the scale are lit, the root most of all.
    constexpr int kTopY = kKey.y + 38, kHeight = kKey.h - 38;
    const auto edge = [](int key) { return kKey.x + key * (kKey.w + 1) / 14; };  // left side of a white key
    const auto color = [&](int pitch, Color rest) {
        if (pitch == s.brain.root % 12) return kText;
        return QuantizeToScale(uint8_t(60 + pitch), s.brain.root, s.brain.scale) == 60 + pitch ? accent : rest;
    };
    static constexpr int white[7] = {0, 2, 4, 5, 7, 9, 11};
    for (int i = 0; i < 14; ++i)
        fb.RoundFill({edge(i), kTopY, edge(i + 1) - edge(i) - 1, kHeight}, 2, color(white[i % 7], kRaised));
    static constexpr int black[5][2] = {{1, 1}, {2, 3}, {4, 6}, {5, 8}, {6, 10}};  // before which white key, pitch
    for (int octave = 0; octave < 2; ++octave)
        for (const auto& key : black) {
            const Rect r{edge(octave * 7 + key[0]) - 5, kTopY, 9, kHeight * 3 / 5};
            fb.Fill({r.x - 1, r.y, r.w + 2, r.h + 1}, kBlack);
            fb.Fill(r, color(key[1], kPanel));
        }
}

void DrawChord(Framebuffer& fb, const UiState& s, int) {
    Panel(fb, kChord, "ON PAD 1");
    const bool used = s.padMode == PadMode::Chords;
    uint8_t notes[4] = {};
    const int count = PadChordNotes(0, s.octave, s.brain.root, s.brain.scale, s.brain.chord, notes);
    // Each note as high as it sounds, over a bit more than an octave.
    for (int i = 0; i < count; ++i) {
        const int y = kChord.y + kChord.h - 14 - (int(notes[i]) - int(notes[0])) * 60 / 12;
        fb.RoundFill({kChord.x + 8, y, 52, 7}, 2, used ? Accent(s) : kLine);
        fb.Text(kFontSmall, kChord.x + 67, y + 7, RootName(uint8_t(notes[i] % 12)), used ? kText : kFaint);
    }
}

void DrawVelocity(Framebuffer& fb, const UiState& s, int) {
    if (s.fixedVel) {
        Level(fb, kVelocity, "ALWAYS", s.fixedVelocity, Accent(s));
        return;
    }
    Panel(fb, kVelocity, "AS YOU HIT");
    const float top = float(kVelocity.y + kHeadH + 2), bottom = float(kVelocity.y + kVelocity.h);
    constexpr int kPoints = 25;  // from the softest hit on the left to the hardest
    Point line[kPoints];
    for (int i = 0; i < kPoints; ++i) {
        const float strength = float(i) / float(kPoints - 1);
        line[i] = {float(kVelocity.x) + strength * float(kVelocity.w),
                   bottom - PadVelocity(strength, s.padSensitivity) * (bottom - top)};
    }
    fb.Area(line, kPoints, bottom, Accent(s), 72);
    fb.Polyline(line, kPoints, 2.0f, Accent(s));
    fb.RoundCorners(kVelocity, kRadius, kBlack);
}

void DrawPads(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kPads, kBlack);
    const Color accent = Accent(s);
    for (int pad = 0; pad < 16; ++pad) {
        const Rect r{pad % 4 * kColumnW + 4, kPads.y + (3 - pad / 4) * 33, kColumnW - 8, 30};
        char label[16];
        if (s.brain.leading) {  // the chords that the following tracks can go to
            const bool now = pad == s.brain.degree, next = pad == s.brain.cue;
            fb.RoundFill(r, 4, now ? accent : next ? kLine : kPanel);
            if (pad >= ScaleSize(s.brain.scale)) continue;
            BrainState key = s.brain;
            if (key.chord == ChordType::Power) key.chord = ChordType::Triad;  // its name says neither major nor minor
            FormatPadLabel(PadMode::Chords, pad, 3, s.engine, key, label, sizeof label);
            fb.Text(kFontTitle, r.x + 8, r.y + 21, label, now ? kBlack : next ? kNotice : kText);
            char number[4];
            std::snprintf(number, sizeof number, "%d", pad + 1);
            fb.TextRight(kFontSmall, r.x + r.w - 7, r.y + 12, number, now ? Shade(accent, 40) : kFaint);
            continue;
        }
        FormatPadLabel(s.padMode, pad, s.octave, s.engine, s.brain, label, sizeof label);
        bool lit = pad == 0;
        if (s.padMode == PadMode::Keyboard)
            lit = PadScaleNote(pad, s.octave, s.brain.root, s.brain.scale) % 12 == s.brain.root % 12;
        if (s.padMode == PadMode::Pad)
            lit = !IsKit(s.engine) && PadScaleNote(pad, s.octave, 0, ScaleId::Chromatic) % 12 == 0;
        if (s.padMode == PadMode::Step) {
            const SeqTrackPattern& track = PatternOf(s).tracks[s.track];
            const int step = seq::FirstStep(s, track) + pad;
            lit = track.steps[step].active;
            std::snprintf(label, sizeof label, "%d", step + 1);
        }
        fb.RoundFill(r, 4, lit ? accent : kPanel);
        fb.Text(kFontTitle, r.x + 8, r.y + 21, label, lit ? kBlack : kText);
        if (s.padMode == PadMode::Step) continue;
        char number[4];
        std::snprintf(number, sizeof number, "%d", pad + 1);
        fb.TextRight(kFontSmall, r.x + r.w - 7, r.y + 12, number, lit ? Shade(accent, 40) : kFaint);
    }
}

}  // namespace pad
}  // namespace monad
