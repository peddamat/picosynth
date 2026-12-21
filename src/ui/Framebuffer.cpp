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

int TextWidth(const Font& font, const char* text) { return int(std::strlen(text)) * font.width; }

void Framebuffer::Text(const Font& font, int x, int baselineY, const char* text, Color color) {
    const int top = baselineY - font.baseline;
    for (; *text; ++text, x += font.width) {
        int glyph = uint8_t(*text) - 32;
        if (glyph < 0 || glyph > 95) glyph = '?' - 32;
        const uint8_t* bits = font.bits + glyph * font.width * font.height;
        const Rect c = Intersect({x, top, font.width, font.height}, clip_);
        for (int py = c.y; py < c.y + c.h; ++py) {
            uint16_t* row = Row(py);
            const uint8_t* src = bits + (py - top) * font.width;
            for (int px = c.x; px < c.x + c.w; ++px) Blend(row[px], color, src[px - x]);
        }
    }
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

void Framebuffer::Disc(float cx, float cy, float radius, Color color) {
    const Rect box = Intersect({int(cx - radius - 1), int(cy - radius - 1), int(2 * radius) + 4, int(2 * radius) + 4}, clip_);
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) {
            const float d = std::hypot(float(x) + 0.5f - cx, float(y) + 0.5f - cy);
            Blend(Row(y)[x], color, Coverage(radius - d + 0.5f));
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

}  // namespace monad
