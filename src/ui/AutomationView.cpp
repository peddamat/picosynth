#include "ui/AutomationView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SoundView.h"

namespace monad {
namespace automation {

using namespace theme;

namespace {

// The large graph.
constexpr int kColumn = 28, kFirstX = kGraph.x + 4, kBarW = 25, kBase = kGraph.y + 106, kBarH = 86;
constexpr Rect kPlot{kGraph.x, kGraph.y + 2, kGraph.w, 108};

const SeqTrackPattern& TrackOf(const UiState& s) { return PatternOf(s).tracks[s.track]; }
int Selected(const UiState& s) { return s.selectedStep & (kSeqSteps - 1); }
int LengthOf(const SeqTrackPattern& track) { return std::max(1, std::min(kSeqSteps, int(track.length))); }
int FirstStep(const UiState& s) { return std::max(0, std::min(kSeqSteps / kPageSteps - 1, s.seqPage)) * kPageSteps; }
int HeightOf(float value, int most) { return std::max(2, int(value * float(most) + 0.5f)); }

// As the SOUND and MIX / FX pages say it, at a value that the knob does not have now.
void FormatValue(const UiState& s, int slot, float value, char* text, size_t size) {
    if (slot == kLockLevel) {
        FormatLevel(value, text, size);
    } else if (slot == kLockPan) {
        FormatPan(value, text, size);
    } else if (slot == kLockSendB) {
        FormatParam(s.engine, kFxSend, value, text, size);
    } else {
        UiState at = s;
        at.view = View::Sound;
        at.params[slot] = value;
        std::snprintf(text, size, "%s", sound::KnobOf(at, slot).text);
    }
}

}  // namespace

int RecordedSlots(const SeqTrackPattern& track, int (&slots)[kNumLockSlots]) {
    const uint16_t locked = LockedSlots(track);
    int count = 0;
    for (int slot = 0; slot < kNumLockSlots; ++slot)
        if (locked >> slot & 1) slots[count++] = slot;
    return count;
}

int ShownSlot(const SeqTrackPattern& track, int wanted) {
    const uint16_t locked = LockedSlots(track);
    if (wanted >= 0 && wanted < kNumLockSlots && (locked >> wanted & 1)) return wanted;
    int slots[kNumLockSlots];
    return RecordedSlots(track, slots) > 0 ? slots[0] : -1;
}

float Rest(const UiState& s, int slot) {
    return slot < kNumParams    ? s.params[slot]
           : slot == kLockLevel ? s.level[s.track]
           : slot == kLockPan   ? s.pan[s.track]
                                : s.sendB[s.track];
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "AUTOMATION");
        const int slot = ShownSlot(TrackOf(s), s.autoSlot);
        if (slot >= 0) std::snprintf(t.detail, sizeof t.detail, "%s", LockName(s.engine, slot));
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "RECORDED KNOBS");
    int slots[kNumLockSlots];
    const int count = RecordedSlots(TrackOf(s), slots);
    if (count == 0)
        std::snprintf(t.detail, sizeof t.detail, "none on this pattern");
    else
        std::snprintf(t.detail, sizeof t.detail, "%d on this pattern", count);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const int shown = ShownSlot(TrackOf(s), s.autoSlot);
    Knob k;
    if (shown < 0) return k;
    switch (slot) {
        case 0: {
            int slots[kNumLockSlots];
            const int count = RecordedSlots(TrackOf(s), slots);
            const int at = int(std::find(slots, slots + count, shown) - slots);
            k = MakeKnob("KNOB", count > 1 ? float(at) / float(count - 1) : 0.0f, count);
            std::snprintf(k.text, sizeof k.text, "%s", LockName(s.engine, shown));
            break;
        }
        case 1:
            k = MakeKnob("STEP", float(Selected(s) % kPageSteps) / float(kPageSteps - 1), kPageSteps);
            std::snprintf(k.text, sizeof k.text, "%d", Selected(s) + 1);
            break;
        case 2: {
            const StepLock* const lock = FindLock(TrackOf(s).steps[Selected(s)], shown);
            k = MakeKnob("VALUE", lock ? lock->Value01() : 0.0f, 0, lock && shown == kLockPan);
            if (lock)
                FormatValue(s, shown, lock->Value01(), k.text, sizeof k.text);
            else
                std::snprintf(k.text, sizeof k.text, "REST");
            break;
        }
        default: break;
    }
    return k;
}

