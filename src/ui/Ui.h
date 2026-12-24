// Draws both 480x272 screens and works out which parts have to be sent.
//
// A screen is a list of widgets. Each has a fixed area, and a key made from the state it shows.
// When the key changes the widget is redrawn, and the pixels that really differ are sent.
#pragma once
#include <cstdint>

#include "ui/DirtyRects.h"
#include "ui/Framebuffer.h"
#include "ui/UiState.h"

namespace monad {

class Mk3Backend;

struct FrameStats {
    int rects = 0;
    int bytes = 0;
};

class Ui {
public:
    Ui();

    // Forgets what was sent, for example after the controller was unplugged.
    void Invalidate();
    // Returns false if a transfer failed. The next call then sends everything again.
    bool Render(const UiState& state, Mk3Backend& panel, FrameStats* stats = nullptr);

    const Framebuffer& Screen(int i) const { return now_[i]; }

private:
    struct Widget {
        Rect area;
        void (*draw)(Framebuffer&, const UiState&, int index);
        uint64_t (*key)(const UiState&, int index);
        int index;
    };
    static constexpr int kMaxWidgets = 18;
    struct Page {
        Widget widgets[kMaxWidgets];
        int count;
    };
    static const Page& PageFor(const UiState& state, int screen);

    Framebuffer now_[2], sent_[2];
    uint64_t keys_[2][kMaxWidgets] = {};
    int shownView_ = -1, shownFxPage_ = 0;
    Overlay shownOverlay_ = Overlay::None;
    bool shownPerform_ = false;
    bool sentValid_ = false;
};

}  // namespace monad
