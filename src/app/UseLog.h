// What was done on the controller and what the screens showed, as text, so that a remark about a page can be matched
// with what was on it. And marks: SHIFT + SETTINGS keeps a picture of both screens with the last lines. See docs/USE_LOG.md.
//
// The input thread only passes on its events. The lines are made on the UI thread, which knows the page, and written by
// the loader thread. The audio thread knows nothing of this.
#pragma once
#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <string>

#include "core/Events.h"
#include "core/SpscRing.h"
#include "ui/UiState.h"

namespace monad {

class UseLog {
public:
    using Clock = std::chrono::steady_clock;  // on Linux it counts from the start of the board, as /proc/uptime does
    static constexpr size_t kTail = 60;       // lines that a mark takes along

    void Enable(const std::string& firstLine);  // before the threads start
    bool On() const { return on_; }

    // Input thread.
    void Input(const InputEvent& event) {
        if (on_) events_.Push({event, Clock::now()});  // with a full ring, the log misses something
    }
    void WantMark(int number) { wanted_.store(number, std::memory_order_release); }
    // Lines to append to the file, or a mark to keep. Null if there is nothing new.
    std::unique_ptr<std::string> TakeLines() { return Take(lines_); }
    std::unique_ptr<std::string> TakeMark() { return Take(mark_); }
    static int NumberOf(const std::string& mark);

    // UI thread, once for each frame. playing: whether the pattern runs.
    void Frame(const UiState& s);

private:
    struct Event {
        InputEvent event;
        Clock::time_point time;
    };
    static std::unique_ptr<std::string> Take(std::atomic<std::string*>& box) {
        return std::unique_ptr<std::string>(box.exchange(nullptr, std::memory_order_acquire));
    }
    void Line(Clock::time_point time, const std::string& text);
    void EndTurn();  // the line of a knob that was turned, with where it ended
    void EndPads();
    void See(const UiState& s, const Event& e);

    bool on_ = false;
    SpscRing<Event, 256> events_;
    std::atomic<int> wanted_{0};
    std::atomic<std::string*> lines_{nullptr}, mark_{nullptr};

    // UI thread.
    int marked_ = 0;
    std::string page_, waiting_;
    std::deque<std::string> tail_;
    int knob_ = -1;  // 0 to 7 is a knob, 8 the 4D encoder
    float turned_ = 0.0f;
    std::string knobText_;
    int pads_ = 0;
    std::string padText_;
    Clock::time_point last_{}, down_[int(Button::Last) + 1] = {};

public:
    ~UseLog() {
        delete lines_.exchange(nullptr);
        delete mark_.exchange(nullptr);
    }
};

// Both screens as they are for this state, without what SHIFT changes: a line "picture 480 272", and then for each
// screen runs of a byte (the length less one) and two bytes (RGB565, the low one first).
std::string PictureOf(UiState s);

const char* NameOf(Button b);
const char* NameOf(Overlay page);

}  // namespace monad
