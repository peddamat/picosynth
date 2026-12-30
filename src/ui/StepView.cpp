#include "ui/StepView.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "ui/SeqView.h"

namespace monad {
namespace step {

using namespace theme;

namespace {
int Selected(const UiState& s) { return s.selectedStep & (kSeqSteps - 1); }
const SeqTrackPattern& TrackOf(const UiState& s) { return PatternOf(s).tracks[s.track]; }
const SeqStep& StepOf(const UiState& s) { return TrackOf(s).steps[Selected(s)]; }
ShownNote NoteOfKnobs(const UiState& s) { return Shown(StepOf(s), s.pickedNote); }
// Behind the largest value of notes that differ.
void SayMixed(Knob& k, bool mixed) {
    if (!mixed) return;
    if (char* unit = std::strchr(k.text, ' ')) *unit = 0;
    std::strncat(k.text, " mixed", sizeof k.text - std::strlen(k.text) - 1);
}
int LengthOf(const SeqTrackPattern& track) { return std::max(1, std::min(kSeqSteps, int(track.length))); }
bool SureToPlay(const SeqStep& step) { return step.active && step.prob >= 100 && step.condB <= 1; }

constexpr int kHereX = kLeft + 120, kRestX = kLeft + 240;
constexpr int kCellW = 80, kFirstX = kLength.x + 7, kBarTop = kLength.y + 25, kBarH = kLength.h - 33;

void FormatKnob(const UiState& s, int slot, float value, char* text, size_t size) {
    if (slot == kLockLevel)
        FormatLevel(value, text, size);
    else if (slot == kLockPan)
        FormatPan(value, text, size);
    else
        FormatParam(s.engine, slot == kLockSendB ? int(kFxSend) : slot, value, text, size);
}
}  // namespace

// The pattern starts again after its last step.
int StepAfter(const UiState& s, int count) {
    const int length = LengthOf(TrackOf(s));
    return (Selected(s) + count) % (Selected(s) < length ? length : kSeqSteps);
}

LockText LockOf(const UiState& s, int row) {
    LockText t;
    const StepLock& lock = StepOf(s).locks[row];
    if (lock.slot < 0) return t;
    std::snprintf(t.name, sizeof t.name, "%s", LockName(s.engine, lock.slot));
    FormatKnob(s, lock.slot, lock.Value01(), t.here, sizeof t.here);
    const float rest = lock.slot < kNumParams    ? s.params[lock.slot]
                       : lock.slot == kLockLevel ? s.level[s.track]
                       : lock.slot == kLockPan   ? s.pan[s.track]
                                                 : s.sendB[s.track];
    FormatKnob(s, lock.slot, rest, t.rest, sizeof t.rest);
    return t;
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 1) {
        std::snprintf(t.text, sizeof t.text, "LOCKED HERE");
        std::snprintf(t.detail, sizeof t.detail, "%d of %d places used", LockCount(StepOf(s)), kStepLocks);
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "STEP %d", Selected(s) + 1);
    const bool reached = Selected(s) < LengthOf(TrackOf(s));
    std::snprintf(t.detail, sizeof t.detail, "%s", !reached ? "after the end" : StepOf(s).active ? "on" : "off");
    if (reached && StepOf(s).active) t.color = kText;
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const SeqStep& step = StepOf(s);
    const ShownNote shown = NoteOfKnobs(s);
    Knob k;
    switch (slot) {
        case 0: {
            const int note = step.active ? shown.note : seq::NoteOf(s, step);
            k = MakeKnob("NOTE", float(note & 127) / 127.0f);
            FormatNoteName(uint8_t(note), s.engine, k.text, sizeof k.text);
            if (shown.count > 1) std::strncat(k.text, "+", sizeof k.text - std::strlen(k.text) - 1);
            break;
        }
        case 1:
            k = MakeKnob("VELOCITY", float(shown.velocity) / 127.0f);
            std::snprintf(k.text, sizeof k.text, "%d", int(shown.velocity));
            SayMixed(k, shown.mixedVelocity);
            break;
        case 2:
            k = MakeKnob("NOTE LENGTH", float(GatePosition(shown.gate)) / float(kGatePositions - 1));
            seq::FormatGate(shown.gate, k.text, sizeof k.text);
            SayMixed(k, shown.mixedGate);
            break;
        case 3:
            k = MakeKnob("CHANCE", float(step.prob) / 100.0f);
            std::snprintf(k.text, sizeof k.text, "%d%%", int(step.prob));
            break;
        case 4:
            k = MakeKnob("PLAYS", float(ConditionOf(step)) / float(kNumConditions - 1), kNumConditions);
            if (step.condB <= 1)
                std::snprintf(k.text, sizeof k.text, "ALWAYS");
            else
                std::snprintf(k.text, sizeof k.text, "%d of %d", int(step.condA), int(step.condB));
            break;
        case 5:
            k = MakeKnob("REPEATS", float(step.ratchet - 1) / float(kMaxRatchet - 1), kMaxRatchet);
            std::snprintf(k.text, sizeof k.text, "%d", int(step.ratchet));
            break;
        case 6:
            k = MakeKnob("TRICK", float(step.trick) / float(int(StepTrick::Count) - 1), int(StepTrick::Count));
            std::snprintf(k.text, sizeof k.text, "%s", StepTrickName(step.trick));
            break;
        case 7: {
            const int offset = step.active ? shown.offset : 0;
            const int percent = (std::abs(offset) * 100 + kOffsetUnits / 2) / kOffsetUnits;
            k = MakeKnob("TIMING", float(offset + kMaxOffset) / float(2 * kMaxOffset), 0, true);
            if (offset == 0)
                std::snprintf(k.text, sizeof k.text, "ON GRID");
            else
                std::snprintf(k.text, sizeof k.text, "%d%% %s", percent, offset < 0 ? "early" : "late");
            if (step.active && shown.mixedOffset) {
                std::snprintf(k.text, sizeof k.text, "%s%d%%", offset < 0 ? "-" : "+", percent);
                SayMixed(k, true);
            }
            break;
        }
        default: break;
    }
    return k;
}

void DrawStrip(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kStrip, kBlack);
    const SeqTrackPattern& track = TrackOf(s);
    const int first = Selected(s) / kPageSteps * kPageSteps, playing = theme::StepOf(s, s.track);
    const Color accent = s.muted ? kFaint : Accent(s);
    for (int i = 0; i < kPageSteps; ++i) {
        const int left = kStrip.x + i * (kStrip.w + 2) / kPageSteps;
        const int right = kStrip.x + (i + 1) * (kStrip.w + 2) / kPageSteps - 2, step = first + i;
        const bool active = track.steps[step].active, selected = step == Selected(s);
        if (step >= LengthOf(track))
            fb.Fill({left, kStrip.y + 8, right - left, 2}, kRaised);
        else
            fb.RoundFill({left, kStrip.y + 2, right - left, 14}, 2,
                         step == playing ? kText : !active ? kRaised : selected ? accent : Shade(accent, 55));
        if (selected) fb.Fill({left, kStrip.y + 18, right - left, 2}, kText);
    }
}

