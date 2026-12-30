#include "ui/MacroView.h"

#include <algorithm>
#include <cstdio>

namespace monad {
namespace macro {

using namespace theme;

namespace {
const Macro& Selected(const UiState& s) { return s.macros.macros[s.macros.selected & (kNumMacros - 1)]; }
int Percent(float v) { return int(v * 100.0f + (v < 0.0f ? -0.5f : 0.5f)); }

void TrackBlock(Framebuffer& fb, int x, int baseline, int track) {
    const char number[2] = {TrackLetter(track), 0};
    fb.RoundFill({x, baseline - 12, 14, 14}, 3, kTrackColors[track]);
    fb.TextCentered(kFontLabel, x + 7, baseline, number, kBlack);
}
}  // namespace

const char* ParamName(int slot) {
    static const char* const names[kNumEncoders] = {"MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4",
                                                    "DEPTH 1", "DEPTH 2", "DEPTH 3", "DEPTH 4"};
    return names[slot & 7];
}

const char* TargetName(const UiState& s, const MacroTarget& target) { return LockName(s.engines[target.track], target.slot); }

Range RangeOf(const UiState& s, int target) {
    const Macro& m = Selected(s);
    Range range;
    if (target >= m.count) return range;
    const MacroTarget& t = m.targets[target];
    // What the other macros add to this knob stays where it is.
    const float from = t.rest + MacroOffset(s.macros.macros, t.track, t.slot) - m.value * t.depth;
    const auto limit = [](float v) { return std::min(1.0f, std::max(0.0f, v)); };
    range.used = true;
    range.knob = s.macroKnobs[target];
    range.from = limit(from);
    range.to = limit(from + t.depth);
    return range;
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "MACROS");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "MACRO %d", s.macros.selected + 1);
    const int count = Selected(s).count;
    std::snprintf(t.detail, sizeof t.detail, count == 0 ? "moves nothing yet" : count == 1 ? "moves 1 knob" : "moves %d knobs", count);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    if (slot < 4) {
        Knob k = MakeKnob(ParamName(slot), s.macros.macros[slot].value);
        std::snprintf(k.text, sizeof k.text, "%d%%", Percent(s.macros.macros[slot].value));
        return k;
    }
    const Macro& m = Selected(s);
    if (slot - 4 >= m.count) return {};
    Knob k = MakeKnob("DEPTH", 0.5f + 0.5f * m.targets[slot - 4].depth, 0, true);
    std::snprintf(k.text, sizeof k.text, "%+d%%", Percent(m.targets[slot - 4].depth));
    return k;
}

void DrawColumn(Framebuffer& fb, const UiState& s, int i) {
    const Rect area = ColumnRect(i);
    const Macro& m = s.macros.macros[i];
    const bool selected = s.macros.selected == i;
    fb.Fill(area, kBlack);
    fb.RoundFill({area.x + 4, area.y, area.w - 8, area.h}, 4, selected ? Shade(Accent(s), 24) : kPanel);
    if (m.count == 0) {
        fb.TextCentered(kFontBody, area.x + area.w / 2, area.y + 62, "No knobs", selected ? kText : kDim);
        fb.TextCentered(kFontBody, area.x + area.w / 2, area.y + 78, "yet", selected ? kText : kDim);
    }
    for (int k = 0; k < m.count; ++k) {
        const MacroTarget& t = m.targets[k];
        const int y = area.y + 18 + k * 34;
        char text[16];
        TrackBlock(fb, area.x + 12, y, t.track);
        fb.TextFit(kFontLabel, area.x + 32, y, 80, TargetName(s, t), kText);
        std::snprintf(text, sizeof text, "%+d%%", Percent(t.depth));
        fb.Text(kFontBody, area.x + 32, y + 15, text, kDim);
    }
}

void DrawTarget(Framebuffer& fb, const UiState& s, int target) {
    const Rect area = TargetRect(target);
    const Range range = RangeOf(s, target);
    fb.Fill(area, kBlack);
    fb.RoundFill({area.x + 4, area.y, area.w - 8, area.h}, 4, kPanel);
    if (!range.used) return;
    const MacroTarget& t = Selected(s).targets[target];
    TrackBlock(fb, area.x + 12, area.y + 18, t.track);
    fb.TextFit(kFontLabel, area.x + 32, area.y + 18, 80, TargetName(s, t), kText);

    // The way of the knob, and the part of it that the macro covers.
    const int top = area.y + 32, height = area.h - 42, x = area.x + 12;
    const auto y = [&](float v) { return top + height - int(v * float(height) + 0.5f); };
    const int high = y(std::max(range.from, range.to)), low = y(std::min(range.from, range.to));
    fb.RoundFill({x, top, 14, height}, 3, kBlack);
    fb.RoundFill({x, high, 14, std::max(2, low - high)}, 3, kTrackColors[t.track]);
    fb.Fill({x - 3, y(range.knob) - 1, 20, 3}, kText);
    const auto label = [&](float v, const char* name) {
        char text[24];
        std::snprintf(text, sizeof text, "%d%%", Percent(v));
        const int base = std::max(top + 9, std::min(top + height, y(v) + 4));
        fb.Text(kFontBody, x + 23, base, name, kFaint);
        fb.TextRight(kFontBodyBold, x + 91, base, text, kText);
    };
    if (std::abs(low - high) >= 24) label(range.from, "from");
    label(range.to, "to");
}

void DrawHelp(Framebuffer& fb, const UiState&, int) {
    constexpr int kBase = kHelp.y + 14;
    fb.Fill(kHelp, kBlack);
    Hint(fb, kLeft, kBase, "SHIFT + MACRO", "then turn a knob to add it");
    Hint(fb, kLeft + 2 * kColumnW + 28, kBase, "ERASE + KNOB", "remove it");
}

}  // namespace macro
}  // namespace monad
