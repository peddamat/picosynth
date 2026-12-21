#include "ui/Ui.h"

#include <cstring>

#include "hal/Mk3Backend.h"
#include "ui/SoundView.h"

namespace monad {

namespace {

constexpr Color kBackground = 0x090A0F;
constexpr Rect kFullScreen{0, 0, kScreenW, kScreenH};

// FNV-1a over the bytes of each value.
class Key {
public:
    template <typename T>
    Key& Add(const T& value) {
        unsigned char bytes[sizeof(T)];
        std::memcpy(bytes, &value, sizeof(T));
        for (unsigned char b : bytes) hash_ = (hash_ ^ b) * 1099511628211ull;
        return *this;
    }
    operator uint64_t() const { return hash_; }

private:
    uint64_t hash_ = 14695981039346656037ull;
};

int Voice(const UiState& s) { return s.audio ? s.audio->activeVoices >> s.track & 1 : 0; }

uint64_t HeaderLeftKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.engine).Add(s.muted).Add(Voice(s));
}
uint64_t EngineStripKey(const UiState& s, int) { return Key().Add(s.track).Add(s.engine); }
uint64_t TrackKey(const UiState& s, int) { return Key().Add(s.track); }
uint64_t ScopeKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.muted).Add(s.audio ? s.audio->sequence : 0u);
}
uint64_t FilterKey(const UiState& s, int) {
    return Key().Add(s.track).Add(s.params[kCutoff]).Add(s.params[kReso]);
}
uint64_t EnvelopeKey(const UiState& s, int) { return Key().Add(s.params[kDecay]); }
uint64_t EncoderKey(const UiState& s, int slot) {
    return Key()
        .Add(s.track)
        .Add(slot < 4 ? uint8_t(s.engine) : uint8_t(0))
        .Add(s.params[slot])
        .Add(s.touchedEncoder == slot);
}

void DrawPlaceholder(Framebuffer& fb, const UiState& s, int screen) {
    static const char* const names[4] = {"SOUND", "SEQ", "SAMPLER", "MIX / FX"};
    static const char* const when[4] = {"", "MILESTONE 3", "MILESTONE 4", "MILESTONE 5"};
    fb.Fill(kFullScreen, kBackground);
    fb.Fill({0, 0, kScreenW, 28}, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, kTrackColors[s.track]);
    if (screen == 0) {
        fb.Text(kFontHeader, 12, 18, names[int(s.view)], 0xF1F5F9);
        fb.TextCentered(kFontBody, kScreenW / 2, 140, when[int(s.view)], 0x64748B);
    }
}
uint64_t PlaceholderKey(const UiState& s, int) { return Key().Add(s.view).Add(s.track); }

Rect EncoderRect(int column) {
    return {column * sound::kEncoderW, sound::kEncoderTop, sound::kEncoderW, sound::kEncoderH};
}

}  // namespace

const Ui::Page& Ui::PageFor(View view, int screen) {
    using namespace sound;
    static const Page soundPages[2] = {
        {{{kHeader, DrawHeaderLeft, HeaderLeftKey, 0},
          {kEngineStrip, DrawEngineStrip, EngineStripKey, 0},
          {kScope, DrawScope, ScopeKey, 0},
          {EncoderRect(0), DrawEncoder, EncoderKey, 0},
          {EncoderRect(1), DrawEncoder, EncoderKey, 1},
          {EncoderRect(2), DrawEncoder, EncoderKey, 2},
          {EncoderRect(3), DrawEncoder, EncoderKey, 3}},
         7},
        {{{kHeader, DrawHeaderRight, TrackKey, 0},
          {kFilter, DrawFilter, FilterKey, 0},
          {kEnvelope, DrawEnvelope, EnvelopeKey, 0},
          {EncoderRect(0), DrawEncoder, EncoderKey, 4},
          {EncoderRect(1), DrawEncoder, EncoderKey, 5},
          {EncoderRect(2), DrawEncoder, EncoderKey, 6},
          {EncoderRect(3), DrawEncoder, EncoderKey, 7}},
         7},
    };
    static const Page placeholders[2] = {
        {{{kFullScreen, DrawPlaceholder, PlaceholderKey, 0}}, 1},
        {{{kFullScreen, DrawPlaceholder, PlaceholderKey, 1}}, 1},
    };
    return view == View::Sound ? soundPages[screen] : placeholders[screen];
}

Ui::Ui()
    : now_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)},
      sent_{Framebuffer(kScreenW, kScreenH), Framebuffer(kScreenW, kScreenH)} {}

void Ui::Invalidate() { sentValid_ = false; }

bool Ui::Render(const UiState& state, Mk3Backend& panel, FrameStats* stats) {
    const bool newView = int(state.view) != shownView_;
    shownView_ = int(state.view);

    for (int screen = 0; screen < 2; ++screen) {
        Framebuffer &now = now_[screen], &sent = sent_[screen];
        const Page& page = PageFor(state.view, screen);
        DirtyRects dirty;

        if (newView) {
            now.ResetClip();
            now.Fill(kFullScreen, kBackground);
        }
        for (int i = 0; i < page.count; ++i) {
            const Widget& w = page.widgets[i];
            const uint64_t key = w.key(state, w.index);
            if (!newView && key == keys_[screen][i]) continue;
            keys_[screen][i] = key;
            now.SetClip(w.area);
            w.draw(now, state, w.index);
            if (!newView && sentValid_) dirty.Add(ChangedArea(now, sent, w.area));
        }
        if (!sentValid_)
            dirty.Add(kFullScreen);
        else if (newView)
            dirty.Add(ChangedArea(now, sent, kFullScreen));

        for (int i = 0; i < dirty.Count(); ++i) {
            const Rect r = dirty[i];
            if (!panel.Blit(screen, r, now.Row(r.y) + r.x, kScreenW)) {
                sentValid_ = false;
                return false;
            }
            for (int y = r.y; y < r.y + r.h; ++y)
                std::memcpy(sent.Row(y) + r.x, now.Row(y) + r.x, size_t(r.w) * 2);
            if (stats) {
                ++stats->rects;
                stats->bytes += r.Area() * 2;
            }
        }
    }
    sentValid_ = true;
    return true;
}

}  // namespace monad