void DrawNote(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kNote, kBlack);
    fb.RoundFill(kNote, kRadius, kPanel);
    const SeqStep& step = StepOf(s);
    const int middle = kNote.x + kNote.w / 2;
    char text[16];
    const int count = step.active ? NoteCount(step) : 1;
    if (count == 1) {
        FormatNoteName(uint8_t(seq::NoteOf(s, step)), s.engine, text, sizeof text);
        const Font& font = TextWidth(kFontDisplay, text) <= kNote.w - 12 ? kFontDisplay : kFontValue;
        fb.TextCentered(font, middle, kNote.y + 55, text, step.active ? kText : kFaint);
    } else {  // the lowest at the bottom, as on a keyboard that stands
        int order[kStepNotes];
        for (int i = 0; i < count; ++i) {
            int at = i;
            for (; at > 0 && NoteAt(step, order[at - 1]).note < NoteAt(step, i).note; --at) order[at] = order[at - 1];
            order[at] = i;
        }
        const bool one = IsPicked(step, s.pickedNote);
        for (int row = 0; row < count; ++row) {
            const int base = kNote.y + 8 + (4 - count) * 8 + (row + 1) * 15;
            const bool lit = !one || order[row] == s.pickedNote;
            FormatNoteName(NoteAt(step, order[row]).note, s.engine, text, sizeof text);
            if (one && lit) fb.RoundFill({kNote.x + 8, base - 12, kNote.w - 16, 15}, 3, Accent(s));
            fb.TextCentered(kFontBodyBold, middle, base, text, one && lit ? kBlack : lit ? kText : kDim);
        }
    }
    if (PadsChoose(s)) {
        fb.TextCentered(kFontLabel, middle, kNote.y + 80, "HIT A PAD", kDim);
        return;
    }
    // The page closes with the pad, unless this button is pressed.
    const int width = TextWidth(kFontLabel, "EVENTS") + 18 + TextWidth(kFontBody, "stay");
    Hint(fb, middle - width / 2, kNote.y + 82, "EVENTS", "stay");
}

