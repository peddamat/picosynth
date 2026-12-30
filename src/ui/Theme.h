// The look that all screens share: colours, the grid, and the parts every view is built from.
//
// The grid is the controller's: four columns of 120 px, one above each knob. From top to bottom a screen has
// the names of the buttons above it, a title, a picture, and the knobs. Things are told apart by brightness
// and size, not by lines around them. Colour always means something: a track, or one of the states below.
#pragma once
#include <cstdint>

#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {
namespace theme {

// Greys in steps of 8. RGB565 gives anything else a green or purple cast.
constexpr Color kBlack = 0x000000;
constexpr Color kPanel = 0x181818;   // an area something is drawn in
constexpr Color kRaised = 0x303030;  // on top of that: a key, the part of a bar that is not filled
constexpr Color kLine = 0x484848;
constexpr Color kFaint = 0x909090;  // there, but without a function now
constexpr Color kDim = 0xA8A8A8;    // names and explanations
constexpr Color kText = 0xF8F8F8;

constexpr Color kRecord = 0xFF3838;  // recording, and errors
constexpr Color kPlay = 0x38E070;
constexpr Color kNotice = 0xFFB020;  // look here: busy, waiting for you

constexpr int kColumnW = kScreenW / 4;
constexpr int kInset = 12;
constexpr int kInnerW = kColumnW - 2 * kInset;  // of a column
constexpr int kLeft = kInset, kRight = kScreenW - kInset, kWidth = kRight - kLeft;
constexpr int ColumnX(int column) { return column * kColumnW + kInset; }

// The knobs and the buttons stand 28 mm apart and a column is 24 mm wide. Text at the outer edges of the outer
// columns and in the middle of the inner ones is within 3 mm of its knob.
int AnchorX(int column, int width);

constexpr Rect kKeys{0, 0, kScreenW, 20};
constexpr Rect kTitle{0, 20, kScreenW, 32};
constexpr int kTop = 56, kBottom = 186;  // of the picture
constexpr Rect kPicture{kLeft, kTop, kWidth, kBottom - kTop};
constexpr int kKnobTop = 192;
constexpr Rect KnobRect(int column) { return {column * kColumnW, kKnobTop, kColumnW, kScreenH - kKnobTop}; }

inline Color Accent(const UiState& s) { return kTrackColors[s.track & (kNumTracks - 1)]; }
Color Shade(Color color, int percent);  // mixed with black

// Short, for people. EngineName in Params.h is for files.
const char* EngineTitle(EngineId engine);
const char* EngineLabel(EngineId engine);

const PatternState& PatternOf(const UiState& s);  // never null
bool Playing(const UiState& s);
int StepOf(const UiState& s, int track);  // the step a track plays now, -1 while stopped

// One knob. The drawing and the key that decides about a redraw are both made from this, so they cannot
// disagree.
struct Knob {
    char name[16] = {};  // empty: the knob has no function here
    char text[24] = {};
    float value = 0.0f;    // 0..1
    uint8_t steps = 0;     // of a choice. 0 = continuous, 1 = nothing to choose, 2 = a switch
    bool bipolar = false;  // starts from the middle
    bool locked = false;   // some step of the track moves it
    bool marked = false;   // the 4D encoder turns it too
};
Knob MakeKnob(const char* name, float value, int steps = 0, bool bipolar = false);
void DrawKnob(Framebuffer& fb, const UiState& s, int slot, const Knob& knob);
bool Wanted(const UiState& s, int slot);  // a lesson asks for this knob, and it is lit right now

bool AboutProjects(Overlay page);  // these pages are not about a track, and say themselves how saving went
bool ShowsNotice(const UiState& s);  // in the left title

// What a title says. Everything else in the title bar comes from the state and is the same on every page.
struct Title {
    char text[64] = {};
    char detail[64] = {};
    Color color = kDim;  // of the detail
};
// Left: the track, the title and the modes that are on. Right: the title, the tempo and the beat.
void DrawTitle(Framebuffer& fb, const UiState& s, int screen, const Title& title);
uint64_t TitleState(const UiState& s, int screen);  // for the key: all of it that is not in the Title
// The names of the eight buttons above the screens.
void DrawKeys(Framebuffer& fb, const UiState& s, int screen);
uint64_t KeysState(const UiState& s, int screen);

// Under the picture: what the keys above the right screen do with SHIFT.
void ShiftKeys(Framebuffer& fb, int baseline, Overlay page);

void Caption(Framebuffer& fb, int x, int baseline, const char* text, Color color = kDim);
// A choice of a few. available: bit per choice.
void Segments(Framebuffer& fb, const Rect& r, const char* const* names, int count, int active, Color accent,
              unsigned available = ~0u);
// A key and what it does. Returns where it ends.
int Hint(Framebuffer& fb, int x, int baseline, const char* key, const char* action);
// A line of a list, 18 px high. The end of a file name is less bright than the name.
constexpr int kRowH = 18;
void ListRow(Framebuffer& fb, const Rect& r, bool selected, const char* left, const char* right, Color accent,
             bool file = false);
// A panel with a small heading. Pictures in it start kHeadH below its top.
constexpr int kHeadH = 22;
constexpr int kRadius = 4;
void Panel(Framebuffer& fb, const Rect& r, const char* heading);
// A level in a panel, filled from below.
void Level(Framebuffer& fb, const Rect& r, const char* heading, float value, Color color);
void FormatBytes(uint32_t bytes, char* text, size_t size);

}  // namespace theme
}  // namespace monad
