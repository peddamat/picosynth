// Software renderer for RGB565. No allocation after construction.
#pragma once
#include <cstdint>
#include <vector>

#include "ui/Font.h"
#include "ui/Rect.h"

namespace monad {

using Color = uint32_t;  // 0xRRGGBB

constexpr uint16_t To565(Color c) {
    return uint16_t(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}

struct Point {
    float x, y;
};

class Framebuffer {
public:
    Framebuffer(int width, int height);

    int Width() const { return width_; }
    int Height() const { return height_; }
    uint16_t* Row(int y) { return &pixels_[size_t(y) * size_t(width_)]; }
    const uint16_t* Row(int y) const { return &pixels_[size_t(y) * size_t(width_)]; }

    // Every drawing call is limited to this area.
    void SetClip(const Rect& r) { clip_ = Intersect(r, {0, 0, width_, height_}); }
    void ResetClip() { clip_ = {0, 0, width_, height_}; }

    void Fill(const Rect& r, Color color, int alpha = 255);
    void Outline(const Rect& r, Color color, int alpha = 255);  // 1 px, inside r
    void Text(const Font& font, int x, int baselineY, const char* text, Color color);
    void TextCentered(const Font& font, int centerX, int baselineY, const char* text, Color color);
    void TextRight(const Font& font, int rightX, int baselineY, const char* text, Color color);
    // Angles in radians, clockwise from the right. Round ends.
    void Arc(float cx, float cy, float radius, float start, float end, float width, Color color);
    void Disc(float cx, float cy, float radius, Color color);
    void Polyline(const Point* points, int count, float width, Color color);

private:
    void Blend(uint16_t& pixel, Color color, int alpha);

    int width_, height_;
    Rect clip_;
    std::vector<uint16_t> pixels_;
    std::vector<uint8_t> coverage_;  // scratch for Polyline, so joints are not drawn twice
};

int TextWidth(const Font& font, const char* text);

}  // namespace monad
