#include "hal/desktop/SdlMk3.h"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "engine/Params.h"
#include "engine/Sequencer.h"
#include "hal/Lights.h"
#include "ui/PerformView.h"
#include "ui/SeqView.h"
#include "ui/UiState.h"

namespace monad {

namespace {
// Window layout, in pixels at scale 1.
constexpr int kW = 1040, kH = 536;
constexpr int kScreenX[2] = {28, 532};
constexpr int kScreenY = 64, kKnobY = 384, kKnobRadius = 25, kTrackY = 448, kFooterY = 504;
constexpr int kNumButtons = 16;  // 8 above the screens, 8 tracks

// Measured on a real MK3 by the maschine-fl project.
constexpr double kMk3BytesPerSecond = 7.7e6;

Rect ButtonRect(int i) {
    if (i < 8) return {kScreenX[i / 4] + i % 4 * 120 + 4, 16, 112, 34};
    i -= 8;
    return {kScreenX[i / 4] + i % 4 * 120 + 4, kTrackY, 112, 30};
}
int KnobX(int i) { return kScreenX[i / 4] + i % 4 * 120 + 60; }

double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Two rows like a piano: A W S E D F T G Y H U J K
int SemitoneFor(int scancode) {
    static const int keys[13] = {SDL_SCANCODE_A, SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_E, SDL_SCANCODE_D,
                                 SDL_SCANCODE_F, SDL_SCANCODE_T, SDL_SCANCODE_G, SDL_SCANCODE_Y, SDL_SCANCODE_H,
                                 SDL_SCANCODE_U, SDL_SCANCODE_J, SDL_SCANCODE_K};
    for (int i = 0; i < 13; ++i)
        if (keys[i] == scancode) return i;
    return -1;
}
}  // namespace

SdlMk3::SdlMk3(const Options& options)
    : options_(options),
      canvas_(kW, kH),
      screens_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)} {
    std::fill(std::begin(keyNote_), std::end(keyNote_), -1);
}

SdlMk3::~SdlMk3() {
    if (texture_) SDL_DestroyTexture(texture_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

bool SdlMk3::Open(std::string& error) {
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        error = SDL_GetError();
        return false;
    }
    float scale = options_.scale;
    if (scale <= 0.0f) {
        SDL_Rect bounds{0, 0, 1280, 720};
        SDL_GetDisplayUsableBounds(0, &bounds);
        const float fit = std::min(float(bounds.w) / kW, float(bounds.h - 40) / kH);
        scale = std::min(3.0f, std::max(0.75f, std::floor(fit * 2.0f) / 2.0f));
    }
    window_ = SDL_CreateWindow("MONAD-PICO // Maschine MK3 simulator", SDL_WINDOWPOS_CENTERED,
                               SDL_WINDOWPOS_CENTERED, int(kW * scale), int(kH * scale), SDL_WINDOW_RESIZABLE);
    if (window_) renderer_ = SDL_CreateRenderer(window_, -1, 0);
    if (renderer_) {
        SDL_RenderSetLogicalSize(renderer_, kW, kH);
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, kW, kH);
    }
    if (!texture_) {
        error = SDL_GetError();
        return false;
    }
    return true;
}

// ---- Input -------------------------------------------------------------------------------------

void SdlMk3::Push(InputEvent::Type type, int index, float value) {
    {
        std::lock_guard<std::mutex> lock(inputMutex_);
        input_.push_back({type, uint8_t(index), value});
    }
    inputReady_.notify_one();
}

bool SdlMk3::ReadInput(InputEvent& event, int timeoutMs) {
    std::unique_lock<std::mutex> lock(inputMutex_);
    if (!inputReady_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this] { return !input_.empty(); }))
        return false;
    event = input_.front();
    input_.pop_front();
    return true;
}

int SdlMk3::EncoderAt(int x, int y) const {
    for (int i = 0; i < kNumEncoders; ++i)
        if (std::abs(x - KnobX(i)) <= 40 && std::abs(y - kKnobY) <= kKnobRadius + 14) return i;
    return -1;
}

int SdlMk3::ButtonAt(int x, int y) const {
    for (int i = 0; i < kNumButtons; ++i)
        if (ButtonRect(i).Contains(x, y)) return i;
    return -1;
}

void SdlMk3::Touch(int encoder, bool held) {
    if (encoder == touched_ && held == touchHeld_) return;
    if (touched_ >= 0) Push(InputEvent::Type::EncoderTouch, touched_, 0.0f);
    touched_ = encoder;
    touchHeld_ = held;
    if (encoder >= 0) Push(InputEvent::Type::EncoderTouch, encoder, held ? 1.0f : kHoverTouch);
}

