#include "ui/DirtyRects.h"

#include <algorithm>
#include <cstring>

namespace monad {

void DirtyRects::Add(Rect r) {
    if (r.Empty()) return;
    for (int i = 0; i < count_;) {
        const Rect joined = Union(rects_[i], r);
        const bool overlap = !Intersect(rects_[i], r).Empty();
        // 64 pixels is roughly the fixed cost of one more transfer.
        if (overlap || joined.Area() <= rects_[i].Area() + r.Area() + 64) {
            r = joined;
            rects_[i] = rects_[--count_];
            i = 0;  // the bigger rectangle may now reach others
        } else {
            ++i;
        }
    }
    if (count_ == kMax) {
        for (int i = 0; i < count_; ++i) r = Union(r, rects_[i]);
        count_ = 0;
    }
    rects_[count_++] = r;
}

Rect ChangedArea(const Framebuffer& now, const Framebuffer& sent, Rect r) {
    r = Intersect(r, {0, 0, now.Width(), now.Height()});
    if (r.Empty()) return {};
    int left = r.x + r.w, right = r.x - 1, top = -1, bottom = -1;
    for (int y = r.y; y < r.y + r.h; ++y) {
        const uint16_t *a = now.Row(y), *b = sent.Row(y);
        if (std::memcmp(a + r.x, b + r.x, size_t(r.w) * 2) == 0) continue;
        if (top < 0) top = y;
        bottom = y;
        int x = r.x;
        while (a[x] == b[x]) ++x;
        left = std::min(left, x);
        x = r.x + r.w - 1;
        while (a[x] == b[x]) --x;
        right = std::max(right, x);
    }
    if (top < 0) return {};
    left &= ~3;
    right = std::min(right | 3, now.Width() - 1);
    top &= ~1;
    bottom = std::min(bottom | 1, now.Height() - 1);
    return {left, top, right - left + 1, bottom - top + 1};
}

}  // namespace monad
