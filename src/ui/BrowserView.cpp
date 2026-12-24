#include "ui/BrowserView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SamplerView.h"

namespace monad {
namespace browser {

namespace {
constexpr Color kPanel = 0x0C0E15, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B, kGrey = 0x94A3B8;
constexpr Color kBusy = 0xFBBF24, kError = 0xFB7185;
constexpr float kPi = 3.14159265f;
constexpr const char* kTypeNames[BrowserState::kTypes] = {"WAV", "SF2", "DX7"};

Color Accent(const UiState& s) { return kTrackColors[s.track]; }

const SamplerState& StateOf(const UiState& s) {
    static const SamplerState none;
    return s.sampler ? *s.sampler : none;
}

const SamplerState::Row* SelectedRow(const BrowserState& b) {
    return b.selectedRow >= 0 && b.selectedRow < b.rowCount ? &b.rows[b.selectedRow] : nullptr;
}
}  // namespace

const char* ParamName(int slot) {
    static constexpr const char* const kNames[kNumEncoders] = {"TYPE",  "FILE",    "PREVIEW", "LEVEL",
                                                               "TRACK", "LOAD AS", "-",       "-"};
    return slot >= 0 && slot < kNumEncoders ? kNames[slot] : "";
}

float EncoderValue(int slot, const BrowserState& b, int track) {
    const int files = b.count[b.type];
    switch (slot) {
        case kType: return float(b.type) / float(BrowserState::kTypes - 1);
        case kFile: return files > 1 ? float(b.selected) / float(files - 1) : 0.0f;
        case kPreview: return b.autoPreview ? 1.0f : 0.0f;
        case kLevel: return b.level;
        case kTrack: return float(track) / float(kNumTracks - 1);
        case kLoadAs: return b.mono ? 1.0f : 0.0f;
        default: return 0.0f;
    }
}

void FormatParam(int slot, const BrowserState& b, int track, char* text, size_t size) {
    const int files = b.count[b.type];
    switch (slot) {
        case kType: std::snprintf(text, size, "%s", kTypeNames[b.type]); break;
        case kFile: std::snprintf(text, size, "%d/%d", files > 0 ? b.selected + 1 : 0, files); break;
        case kPreview: std::snprintf(text, size, "%s", b.autoPreview ? "AUTO" : "OFF"); break;
        case kLevel: std::snprintf(text, size, "%d%%", int(b.level * 100.0f + 0.5f)); break;
        case kTrack: std::snprintf(text, size, "T%d", track + 1); break;
        case kLoadAs:
            std::snprintf(text, size, "%s", b.type != BrowserState::Wav ? kTypeNames[b.type] : b.mono ? "MONO" : "STEREO");
            break;
        default: text[0] = 0;
    }
}

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    const BrowserState& b = StateOf(s).browser;
    char right[48];
    char left[32];
    std::snprintf(left, sizeof left, "BROWSER " MONAD_BULLET " %s", kTypeNames[b.type]);
    std::snprintf(right, sizeof right, "WAV %d " MONAD_BULLET " SF2 %d " MONAD_BULLET " DX7 %d", b.count[0], b.count[1],
                  b.count[2]);
    sampler::Header(fb, left, right, Accent(s));
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    char left[32];
    std::snprintf(left, sizeof left, "LOAD TO TRK %d", s.track + 1);
    sampler::Header(fb, left, StateOf(s).folder, Accent(s));
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& state = StateOf(s);
    const BrowserState& b = state.browser;
    fb.Fill(kList, 0x090A0F);
    if (b.rowCount == 0) {
        const char* text = !state.listRead      ? "READING FOLDER"
                           : !state.folderFound ? "FOLDER NOT FOUND"
                           : b.count[b.type] > 0 ? "READING BANK"
                           : b.type == BrowserState::Sf2 ? "NO SF2 FILES IN THIS FOLDER"
                           : b.type == BrowserState::Dx7 ? "NO SYX FILES IN THIS FOLDER"
                                                         : "NO WAV FILES IN THIS FOLDER";
        if (b.count[b.type] > 0 && b.preview == BrowserState::Preview::Error) text = b.message;
        fb.TextCentered(kFontBody, kScreenW / 2, 112, text, kDim);
        return;
    }
    for (int i = 0; i < b.rowCount; ++i) sampler::FileRow(fb, i, i == b.selectedRow, b.rows[i], Accent(s));
}

void DrawDetails(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& state = StateOf(s);
    const BrowserState& b = state.browser;
    fb.Fill(kDetails, kPanel);
    fb.Outline(kDetails, kPanelEdge);

    const SamplerState::Row* row = SelectedRow(b);
    char from[64] = "SELECTED";
    if (b.type == BrowserState::Dx7 && b.bank[0]) std::snprintf(from, sizeof from, "SELECTED IN %s", b.bank);
    fb.Text(kFontSmall, 20, 52, from, kDim);
    fb.Text(kFontBodyBold, 20, 66, row ? row->name : "-", kText);
    if (b.preview == BrowserState::Preview::Loading)
        fb.TextRight(kFontSmall, kDetails.x + kDetails.w - 8, 52, "PREVIEW LOADING", kBusy);
    else if (b.preview == BrowserState::Preview::Error)
        fb.TextRight(kFontSmall, kDetails.x + kDetails.w - 8, 52, b.message, kError);

    char text[24];
    std::snprintf(text, sizeof text, "NOW ON TRK %d", s.track + 1);
    fb.Text(kFontSmall, 20, 84, text, kDim);
    const bool hasFile = state.frames > 0 || state.font.count > 0;
    const char* now = s.engine == EngineId::MsfaDx7 && state.patch[0] ? state.patch
                      : hasFile                                      ? state.name
                                                                     : EngineName(s.engine);
    fb.Text(kFontBody, 20, 98, now, kGrey);

    fb.Fill({20, 107, 440, 1}, kPanelEdge);
    fb.Text(kFontSmall, 20, 121, "PUSH 4D: LOAD", kGrey);
    fb.Text(kFontSmall, 240, 121, "SHIFT + PUSH: LOAD AS MONO", kGrey);
    fb.Text(kFontSmall, 20, 137, "BROWSER: CLOSE", kGrey);
    fb.Text(kFontSmall, 240, 137, "SHIFT + BROWSER: PREVIEW AGAIN", kGrey);
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const BrowserState& b = StateOf(s).browser;
    char text[16];
    FormatParam(slot, b, s.track, text, sizeof text);
    DrawKnob(fb, s, slot, slot <= kLoadAs, EncoderValue(slot, b, s.track), text, ParamName(slot));
}

void DrawKnob(Framebuffer& fb, const UiState& s, int slot, bool used, float value, const char* text, const char* name) {
    const Color accent = Accent(s);
    const int column = slot % 4, x = column * kEncoderW, cx = x + kEncoderW / 2;
    const bool touched = used && s.touchedEncoder == slot;

    fb.Fill({x, kEncoderTop, kEncoderW, kEncoderH}, 0x0D0F16);
    fb.Fill({x, kEncoderTop, kEncoderW, 1}, 0x1D2230);
    if (column > 0) fb.Fill({x, 196, 1, 72}, 0x181C28);
    if (touched) {
        fb.Fill({x + 3, 195, kEncoderW - 6, 74}, accent, 24);
        fb.Outline({x + 3, 195, kEncoderW - 6, 74}, accent, 136);
    }
    if (used) {
        value = std::max(0.0f, std::min(1.0f, value));
        const float start = kPi * 0.75f, sweep = kPi * 1.5f;
        fb.Arc(float(cx), 228.0f, 18.0f, start, start + sweep, 3.5f, 0x232838);
        fb.Arc(float(cx), 228.0f, 18.0f, start, start + sweep * value, touched ? 4.5f : 3.5f,
               touched ? 0xFFFFFF : accent);
        fb.TextCentered(kFontSmall, cx, 231, text, touched ? 0xFFFFFF : 0xCBD5E1);
    }
    fb.TextCentered(kFontBodyBold, cx, 262, name, touched ? accent : kDim);
}

}  // namespace browser
}  // namespace monad
