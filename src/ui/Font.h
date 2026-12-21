#pragma once
#include <cstdint>

namespace monad {

// Fixed-width bitmap font: 96 glyphs from ASCII 32, 8-bit coverage, width*height bytes each.
struct Font {
    int width, height, baseline;
    const uint8_t* bits;
};

#define MONAD_BULLET "\x7f"  // glyph 127

extern const Font kFontHeader;    // bold, 7 px advance
extern const Font kFontBody;      // medium, 6 px
extern const Font kFontBodyBold;  // bold, 6 px
extern const Font kFontSmall;     // bold, 5 px

}  // namespace monad