void DrawLength(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kLength, kBlack);
    fb.RoundFill(kLength, kRadius, kPanel);
    const SeqTrackPattern& track = TrackOf(s);
    const SeqStep& step = StepOf(s);
    const Color accent = s.muted || !step.active ? kFaint : Accent(s);
    const ShownNote shown = NoteOfKnobs(s);
    const auto heightOf = [](int velocity) { return std::max(6, velocity * kBarH / 127); };
    const auto bar = [&](int x, int width, int height, Color color, int alpha) {
        fb.RoundFill({x, kBarTop + kBarH - height, std::max(3, width), height}, 3, color, alpha);
    };
    for (int i = 0; i < kShownSteps; ++i) {
        const int x = kFirstX + i * kCellW;
        char number[12];
        std::snprintf(number, sizeof number, "%d", StepAfter(s, i) + 1);
        fb.Text(kFontLabel, x + 2, kLength.y + 16, number, i == 0 ? kText : kDim);
        if (i == 0) continue;
        fb.Fill({x - 2, kBarTop - 5, 1, kBarH + 5}, kRaised);
        const SeqStep& other = track.steps[StepAfter(s, i)];
        const int width = std::min(int(Shown(other).gate), kGateUnits) * (kCellW - 3) / kGateUnits;
        if (other.active) bar(x, width, heightOf(Shown(other).velocity), kRaised, 255);
    }
    const int alpha = 70 + std::min(100, int(step.prob)) * 185 / 100, height = heightOf(shown.velocity);
    const int repeats = std::max(1, std::min(kMaxRatchet, int(step.ratchet)));
    if (repeats > 1) {  // they all fit into the step, whatever the length says. See Sequencer::AdvanceBlock
        const float part = std::min(float(shown.gate) / float(kGateUnits), 0.65f / float(repeats));
        for (int i = 0; i < repeats; ++i)
            bar(kFirstX + i * kCellW / repeats, int(part * float(kCellW)), height, accent, alpha);
        return;
    }
    // It begins where the note plays. There is no room for the step before, so an early one is cut off on the left.
    const int offset = int(shown.offset) * (100 - std::min(100, int(track.tight))) / 100;
    int from = offset * kCellW / kOffsetUnits, to = from + int(shown.gate) * kCellW / kGateUnits;
    for (int i = 1; i < kShownSteps && !RingsOn(track, s.engine); ++i)  // a new note ends this one
        if (SureToPlay(track.steps[StepAfter(s, i)])) to = std::min(to, i * kCellW);
    if (from < 0) fb.Fill({kLength.x + 2, kBarTop + 2, 3, kBarH - 2}, accent);
    from = std::max(0, from);
    for (int i = 0; i < kShownSteps; ++i) {
        const int begin = std::max(from, i * kCellW), end = std::min(to, (i + 1) * kCellW);
        if (begin >= end && !(i == 0 && begin == from)) continue;
        bar(kFirstX + begin, end - begin - 3, height, i == 0 ? accent : Shade(accent, 45), i == 0 ? alpha : 255);
    }
}

void DrawHead(Framebuffer& fb, const UiState&, int) {
    fb.Fill(kHead, kBlack);
    Caption(fb, kHereX, kHead.y + 13, "THIS STEP");
    Caption(fb, kRestX, kHead.y + 13, "THE REST");
}

void DrawLock(Framebuffer& fb, const UiState& s, int row) {
    const Rect r = LockRect(row);
    const int base = r.y + 17;
    fb.Fill(r, kBlack);
    fb.RoundFill(r, 3, kPanel);
    const LockText t = LockOf(s, row);
    if (!t.name[0]) {
        const bool next = row == LockCount(StepOf(s));
        fb.Text(kFontBody, r.x + 9, base, next ? "Free. In SOUND or MIX / FX, hold its pad and turn a knob" : "Free", kDim);
        return;
    }
    fb.Text(kFontBodyBold, r.x + 9, base, t.name, kText);
    fb.Text(kFontBodyBold, kHereX, base, t.here, Accent(s));
    fb.Text(kFontBody, kRestX, base, t.rest, kDim);
    const char* const remove = "ERASE + KNOB";
    const int w = TextWidth(kFontLabel, remove) + 11;
    fb.RoundFill({r.x + r.w - 9 - w, base - 13, w, 17}, 3, kRaised);
    fb.Text(kFontLabel, r.x + r.w - 9 - w + 6, base, remove, kText);
}

}  // namespace step
}  // namespace monad
