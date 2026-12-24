#include "ui/Framebuffer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace monad {

namespace {
constexpr float kTwoPi = 6.28318531f;
int Coverage(float c) { return c <= 0.0f ? 0 : c >= 1.0f ? 255 : int(c * 255.0f + 0.5f); }
}  // namespace

Framebuffer::Framebuffer(int width, int height)
    : width_(width),
      height_(height),
      clip_{0, 0, width, height},
      pixels_(size_t(width) * size_t(height), 0),
      coverage_(size_t(width) * size_t(height), 0) {}

void Framebuffer::Blend(uint16_t& pixel, Color color, int alpha) {
    if (alpha >= 255) {
        pixel = To565(color);
        return;
    }
    if (alpha <= 0) return;
    const int r = (pixel >> 8 & 0xF8) | (pixel >> 13), g = (pixel >> 3 & 0xFC) | (pixel >> 9 & 3),
              b = (pixel << 3 & 0xF8) | (pixel >> 2 & 7);
    const int cr = color >> 16 & 255, cg = color >> 8 & 255, cb = color & 255;
    const int nr = r + (cr - r) * alpha / 255, ng = g + (cg - g) * alpha / 255,
              nb = b + (cb - b) * alpha / 255;
    pixel = uint16_t((nr >> 3) << 11 | (ng >> 2) << 5 | (nb >> 3));
}

void Framebuffer::Fill(const Rect& r, Color color, int alpha) {
    const Rect c = Intersect(r, clip_);
    if (c.Empty()) return;
    const uint16_t solid = To565(color);
    for (int y = c.y; y < c.y + c.h; ++y) {
        uint16_t* row = Row(y);
        if (alpha >= 255)
            std::fill(row + c.x, row + c.x + c.w, solid);
        else
            for (int x = c.x; x < c.x + c.w; ++x) Blend(row[x], color, alpha);
    }
}

void Framebuffer::Outline(const Rect& r, Color color, int alpha) {
    Fill({r.x, r.y, r.w, 1}, color, alpha);
    Fill({r.x, r.y + r.h - 1, r.w, 1}, color, alpha);
    Fill({r.x, r.y + 1, 1, r.h - 2}, color, alpha);
    Fill({r.x + r.w - 1, r.y + 1, 1, r.h - 2}, color, alpha);
}

// Calls dot(pixel, coverage) for the pixels in the four corners.
template <typename Fn>
void Framebuffer::EachCorner(const Rect& r, int radius, Fn&& dot) {
    const auto at = [&](int x, int y, int cover) {
        if (clip_.Contains(x, y)) dot(Row(y)[x], cover);
    };
    for (int y = 0; y < radius; ++y)
        for (int x = 0; x < radius; ++x) {
            const float d = std::hypot(float(radius - x) - 0.5f, float(radius - y) - 0.5f);
            const int cover = Coverage(float(radius) - d + 0.5f);
            const int right = r.x + r.w - 1 - x, bottom = r.y + r.h - 1 - y;
            at(r.x + x, r.y + y, cover);
            at(right, r.y + y, cover);
            at(r.x + x, bottom, cover);
            at(right, bottom, cover);
        }
}

void Framebuffer::RoundFill(const Rect& r, int radius, Color color, int alpha) {
    if (r.Empty()) return;
    radius = std::min(radius, std::min(r.w, r.h) / 2);
    Fill({r.x, r.y + radius, r.w, r.h - 2 * radius}, color, alpha);
    Fill({r.x + radius, r.y, r.w - 2 * radius, radius}, color, alpha);
    Fill({r.x + radius, r.y + r.h - radius, r.w - 2 * radius, radius}, color, alpha);
    EachCorner(r, radius, [&](uint16_t& pixel, int cover) { Blend(pixel, color, cover * alpha / 255); });
}

void Framebuffer::RoundCorners(const Rect& r, int radius, Color outside) {
    EachCorner(r, radius, [&](uint16_t& pixel, int cover) { Blend(pixel, outside, 255 - cover); });
}

static const Glyph& GlyphOf(const Font& font, char c) {
    int i = int(uint8_t(c)) - int(font.first);
    if (i < 0 || i >= int(font.count)) i = font.first == ' ' ? '?' - ' ' : 0;
    return font.glyphs[i];
}

int TextWidth(const Font& font, const char* text) {
    int width = 0;
    for (; *text; ++text) width += GlyphOf(font, *text).advance;
    return width;
}

void Framebuffer::Text(const Font& font, int x, int baselineY, const char* text, Color color) {
    for (; *text; ++text) {
        const Glyph& g = GlyphOf(font, *text);
        const int left = x + g.x, top = baselineY - g.y;
        const Rect c = Intersect({left, top, g.w, g.h}, clip_);
        for (int py = c.y; py < c.y + c.h; ++py) {
            uint16_t* row = Row(py);
            const uint8_t* src = font.bits + g.offset + (py - top) * int(g.w);
            for (int px = c.x; px < c.x + c.w; ++px) Blend(row[px], color, src[px - left]);
        }
        x += g.advance;
    }
}

void Framebuffer::TextFit(const Font& font, int x, int baselineY, int width, const char* text, Color color) {
    if (TextWidth(font, text) <= width) return Text(font, x, baselineY, text, color);
    char part[64];
    const int dots = TextWidth(font, "...");
    int used = 0, n = 0;
    for (; text[n] && n < int(sizeof part) - 4; ++n) {
        const int advance = GlyphOf(font, text[n]).advance;
        if (used + advance + dots > width) break;
        used += advance;
        part[n] = text[n];
    }
    std::strcpy(part + n, "...");
    Text(font, x, baselineY, part, color);
}

