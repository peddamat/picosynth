#include "ui/MacroView.h"

#include <algorithm>
#include <cstdio>

#include "ui/BrowserView.h"

namespace monad {
namespace macro {

namespace {
constexpr Color kPanel = 0x0C0E15, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kGrey = 0x94A3B8, kDim = 0x64748B;
constexpr int kBarX = 196, kBarW = 256;

const Macro& Selected(const UiState& s) { return s.macros.macros[s.macros.selected]; }

void Header(Framebuffer& fb, const char* left, const char* right, Color accent) {
    fb.Fill(kHeader, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, accent);
    fb.Text(kFontHeader, 12, 18, left, kText);
    fb.TextRight(kFontBody, kScreenW - 12, 18, right, accent);
}

int Percent(float v) { return int(v * 100.0f + (v < 0.0f ? -0.5f : 0.5f)); }
}  // namespace

const char* ParamName(int slot) {
    static const char* const names[kNumEncoders] = {"MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4",
                                                    "DEPTH 1", "DEPTH 2", "DEPTH 3", "DEPTH 4"};
    return names[slot & 7];
}

const char* TargetName(const UiState& s, const MacroTarget& target) { return LockName(s.engines[target.track], target.slot); }

float EncoderValue(int slot, const UiState& s) {
    if (slot < 4) return s.macros.macros[slot].value;
    const Macro& m = Selected(s);
    return slot - 4 < m.count ? 0.5f + 0.5f * m.targets[slot - 4].depth : 0.0f;
}

void FormatParam(int slot, const UiState& s, char* text, size_t size) {
    const Macro& m = Selected(s);
    if (slot < 4)
        std::snprintf(text, size, "%d%%", Percent(s.macros.macros[slot].value));
    else if (slot - 4 < m.count)
        std::snprintf(text, size, "%+d%%", Percent(m.targets[slot - 4].depth));
    else
        text[0] = 0;
}

Row RowOf(const UiState& s, int target) {
    const Macro& m = Selected(s);
    Row row;
    if (target >= m.count) return row;
    const MacroTarget& t = m.targets[target];
    // What the other macros add to this knob stays where it is.
    const float from = t.rest + MacroOffset(s.macros.macros, t.track, t.slot) - m.value * t.depth;
    const auto limit = [](float v) { return std::min(1.0f, std::max(0.0f, v)); };
    row.used = true;
    row.knob = s.macroKnobs[target];
    row.from = limit(from);
    row.to = limit(from + t.depth);
    return row;
}

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    char text[24];
    std::snprintf(text, sizeof text, "MACRO %d SELECTED", s.macros.selected + 1);
    Header(fb, "MACROS", text, kTrackColors[s.track]);
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    char text[24];
    std::snprintf(text, sizeof text, "MACRO %d TARGETS", s.macros.selected + 1);
    Header(fb, text, "DEPTH", kTrackColors[s.track]);
}

void DrawColumn(Framebuffer& fb, const UiState& s, int i) {
    const Rect area = ColumnRect(i);
    const Macro& m = s.macros.macros[i];
    const bool selected = s.macros.selected == i;
    fb.Fill(area, kPanel);
    fb.Outline(area, selected ? kTrackColors[s.track] : kPanelEdge);
    if (m.count == 0) fb.TextCentered(kFontBody, area.x + area.w / 2, area.y + 76, "NO TARGETS", kDim);
    for (int k = 0; k < m.count; ++k) {
        const MacroTarget& t = m.targets[k];
        const int y = area.y + 17 + k * 35;
        char text[16];
        std::snprintf(text, sizeof text, "T%d", t.track + 1);
        fb.Text(kFontBodyBold, area.x + 8, y, text, kTrackColors[t.track]);
        fb.Text(kFontBodyBold, area.x + 26, y, TargetName(s, t), kText);
        std::snprintf(text, sizeof text, "%+d%%", Percent(t.depth));
        fb.Text(kFontBody, area.x + 26, y + 13, text, kGrey);
    }
}

void DrawRow(Framebuffer& fb, const UiState& s, int target) {
    const Rect area = RowRect(target);
    const Row row = RowOf(s, target);
    fb.Fill(area, kPanel);
    fb.Outline(area, kPanelEdge);
    if (!row.used) {
        fb.Text(kFontBody, area.x + 12, area.y + 18, "-", kDim);
        return;
    }
    const MacroTarget& t = Selected(s).targets[target];
    const Color color = kTrackColors[t.track];
    char text[16];
    std::snprintf(text, sizeof text, "TRK %d", t.track + 1);
    fb.Text(kFontBodyBold, area.x + 12, area.y + 18, text, color);
    fb.Text(kFontBodyBold, area.x + 60, area.y + 18, TargetName(s, t), kText);

    const auto x = [](float v) { return kBarX + int(v * float(kBarW) + 0.5f); };
    const int left = x(std::min(row.from, row.to)), right = x(std::max(row.from, row.to));
    fb.Fill({kBarX, area.y + 12, kBarW, 4}, 0x232838);
    fb.Fill({left, area.y + 12, right - left, 4}, color);
    fb.Fill({x(row.knob) - 2, area.y + 6, 4, 16}, kText);
}

void DrawHelp(Framebuffer& fb, const UiState&, int) {
    fb.Fill(kHelp, 0x090A0F);
    fb.Text(kFontBodyBold, 20, 175, "SHIFT + MACRO", kText);
    fb.Text(kFontBody, 104, 175, "TURN A KNOB TO ADD IT", kGrey);
    fb.Text(kFontBodyBold, 260, 175, "ERASE + KNOB", kText);
    fb.Text(kFontBody, 338, 175, "REMOVE", kGrey);
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const Macro& m = Selected(s);
    const bool used = slot < 4 || slot - 4 < m.count;
    char text[16];
    FormatParam(slot, s, text, sizeof text);
    browser::DrawKnob(fb, s, slot, used, EncoderValue(slot, s), text,
                      slot < 4 ? ParamName(slot) : used ? TargetName(s, m.targets[slot - 4]) : "");
}

}  // namespace macro
}  // namespace monad