// The pads and the strip are on the right screen while PERFORM is held.
bool SdlMk3::PressPerformPage(int x, int y) {
    {
        std::lock_guard<std::mutex> lock(screenMutex_);
        if (!panel_.perform) return false;
    }
    x -= kScreenX[1];
    y -= kScreenY;
    if (perform::kAmount.Contains(x, y)) {
        draggingAmount_ = true;
        DragAmount(x + kScreenX[1]);
        return true;
    }
    for (int pad = 0; pad < 16; ++pad)
        if (perform::PadRect(pad).Contains(x, y)) {
            throwPad_ = pad;
            Push(InputEvent::Type::PadHit, pad, 1.0f);
            return true;
        }
    return false;
}

void SdlMk3::DragAmount(int x) {
    const float at = float(x - kScreenX[1] - perform::kAmount.x) / float(perform::kAmount.w);
    Push(InputEvent::Type::StripTouch, 0, std::min(1.0f, std::max(0.0f, at)));
}

void SdlMk3::ReleasePerformPage() {
    if (throwPad_ >= 0) Push(InputEvent::Type::PadHit, throwPad_, 0.0f);
    if (draggingAmount_) Push(InputEvent::Type::StripTouch, 0, -1.0f);
    throwPad_ = -1;
    draggingAmount_ = false;
}

void SdlMk3::ReleaseAllNotes() {
    ReleasePerformPage();
    Push(InputEvent::Type::Button, int(Button::StripPerform), 0.0f);
    Push(InputEvent::Type::Button, int(Button::Erase), 0.0f);
    muteKey_ = false;
    Push(InputEvent::Type::Button, int(Button::Scene), 0.0f);
    Push(InputEvent::Type::Button, int(Button::Pattern), 0.0f);
    Push(InputEvent::Type::Button, int(Button::Mute), 0.0f);
    for (int& note : keyNote_) {
        if (note >= 0) Push(InputEvent::Type::NoteOff, note, 0.0f);
        note = -1;
    }
}

void SdlMk3::PressActionKey(int key) {
    const bool shift = (SDL_GetModState() & KMOD_SHIFT) != 0;
    if (shift) Push(InputEvent::Type::Button, int(Button::Shift), 1.0f);
    Push(InputEvent::Type::Button, int(Button::Action1) + key, 1.0f);
    if (shift) Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
}

