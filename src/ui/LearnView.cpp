#include "ui/LearnView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ui/PanelMap.h"

namespace monad {
namespace learn {

using namespace theme;

namespace {

const LessonInfo* InfoOf(const UiState& s) { return s.learn.lessons ? s.learn.lessons + s.learn.lesson % kNumLessons : nullptr; }

void Tick(Framebuffer& fb, float x, float y, float size, float width, Color color) {
    const Point points[3] = {{x, y + size * 0.5f}, {x + size * 0.38f, y + size * 0.86f}, {x + size, y + size * 0.1f}};
    fb.Polyline(points, 3, width, color);
}

// To the right, or with a negative length to the left.
void Arrow(Framebuffer& fb, float x, float y, float length, Color color) {
    const float end = x + length, back = length < 0.0f ? 5.0f : -5.0f;
    const Point line[2] = {{x, y}, {end, y}};
    const Point head[3] = {{end + back, y - 5}, {end, y}, {end + back, y + 5}};
    fb.Polyline(line, 2, 2.0f, color);
    fb.Polyline(head, 3, 2.0f, color);
}

// --- The idea of each lesson, in a picture of 216 x 82 px ---

constexpr int kIdeaW = 216, kIdeaH = 82;
constexpr Color kDrums = kTrackColors[0], kBass = kTrackColors[1], kChords = kTrackColors[2];

// Sixteen steps in a row.
void Steps(Framebuffer& fb, int x, int y, int cell, int height, unsigned mask, Color color, Color rest = kRaised) {
    for (int i = 0; i < 16; ++i)
        fb.Fill({x + i * cell + i / 4 * 2, y, cell - 2, height}, (mask >> i & 1) != 0 ? color : rest);
}

// Drums that go and come back over a song that plays on.
void IdeaPlay(Framebuffer& fb, int x, int y) {
    static constexpr Color kColors[5] = {kTrackColors[0], kTrackColors[1], kTrackColors[2], kTrackColors[3], kTrackColors[4]};
    for (int t = 0; t < 5; ++t) {
        const int top = y + 4 + t * 15;
        if (t == 0) {
            fb.RoundFill({x + 4, top, 82, 11}, 2, kColors[t]);
            fb.Outline({x + 90, top, 56, 11}, kLine);
            fb.TextCentered(kFontSmall, x + 118, top + 10, "MUTE", kText);
            fb.RoundFill({x + 150, top, 62, 11}, 2, kColors[t]);
        } else {
            fb.RoundFill({x + 4, top, 208, 11}, 2, Shade(kColors[t], 60));
        }
    }
}

void IdeaBeat(Framebuffer& fb, int x, int y) {
    static constexpr struct {
        const char* name;
        unsigned mask;
    } kRows[3] = {{"HAT", 0x4044}, {"SNARE", 0x1010}, {"KICK", 0x0501}};
    for (int r = 0; r < 3; ++r) {
        const int top = y + 6 + r * 25;
        fb.Text(kFontSmall, x + 5, top + 15, kRows[r].name, kDim);
        Steps(fb, x + 50, top, 10, 20, kRows[r].mask, kDrums);
    }
}

// The same notes with three sounds.
void IdeaSound(Framebuffer& fb, int x, int y) {
    for (int k = 0; k < 3; ++k) {
        const int left = x + 6 + k * 72;
        const bool chosen = k == 2;
        fb.RoundFill({left, y + 6, 60, 46}, 4, chosen ? Shade(kBass, 35) : kPanel);
        Point wave[53];
        for (int i = 0; i < 53; ++i) {
            const float phase = std::fmod(float(i) / 26.0f, 1.0f);
            const float v = k == 0 ? std::sin(phase * 6.2832f) : k == 1 ? (phase < 0.5f ? 0.9f : -0.9f) : 1.0f - 2.0f * phase;
            wave[i] = {float(left + 4 + i), float(y + 29) - v * 15.0f};
        }
        fb.Polyline(wave, 53, 2.0f, chosen ? kBass : kFaint);
        if (k < 2) Arrow(fb, float(left + 61), float(y + 29), 9.0f, kFaint);
    }
    Steps(fb, x + 20, y + 62, 11, 12, 0x4449, kBass);
}

// The pads as a scale, and the line that climbs over them.
void IdeaKeys(Framebuffer& fb, int x, int y) {
    for (int i = 0; i < 16; ++i) {
        const Rect pad{x + 6 + i % 4 * 23, y + 3 + (3 - i / 4) * 19, 21, 17};
        const bool root = i % 7 == 0;
        fb.RoundFill(pad, 2, root ? kBass : Shade(kBass, 35));
    }
    static constexpr int kNotes[5] = {0, 0, 2, 4, 3}, kAt[5] = {0, 3, 6, 10, 14};
    for (int i = 0; i < 5; ++i) fb.RoundFill({x + 112 + kAt[i] * 6, y + 58 - kNotes[i] * 11, 13, 9}, 2, kBass);
    fb.Fill({x + 110, y + 74, 100, 2}, kLine);
}

// A note that is taken away, one that moves, and the arrow back.
void IdeaFix(Framebuffer& fb, int x, int y) {
    static constexpr int kAt[6] = {0, 2, 4, 6, 8, 10}, kHigh[6] = {0, 0, 1, 3, 2, 1};
    for (int i = 0; i < 6; ++i) {
        const Rect note{x + 8 + kAt[i] * 17, y + 52 - kHigh[i] * 12, 26, 10};
        if (i == 3) {
            fb.Outline(note, kRecord);
            const Point a[2] = {{float(note.x + 7), float(note.y - 2)}, {float(note.x + 19), float(note.y + 12)}};
            const Point b[2] = {{float(note.x + 19), float(note.y - 2)}, {float(note.x + 7), float(note.y + 12)}};
            fb.Polyline(a, 2, 2.0f, kRecord);
            fb.Polyline(b, 2, 2.0f, kRecord);
        } else {
            fb.RoundFill(note, 2, kBass);
        }
    }
    fb.Arc(float(x + 24), float(y + 18), 9.0f, 3.6f, 7.6f, 2.0f, kText);
    const Point head[3] = {{float(x + 10), float(y + 12)}, {float(x + 16), float(y + 15)}, {float(x + 20), float(y + 8)}};
    fb.Polyline(head, 3, 2.0f, kText);
    fb.Text(kFontSmall, x + 40, y + 22, "UNDO", kText);
    fb.Fill({x + 4, y + 70, 208, 2}, kLine);
}

float FilterAt(float at, float cutoff, float peak) {
    const float d = (at - cutoff) * 9.0f;
    return (d < 0.0f ? 1.0f : std::exp(-d * 0.8f)) * 0.55f + peak * std::exp(-d * d * 1.6f);
}

// The filter: open, and closed with a peak.
void IdeaShape(Framebuffer& fb, int x, int y) {
    Point open[52], closed[52];
    for (int i = 0; i < 52; ++i) {
        const float at = float(i) / 51.0f, px = float(x + 6 + i * 4);
        open[i] = {px, float(y + 72) - FilterAt(at, 0.8f, 0.0f) * 66.0f};
        closed[i] = {px, float(y + 72) - FilterAt(at, 0.42f, 0.38f) * 66.0f};
    }
    fb.Area(closed, 52, float(y + 72), kBass, 90);
    fb.Polyline(open, 52, 2.0f, kFaint);
    fb.Polyline(closed, 52, 2.5f, kBass);
    fb.Fill({x + 4, y + 73, 208, 2}, kLine);
    fb.Text(kFontSmall, x + 104, y + 14, "RESO", kText);
    fb.Text(kFontSmall, x + 150, y + 28, "CUTOFF", kText);
    Arrow(fb, float(x + 164), float(y + 46), -44.0f, kText);
}

// A value per step that goes up and down, and one step that is hit four times.
void IdeaMove(Framebuffer& fb, int x, int y) {
    for (int i = 0; i < 16; ++i) {
        const int h = 8 + int(17.0f * (1.0f - std::cos(float(i) * 6.2832f / 16.0f)));
        fb.Fill({x + 8 + i * 12 + i / 4 * 2, y + 46 - h, 10, h}, kBass);
    }
    Steps(fb, x + 8, y + 56, 12, 18, 0x0515, kDrums);
    const int left = x + 8 + 14 * 12 + 6;
    fb.Fill({left, y + 56, 10, 18}, kRaised);
    for (int i = 0; i < 4; ++i) fb.Fill({left + i * 3, y + 56, 2, 18}, kText);
}

void IdeaPatterns(Framebuffer& fb, int x, int y) {
    for (int p = 0; p < 2; ++p) {
        const int left = x + 4 + p * 118;
        fb.RoundFill({left, y + 8, 90, 58}, 4, p == 0 ? kPanel : Shade(kDrums, 30));
        const char number[2] = {char('1' + p), 0};
        fb.Text(kFontValue, left + 8, y + 32, number, p == 0 ? kDim : kText);
        const unsigned mask = p == 0 ? 0x5554u & 0x1155u : 0xB155u;
        for (int i = 0; i < 16; ++i)
            fb.Fill({left + 28 + i % 8 * 7, y + 18 + i / 8 * 20, 5, 14}, (mask >> i & 1) != 0 ? kDrums : kRaised);
    }
    Arrow(fb, float(x + 98), float(y + 37), 18.0f, kText);
}

// The tracks from top to bottom, and the scenes from left to right.
void IdeaSong(Framebuffer& fb, int x, int y) {
    static constexpr struct {
        const char* name;
        int from, width;
        unsigned tracks;
    } kScenes[2] = {{"1  INTRO", 4, 70, 2}, {"2  MAIN", 78, 134, 7}};
    static constexpr Color kColors[3] = {kDrums, kBass, kChords};
    for (const auto& scene : kScenes) {
        fb.Text(kFontSmall, x + scene.from, y + 14, scene.name, kText);
        for (int t = 0; t < 3; ++t) {
            const Rect r{x + scene.from, y + 22 + t * 16, scene.width, 12};
            if ((scene.tracks >> t & 1) != 0) fb.RoundFill(r, 2, kColors[t]);
            else fb.Outline(r, kRaised);
        }
    }
    Arrow(fb, float(x + 4), float(y + 76), 204.0f, kLine);
}

// Three faders, and a level that steps back with every kick.
void IdeaMix(Framebuffer& fb, int x, int y) {
    static constexpr Color kColors[3] = {kDrums, kBass, kChords};
    static constexpr int kAt[3] = {46, 32, 38};
    for (int t = 0; t < 3; ++t) {
        const int left = x + 10 + t * 24;
        fb.Fill({left + 5, y + 8, 4, 64}, kRaised);
        fb.Fill({left + 5, y + 72 - kAt[t], 4, kAt[t]}, kColors[t]);
        fb.RoundFill({left, y + 68 - kAt[t], 14, 8}, 2, kText);
    }
    Point pump[61];
    for (int i = 0; i < 61; ++i) {
        const float phase = std::fmod(float(i) / 20.0f, 1.0f);
        pump[i] = {float(x + 90 + i * 2), float(y + 62) - 44.0f * (1.0f - std::exp(-phase * 3.2f))};
    }
    fb.Area(pump, 61, float(y + 66), kChords, 80);
    fb.Polyline(pump, 61, 2.0f, kChords);
    for (int i = 0; i < 3; ++i) fb.Disc(float(x + 90 + i * 40), float(y + 74), 4.0f, kDrums);
}

using IdeaFn = void (*)(Framebuffer&, int x, int y);
constexpr IdeaFn kIdeas[kNumLessons] = {IdeaPlay,  IdeaBeat, IdeaSound,    IdeaKeys, IdeaFix,
                                        IdeaShape, IdeaMove, IdeaPatterns, IdeaSong, IdeaMix};

}  // namespace

Title TitleOf(const UiState& s, int screen) {
    Title t;
    const LessonInfo* const info = InfoOf(s);
    if (screen == 1) {
        if (!info) return t;
        std::snprintf(t.text, sizeof t.text, "%s", info->title);
        std::snprintf(t.detail, sizeof t.detail, "%d minutes", info->minutes);
        return t;
    }
    int done = 0;
    for (int i = 0; i < kNumLessons; ++i) done += s.learn.finished >> i & 1;
    std::snprintf(t.text, sizeof t.text, "LEARN");
    if (done == kNumLessons) {
        std::snprintf(t.detail, sizeof t.detail, "All ten done. It is yours now");
    } else if (s.learn.after) {
        std::snprintf(t.detail, sizeof t.detail, "Well done. The next one is ready");
    } else if (done == 0) {
        std::snprintf(t.detail, sizeof t.detail, "Ten lessons with your own hands");
    } else {
        std::snprintf(t.detail, sizeof t.detail, "%d of %d done", done, kNumLessons);
    }
    if (s.learn.after) t.color = kPlay;
    return t;
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kList, kBlack);
    if (!s.learn.lessons) return;
    constexpr int kRow = 21;
    for (int i = 0; i < kNumLessons; ++i) {
        const Rect row{kList.x, kList.y + i * kRow, kList.w, kRow - 1};
        const bool selected = i == s.learn.lesson, done = (s.learn.finished >> i & 1) != 0;
        const int base = row.y + 15;
        if (selected) fb.RoundFill(row, 3, kNotice);
        char number[4], minutes[12];
        std::snprintf(number, sizeof number, "%d", i + 1);
        std::snprintf(minutes, sizeof minutes, "%d min", s.learn.lessons[i].minutes);
        fb.TextRight(kFontBodyBold, row.x + 26, base, number, selected ? kBlack : kDim);
        fb.Text(selected ? kFontBodyBold : kFontBody, row.x + 40, base, s.learn.lessons[i].title, selected ? kBlack : done ? kDim : kText);
        fb.TextRight(kFontBody, row.x + row.w - 42, base, minutes, selected ? Shade(kNotice, 30) : kFaint);
        if (done) Tick(fb, float(row.x + row.w - 26), float(row.y + 3), 13.0f, 2.5f, selected ? kBlack : kPlay);
    }
}

void DrawAbout(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kAbout, kBlack);
    const LessonInfo* const info = InfoOf(s);
    if (!info) return;
    for (int i = 0; i < LessonInfo::kLines; ++i) fb.Text(kFontBody, kLeft, 68 + i * 16, info->goal[i], kText);

