#pragma once
#include <cstdint>

namespace monad {

struct Glyph {
    uint16_t offset;  // into Font::bits, w * h bytes of coverage
    int8_t x, y;      // from the pen to the left edge, and from the baseline up to the top edge
    uint8_t w, h, advance;
};

// A proportional bitmap font. All digits are equally wide.
struct Font {
    uint8_t first, count;  // the characters it has
    uint8_t cap;           // height of capitals and digits
    const Glyph* glyphs;
    const uint8_t* bits;
};

#define MONAD_BULLET "\x7f"  // glyph 127

extern const Font kFontSmall;     // 7 px capitals: numbers and notes inside a picture
extern const Font kFontLabel;     // 8 px, spaced: names of knobs and sections, always in capitals
extern const Font kFontBody;      // 9 px: lists and sentences
extern const Font kFontBodyBold;
extern const Font kFontTitle;     // 12 px: the title of a screen
extern const Font kFontValue;     // 14 px: the value of a knob
extern const Font kFontDisplay;   // 22 px: the one thing a screen is about
extern const Font kFontHuge;      // 42 px, only + , - . / and digits: the tempo

}  // namespace monad
