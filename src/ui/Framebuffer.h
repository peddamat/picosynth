// Software renderer for RGB565. No allocation after construction.
#pragma once
#include <cstddef>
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
    void RoundFill(const Rect& r, int radius, Color color, int alpha = 255);
    // Paints what is outside the rounded corners of r, after a picture was drawn up to its edges.
    void RoundCorners(const Rect& r, int radius, Color outside);
    void Text(const Font& font, int x, int baselineY, const char* text, Color color);
    void TextCentered(const Font& font, int centerX, int baselineY, const char* text, Color color);
    void TextRight(const Font& font, int rightX, int baselineY, const char* text, Color color);
    // Ends the text with "..." if it is wider than this.
    void TextFit(const Font& font, int x, int baselineY, int width, const char* text, Color color);
    // Angles in radians, clockwise from the right. Round ends.
    void Arc(float cx, float cy, float radius, float start, float end, float width, Color color);
    void Disc(float cx, float cy, float radius, Color color, int alpha = 255);
    void Polyline(const Point* points, int count, float width, Color color);
    // Fills between a curve and a horizontal line. The points go from left to right.
    void Area(const Point* points, int count, float y, Color color, int alpha);

private:
    template <typename Fn>
    void EachCorner(const Rect& r, int radius, Fn&& dot);
    void Blend(uint16_t& pixel, Color color, int alpha);

    int width_, height_;
    Rect clip_;
    std::vector<uint16_t> pixels_;
    std::vector<uint8_t> coverage_;  // scratch for Polyline, so joints are not drawn twice
};

int TextWidth(const Font& font, const char* text);

}  // namespace monad
