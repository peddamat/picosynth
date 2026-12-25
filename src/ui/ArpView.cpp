#include "ui/ArpView.h"

#include <algorithm>
#include <cstdio>

namespace monad {
namespace arp {

using namespace theme;

namespace {
bool Running(const UiState& s) { return s.noteRepeat && s.arp.on; }
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 1) {
        std::snprintf(t.text, sizeof t.text, "RATE AND STRUM");
        std::snprintf(t.detail, sizeof t.detail, Running(s) ? "" : "strum: CHORDS without NOTE REPEAT");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "ARPEGGIO");
    std::snprintf(t.detail, sizeof t.detail, "%s", !Running(s) ? "OFF" : s.arp.hold ? "ON, plays on" : "ON");
    if (Running(s)) t.color = kPlay;
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    Knob k;
    switch (slot) {
        case kOrder:
            k = MakeKnob("ORDER", float(s.arp.order) / float(int(ArpOrder::Count) - 1), int(ArpOrder::Count));
            std::snprintf(k.text, sizeof k.text, "%s", ArpOrderName(s.arp.order));
            break;
        case kOctaves:
            k = MakeKnob("OCTAVES", float(s.arp.octaves - 1) / float(kMaxArpOctaves - 1), kMaxArpOctaves);
            std::snprintf(k.text, sizeof k.text, "%d", s.arp.octaves);
            break;
        case kHold:
            k = MakeKnob("HOLD", s.arp.hold ? 1.0f : 0.0f, 2);
            std::snprintf(k.text, sizeof k.text, "%s", s.arp.hold ? "ON" : "OFF");
            break;
        case kRate:
            k = MakeKnob("RATE", float(s.repeatRate) / float(int(RepeatRate::Count) - 1), int(RepeatRate::Count));
            std::snprintf(k.text, sizeof k.text, "%s", RepeatRateName(s.repeatRate));
            break;
        case kGate:
            k = MakeKnob("GATE", s.repeatGate);
            std::snprintf(k.text, sizeof k.text, "%d%%", int(s.repeatGate * 100.0f + 0.5f));
            break;
        case kStrumTime:
            k = MakeKnob("STRUM", float(s.arp.strumMs) / float(kMaxStrumMs));
            if (s.arp.strumMs == 0)
                std::snprintf(k.text, sizeof k.text, "OFF");
            else
                std::snprintf(k.text, sizeof k.text, "%d ms", s.arp.strumMs);
            break;
        case kStrumOrder:
            k = MakeKnob("STRUM FROM", s.arp.strumDown ? 1.0f : 0.0f, 2);
            std::snprintf(k.text, sizeof k.text, "%s", s.arp.strumDown ? "TOP" : "BOTTOM");
            break;
        default: break;
    }
    return k;
}

void DrawOrders(Framebuffer& fb, const UiState& s, int) {
    const char* names[int(ArpOrder::Count)];
    for (int i = 0; i < int(ArpOrder::Count); ++i) names[i] = ArpOrderName(ArpOrder(i));
    fb.Fill(kOrders, kBlack);
    Segments(fb, kOrders, names, int(ArpOrder::Count), int(s.arp.order), Accent(s));
}

void DrawShape(Framebuffer& fb, const UiState& s, int) {
    // Sixteen notes of the arpeggio, as if three pads were held: played in the order 1, 3, 2.
    static constexpr uint8_t kHeld[3] = {0, 7, 4};
    constexpr int kNotes = 16, kLowest = kShape.y + kShape.h - 12, kSemitones = 12 * (kMaxArpOctaves - 1) + 7;
    fb.Fill(kShape, kBlack);
    fb.RoundFill(kShape, kRadius, kPanel);
    const int step = (kShape.w - 12) / kNotes;
    const int length = std::max(4, int(std::min(1.0f, s.repeatGate) * float(step - 2)));
    for (int i = 0; i < kNotes; ++i) {
        const int note = ArpNote(kHeld, 3, s.arp, uint32_t(i));
        const int y = kLowest - note * (kShape.h - 22) / kSemitones;
        fb.RoundFill({kShape.x + 8 + i * step, y, length, 5}, 2, Running(s) ? Accent(s) : kFaint);
    }
}

void DrawStrum(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kStrum, kBlack);
    Panel(fb, kStrum, "A CHORD ON ONE PAD");
    // Four notes, the lowest at the bottom. The full width is the slowest strum and a bit.
    constexpr int kNotes = 4, kLeftEnd = kStrum.x + 10, kRightEnd = kStrum.x + kStrum.w - 10;
    constexpr int kLatest = (kRightEnd - kLeftEnd) * 3 / 4;
    for (int i = 0; i < kNotes; ++i) {
        const int place = s.arp.strumDown ? kNotes - 1 - i : i;
        const int x = kLeftEnd + place * int(s.arp.strumMs) * kLatest / ((kNotes - 1) * kMaxStrumMs);
        const int y = kStrum.y + kStrum.h - 18 - i * 18;
        fb.RoundFill({x, y, kRightEnd - x, 10}, 2, s.arp.strumMs > 0 ? Accent(s) : kLine);
    }
}

}  // namespace arp
}  // namespace monad
