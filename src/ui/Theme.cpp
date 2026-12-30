#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ui/Actions.h"

namespace monad {
namespace theme {

namespace {

// "2.7kHz" is a number and a unit. "1/16T" and "6-OP A" are names.
int UnitStart(const char* text) {
    static const char* const units[] = {"%", "Hz", "kHz", "ms", "dB", "ct", "st", "x", " step", " steps"};
    const size_t length = std::strlen(text);
    int best = int(length);
    for (const char* unit : units) {
        const size_t n = std::strlen(unit);
        if (n < length && std::strcmp(text + length - n, unit) == 0) best = std::min(best, int(length - n));
    }
    for (int i = 0; i < best; ++i)
        if (!std::strchr("+-.0123456789", text[i])) return int(length);
    return best;
}

void DrawValue(Framebuffer& fb, int column, int baseline, const char* text, Color color, Color unitColor) {
    const int split = UnitStart(text);
    char number[24];
    std::snprintf(number, sizeof number, "%.*s", split, text);
    const int unitW = text[split] ? TextWidth(kFontBody, text + split) + 2 : 0;
    const Font* font = &kFontValue;
    if (TextWidth(*font, number) + unitW > kInnerW + 4) font = &kFontTitle;
    if (TextWidth(*font, number) + unitW > kInnerW + 4) font = &kFontBodyBold;
    const int numberW = TextWidth(*font, number), x = AnchorX(column, numberW + unitW);
    fb.Text(*font, x, baseline, number, color);
    fb.Text(kFontBody, x + numberW + 2, baseline, text + split, unitColor);
}

bool AboutProjects(const UiState& s) { return theme::AboutProjects(s.overlay); }

struct Chip {
    char text[28];
    Color fill, ink;
};
constexpr int kMaxChips = 7;

// The modes that are on, the most important one last.
int Chips(const UiState& s, Chip chips[kMaxChips]) {
    if (ShowsNotice(s)) return 0;  // it is short, and needs their room
    int n = 0;
    const auto add = [&](Color fill, Color ink, const char* format, int value) {
        std::snprintf(chips[n].text, sizeof chips[n].text, format, value);
        chips[n].fill = fill;
        chips[n].ink = ink;
        ++n;
    };
    const bool playing = PatternOf(s).playing;
    if (s.bank.songChain && s.rec && playing)
        add(kNotice, kBlack, "SONG WAITS", 0);
    else if (s.bank.songChain && s.overlay != Overlay::Song && !AboutProjects(s))
        add(kRaised, kPlay, "SONG", 0);
    if (s.padMode == PadMode::Step && s.overlay != Overlay::Pad) add(kRaised, kText, "STEP PADS", 0);
    const bool held = s.overlay == Overlay::Mute || s.overlay == Overlay::Solo;  // the pads are tracks
    if (s.padMode != PadMode::Step && s.overlay != Overlay::Pad && !held && !AboutProjects(s))
        add(kRaised, kText, "OCT %d", s.octave);
    if (s.lockActive) add(kText, kBlack, "LOCK", 0);
    // On the Automation page a held pad only chooses the step.
    if (LocksKnobs(s) && s.overlay != Overlay::Step && (s.eventsMode || s.overlay != Overlay::Automation))
        add(kText, kBlack, "LOCK STEP %d", (s.selectedStep & (kSeqSteps - 1)) + 1);
    if (s.macros.assigning) {
        static const char* const texts[4] = {"TURN A KNOB: M%d", "ADDED TO M%d", "M%d IS FULL", "NOT THIS KNOB"};
        add(kNotice, kBlack, texts[int(s.macros.note) & 3], s.macros.selected + 1);
    } else if (s.stepFull) {
        add(kNotice, kBlack, "STEP FULL", 0);
    }
    if (s.automation) {
        const bool records = s.pattern && s.pattern->playing;
        add(records ? kRecord : Shade(kRecord, 30), records ? kBlack : kRecord, "AUTO", 0);
    }
    if (s.rec && playing && s.audio && s.audio->beatsToGo > 0)
        add(kRecord, kBlack, "REC IN %d", s.audio->beatsToGo);
    else if (s.rec && playing)
        add(kRecord, kBlack, "REC PATTERN %d", (s.bank.activePat[s.track & 7] & 3) + 1);
    else if (s.rec)
        add(kRecord, kBlack, s.padMode == PadMode::Step ? "REC: PRESS PLAY" : "REC: HIT A PAD TO START", 0);
    return n;
}

uint64_t Hash(uint64_t hash, const char* text) {
    for (; *text; ++text) hash = (hash ^ uint8_t(*text)) * 1099511628211ull;
    return hash;
}

}  // namespace

bool AboutProjects(Overlay page) {
    return page == Overlay::File || page == Overlay::Export || page == Overlay::Versions || page == Overlay::Name ||
           page == Overlay::Missing;
}

bool ShowsNotice(const UiState& s) {
    return s.notice == Notice::Marked || ((s.notice != Notice::None || s.asked == Action::AskClear) && !AboutProjects(s.overlay));
}

int AnchorX(int column, int width) {
    const int space = kInnerW - width;
    return ColumnX(column) + (column == 0 ? 0 : column == 3 ? space : space / 2);
}

Color Shade(Color color, int percent) {
    Color c = 0;
    for (int shift = 0; shift < 24; shift += 8) c |= ((color >> shift & 255) * Color(percent) / 100) << shift;
    return c;
}

const char* EngineTitle(EngineId engine) {
    static const char* const names[kNumEngines] = {"ANALOG", "PLAITS", "DRUM", "DX7", "SAMPLER", "SOUNDFONT", "KIT", "POLY"};
    return names[engine < EngineId::Count ? int(engine) : 0];
}

const char* EngineLabel(EngineId engine) { return engine == EngineId::SoundFont ? "SF2" : EngineTitle(engine); }

const PatternState& PatternOf(const UiState& s) {
    if (s.pattern) return *s.pattern;
    static const PatternState fallback = [] {
        PatternState p{};
        InitDefaultPatterns(p);
        return p;
    }();
    return fallback;
}

bool Playing(const UiState& s) { return s.audio && s.audio->seqPlaying; }

int StepOf(const UiState& s, int track) {
    if (!Playing(s)) return -1;
    const int length = std::max(1, std::min(kSeqSteps, int(PatternOf(s).tracks[track].length)));
    return (int(s.audio->seqStep % uint32_t(length)) + s.audio->trackShift[track] + 2 * kSeqSteps * length) % length;
}

Knob MakeKnob(const char* name, float value, int steps, bool bipolar) {
    Knob k;
    std::snprintf(k.name, sizeof k.name, "%s", name);
    k.value = std::max(0.0f, std::min(1.0f, value));
    k.steps = uint8_t(steps);
    k.bipolar = bipolar;
    return k;
}

bool Wanted(const UiState& s, int slot) {
    return LearnLit(s) && s.learn.target.kind == LearnTarget::Kind::Turn && s.learn.target.knob == slot;
}

namespace {
// A lesson asks for the button behind this name.
bool Wanted(const UiState& s, Button button) {
    const LearnTarget& t = s.learn.target;
    return LearnLit(s) && t.button == button && (t.kind == LearnTarget::Kind::Press || t.kind == LearnTarget::Kind::Hold);
}
}  // namespace

void DrawKnob(Framebuffer& fb, const UiState& s, int slot, const Knob& knob) {
    constexpr int kBarY = 252, kBarH = 4;
    const int column = slot % 4, x = ColumnX(column);
    const bool touched = knob.name[0] && s.touchedEncoder == slot;
    const Color accent = Accent(s);
    fb.Fill(KnobRect(column), kBlack);
    if (!knob.name[0]) return;
    if (touched) fb.RoundFill({x - 8, 196, kInnerW + 16, 72}, 4, Shade(accent, 24));

    const int nameW = TextWidth(kFontLabel, knob.name), nameX = AnchorX(column, nameW);
    // The value stays legible while it is turned.
    const bool wanted = Wanted(s, slot);
    if (wanted) fb.RoundFill({x - 8, 196, kInnerW + 16, 22}, 4, kNotice);
    fb.Text(kFontLabel, nameX, 211, knob.name, wanted ? kBlack : touched ? accent : kDim);
    if (knob.locked) fb.Disc(float(column == 3 ? nameX - 8 : nameX + nameW + 6), 206.0f, 3.0f, kText);
    DrawValue(fb, column, 241, knob.text, kText, touched ? kText : kDim);

    const Color rest = touched ? Shade(accent, 45) : kRaised, lit = touched ? kText : accent;
    if (knob.steps == 1) return;
    if (knob.steps == 2) {
        fb.Fill({x, kBarY, kInnerW, kBarH}, knob.value > 0.5f ? lit : rest);
        return;
    }
    if (knob.steps > 2 && knob.steps <= 16) {  // more would be too narrow
        const int count = knob.steps, on = int(knob.value * float(count - 1) + 0.5f);
        for (int i = 0; i < count; ++i) {
            const int left = i * (kInnerW + 2) / count, right = (i + 1) * (kInnerW + 2) / count - 2;
            fb.Fill({x + left, kBarY, right - left, kBarH}, i == on ? lit : rest);
        }
        return;
    }
    fb.Fill({x, kBarY, kInnerW, kBarH}, rest);
    const int at = int(knob.value * float(kInnerW) + 0.5f), from = knob.bipolar ? kInnerW / 2 : 0;
    fb.Fill({x + std::min(at, from), kBarY, std::abs(at - from), kBarH}, lit);
    if (knob.bipolar) fb.Fill({x + from - 1, kBarY - 3, 2, kBarH + 6}, at == from ? lit : kLine);
}

void DrawTitle(Framebuffer& fb, const UiState& s, int screen, const Title& title) {
    constexpr int kBase = 42;
    fb.Fill(kTitle, kBlack);
    int left = kLeft, right = kRight;
    if (screen == 0) {
        const char number[2] = {TrackLetter(s.track), 0};
        // The engine is part of the badge, unless the title is its name already. The projects are not about a track, and
        // need the room for their warnings.
        const bool named = AboutProjects(s) || s.shiftPage || !std::strcmp(title.text, EngineTitle(s.engine));
        const char* const engine = named ? "" : EngineLabel(s.engine);
        const int badge = 20 + (named ? 0 : TextWidth(kFontLabel, engine) + 6);
        const Color ink = s.muted ? kText : kBlack;
        fb.RoundFill({kLeft, kBase - 15, badge, 18}, 3, s.muted ? kLine : Accent(s));
        fb.TextCentered(kFontTitle, kLeft + 10, kBase, number, ink);
        fb.Text(kFontLabel, kLeft + 20, kBase - 1, engine, ink);
        left += badge + 9;
        Chip chips[kMaxChips];
        for (int i = Chips(s, chips) - 1; i >= 0; --i) {
            const int w = TextWidth(kFontLabel, chips[i].text) + 11;
            right -= w;
            fb.RoundFill({right, kBase - 14, w, 16}, 3, chips[i].fill);
            fb.Text(kFontLabel, right + 6, kBase - 2, chips[i].text, chips[i].ink);
            right -= 4;
        }
    } else {
        const bool playing = Playing(s);
        const int beat = playing ? int(s.audio->seqStep / 4 % 4) : -1;
        for (int i = 0; i < 4; ++i)
            fb.Fill({kRight - 34 + i * 9, kBase - 12, 7, 12}, i == beat ? (i == 0 ? kText : kPlay) : kRaised);
        char tempo[12];
        std::snprintf(tempo, sizeof tempo, "%.1f", double(PatternOf(s).bpm));
        right -= 42;
        fb.TextRight(kFontTitle, right, kBase, tempo, playing ? kText : kDim);
        right -= TextWidth(kFontTitle, "200.0") + 12;
    }
    const int space = std::max(0, right - 8 - left), width = TextWidth(kFontTitle, title.text);
    fb.TextFit(kFontTitle, left, kBase, space, title.text, kText);
    if (width + 40 < space) fb.TextFit(kFontBody, left + width + 9, kBase, space - width - 9, title.detail, title.color);
}

uint64_t TitleState(const UiState& s, int screen) {
    uint64_t hash = 14695981039346656037ull;
    if (screen == 0) {
        Chip chips[kMaxChips];
        const int n = Chips(s, chips);
        for (int i = 0; i < n; ++i) hash = Hash(hash, chips[i].text) + chips[i].fill;
        return (hash * 31 + uint64_t(s.track * 2 + int(s.muted))) * 31 + uint64_t(s.engine);
    }
    const uint64_t beat = Playing(s) ? 1 + s.audio->seqStep / 4 % 4 : 0;
    return uint64_t(PatternOf(s).bpm * 10.0f + 0.5f) * 8 + beat;
}

void DrawKeys(Framebuffer& fb, const UiState& s, int screen) {
    fb.Fill(kKeys, kBlack);
    const auto key = [&](int column, const char* name, Color fill, Color ink) {
        // Its top is outside the screen: it hangs from the button.
        if (fill != kBlack) fb.RoundFill({column * kColumnW + 4, -4, kColumnW - 8, 22}, 4, fill);
        fb.Text(kFontLabel, AnchorX(column, TextWidth(kFontLabel, name)), 14, name, ink);
    };
    if (screen == 0) {
        static const char* const names[4] = {"SOUND", "SEQ", "SAMPLER", "MIX / FX"};
        for (int i = 0; i < 4; ++i) {
            const bool active = i == int(s.view);
            if (Wanted(s, Button(int(Button::ViewSound) + i))) {
                key(i, names[i], kNotice, kBlack);
                continue;
            }
            // An overlay covers the view, which is still there behind it.
            const bool covered = s.overlay != Overlay::None || s.shiftPage;
            key(i, names[i], !active ? kBlack : covered ? kRaised : Accent(s), !active ? kDim : covered ? kText : kBlack);
        }
        return;
    }
    // What the page itself offers stands out from what the keys do everywhere.
    const bool own = HasOwnActions(s.overlay) || s.learn.keys;
    for (int i = 0; i < kActionKeys; ++i) {
        const ActionKey k = ActionKeyOf(s, i);
        if (k.action == Action::None) continue;
        if (Wanted(s, Button(int(Button::Action1) + i))) {
            key(i, k.name, kNotice, kBlack);
            continue;
        }
        switch (k.state) {
            case ActionKey::On: {
                const Color fill = k.action == Action::RestoreSnapshot                        ? kNotice
                                   : k.action == Action::Play || k.action == Action::PlaySong ? kPlay
                                   : k.action >= Action::FxClouds && k.action <= Action::FxPump ? Accent(s)
                                                                                              : kText;
                key(i, k.name, fill, kBlack);
                break;
            }
            case ActionKey::Asks: key(i, k.name, kNotice, kBlack); break;
            case ActionKey::Ready: key(i, k.name, own ? kRaised : kBlack, own ? kText : kDim); break;
            default: key(i, k.name, kBlack, kFaint); break;
        }
    }
}

uint64_t KeysState(const UiState& s, int screen) {
    if (screen == 1) {
        uint64_t hash = uint64_t(HasOwnActions(s.overlay) || s.learn.keys) | uint64_t(s.track) << 1;
        for (int i = 0; i < kActionKeys; ++i) {
            const ActionKey k = ActionKeyOf(s, i);
            hash = hash * 2 + uint64_t(Wanted(s, Button(int(Button::Action1) + i)));
            hash = (hash * 31 + uint64_t(k.action)) * 31 + k.state;
            for (const char* c = k.name; *c; ++c) hash = hash * 31 + uint64_t(*c);
        }
        return hash;
    }
    uint64_t wanted = 0;
    for (int i = 0; i < 4; ++i) wanted |= uint64_t(Wanted(s, Button(int(Button::ViewSound) + i))) << i;
    return uint64_t(s.view) | uint64_t(s.overlay != Overlay::None || s.shiftPage) << 4 | uint64_t(s.track) << 8 | wanted << 16;
}

void ShiftKeys(Framebuffer& fb, int baseline, Overlay page) {
    UiState shifted;
    shifted.overlay = page;
    shifted.shiftHeld = true;
    for (int i = 0; i < kActionKeys; ++i) {
        const ActionKey k = ActionKeyOf(shifted, i);
        if (k.action == Action::None) continue;
        const int w = TextWidth(kFontLabel, k.name) + 12, x = AnchorX(i, w);
        fb.RoundFill({x, baseline - 12, w, 16}, 3, kRaised);
        fb.Text(kFontLabel, x + 6, baseline, k.name, kText);
    }
}

void Caption(Framebuffer& fb, int x, int baseline, const char* text, Color color) {
    fb.Text(kFontLabel, x, baseline, text, color);
}

void Segments(Framebuffer& fb, const Rect& r, const char* const* names, int count, int active, Color accent,
              unsigned available) {
    fb.RoundFill(r, 4, kPanel);
    for (int i = 0; i < count; ++i) {
        const int x0 = r.x + i * r.w / count, x1 = r.x + (i + 1) * r.w / count;
        if (i == active) {
            fb.RoundFill({x0, r.y, x1 - x0, r.h}, 4, kRaised);
            fb.Fill({x0 + 4, r.y + r.h - 2, x1 - x0 - 8, 2}, accent);
        }
        fb.TextCentered(kFontLabel, (x0 + x1) / 2, r.y + (r.h + kFontLabel.cap) / 2, names[i],
                        i == active ? kText : available >> i & 1 ? kDim : kFaint);
    }
}

int Hint(Framebuffer& fb, int x, int baseline, const char* key, const char* action) {
    const int w = TextWidth(kFontLabel, key) + 11;
    fb.RoundFill({x, baseline - 12, w, 16}, 3, kRaised);
    fb.Text(kFontLabel, x + 6, baseline, key, kText);
    fb.Text(kFontBody, x + w + 7, baseline, action, kDim);
    return x + w + 7 + TextWidth(kFontBody, action);
}

void ListRow(Framebuffer& fb, const Rect& r, bool selected, const char* left, const char* right, Color accent, bool file) {
    constexpr int kPad = 8;
    const int base = r.y + (r.h + kFontBody.cap) / 2;
    const Font& font = selected ? kFontBodyBold : kFontBody;
    if (selected) fb.RoundFill(r, 3, accent);
    const int rightW = TextWidth(kFontBody, right), space = r.w - 2 * kPad - (rightW ? rightW + 12 : 0);
    fb.TextRight(kFontBody, r.x + r.w - kPad, base, right, selected ? Shade(accent, 25) : kDim);
    const char* const dot = file ? std::strrchr(left, '.') : nullptr;
    if (dot && TextWidth(font, left) <= space) {
        char name[64];
        std::snprintf(name, sizeof name, "%.*s", int(dot - left), left);
        fb.Text(font, r.x + kPad, base, name, selected ? kBlack : kText);
        fb.Text(font, r.x + kPad + TextWidth(font, name), base, dot, selected ? Shade(accent, 25) : kFaint);
        return;
    }
    fb.TextFit(font, r.x + kPad, base, space, left, selected ? kBlack : kText);
}

void Panel(Framebuffer& fb, const Rect& r, const char* heading) {
    fb.Fill(r, kBlack);
    fb.RoundFill(r, kRadius, kPanel);
    fb.Text(kFontSmall, r.x + 8, r.y + 15, heading, kFaint);
}

void Level(Framebuffer& fb, const Rect& r, const char* heading, float value, Color color) {
    Panel(fb, r, heading);
    const int h = int(std::max(0.0f, std::min(1.0f, value)) * float(r.h - kHeadH - 2) + 0.5f);
    const Point line[2] = {{float(r.x), float(r.y + r.h - 1 - h)}, {float(r.x + r.w), float(r.y + r.h - 1 - h)}};
    fb.Area(line, 2, float(r.y + r.h), color, 72);
    fb.Fill({r.x, r.y + r.h - 2 - h, r.w, 2}, color);
    fb.RoundCorners(r, kRadius, kBlack);
}

void FormatBytes(uint32_t bytes, char* text, size_t size) {
    if (bytes >= 100000)
        std::snprintf(text, size, "%.1f MB", double(bytes) / (1024.0 * 1024.0));
    else if (bytes > 0)
        std::snprintf(text, size, "%d KB", int((bytes + 1023) / 1024));
    else if (size > 0)
        text[0] = 0;
}

}  // namespace theme
}  // namespace monad
