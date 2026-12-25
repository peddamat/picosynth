// A Maschine MK3 in a window: two 480x272 screens, 8 touch encoders, buttons and a piano keyboard.
// The screens show only what Blit() delivered, so a missed update is visible.
#pragma once
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "hal/Mk3Backend.h"
#include "ui/Framebuffer.h"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
union SDL_Event;

namespace monad {

class SdlMk3 final : public Mk3Backend {
public:
    struct Options {
        float scale = 0.0f;     // 0 = fit the display
        bool mk3Speed = false;  // make Blit take as long as on the real controller
    };

    explicit SdlMk3(const Options& options);
    ~SdlMk3() override;

    bool Open(std::string& error);  // main thread
    // Main thread. Handles window events and redraws. Returns false when the window is closed.
    bool Pump();
    void SetStatus(const std::string& text) { status_ = text; }

    bool ReadInput(InputEvent& event, int timeoutMs) override;
    bool Blit(int screen, const Rect& area, const uint16_t* pixels, int stride) override;
    void ShowPanel(const PanelState& state) override;

private:
    struct Sent {
        int screen;
        Rect area;
        double time;
    };

    void Push(InputEvent::Type type, int index, float value);
    void HandleEvent(const SDL_Event& event);
    bool HandleShiftPadKey(int key, bool shift);
    void HandleKey(int scancode, bool down);
    void PressActionKey(int key);  // 0 to 3, above the right screen
    void Touch(int encoder, bool held = false);  // held: with the mouse button
    bool PressPerformPage(int x, int y);
    void DragAmount(int x);
    void ReleasePerformPage();
    void ReleaseAllNotes();
    int EncoderAt(int x, int y) const;
    int ButtonAt(int x, int y) const;
    void Draw();

    Options options_;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    Framebuffer canvas_;

    // Main thread only.
    int touched_ = -1, dragging_ = -1, dragY_ = 0;
    bool touchHeld_ = false;  // with the mouse button
    int octave_ = 3;
    int throwPad_ = -1;         // the one the mouse holds on the PERFORM page
    bool draggingAmount_ = false;
    bool muteKey_ = false;  // M is down, so 1 to 8 are pads
    int keyNote_[512];
    bool showDirty_ = false, quit_ = false;
    double lastDraw_ = 0.0;
    std::string status_;

    // Shared with the UI thread.
    std::mutex screenMutex_;
    Framebuffer screens_[2];
    PanelState panel_;
    std::vector<Sent> sent_;  // the last second

    // Shared with the input thread.
    std::mutex inputMutex_;
    std::condition_variable inputReady_;
    std::deque<InputEvent> input_;
};

}  // namespace monad
