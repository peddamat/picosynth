#include "ui/SamplerView.h"

#include <algorithm>
#include <cstdio>

#include "engine/Params.h"

namespace monad {
namespace sampler {

using namespace theme;

namespace {
Rect RowRect(int row) { return {kLeft, kTop + row * kRowH, kWidth, kRowH}; }

void DrawPresets(Framebuffer& fb, const UiState& s) {
    const FontPresets& font = StateOf(s).font;
    const PresetRows rows = VisiblePresets(s);
    const bool playing = s.engine == EngineId::SoundFont;
    for (int i = rows.first; i < rows.end; ++i) {
        char number[24];
        std::snprintf(number, sizeof number, "%d : %d", int(font.entries[i].bank), int(font.entries[i].number));
        ListRow(fb, RowRect(i - rows.first), playing && i == rows.selected, font.entries[i].name, number,
                s.muted ? kDim : Accent(s));
    }
}

double Megabytes(uint32_t bytes) { return double(bytes) / (1024.0 * 1024.0); }
}  // namespace

const SamplerState& StateOf(const UiState& s) {
    static const SamplerState none;
    return s.sampler ? *s.sampler : none;
}

void Empty(Framebuffer& fb, const Rect& area, const char* text, const char* help) {
    const int x = area.x + area.w / 2, y = area.y + area.h / 2;
    fb.TextCentered(kFontTitle, x, y + (help[0] ? -3 : 6), text, kDim);
    fb.TextCentered(kFontBody, x, y + 16, help, kFaint);
}

void FileRow(Framebuffer& fb, int row, bool selected, const SamplerState::Row& file, Color accent) {
    char size[16];
    FormatBytes(file.bytes, size, sizeof size);
    ListRow(fb, RowRect(row), selected, file.name, size, accent, true);
}

PresetRows VisiblePresets(const UiState& s) {
    constexpr int kRows = 7;
    const FontPresets& font = StateOf(s).font;
    const bool playing = s.engine == EngineId::SoundFont;  // another engine's knobs mean something else
    const int selected = playing ? FontPresetIndex(font, s.params[0], s.params[1]) : 0;
    const int first = std::max(0, std::min(selected - kRows / 2, font.count - kRows));
    return {first, std::min(font.count, first + kRows), selected};
}

Title TitleOf(const UiState& s, int screen) {
    const SamplerState& state = StateOf(s);
    Title t;
    if (screen == 1) {
        std::snprintf(t.text, sizeof t.text, "FILES");
        std::snprintf(t.detail, sizeof t.detail, "%s", state.folder);
        return t;
    }
    const bool font = state.font.count > 0;
    if (!font && state.frames == 0) {
        std::snprintf(t.text, sizeof t.text, "NO SAMPLE");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "%s", state.name);
    if (font && s.engine == EngineId::SoundFont) {
        std::snprintf(t.detail, sizeof t.detail, "%d preset%s", state.font.count, state.font.count == 1 ? "" : "s");
    } else if (!font && s.engine == EngineId::Sampler) {
        const int slices = SampleSlices(s.params[2]);
        std::snprintf(t.detail, sizeof t.detail, "%s, %d slice%s", state.channels == 2 ? "stereo" : "mono", slices,
                      slices == 1 ? "" : "s");
    } else {
        std::snprintf(t.detail, sizeof t.detail, "press ENGINE to play it");
        t.color = kNotice;
    }
    return t;
}

uint16_t HeldSlices(const UiState& s) {
    const int slices = SampleSlices(s.params[2]);
    uint16_t held = 0;
    for (int pad = 0; slices > 1 && s.padsHeld >> pad; ++pad) {
        if (!(s.padsHeld >> pad & 1)) continue;
        uint8_t notes[4] = {};
        const int count = PadNotes(s.padMode, pad, s.octave, s.brain, notes, s.engine);
        for (int i = 0; i < count; ++i) held |= uint16_t(1u << SliceOfNote(notes[i], slices));
    }
    return held;
}

void DrawWave(Framebuffer& fb, const UiState& s, int place) {
    const Rect area = place == kInSound ? kWaveInSound : kWave;
    const SamplerState& state = StateOf(s);
    fb.Fill(area, kBlack);
    if (state.font.count > 0) {
        DrawPresets(fb, s);
        return;
    }
    fb.RoundFill(area, 4, kPanel);
    if (state.frames == 0) {
        Empty(fb, area, "THIS TRACK HAS NO SAMPLE", place == kInSound ? "Press BROWSER to pick one."
                                 : "Turn the 4D encoder to pick a file, and push it to load.");
        return;
    }
    // Another engine plays this track, so its knobs say nothing about the sample.
    const bool playing = s.engine == EngineId::Sampler;
    const int kFirst = area.x + (area.w - kOverviewColumns) / 2, kFlagH = 14;
    const int kMiddle = area.y + kFlagH + (area.h - kFlagH) / 2, kHalf = (area.h - kFlagH) / 2 - 3;
    const auto column = [&](uint32_t frame) {
        return kFirst + int(uint64_t(frame) * uint64_t(kOverviewColumns - 1) / uint64_t(state.frames));
    };
    const int slices = playing ? SampleSlices(s.params[2]) : 1;
    const auto slice = [&](int i) { return SliceRegion(state.frames, s.params[0], s.params[1], slices, i); };
    const int start = playing ? column(slice(0).start) : kFirst;
    const int end = playing ? column(slice(slices - 1).end) : kFirst + kOverviewColumns - 1;
    const Color accent = playing && !s.muted ? Accent(s) : kFaint;

    if (playing) fb.Fill({start, area.y, end - start, area.h}, Shade(accent, 22));
    for (int i = 0; i < kOverviewColumns; ++i) {
        const int x = kFirst + i;
        const int top = kMiddle - int(state.overview.high[i]) * kHalf / 127;
        const int bottom = kMiddle - int(state.overview.low[i]) * kHalf / 127;
        fb.Fill({x, top, 1, std::max(1, bottom - top + 1)}, x >= start && x <= end ? accent : kLine);
    }
    if (!playing) return;
    const uint16_t held = HeldSlices(s);
    for (int i = 0; slices > 1 && i < slices; ++i) {
        const int x = column(slice(i).start), width = column(slice(i).end) - x;
        if (held >> i & 1) fb.Fill({x, area.y, width, area.h}, kText, 70);  // the pad for this one is down
        if (i > 0) fb.Fill({x, area.y, 1, area.h}, kText, 170);
        char number[12];
        std::snprintf(number, sizeof number, "%d", i + 1);
        if (width >= 16) fb.Text(kFontSmall, x + (i ? 4 : 5), area.y + 14, number, kText);
    }
    fb.Fill({start, area.y, 2, area.h}, kText);
    fb.Fill({end - 1, area.y, 2, area.h}, kText);
    fb.RoundCorners(area, kRadius, kBlack);
}

void DrawFiles(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& state = StateOf(s);
    fb.Fill(kFiles, kBlack);
    if (state.rowCount == 0) {
        if (!state.listRead)
            Empty(fb, kFiles, "READING THE FOLDER");
        else if (!state.folderFound)
            Empty(fb, kFiles, "FOLDER NOT FOUND", state.folder);
        else
            Empty(fb, kFiles, "NO FILES", "Copy WAV or SF2 files into this folder.");
        return;
    }
    for (int i = 0; i < state.rowCount; ++i) FileRow(fb, i, i == state.selectedRow, state.rows[i], Accent(s));
}

void DrawPool(Framebuffer& fb, const UiState& s, int browser) {
    const SamplerState& state = StateOf(s);
    const BrowserState& b = state.browser;
    const int files = browser ? b.count : state.fileCount;
    constexpr int kBase = kPool.y + 12;
    fb.Fill(kPool, kBlack);
    char text[64];
    std::snprintf(text, sizeof text, "MEMORY %.1f OF %.0f MB", Megabytes(state.poolUsed), Megabytes(state.poolLimit));
    fb.Text(kFontSmall, kLeft, kBase, text, kFaint);
    if (state.status == SamplerState::Status::Loading) {
        std::snprintf(text, sizeof text, "LOADING TO TRACK %c: %d%%", TrackLetter(state.loadTrack), int(state.percent));
        fb.TextRight(kFontLabel, kRight, kBase, text, kNotice);
    } else if (state.status == SamplerState::Status::Error) {
        fb.TextRight(kFontLabel, kRight, kBase, state.message, kRecord);
    } else if (files > 0) {
        std::snprintf(text, sizeof text, "FILE %d OF %d", (browser ? b.selected : state.selectedFile) + 1, files);
        fb.TextRight(kFontSmall, kRight, kBase, text, kFaint);
    }
    const bool loading = state.status == SamplerState::Status::Loading;
    const double used = loading ? double(state.percent) / 100.0
                                : std::min(1.0, double(state.poolUsed) / double(std::max(1u, state.poolLimit)));
    fb.Fill({kLeft, kPool.y + 17, kWidth, 3}, kRaised);
    fb.Fill({kLeft, kPool.y + 17, int(double(kWidth) * used + 0.5), 3}, loading ? kNotice : used > 0.85 ? kRecord : kFaint);
}

}  // namespace sampler
}  // namespace monad
