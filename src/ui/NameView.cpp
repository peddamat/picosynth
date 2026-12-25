#include "ui/NameView.h"

#include <cstdio>
#include <cstring>

#include "ui/SamplerView.h"

namespace monad {
namespace naming {

using namespace theme;

namespace {
const NameState& NameOf(const UiState& s) { return sampler::StateOf(s).naming; }

// The character from byte `from` to `to`.
void Part(const NameState& n, int from, int to, char (&out)[8]) {
    std::snprintf(out, sizeof out, "%.*s", to - from, n.text + from);
}
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    const NameState& n = NameOf(s);
    Title t;
    if (screen == 1) {
        std::snprintf(t.text, sizeof t.text, "LETTERS");
        std::snprintf(t.detail, sizeof t.detail, "hit again for the next one");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "NAME");
    if (n.message[0]) {
        std::snprintf(t.detail, sizeof t.detail, "%s", n.message);
        t.color = kRecord;
    } else if (n.busy) {
        std::snprintf(t.detail, sizeof t.detail, "%s", n.saving ? "Saving" : "Renaming");
        t.color = kNotice;
    } else {
        std::snprintf(t.detail, sizeof t.detail, "of %.59s", n.of);
    }
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const NameState& n = NameOf(s);
    if (slot == 0) {
        const char chosen = NameChosen(n);
        const char upper = chosen >= 'a' && chosen <= 'z' ? char(chosen - 32) : chosen;
        const char* const at = upper ? std::strchr(kNameSet, upper) : nullptr;
        Knob k = MakeKnob("LETTER", at ? float(at - kNameSet) / float(kNameSetSize - 1) : 0.0f);
        if (chosen == ' ')
            std::snprintf(k.text, sizeof k.text, "SPACE");
        else
            std::snprintf(k.text, sizeof k.text, "%c", chosen ? chosen : '-');
        return k;
    }
    if (slot == 1) {
        const int length = NameLength(n);
        Knob k = MakeKnob("PLACE", length > 0 ? float(n.place) / float(length) : 0.0f);
        std::snprintf(k.text, sizeof k.text, "%d", n.place);
        return k;
    }
    if (slot == 2) {
        Knob k = MakeKnob("CASE", n.lower ? 1.0f : 0.0f, 2);
        std::snprintf(k.text, sizeof k.text, "%s", n.lower ? "LOWER" : "UPPER");
        return k;
    }
    return {};
}

void DrawField(Framebuffer& fb, const UiState& s, int) {
    const NameState& n = NameOf(s);
    fb.Fill(kField, kBlack);
    const Rect box{kLeft, kField.y + 6, kWidth, 62};
    fb.RoundFill(box, kRadius, kPanel);
    constexpr int kBase = 108, kPad = 14;
    const int length = NameLength(n), room = box.w - 2 * kPad;
    const auto widthOf = [&](int i) {
        char c[8];
        Part(n, NameOffset(n, i), NameOffset(n, i + 1), c);
        return TextWidth(kFontDisplay, c) + 1;
    };
    // A name that is too wide starts later, so that the cursor is always in view.
    int first = 0, before = 0;
    for (int i = 0; i < n.place; ++i) before += widthOf(i);
    while (before > room && first < n.place) before -= widthOf(first++);
    int x = box.x + kPad;
    if (n.place == 0) fb.Fill({x - 4, kBase - 30, 3, 36}, Accent(s));
    for (int i = first; i < length; ++i) {
        const int w = widthOf(i);
        if (x + w > box.x + box.w - 6) break;
        char c[8];
        Part(n, NameOffset(n, i), NameOffset(n, i + 1), c);
        const bool chosen = i == n.place - 1;
        if (chosen) fb.RoundFill({x - 2, kBase - 32, w + 3, 40}, 3, Accent(s));
        fb.Text(kFontDisplay, x, kBase, c, chosen ? kBlack : kText);
        x += w;
    }
}

// The characters around the chosen one, as the LETTER knob goes through them.
void DrawStrip(Framebuffer& fb, const UiState& s, int) {
    const NameState& n = NameOf(s);
    fb.Fill(kStrip, kBlack);
    const char chosen = NameChosen(n);
    const char upper = chosen >= 'a' && chosen <= 'z' ? char(chosen - 32) : chosen;
    const char* const at = upper ? std::strchr(kNameSet, upper) : nullptr;
    if (!at) return;
    constexpr int kEach = 7, kSlot = 34, kBase = 164;
    for (int i = -(kEach - 1); i < kEach; ++i) {
        const int index = int(at - kNameSet) + i;
        if (index < 0 || index >= kNameSetSize) continue;
        char c = kNameSet[index];
        if (n.lower && c >= 'A' && c <= 'Z') c = char(c + 32);
        const char text[2] = {c == ' ' ? '_' : c, 0};
        const int x = kScreenW / 2 + i * kSlot;
        if (i == 0) {
            fb.TextCentered(kFontValue, x, kBase, c == ' ' ? "SP" : text, kText);
            fb.Fill({x - 12, kBase + 8, 24, 3}, Accent(s));
        } else {
            fb.TextCentered(kFontBody, x, kBase, c == ' ' ? "SP" : text, kFaint);
        }
    }
}

// Laid out like the pads: the first one is at the bottom left.
void DrawPads(Framebuffer& fb, const UiState& s, int) {
    const NameState& n = NameOf(s);
    fb.Fill(kPads, kBlack);
    const int chosen = NamePadOf(n);
    for (int pad = 0; pad < 16; ++pad) {
        const Rect r{(pad % 4) * kColumnW + 4, kPads.y + (3 - pad / 4) * 33, kColumnW - 8, 31};
        fb.RoundFill(r, kRadius, pad == chosen ? Accent(s) : kPanel);
        char text[12] = {};
        const char* const letters = NamePadLetters(pad);
        for (int i = 0, at = 0; letters[i] && at + 3 < int(sizeof text); ++i) {
            if (at > 0) text[at++] = ' ';
            text[at++] = n.lower && letters[i] >= 'A' && letters[i] <= 'Z' ? char(letters[i] + 32) : letters[i];
        }
        fb.Text(kFontBodyBold, r.x + 8, r.y + 20, text, pad == chosen ? kBlack : kText);
    }
}

}  // namespace naming
}  // namespace monad
