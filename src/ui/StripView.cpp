#include "ui/StripView.h"

#include <cstdio>

namespace monad {
namespace strip {

using namespace theme;

namespace {
const char* Explain(int choice) {
    const int id = kStripEffects[choice];
    if (id < 0) return "The filters of all tracks, from the middle";
    if (IsStutter(id)) return "Repeats the last notes. Left: shorter";
    if (id == kLowPassThrow) return "Takes the highs away, further right more";
    if (id == kHighPassThrow) return "Takes the lows away, further right more";
    if (id == kBitcrush) return "Rough and digital, further right more";
    return "Sends this track there, further right more";
}
int Chosen(const UiState& s) { return s.stripEffect >= 0 && s.stripEffect < kNumStripEffects ? s.stripEffect : 0; }
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    Title t;
    std::snprintf(t.text, sizeof t.text, "%s", screen == 0 ? "TOUCH STRIP" : "EFFECTS");
    if (screen == 1) std::snprintf(t.detail, sizeof t.detail, "touch the strip to hear it");
    (void)s;
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    if (slot != 0) return {};
    Knob k = MakeKnob("EFFECT", float(Chosen(s)) / float(kNumStripEffects - 1), kNumStripEffects);
    std::snprintf(k.text, sizeof k.text, "%s", StripEffectName(Chosen(s)));
    return k;
}

void DrawWhat(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kWhat, kBlack);
    fb.Text(kFontTitle, kWhat.x, kWhat.y + 20, StripEffectName(Chosen(s)), kText);
    fb.TextFit(kFontBody, kWhat.x, kWhat.y + 42, kWhat.w, Explain(Chosen(s)), kDim);
    fb.TextFit(kFontBody, kWhat.x, kWhat.y + 62, kWhat.w, "Hold PERFORM for effects on the pads", kFaint);
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kList, kBlack);
    constexpr int kGap = 8, kW = (kList.w - kGap) / 2, kH = kList.h / kRows;
    for (int i = 0; i < kNumStripEffects; ++i) {
        const Rect row{kList.x + i / kRows * (kW + kGap), kList.y + i % kRows * kH, kW, kH - 2};
        ListRow(fb, row, i == Chosen(s), StripEffectName(i), "", Accent(s));
    }
}

}  // namespace strip
}  // namespace monad
