#include "ui/PanelMap.h"

#include <algorithm>

namespace monad {
namespace panelmap {

namespace {

struct Place {
    Button button;
    int16_t x, y, w, h;
};

// As in tools/make_manual.py, which draws the same front for the manual.
constexpr Place kPlaces[] = {
    {Button::Engine, 96, 16, 76, 46},        {Button::Browser, 14, 124, 76, 46},    {Button::Sampling, 96, 124, 76, 46},
    {Button::PagePrev, 14, 178, 76, 46},     {Button::PageNext, 96, 178, 76, 46},   {Button::File, 14, 232, 76, 46},
    {Button::Settings, 96, 232, 76, 46},     {Button::Auto, 14, 286, 76, 46},       {Button::Macro, 96, 286, 76, 46},
    {Button::ViewSound, 188, 16, 104, 18},   {Button::ViewSeq, 308, 16, 104, 18},   {Button::ViewSampler, 428, 16, 104, 18},
    {Button::ViewMix, 548, 16, 104, 18},     {Button::Volume, 178, 420, 78, 36},    {Button::Swing, 178, 462, 78, 36},
    {Button::Tempo, 178, 504, 78, 36},       {Button::NoteRepeat, 264, 420, 88, 78}, {Button::Lock, 264, 504, 88, 36},
    {Button::StripPitch, 14, 556, 80, 26},   {Button::StripMod, 100, 556, 80, 26},  {Button::StripPerform, 186, 556, 80, 26},
    {Button::StripNotes, 272, 556, 80, 26},  {Button::Restart, 14, 742, 80, 42},    {Button::Erase, 100, 742, 80, 42},
    {Button::Tap, 186, 742, 80, 42},         {Button::Follow, 272, 742, 80, 42},    {Button::Play, 14, 790, 80, 42},
    {Button::Rec, 100, 790, 80, 42},         {Button::Stop, 186, 790, 80, 42},      {Button::Shift, 272, 790, 80, 42},
    {Button::FixedVel, 372, 420, 96, 40},    {Button::Scene, 372, 466, 96, 40},     {Button::Pattern, 372, 512, 96, 40},
    {Button::Events, 372, 558, 96, 40},      {Button::Variation, 372, 604, 96, 40}, {Button::Duplicate, 372, 650, 96, 40},
    {Button::Select, 372, 696, 96, 40},      {Button::Solo, 372, 742, 96, 40},      {Button::Mute, 372, 788, 96, 40},
    {Button::PadMode, 492, 420, 157, 28},    {Button::Keyboard, 659, 420, 157, 28}, {Button::Chords, 826, 420, 157, 28},
    {Button::StepMode, 993, 420, 157, 28},
};
// CHANNEL, ARRANGER and MIXER do what the keys SOUND, SEQ and MIX / FX do. The lessons name the keys, so only those are marked.
constexpr Rect kTwins[] = {{14, 16, 76, 46}, {14, 70, 76, 46}, {96, 70, 76, 46}};
constexpr Rect kNav{38, 428, 104, 104}, kStrip{14, 600, 338, 20};
constexpr Rect kScreens[2] = {{180, 44, 480, 272}, {668, 44, 480, 272}};

constexpr Rect GroupRect(int i) { return {14 + i % 4 * 86, 636 + i / 4 * 50, 80, 44}; }
constexpr Rect ActionRect(int i) { return {676 + i * 120, 16, 104, 18}; }
constexpr Rect PadRect(int i) { return {492 + i % 4 * 167, 458 + (3 - i / 4) * 94, 157, 86}; }
constexpr Rect KnobRect(int i) { return {216 + i * 120 + (i > 3 ? 8 : 0), 332, 48, 48}; }

struct Scale {
    int x, y, width;
    int Of(int v) const { return (v * width + kW / 2) / kW; }
    Rect operator()(const Rect& r, int grow = 0) const {
        const int x0 = Of(r.x), y0 = Of(r.y);
        return {x + x0 - grow, y + y0 - grow, std::max(2, Of(r.x + r.w) - x0) + 2 * grow, std::max(2, Of(r.y + r.h) - y0) + 2 * grow};
    }
};

void Dot(Framebuffer& fb, const Rect& r, Color color) {
    fb.Disc(float(r.x) + float(r.w) * 0.5f, float(r.y) + float(r.h) * 0.5f, float(std::min(r.w, r.h)) * 0.5f, color);
}

bool IsRound(const LearnTarget& t) {
    using Kind = LearnTarget::Kind;
    return t.kind == Kind::Turn || t.kind == Kind::TurnNav || t.kind == Kind::PushNav;
}

}  // namespace

int PlacesOf(Button button, Rect (&out)[16]) {
    int count = 0;
    if (button >= Button::Track1 && int(button) < int(Button::Track1) + 8) out[count++] = GroupRect(int(button) - int(Button::Track1));
    if (button >= Button::Action1 && button <= Button::Action4) out[count++] = ActionRect(int(button) - int(Button::Action1));
    for (const Place& p : kPlaces)
        if (p.button == button) out[count++] = {p.x, p.y, p.w, p.h};
    return count;
}

int PlacesOf(const LearnTarget& t, Rect (&out)[16]) {
    using Kind = LearnTarget::Kind;
    int count = 0;
    switch (t.kind) {
        case Kind::None: break;
        case Kind::Press:
        case Kind::Hold:
        case Kind::LetGo: return PlacesOf(t.button, out);
        case Kind::Hit:
        case Kind::HoldPad:
        case Kind::LetGoPad:
            for (int i = 0; i < 16; ++i)
                if ((t.pads >> i & 1) != 0) out[count++] = PadRect(i);
            break;
        case Kind::Turn: out[count++] = KnobRect(t.knob & 7); break;
        case Kind::TurnNav:
        case Kind::PushNav: out[count++] = kNav; break;
    }
    return count;
}

void Draw(Framebuffer& fb, int x, int y, int width, Color ground, Color quiet, Color screens) {
    const Scale at{x, y, width};
    fb.RoundFill({x, y, width, HeightOf(width)}, 3, ground);
    for (const Rect& r : kScreens) fb.Fill(at(r), screens);
    for (const Place& p : kPlaces) fb.Fill(at({p.x, p.y, p.w, p.h}), quiet);
    for (const Rect& r : kTwins) fb.Fill(at(r), quiet);
    for (int i = 0; i < 8; ++i) fb.Fill(at(GroupRect(i)), quiet);
    for (int i = 0; i < 4; ++i) fb.Fill(at(ActionRect(i)), quiet);
    for (int i = 0; i < 16; ++i) fb.Fill(at(PadRect(i)), quiet);
    for (int i = 0; i < 8; ++i) Dot(fb, at(KnobRect(i)), quiet);
    Dot(fb, at(kNav), quiet);
    fb.Fill(at(kStrip), quiet);
}

void Mark(Framebuffer& fb, int x, int y, int width, const LearnTarget& target, Color color, int grow) {
    const Scale at{x, y, width};
    Rect places[16];
    const int count = PlacesOf(target, places);
    // Pads are large enough, and with a margin they would touch.
    const bool pads = target.pads != 0;
    for (int i = 0; i < count; ++i) {
        if (IsRound(target)) Dot(fb, at(places[i], grow), color);
        else fb.Fill(at(places[i], pads ? 0 : grow), color);
    }
}

void Mark(Framebuffer& fb, int x, int y, int width, Button button, Color color, int grow) {
    LearnTarget target;
    target.kind = LearnTarget::Kind::Press;
    target.button = button;
    Mark(fb, x, y, width, target, color, grow);
}

}  // namespace panelmap
}  // namespace monad