void DrawGraph(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kGraph, kBlack);
    fb.RoundFill(kPlot, kRadius, kPanel);
    const SeqTrackPattern& track = TrackOf(s);
    const int slot = ShownSlot(track, s.autoSlot);
    if (slot < 0) {
        fb.TextCentered(kFontBody, kGraph.x + kGraph.w / 2, kPlot.y + kPlot.h / 2 + 5,
                        "Nothing recorded yet. Turn on AUTO, press PLAY, turn a knob.", kDim);
        return;
    }
    const Color accent = s.muted ? kFaint : Accent(s);
    const int first = FirstStep(s);
    int tops[kPageSteps];  // of the bars
    for (int i = 0; i < kPageSteps; ++i) {
        const int step = first + i, x = kFirstX + i * kColumn;
        const bool chosen = step == Selected(s), reached = step < LengthOf(track);
        const StepLock* const lock = FindLock(track.steps[step], slot);
        tops[i] = kBase;
        if (lock) {
            const int h = HeightOf(lock->Value01(), kBarH);
            tops[i] = kBase - h;
            fb.RoundFill({x, kBase - h, kBarW, h}, 2, chosen ? kText : reached ? accent : kLine);
        } else if (chosen) {
            fb.Fill({x, kBase - 2, kBarW, 2}, kText);
        }
        char number[12];
        std::snprintf(number, sizeof number, "%d", step + 1);
        fb.TextCentered(kFontLabel, x + kBarW / 2, kGraph.y + kGraph.h - 5, number,
                        chosen ? kText : reached ? kDim : kLine);
    }

    const int rest = kBase - int(Rest(s, slot) * float(kBarH) + 0.5f);
    for (int x = kPlot.x; x + 5 <= kPlot.x + kPlot.w; x += 10) fb.Fill({x, rest, 5, 1}, kDim);
    // Next to its line, on the side where no bar is in the way. Otherwise above all bars.
    const char* const label = "KNOB AT REST";
    const int width = TextWidth(kFontLabel, label);
    const auto free = [&](int x) {
        for (int i = 0; i < kPageSteps; ++i) {
            const int left = kFirstX + i * kColumn;
            if (left < x + width + 2 && left + kBarW > x - 2 && tops[i] < rest - 2) return false;
        }
        return true;
    };
    const int right = kPlot.x + kPlot.w - 6 - width, left = kPlot.x + 6;
    if (free(right))
        fb.Text(kFontLabel, right, rest - 4, label, kDim);
    else if (free(left))
        fb.Text(kFontLabel, left, rest - 4, label, kDim);
    else {
        for (int i = 0; i < 3; ++i) fb.Fill({right - 26 + i * 8, kPlot.y + 9, 5, 1}, kDim);
        fb.Text(kFontLabel, right, kPlot.y + 14, label, kDim);
    }
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    constexpr int kRowStep = 42, kRowHeight = 38, kGraphX = kList.x + 116, kCell = 21, kCellW = 17, kMost = 28;
    fb.Fill(kList, kBlack);
    const SeqTrackPattern& track = TrackOf(s);
    int slots[kNumLockSlots];
    const int count = RecordedSlots(track, slots), shown = ShownSlot(track, s.autoSlot);
    const int at = int(std::find(slots, slots + count, shown) - slots);
    const int top = std::max(0, std::min(at - kRows / 2, count - kRows));
    const Color accent = s.muted ? kFaint : Accent(s);
    const int first = FirstStep(s);
    for (int row = 0; row < kRows && top + row < count; ++row) {
        const int slot = slots[top + row], y = kList.y + row * kRowStep;
        const bool chosen = slot == shown;
        fb.RoundFill({kList.x, y, kList.w, kRowHeight}, kRadius, chosen ? kRaised : kPanel);
        fb.TextFit(kFontBodyBold, kList.x + 9, y + 16, kGraphX - kList.x - 13, LockName(s.engine, slot), kText);
        int steps = 0;
        for (int i = 0; i < LengthOf(track); ++i) steps += FindLock(track.steps[i], slot) != nullptr;
        char text[16];
        std::snprintf(text, sizeof text, "%d step%s", steps, steps == 1 ? "" : "s");
        fb.Text(kFontBody, kList.x + 9, y + 31, text, kDim);
        for (int i = 0; i < kPageSteps; ++i) {
            const StepLock* const lock = FindLock(track.steps[first + i], slot);
            const int x = kGraphX + i * kCell, h = lock ? HeightOf(lock->Value01(), kMost) : 2;
            fb.Fill({x, y + 33 - h, kCellW, h}, lock ? accent : chosen ? kLine : kRaised);
        }
    }
}

}  // namespace automation
}  // namespace monad