void SdlMk3::HandleKey(int key, bool down) {
    const int semitone = SemitoneFor(key);
    if (semitone >= 0) {
        if (down) {
            keyNote_[key] = octave_ * 12 + 12 + semitone;
            Push(InputEvent::Type::NoteOn, keyNote_[key], 0.85f);
        } else if (keyNote_[key] >= 0) {
            Push(InputEvent::Type::NoteOff, keyNote_[key], 0.0f);
            keyNote_[key] = -1;
        }
        return;
    }
    if (key == SDL_SCANCODE_Q) {
        const bool shift = down && (SDL_GetModState() & KMOD_SHIFT) != 0;
        if (shift) Push(InputEvent::Type::Button, int(Button::Shift), 1.0f);
        Push(InputEvent::Type::Button, int(Button::StripPerform), down ? 1.0f : 0.0f);
        if (shift) Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
        return;
    }
    if (key == SDL_SCANCODE_C) {
        Push(InputEvent::Type::Button, int(Button::Erase), down ? 1.0f : 0.0f);
        return;
    }
    if (key == SDL_SCANCODE_M) {
        muteKey_ = down;
        Push(InputEvent::Type::Button, int(Button::Mute), down ? 1.0f : 0.0f);
        return;
    }
    if (muteKey_ && key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_8) {  // there are no pads here
        Push(InputEvent::Type::PadHit, key - SDL_SCANCODE_1, down ? 1.0f : 0.0f);
        return;
    }
    if (key == SDL_SCANCODE_RETURN && !down) {
        Push(InputEvent::Type::Button, int(Button::NavPush), 0.0f);
        return;
    }
    if (key == SDL_SCANCODE_O && !down) {  // whichever of the two it was
        Push(InputEvent::Type::Button, int(Button::Scene), 0.0f);
        Push(InputEvent::Type::Button, int(Button::Pattern), 0.0f);
        return;
    }
    if (!down) return;
    const auto press = [this](Button b, int offset = 0) { Push(InputEvent::Type::Button, int(b) + offset, 1.0f); };
    if (key >= SDL_SCANCODE_F1 && key <= SDL_SCANCODE_F4)
        press(Button::ViewSound, key - SDL_SCANCODE_F1);
    else if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_8)
        press(Button::Track1, key - SDL_SCANCODE_1);
    else if (key == SDL_SCANCODE_F9)
        press(Button::Settings);
    else if (key == SDL_SCANCODE_R)
        press(Button::Auto);
    else if (key == SDL_SCANCODE_I)
        press(Button::Events);
    else if (key == SDL_SCANCODE_O)
        press((SDL_GetModState() & KMOD_SHIFT) != 0 ? Button::Pattern : Button::Scene);
    else if (key == SDL_SCANCODE_N)
        press(Button::Engine);
    else if (key == SDL_SCANCODE_SPACE)
        press(Button::Play);
    else if (key == SDL_SCANCODE_TAB)
        showDirty_ = !showDirty_;
    else if (key == SDL_SCANCODE_Z)
        octave_ = std::max(0, octave_ - 1);
    else if (key == SDL_SCANCODE_X)
        octave_ = std::min(7, octave_ + 1);
    else if (key == SDL_SCANCODE_UP)
        Push(InputEvent::Type::NavTurn, 0, -1.0f);
    else if (key == SDL_SCANCODE_DOWN)
        Push(InputEvent::Type::NavTurn, 0, 1.0f);
    else if (key == SDL_SCANCODE_LEFT)
        press(Button::PagePrev);
    else if (key == SDL_SCANCODE_RIGHT) {
        const bool twice = (SDL_GetModState() & KMOD_SHIFT) != 0;  // SHIFT + DUPLICATE
        if (twice) press(Button::Shift);
        press(twice ? Button::Duplicate : Button::PageNext);
        if (twice) Push(InputEvent::Type::Button, int(Button::Duplicate), 0.0f);
        if (twice) Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    } else if (key >= SDL_SCANCODE_F5 && key <= SDL_SCANCODE_F8) {
        PressActionKey(key - SDL_SCANCODE_F5);
    } else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_B || key == SDL_SCANCODE_P ||
             key == SDL_SCANCODE_V || (key >= SDL_SCANCODE_F10 && key <= SDL_SCANCODE_F12)) {
        const bool shift = (SDL_GetModState() & KMOD_SHIFT) != 0;
        if (shift) press(Button::Shift);
        press(key == SDL_SCANCODE_B   ? Button::Browser
              : key == SDL_SCANCODE_P ? Button::File
              : key == SDL_SCANCODE_V ? Button::Macro
              : key == SDL_SCANCODE_F10 ? Button::NoteRepeat
              : key == SDL_SCANCODE_F11 ? Button::Rec
              : key == SDL_SCANCODE_F12 ? Button::Sampling
                                      : Button::NavPush);
        if (shift) Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    }
}

// With Ctrl: SHIFT + pad, because there are no pads here.
bool SdlMk3::HandleShiftPadKey(int key, bool shift) {
    int pad = 0;  // counts from 0
    switch (key) {
        case SDL_SCANCODE_Z: pad = shift ? 1 : 0; break;
        case SDL_SCANCODE_Y: pad = 1; break;
        case SDL_SCANCODE_LEFT: pad = 6; break;
        case SDL_SCANCODE_RIGHT: pad = 7; break;
        case SDL_SCANCODE_DELETE:
        case SDL_SCANCODE_BACKSPACE: pad = shift ? 9 : 8; break;
        case SDL_SCANCODE_C: pad = 10; break;
        case SDL_SCANCODE_V: pad = 11; break;
        case SDL_SCANCODE_DOWN: pad = shift ? 14 : 12; break;
        case SDL_SCANCODE_UP: pad = shift ? 15 : 13; break;
        default: return false;
    }
    Push(InputEvent::Type::Button, int(Button::Shift), 1.0f);
    Push(InputEvent::Type::PadHit, pad, 1.0f);
    Push(InputEvent::Type::PadHit, pad, 0.0f);
    Push(InputEvent::Type::Button, int(Button::Shift), 0.0f);
    return true;
}

