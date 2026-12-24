// The areas of one screen that must be sent again.
#pragma once
#include "ui/Framebuffer.h"
#include "ui/Rect.h"

namespace monad {

class DirtyRects {
public:
    static constexpr int kMax = 16;

    void Clear() { count_ = 0; }
    // Joins rectangles that overlap, or that cost about the same when sent as one.
    void Add(Rect r);

    int Count() const { return count_; }
    const Rect& operator[](int i) const { return rects_[i]; }

private:
    Rect rects_[kMax];
    int count_ = 0;
};

// The smallest area inside r where the two buffers differ, aligned to x and width in multiples of
// 4 and y and height in multiples of 2, clipped to the screen. Empty if there is no difference.
Rect ChangedArea(const Framebuffer& now, const Framebuffer& sent, Rect r);

}  // namespace monad