    fb.RoundFill({kLeft, 112, kIdeaW, kIdeaH}, kRadius, kPanel);
    kIdeas[s.learn.lesson % kNumLessons](fb, kLeft, 112);

    int base = 212;
    for (const LessonInfo::Key& k : info->remember) {
        Hint(fb, kLeft, base, k.key, k.does);
        base += 19;
    }
    // Everything of the instrument, with what this lesson uses.
    constexpr int kMapW = 184, kMapX = kRight - kMapW, kMapY = 112;
    panelmap::Draw(fb, kMapX, kMapY, kMapW, kPanel, kRaised, kBlack);
    for (const LearnTarget& t : info->controls) panelmap::Mark(fb, kMapX, kMapY, kMapW, t, kNotice);
    if (s.learn.songKept) fb.Text(kFontBody, kLeft, 267, "Your own song waits, and comes back after this page.", kDim);
}

int CardScreen(const UiState& s) {
    if (!s.learn.On() || s.overlay == Overlay::NoCard || s.overlay == Overlay::Goodbye) return -1;
    const bool pads = s.perform || s.overlay == Overlay::Pad || s.overlay == Overlay::Copy || s.overlay == Overlay::Erase;
    return pads || s.learn.left ? 0 : 1;
}

void DrawCard(Framebuffer& fb, const UiState& s) {
    const LearnState& l = s.learn;
    const LessonInfo* const info = InfoOf(s);
    fb.Fill(kCard, kBlack);
    if (!info) return;
    const bool done = l.phase == LearnState::Phase::Done;
    const Color ground = done ? kPlay : kNotice, soft = Shade(ground, 35);
    constexpr Rect kInner{4, kCard.y + 3, kScreenW - 8, kCard.h - 6};
    fb.RoundFill(kInner, 5, ground);

    constexpr int kMapW = 96, kMapX = kInner.x + 4, kMapY = kInner.y + (kInner.h - panelmap::HeightOf(kMapW)) / 2;
    if (done) {
        Tick(fb, float(kMapX + 24), float(kMapY + 12), 48.0f, 8.0f, kBlack);
    } else {
        panelmap::Draw(fb, kMapX, kMapY, kMapW, kBlack, kRaised, kPanel);
        // What has to be held stays lit, so that nobody lets go of it.
        if (l.held >= 0 && l.target.button != Button(l.held))
            panelmap::Mark(fb, kMapX, kMapY, kMapW, Button(l.held), kNotice);
        panelmap::Mark(fb, kMapX, kMapY, kMapW, l.target, s.learnBlink ? kText : kLine, s.learnBlink ? 1 : 0);
    }

    constexpr int kX = kMapX + kMapW + 12, kEnd = kInner.x + kInner.w - 8;
    static_assert(kEnd - kX >= kWordsWidth, "the words of the lessons are checked for this room");
    char name[40];
    std::snprintf(name, sizeof name, "%d  %s", l.lesson + 1, info->title);
    fb.Text(kFontLabel, kX, kInner.y + 15, name, soft);
    const char* const right = l.showing ? "WATCH. THIS IS HOW" : l.keys ? "SELECT PUTS THE KEYS AWAY" : "SELECT: HELP";
    fb.TextRight(kFontLabel, kEnd, kInner.y + 15, right, soft);
    const int steps = std::max(1, int(l.steps)), room = kEnd - kX + 3;
    for (int i = 0; i < steps; ++i) {
        const int from = i * room / steps, to = (i + 1) * room / steps - 3;
        const bool past = i < l.step || (done && i == l.step);
        fb.Fill({kX + from, kInner.y + 21, to - from, 3}, past ? kBlack : i == l.step ? soft : Shade(ground, 70));
    }
    if (done) {
        fb.Text(kFontValue, kX, kInner.y + 53, l.say, kBlack);
        return;
    }
    fb.Text(kFontTitle, kX, kInner.y + 42, l.say, kBlack);
    const char* const second = std::strchr(l.why, '\n');
    char line[96];
    std::snprintf(line, sizeof line, "%.*s", second ? int(second - l.why) : int(std::strlen(l.why)), l.why);
    fb.Text(kFontBody, kX, kInner.y + 57, line, kBlack);
    if (second) fb.Text(kFontBody, kX, kInner.y + 71, second + 1, kBlack);
}

uint64_t CardKey(const UiState& s) {
    const LearnState& l = s.learn;
    uint64_t hash = 14695981039346656037ull;
    const auto add = [&hash](uint64_t v) { hash = (hash ^ v) * 1099511628211ull; };
    for (const char* text : {l.say, l.why}) {
        for (const char* c = text; *c; ++c) add(uint8_t(*c));
        add(256);
    }
    add(uint64_t(l.lessons != nullptr));
    add(uint64_t(l.phase));
    add(l.lesson), add(l.step), add(l.steps);
    add(uint64_t(l.target.kind)), add(uint64_t(l.target.button)), add(l.target.pads), add(l.target.knob);
    add(uint64_t(l.held + 1));
    add(uint64_t(l.keys) | uint64_t(l.showing) << 1 | uint64_t(s.learnBlink) << 2);
    return hash;
}

}  // namespace learn
}  // namespace monad
