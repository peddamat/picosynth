#include "ui/BrowserView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SamplerView.h"

namespace monad {
namespace browser {

using namespace theme;
using sampler::StateOf;

namespace {
constexpr const char* kTypeNames[BrowserState::kTypes] = {"WAV", "SF2", "DX7"};

const SamplerState::Row* SelectedRow(const BrowserState& b) {
    return b.selectedRow >= 0 && b.selectedRow < b.rowCount ? &b.rows[b.selectedRow] : nullptr;
}
}  // namespace

const char* ParamName(int slot) {
    static constexpr const char* const kNames[kNumEncoders] = {"TYPE",  "FILE",    "PREVIEW", "LEVEL",
                                                               "TRACK", "LOAD AS", "-",       "-"};
    return slot >= 0 && slot < kNumEncoders ? kNames[slot] : "";
}

Title TitleOf(const UiState& s, int screen) {
    const BrowserState& b = StateOf(s).browser;
    Title t;
    if (screen == 1) {
        std::snprintf(t.text, sizeof t.text, "LOAD TO TRACK %d", s.track + 1);
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "BROWSER");
    if (b.type == BrowserState::Dx7 && b.bank[0])
        std::snprintf(t.detail, sizeof t.detail, "%s", b.bank);
    else
        std::snprintf(t.detail, sizeof t.detail, "%s", StateOf(s).folder);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    if (slot > kLoadAs) return {};
    const BrowserState& b = StateOf(s).browser;
    const int files = b.count[b.type];
    const float values[] = {float(b.type) / float(BrowserState::kTypes - 1),
                            files > 1 ? float(b.selected) / float(files - 1) : 0.0f,
                            b.autoPreview ? 1.0f : 0.0f,
                            b.level,
                            float(s.track) / float(kNumTracks - 1),
                            b.mono ? 1.0f : 0.0f};
    static constexpr int steps[] = {BrowserState::kTypes, 0, 2, 0, kNumTracks, 2};
    const bool wav = b.type == BrowserState::Wav;
    Knob k = MakeKnob(ParamName(slot), values[slot], slot == kLoadAs && !wav ? 1 : steps[slot]);
    switch (slot) {
        case kType: std::snprintf(k.text, sizeof k.text, "%s", kTypeNames[b.type]); break;
        case kFile: std::snprintf(k.text, sizeof k.text, "%d/%d", files > 0 ? b.selected + 1 : 0, files); break;
        case kPreview: std::snprintf(k.text, sizeof k.text, "%s", b.autoPreview ? "AUTO" : "OFF"); break;
        case kLevel: std::snprintf(k.text, sizeof k.text, "%d%%", int(b.level * 100.0f + 0.5f)); break;
        case kTrack: std::snprintf(k.text, sizeof k.text, "%d", s.track + 1); break;
        default: std::snprintf(k.text, sizeof k.text, "%s", !wav ? kTypeNames[b.type] : b.mono ? "MONO" : "STEREO"); break;
    }
    return k;
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& state = StateOf(s);
    const BrowserState& b = state.browser;
    fb.Fill(kList, kBlack);
    if (b.rowCount > 0) {
        for (int i = 0; i < b.rowCount; ++i) sampler::FileRow(fb, i, i == b.selectedRow, b.rows[i], Accent(s));
        return;
    }
    if (!state.listRead)
        sampler::Empty(fb, kList, "READING THE FOLDER");
    else if (!state.folderFound)
        sampler::Empty(fb, kList, "FOLDER NOT FOUND", state.folder);
    else if (b.count[b.type] > 0)
        sampler::Empty(fb, kList, b.preview == BrowserState::Preview::Error ? b.message : "READING THE BANK");
    else
        sampler::Empty(fb, kList, b.type == BrowserState::Sf2 ? "NO SF2 FILES" : b.type == BrowserState::Dx7 ? "NO DX7 BANKS" : "NO WAV FILES",
                       b.type == BrowserState::Dx7 ? "Copy SYX files into this folder, or turn TYPE."
                                                   : "Copy some into this folder, or turn TYPE.");
}

void DrawDetails(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& state = StateOf(s);
    const BrowserState& b = state.browser;
    constexpr int kHalf = kDetails.x + 2 * kColumnW;
    fb.Fill(kDetails, kBlack);

    const SamplerState::Row* const row = SelectedRow(b);
    char size[16] = "";
    if (row) FormatBytes(row->bytes, size, sizeof size);
    Caption(fb, kDetails.x, kDetails.y + 11, "SELECTED");
    fb.TextFit(kFontTitle, kDetails.x, kDetails.y + 31, 2 * kColumnW - 20, row ? row->name : "Nothing", row ? kText : kFaint);
    if (b.preview == BrowserState::Preview::Loading)
        fb.Text(kFontBody, kDetails.x, kDetails.y + 47, "Preview is loading", kNotice);
    else if (b.preview == BrowserState::Preview::Error)
        fb.Text(kFontBody, kDetails.x, kDetails.y + 47, b.message, kRecord);
    else
        fb.Text(kFontBody, kDetails.x, kDetails.y + 47, size, kDim);

    const bool hasFile = state.frames > 0 || state.font.count > 0;
    const char* const now = s.engine == EngineId::MsfaDx7 && state.patch[0] ? state.patch
                            : hasFile                                      ? state.name
                                                                           : "No file";
    Caption(fb, kHalf, kDetails.y + 11, "ON THE TRACK NOW");
    fb.TextFit(kFontTitle, kHalf, kDetails.y + 31, 2 * kColumnW - 24, now, kDim);
    fb.Text(kFontBody, kHalf, kDetails.y + 47, EngineTitle(s.engine), kDim);

    fb.Fill({kDetails.x, kDetails.y + 59, kDetails.w, 1}, kRaised);
    Hint(fb, kDetails.x, kDetails.y + 79, "PUSH 4D", "load");
    Hint(fb, kHalf, kDetails.y + 79, "SHIFT + PUSH 4D", "load as mono");
    Hint(fb, kDetails.x, kDetails.y + 99, "BROWSER", "close");
    Hint(fb, kHalf, kDetails.y + 99, "SHIFT + BROWSER", "hear it again");
}

}  // namespace browser
}  // namespace monad