void Framebuffer::TextCentered(const Font& f, int cx, int y, const char* t, Color c) {
    Text(f, cx - TextWidth(f, t) / 2, y, t, c);
}

void Framebuffer::TextRight(const Font& f, int right, int y, const char* t, Color c) {
    Text(f, right - TextWidth(f, t), y, t, c);
}

void Framebuffer::Arc(float cx, float cy, float radius, float start, float end, float width,
                      Color color) {
    const float half = width * 0.5f, outer = radius + half + 1.0f;
    const float inner = std::max(0.0f, radius - half - 1.0f);
    const Point a{cx + radius * std::cos(start), cy + radius * std::sin(start)};
    const Point b{cx + radius * std::cos(end), cy + radius * std::sin(end)};
    const Rect box = Intersect({int(cx - outer), int(cy - outer), int(2 * outer) + 2, int(2 * outer) + 2}, clip_);
    for (int y = box.y; y < box.y + box.h; ++y) {
        uint16_t* row = Row(y);
        for (int x = box.x; x < box.x + box.w; ++x) {
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
            const float d2 = dx * dx + dy * dy;
            if (d2 > outer * outer || d2 < inner * inner) continue;
            float angle = std::atan2(dy, dx) - start;
            angle -= kTwoPi * std::floor(angle / kTwoPi);
            float distance;
            if (angle <= end - start) {
                distance = std::fabs(std::sqrt(d2) - radius);
            } else {
                const float px = float(x) + 0.5f, py = float(y) + 0.5f;
                distance = std::min(std::hypot(px - a.x, py - a.y), std::hypot(px - b.x, py - b.y));
            }
            Blend(row[x], color, Coverage(half - distance + 0.5f));
        }
    }
}

void Framebuffer::Disc(float cx, float cy, float radius, Color color, int alpha) {
    const Rect box = Intersect({int(cx - radius - 1), int(cy - radius - 1), int(2 * radius) + 4, int(2 * radius) + 4}, clip_);
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) {
            const float d = std::hypot(float(x) + 0.5f - cx, float(y) + 0.5f - cy);
            Blend(Row(y)[x], color, Coverage(radius - d + 0.5f) * alpha / 255);
        }
}

void Framebuffer::Polyline(const Point* p, int count, float width, Color color) {
    const float half = width * 0.5f, reach = half + 1.0f;
    Rect touched;
    for (int i = 0; i + 1 < count; ++i) {
        const Point a = p[i], b = p[i + 1];
        const int x0 = int(std::floor(std::min(a.x, b.x) - reach)), x1 = int(std::ceil(std::max(a.x, b.x) + reach));
        const int y0 = int(std::floor(std::min(a.y, b.y) - reach)), y1 = int(std::ceil(std::max(a.y, b.y) + reach));
        const Rect box = Intersect({x0, y0, x1 - x0, y1 - y0}, clip_);
        if (box.Empty()) continue;
        touched = Union(touched, box);
        const float dx = b.x - a.x, dy = b.y - a.y, length2 = std::max(dx * dx + dy * dy, 1e-6f);
        for (int y = box.y; y < box.y + box.h; ++y) {
            uint8_t* cover = &coverage_[size_t(y) * size_t(width_)];
            for (int x = box.x; x < box.x + box.w; ++x) {
                const float px = float(x) + 0.5f - a.x, py = float(y) + 0.5f - a.y;
                const float t = std::min(1.0f, std::max(0.0f, (px * dx + py * dy) / length2));
                const float ex = px - t * dx, ey = py - t * dy, d2 = ex * ex + ey * ey;
                if (d2 >= (half + 0.5f) * (half + 0.5f)) continue;
                const int c = Coverage(half - std::sqrt(d2) + 0.5f);
                if (c > cover[x]) cover[x] = uint8_t(c);
            }
        }
    }
    for (int y = touched.y; y < touched.y + touched.h; ++y) {
        uint8_t* cover = &coverage_[size_t(y) * size_t(width_)];
        uint16_t* row = Row(y);
        for (int x = touched.x; x < touched.x + touched.w; ++x) {
            if (!cover[x]) continue;
            Blend(row[x], color, cover[x]);
            cover[x] = 0;
        }
    }
}

void Framebuffer::Area(const Point* p, int count, float y, Color color, int alpha) {
    if (count < 2) return;
    const int first = std::max(clip_.x, int(std::floor(p[0].x)));
    const int last = std::min(clip_.x + clip_.w - 1, int(std::ceil(p[count - 1].x)) - 1);
    int i = 0;
    for (int x = first; x <= last; ++x) {
        const float at = float(x) + 0.5f;
        while (i + 2 < count && p[i + 1].x < at) ++i;
        const float dx = p[i + 1].x - p[i].x;
        const float t = dx > 1e-6f ? std::min(1.0f, std::max(0.0f, (at - p[i].x) / dx)) : 1.0f;
        const float curve = p[i].y + t * (p[i + 1].y - p[i].y);
        const int top = int(std::min(curve, y) + 0.5f), bottom = int(std::max(curve, y) + 0.5f);
        Fill({x, top, 1, bottom - top}, color, alpha);
    }
}

}  // namespace monad
