#include "ui/SeqView.h"
#include "ui/PadView.h"
#include "ui/StepView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "engine/Kit.h"

namespace monad {
namespace seq {

using namespace theme;

namespace {
constexpr float kPi = 3.14159265f;

int Selected(const UiState& s) { return s.selectedStep & (kSeqSteps - 1); }
int LengthOf(const SeqTrackPattern& track) { return std::max(1, std::min(kSeqSteps, int(track.length))); }

// Fits below a step.
void FormatShortNote(uint8_t note, EngineId engine, char* text, size_t size) {
    static const char* const drums[12] = {"BD", "BD+", "SD", "SD+", "SD+", "CH", "CH", "CH", "CH", "OH", "OH", "OH"};
    if (engine == EngineId::DaisyDrum)
        std::snprintf(text, size, "%s", drums[(note & 127) % 12]);
    else if (engine == EngineId::Kit)
        std::snprintf(text, size, "%s", KitPadShortName(KitPadOf(note)));
    else
        FormatNoteName(note, engine, text, size);
}
}  // namespace

int FirstStep(const UiState& s, const SeqTrackPattern& track) {
    return std::max(0, std::min(PageCount(track) - 1, s.seqPage)) * kPageSteps;
}

void FormatGate(int gate, char* text, size_t size) {
    const int whole = gate / kGateUnits;
    if (whole == 0)
        std::snprintf(text, size, "%d%%", gate * 100 / kGateUnits);
    else if (gate % kGateUnits == 0)
        std::snprintf(text, size, "%d step%s", whole, whole == 1 ? "" : "s");
    else
        std::snprintf(text, size, "%.2f steps", double(gate) / kGateUnits);
}

int NoteOf(const UiState& s, const SeqStep& step) {
    return step.active ? Shown(step).note : NoteForNewStep(s.engine, s.newNote, step.note);
}

int Hits(const SeqTrackPattern& track) {
    int hits = 0;
    for (int i = 0; i < LengthOf(track); ++i) hits += track.steps[i].active;
    return hits;
}

bool ChoosesDrum(const UiState& s) { return s.padMode == PadMode::Step && IsKit(s.engine); }

int NewDrum(const UiState& s) {
    return NoteForNewStep(s.engine, s.newNote, PatternOf(s).tracks[s.track].steps[Selected(s)].note);
}

int NewDrumPad(const UiState& s) { return DrumPadOf(s.engine, s.octave, NewDrum(s), s.newNote >= 0); }

void DrawDrums(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(pad::kPads, kBlack);
    const int chosen = NewDrumPad(s);
    for (int pad = 0; pad < 16; ++pad) {
        const Rect r{pad % 4 * kColumnW + 4, pad::kPads.y + (3 - pad / 4) * 33, kColumnW - 8, 30};
        char label[16];
        FormatPadLabel(PadMode::Pad, pad, s.octave, s.engine, s.brain, label, sizeof label);
        const bool lit = pad == chosen;
        fb.RoundFill(r, 4, lit ? Accent(s) : kPanel);
        fb.Text(kFontTitle, r.x + 8, r.y + 21, label, lit ? kBlack : kText);
    }
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 1 && ChoosesDrum(s)) {
        std::snprintf(t.text, sizeof t.text, "DRUM FOR NEW STEPS");
        return t;
    }
    if (screen == 1) {
        const SeqTrackPattern& track = PatternOf(s).tracks[s.track];
        std::snprintf(t.text, sizeof t.text, "ALL TRACKS");
        if (PageCount(track) > 1)
            std::snprintf(t.detail, sizeof t.detail, "page %d of %d", FirstStep(s, track) / kPageSteps + 1, PageCount(track));
        return t;
    }
    const SeqStep& step = PatternOf(s).tracks[s.track].steps[Selected(s)];
    std::snprintf(t.text, sizeof t.text, "STEP %d", Selected(s) + 1);
    char note[16], added[16], condition[12] = "", repeats[12] = "";
    FormatNoteName(uint8_t(NoteOf(s, step)), s.engine, note, sizeof note);
    FormatNoteName(NoteForNewStep(s.engine, s.newNote, step.note), s.engine, added, sizeof added);
    if (!step.active) {
        std::snprintf(t.detail, sizeof t.detail, "new steps: %s", added);
        return t;
    }
    if (step.condB > 1) std::snprintf(condition, sizeof condition, "   %d:%d", int(step.condA), int(step.condB));
    if (step.ratchet > 1) std::snprintf(repeats, sizeof repeats, "   x%d", int(step.ratchet));
    const int n = std::snprintf(t.detail, sizeof t.detail, "%s%s%s%s%s%s", note, step.extra > 0 ? "+" : "", condition, repeats,
                                step.trick != StepTrick::None ? "   " : "",
                                step.trick != StepTrick::None ? StepTrickName(step.trick) : "");
    // By name: the same drum is there in every octave.
    if (std::strcmp(added, note)) std::snprintf(t.detail + n, sizeof t.detail - size_t(n), "   new steps: %s", added);
    t.color = kText;
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    // With SHIFT, CHANCE and LENGTH turn how often the step plays and how often it repeats.
    if (s.shiftHeld && (slot == 2 || slot == 3)) return step::KnobOf(s, slot + 2);
    const PatternState& pat = PatternOf(s);
    const SeqTrackPattern& track = pat.tracks[s.track];
    const float value = SeqEncoderValue(slot, pat, s.track, Selected(s));
    if (slot == 4 && ChoosesDrum(s)) {
        const int note = NewDrum(s);
        Knob drum = MakeKnob("DRUM", float(std::max(0, NewDrumPad(s))) / 15.0f, 16);
        FormatNoteName(uint8_t(note), s.engine, drum.text, sizeof drum.text);
        return drum;
    }
    Knob k = MakeKnob(SeqParamName(slot), value, slot == 0 ? SelectableSteps(track) : slot == 3 ? kSeqSteps : 0);
    FormatSeqParam(slot, pat, s.track, Selected(s), k.text, sizeof k.text);
    if (slot == 0) std::snprintf(k.text, sizeof k.text, "%d", Selected(s) + 1);
    if (slot == 3) std::snprintf(k.text, sizeof k.text, "%d", LengthOf(track));
    if (slot == 4) {
        FormatGate(Shown(track.steps[Selected(s)]).gate, k.text, sizeof k.text);
    }
    if (slot == 6 && track.euclidK == 0) std::snprintf(k.text, sizeof k.text, "%d/%d", Hits(track), LengthOf(track));
    return k;
}

void DrawStepGrid(Framebuffer& fb, const UiState& s, int) {
    // A page of four beats, each as wide as the knob below it. From the top: number, condition, velocity, length,
    // note, locks.
    constexpr int kCellW = StepRect(0).w, kCellTop = StepRect(0).y, kCellH = StepRect(0).h, kCellBottom = kCellTop + kCellH;
    fb.Fill(kStepGrid, kBlack);
    const SeqTrackPattern& track = PatternOf(s).tracks[s.track];
    const int length = LengthOf(track), selected = Selected(s), playing = StepOf(s, s.track), first = FirstStep(s, track);
    const Color accent = s.muted ? kFaint : Accent(s);

    for (int column = 0; column < kPageSteps; ++column) {
        const int i = first + column;
        const SeqStep& step = track.steps[i];
        const int x = StepRect(column).x, middle = x + kCellW / 2;
        const bool used = i < length;
        char text[16];
        std::snprintf(text, sizeof text, "%d", i + 1);
        if (i == selected) {
            fb.RoundFill({x, kTop - 1, kCellW, 15}, 3, kText);
            fb.RoundFill({x - 1, kCellTop - 1, kCellW + 2, kCellH + 2}, 4, kText);
            fb.RoundFill({x + 1, kCellTop + 1, kCellW - 2, kCellH - 2}, 2, kBlack);
        }
        fb.TextCentered(kFontSmall, middle, kTop + 11, text, i == selected ? kBlack : !used ? kRaised : i % 4 == 0 ? kText : kDim);
        if (!used) {
            fb.RoundFill({x + 9, kCellBottom - 12, 4, 4}, 2, kRaised);
            continue;
        }
        const Rect cell = i == selected ? Rect{x + 2, kCellTop + 2, kCellW - 4, kCellH - 4} : Rect{x, kCellTop, kCellW, kCellH};
        fb.RoundFill(cell, 3, i == playing ? kLine : i % 4 == 0 ? 0x202020 : kPanel);
        if (step.active) {
            // One bar for each repeat. A step that plays only sometimes is less solid.
            const int count = std::max(1, std::min(4, int(step.ratchet)));
            const int h = std::max(4, int(Shown(step).velocity) * (cell.h - 14) / 127);
            for (int r = 0; r < count; ++r) {
                const int left = r * (cell.w + 2) / count, right = (r + 1) * (cell.w + 2) / count - 2;
                fb.RoundFill({cell.x + left, cell.y + cell.h - h, right - left, h}, count > 1 ? 1 : 3,
                             i == playing ? kText : accent, 70 + std::min(100, int(step.prob)) * 185 / 100);
            }
            FormatShortNote(Shown(step).note, s.engine, text, sizeof text);
            if (step.extra > 0) std::strncat(text, "+", sizeof text - std::strlen(text) - 1);
            fb.TextCentered(kFontSmall, middle, kCellBottom + 19, text, i == selected ? kText : kDim);
        }
        if (step.condB > 1) {
            std::snprintf(text, sizeof text, "%d:%d", int(step.condA), int(step.condB));
            fb.TextCentered(kFontSmall, middle, kCellTop + 13, text, kText);
        }
        if (LockCount(step) > 0) fb.RoundFill({x + 4, kCellBottom + 22, kCellW - 8, 3}, 1, kText);
    }

    // How long each note sounds: a line under the bars, from where it plays, which is not always on its step. Without
    // OVERLAP it goes up to the next note that is sure to come. A note that goes on past the last step comes back in on
    // the left, and an early one of step 1 begins on the right.
    const bool ringsOn = RingsOn(track, s.engine);
    const auto ends = [&](int step, int note) {
        const SeqStep& there = track.steps[step];
        if (!there.active || there.prob < 100 || there.condB > 1) return false;
        for (int n = 0; n < NoteCount(there); ++n)
            if (NoteAt(there, n).note == note) return true;
        return !ringsOn;
    };
    const auto startOf = [&](int step) {  // of its first note, from the step on, in 1/kOffsetUnits
        const SeqStep& there = track.steps[step];
        int earliest = there.offset;
        for (int n = 1; n < NoteCount(there); ++n) earliest = std::min(earliest, int(NoteAt(there, n).offset));
        return earliest * (100 - std::min(100, int(track.tight))) / 100;
    };
    constexpr int kUnits = kOffsetUnits / kGateUnits;
    for (int i = 0; i < length; ++i) {
        const SeqStep& step = track.steps[i];
        if (!step.active) continue;
        for (int n = 0; n < NoteCount(step); ++n) {
            const StepNote& note = NoteAt(step, n);
            const int from = int(note.offset) * (100 - std::min(100, int(track.tight))) / 100;
            int to = from + (step.ratchet > 1 ? kGateUnits : int(note.gate)) * kUnits;
            to = std::min(to, length * kOffsetUnits + from);
            for (int k = 1; k <= length && k * kOffsetUnits - kMaxOffset < to; ++k) {
                const int next = (i + k) % length;
                if (ends(next, note.note)) to = std::min(to, std::max(from, k * kOffsetUnits + startOf(next)));
            }
            for (int at = from; at < to;) {
                const int cell = at >= 0 ? at / kOffsetUnits : -1, stop = std::min(to, (cell + 1) * kOffsetUnits);
                const int there = ((i + cell) % length + length) % length, column = there - first;
                if (column >= 0 && column < kPageSteps) {
                    const int x = StepRect(column).x, left = at - cell * kOffsetUnits, right = stop - cell * kOffsetUnits;
                    // To the next step, also over the space between two beats, if the note is still there.
                    const bool goesOn = to > stop && column + 1 < kPageSteps && there + 1 < length;
                    const int begin = x + left * kCellW / kOffsetUnits;
                    const int end = goesOn ? StepRect(column + 1).x : x + right * kCellW / kOffsetUnits;
                    fb.Fill({begin, kCellBottom + 3, std::max(2, end - begin), 3}, accent);
                }
                at = stop;
            }
        }
    }
}

int StepAt(int x, int y) {
    if (!kStepGrid.Contains(x, y)) return -1;
    const int column = x / kColumnW, step = (x % kColumnW - kInset + (kStepW - StepRect(0).w) / 2) / kStepW;
    return column * 4 + std::min(3, std::max(0, step));
}

void DrawMatrix(Framebuffer& fb, const UiState& s, int) {
    constexpr int kRowStep = 16, kCellH = 12, kFirst = kLeft + 20;
    fb.Fill(kMatrix, kBlack);
    const PatternState& pat = PatternOf(s);
    for (int t = 0; t < kNumTracks; ++t) {
        const SeqTrackPattern& track = pat.tracks[t];
        const int y = kTop + 1 + t * kRowStep, playing = StepOf(s, t), first = FirstStep(s, track);
        const bool muted = (s.mutedTracks >> t & 1) != 0;
        const Color color = muted ? kLine : kTrackColors[t];
        const char number[2] = {TrackLetter(t), 0};
        if (t == s.track) fb.RoundFill({kLeft, y, 14, kCellH}, 3, color);
        fb.TextCentered(kFontLabel, kLeft + 7, y + 11, number, t == s.track ? (muted ? kText : kBlack) : muted ? kFaint : color);
        for (int i = first; i < std::min(first + kPageSteps, LengthOf(track)); ++i) {
            const int x = kFirst + (i - first) * 19 + (i - first) / 4 * 4;
            const bool active = track.steps[i].active;
            const Color rest = i == playing ? kLine : i % 4 == 0 ? 0x282828 : kPanel;
            fb.RoundFill({x, y, 17, kCellH}, 2, active ? (i == playing ? kText : color) : rest);
        }
    }
}

void DrawRing(Framebuffer& fb, const UiState& s, int) {
    constexpr float kX = float(ColumnX(3)) + float(kInnerW) * 0.5f, kY = float(kTop) + 64.0f, kRadius = 42.0f;
    fb.Fill(kRing, kBlack);
    const SeqTrackPattern& track = PatternOf(s).tracks[s.track];
    const int length = LengthOf(track), playing = StepOf(s, s.track);
    const Color accent = s.muted ? kFaint : Accent(s);
    const auto at = [&](int i) {
        const float a = -kPi * 0.5f + float(i) / float(length) * 2.0f * kPi;
        return Point{kX + std::cos(a) * kRadius, kY + std::sin(a) * kRadius};
    };
    Point hits[kSeqSteps + 1];
    int count = 0;
    for (int i = 0; i < length; ++i)
        if (track.steps[i].active) hits[count++] = at(i);
    if (count > 1) {
        hits[count] = hits[0];
        fb.Polyline(hits, count + 1, 2.0f, Shade(accent, 45));
    }
    const float large = length > 32 ? 3.0f : length > kPageSteps ? 4.0f : 5.0f;
    for (int i = 0; i < length; ++i) {
        const Point p = at(i);
        const bool active = track.steps[i].active;
        fb.Disc(p.x, p.y, active ? large : large * 0.5f, i == playing ? kText : active ? accent : kLine);
    }
    const bool note = !IsKit(s.engine);
    fb.Disc(kX, kY + 1.0f, note ? 32.0f : 25.0f, kBlack);  // keeps the lines off the text
    char text[16];
    // The note that a push of the 4D encoder or a step pad adds. Drums have the knob DRUM for it, and EUCLID also shows
    // the hits.
    if (note)
        FormatNoteName(uint8_t(NewDrum(s)), s.engine, text, sizeof text);
    else
        std::snprintf(text, sizeof text, "%d", Hits(track));
    fb.TextCentered(kFontDisplay, int(kX), int(kY) + 6, text, kText);
    if (note)
        std::snprintf(text, sizeof text, "NEW");
    else
        std::snprintf(text, sizeof text, "OF %d", length);
    fb.TextCentered(kFontSmall, int(kX), int(kY) + 21, text, kDim);
}

}  // namespace seq
}  // namespace monad