void SdlMk3::HandleEvent(const SDL_Event& e) {
    switch (e.type) {
        case SDL_QUIT: quit_ = true; break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (e.type == SDL_KEYDOWN && (e.key.keysym.mod & KMOD_CTRL) && !(e.key.keysym.mod & (KMOD_ALT | KMOD_GUI)) &&
                !e.key.repeat && HandleShiftPadKey(e.key.keysym.scancode, (e.key.keysym.mod & KMOD_SHIFT) != 0))
                break;
            if (!e.key.repeat && e.key.keysym.scancode < 512 && !(e.key.keysym.mod & (KMOD_ALT | KMOD_CTRL | KMOD_GUI)))
                HandleKey(e.key.keysym.scancode, e.type == SDL_KEYDOWN);
            else if (e.type == SDL_KEYUP)
                HandleKey(e.key.keysym.scancode, false);
            break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) ReleaseAllNotes();
            if (e.window.event == SDL_WINDOWEVENT_LEAVE && dragging_ < 0) Touch(-1);
            break;
        case SDL_MOUSEMOTION:
            if (draggingAmount_) {
                DragAmount(e.motion.x);
            } else if (dragging_ >= 0) {
                const int moved = dragY_ - e.motion.y;
                if (moved != 0) {
                    const float fine = SDL_GetModState() & KMOD_SHIFT ? 0.2f : 1.0f;
                    Push(InputEvent::Type::EncoderTurn, dragging_, float(moved) * 0.0055f * fine);
                    dragY_ = e.motion.y;
                }
            } else {
                Touch(EncoderAt(e.motion.x, e.motion.y));
            }
            break;
        case SDL_MOUSEBUTTONDOWN: {
            if (e.button.button != SDL_BUTTON_LEFT || PressPerformPage(e.button.x, e.button.y)) break;
            const int knob = EncoderAt(e.button.x, e.button.y);
            if (knob >= 0) {
                Touch(knob, true);
                dragging_ = knob;
                dragY_ = e.button.y;
                SDL_CaptureMouse(SDL_TRUE);
                break;
            }
            const int b = ButtonAt(e.button.x, e.button.y);
            if (b >= 0 && b < 4) Push(InputEvent::Type::Button, b, 1.0f);
            if (b >= 4 && b < 8) PressActionKey(b - 4);
            if (b >= 8) Push(InputEvent::Type::Button, int(Button::Track1) + b - 8, 1.0f);
            if (b < 0) {
                int view = 0;
                {
                    std::lock_guard<std::mutex> lock(screenMutex_);
                    view = panel_.overlay == Overlay::None ? panel_.view : -1;
                }
                const int lx = e.button.x - kScreenX[0];
                const int ly = e.button.y - kScreenY;
                const int step = view == 1 ? seq::StepAt(lx, ly) : -1;
                if (step >= 0) Push(InputEvent::Type::StepToggle, step, 1.0f);
            }
            break;
        }
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) ReleasePerformPage();
            if (e.button.button == SDL_BUTTON_LEFT && dragging_ >= 0) {
                dragging_ = -1;
                SDL_CaptureMouse(SDL_FALSE);
                Touch(EncoderAt(e.button.x, e.button.y));
            }
            break;
        case SDL_MOUSEWHEEL:
            if (touched_ >= 0) {
                const float fine = SDL_GetModState() & KMOD_SHIFT ? 0.2f : 1.0f;
                Push(InputEvent::Type::EncoderTurn, touched_, e.wheel.preciseY * 0.035f * fine);
            }
            break;
        default: break;
    }
}

// ---- Output ------------------------------------------------------------------------------------

bool SdlMk3::Blit(int screen, const Rect& r, const uint16_t* pixels, int stride) {
    if (options_.mk3Speed)
        std::this_thread::sleep_for(std::chrono::duration<double>(r.Area() * 2 / kMk3BytesPerSecond));
    std::lock_guard<std::mutex> lock(screenMutex_);
    for (int y = 0; y < r.h; ++y)
        std::copy(pixels + y * stride, pixels + y * stride + r.w, screens_[screen].Row(r.y + y) + r.x);
    sent_.push_back({screen, r, Now()});
    return true;
}

void SdlMk3::ShowPanel(const PanelState& state) {
    std::lock_guard<std::mutex> lock(screenMutex_);
    panel_ = state;
}

