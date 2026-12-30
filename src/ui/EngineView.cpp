#include "ui/EngineView.h"

#include <cstdio>

#include "ui/SoundView.h"

namespace monad {
namespace engines {

using namespace theme;

namespace {
const char* GoodFor(EngineId engine) {
    // In the order of EngineId
    static const char* const text[kNumEngines] = {"bass, leads", "24 models",   "old songs", "keys, bells",
                                                  "loops, takes", "instruments", "16 drums",  "chords, pads"};
    return text[int(engine)];
}
}  // namespace

bool MissesFile(const UiState& s, EngineId engine) {
    return NeedsFile(engine) && (sound::AvailableEngines(s) >> int(engine) & 1) == 0;
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "ENGINE");
        std::snprintf(t.detail, sizeof t.detail, s.pickHeld ? "turn, then let go" : "turn, then push");
    } else if (MissesFile(s, s.pickChoice)) {
        std::snprintf(t.text, sizeof t.text, "%s", EngineTitle(s.pickChoice));
        std::snprintf(t.detail, sizeof t.detail, s.pickHeld ? "let go to choose a sound" : "push to choose a sound");
        t.color = kNotice;
    } else {
        std::snprintf(t.text, sizeof t.text, "%s", EngineTitle(s.engine));
        std::snprintf(t.detail, sizeof t.detail, "you hear it on the pads");
    }
    return t;
}

Knob KnobOf(const UiState& s, int slot) { return slot < 4 ? Knob{} : sound::KnobOfSlot(s, slot - 4); }

void DrawTile(Framebuffer& fb, const UiState& s, int i) {
    const Rect r = TileRect(i);
    fb.Fill(r, kBlack);
    if (i >= Offered(s.pickBefore)) return;
    const EngineId engine = kEngineOrder[i];
    const bool chosen = engine == s.pickChoice;
    fb.RoundFill(r, kRadius, chosen ? Accent(s) : kPanel);
    fb.Text(kFontTitle, r.x + 10, r.y + 25, EngineLabel(engine), chosen ? kBlack : kText);
    fb.TextFit(kFontBody, r.x + 10, r.y + 45, r.w - 16, GoodFor(engine), chosen ? kBlack : kDim);
    const char* const note = engine == s.pickBefore ? "ON THE TRACK" : MissesFile(s, engine) ? "needs a file" : "";
    fb.Text(kFontBody, r.x + 10, r.y + 63, note, chosen ? kBlack : kFaint);
}

void DrawHints(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kHints, kBlack);
    int x = Hint(fb, kLeft, 244, "TURN 4D", "to hear one");
    x = Hint(fb, x + 16, 244, s.pickHeld ? "LET GO" : "PUSH 4D", "takes it");
    Hint(fb, x + 16, 244, "CANCEL", "leaves it");
}

}  // namespace engines
}  // namespace monad