void SdlMk3::Draw() {
    Framebuffer& c = canvas_;
    const double now = Now();
    PanelState panel;
    int bytes = 0;

    c.Fill({0, 0, kW, kH}, 0x15171C);
    c.Fill({kScreenX[0] - 8, kScreenY - 8, kScreenX[1] + kScreenW - kScreenX[0] + 16, kScreenH + 16}, 0x07080C);
    {
        std::lock_guard<std::mutex> lock(screenMutex_);
        panel = panel_;
        sent_.erase(std::remove_if(sent_.begin(), sent_.end(), [&](const Sent& s) { return now - s.time > 1.0; }),
                    sent_.end());
        for (int s = 0; s < 2; ++s)
            for (int y = 0; y < kScreenH; ++y)
                std::copy(screens_[s].Row(y), screens_[s].Row(y) + kScreenW, c.Row(kScreenY + y) + kScreenX[s]);
        for (const Sent& s : sent_) {
            bytes += s.area.Area() * 2;
            const int alpha = int(255 * (1.0 - (now - s.time) / 0.35));
            if (!showDirty_ || alpha <= 0) continue;
            const Rect r{kScreenX[s.screen] + s.area.x, kScreenY + s.area.y, s.area.w, s.area.h};
            c.Fill(r, 0xFBBF24, alpha / 12);
            c.Outline(r, 0xFBBF24, alpha);
        }
    }

    const Color accent = kTrackColors[panel.track];
    static const char* const views[4] = {"1 SOUND", "2 SEQ", "3 SAMPLER", "4 MIX / FX"};
    const PanelLights lights = LightsFor(panel);
    for (int i = 0; i < kNumButtons; ++i) {
        const Rect r = ButtonRect(i);
        const bool track = i >= 8, muted = track && (panel.mutedTracks >> (i - 8) & 1) != 0;
        const Button first = i < 4 ? Button::ViewSound : i < 8 ? Button::Action1 : Button::Track1;
        const Light light = lights[Button(int(first) + (i < 8 ? i & 3 : i & 7))];
        const Color color = LightRgb(light.color);
        c.Fill(r, 0x22252E);
        c.Outline(r, track && light.level == Light::Bright ? color : 0x0A0B0E);
        if (track) {
            char text[16];
            std::snprintf(text, sizeof text, "%c%s", TrackLetter(i - 8), muted ? " MUTED" : "");
            c.Disc(float(r.x + 14), float(r.y + 15), 4.0f, light.level == Light::Off ? 0x475569 : color);
            c.Text(kFontBodyBold, r.x + 26, r.y + 19, text, light.level == Light::Off ? 0x64748B : 0xE2E8F0);
        } else {
            const Rect bar{r.x + 34, r.y + 7, 44, 3};
            c.Fill(bar, 0x2C313C);
            if (light.level != Light::Off) c.Fill(bar, color, light.level == Light::Bright ? 255 : 90);
            c.TextCentered(kFontBodyBold, r.x + r.w / 2, r.y + 26, i < 4 ? views[i] : panel.keys[i - 4].name, light.level == Light::Off ? 0x4B5261 : 0xE2E8F0);
        }
    }

    for (int i = 0; i < kNumEncoders; ++i) {
        const float x = float(KnobX(i)), y = float(kKnobY);
        const bool touched = panel.touchedEncoder == i;
        c.Disc(x, y, kKnobRadius + 5.0f, 0x0A0B0F);
        if (touched) c.Disc(x, y, kKnobRadius + 2.5f, accent);
        c.Disc(x, y, float(kKnobRadius), 0x272B35);
        c.Disc(x, y, kKnobRadius - 6.0f, 0x30343F);
        const float a = (-225.0f + panel.encoders[i] * 270.0f) * 3.14159265f / 180.0f;
        const Point line[2] = {{x + std::cos(a) * 12.0f, y + std::sin(a) * 12.0f},
                               {x + std::cos(a) * 21.0f, y + std::sin(a) * 21.0f}};
        c.Polyline(line, 2, 3.0f, 0xE2E8F0);
        c.TextCentered(kFontBody, int(x), kKnobY + kKnobRadius + 20, panel.knobNames[i], touched ? accent : 0x94A3B8);
    }

    char line[160];
    std::snprintf(line, sizeof line, "SCREENS %4d KB/s  %3.0f%% OF MK3 LIMIT   %s", bytes / 1024,
                  100.0 * bytes / kMk3BytesPerSecond, status_.c_str());
    c.Text(kFontBody, kScreenX[0] + 4, kFooterY, line, 0x94A3B8);
    std::snprintf(line, sizeof line,
                  "A-K PLAY   SPACE RUN   Z/X OCT %d   1-8 TRACK   F1-F8 KEYS   F9 SET   N ENG   B BROWSE   P FILE   Q PERFORM   R AUTO   V MACRO   C ERASE   M MUTE   TAB REDRAWS",
                  octave_);
    c.Text(kFontBody, kScreenX[0] + 4, kFooterY + 18, line, 0x64748B);

    SDL_UpdateTexture(texture_, nullptr, c.Row(0), kW * 2);
    SDL_SetRenderDrawColor(renderer_, 0x15, 0x17, 0x1C, 255);
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    SDL_RenderPresent(renderer_);
}

bool SdlMk3::Pump() {
    SDL_Event event;
    if (SDL_WaitEventTimeout(&event, 5)) {
        do HandleEvent(event);
        while (SDL_PollEvent(&event));
    }
    const double now = Now();
    if (now - lastDraw_ >= 1.0 / 60.0) {
        lastDraw_ = now;
        Draw();
    }
    return !quit_;
}

}  // namespace monad
