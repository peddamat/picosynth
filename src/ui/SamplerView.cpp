#include "ui/SamplerView.h"

#include <algorithm>
#include <cstdio>

#include "engine/Params.h"
#include "ui/SoundView.h"

namespace monad {
namespace sampler {

namespace {
// Colors from the mockup.
constexpr Color kPanel = 0x0C0E15, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B, kGrey = 0x94A3B8;
constexpr Color kOutside = 0x2A3145, kSliceColor = 0xFBBF24, kStartColor = 0x34D399, kEndColor = 0xFB7185;

Color Accent(const UiState& s) { return kTrackColors[s.track]; }

const SamplerState& StateOf(const UiState& s) {
    static const SamplerState none;
    return s.sampler ? *s.sampler : none;
}

void ListRow(Framebuffer& fb, int row, bool selected, const char* left, const char* right, Color accent) {
    const Rect r{kFiles.x, 40 + row * 19, kFiles.w, 17};
    fb.Fill(r, row % 2 == 0 ? 0x0E1018 : 0x0B0D14);
    if (selected) {
        fb.Fill(r, accent, 38);
        fb.Fill({r.x, r.y, 3, r.h}, accent);
    }
    fb.Text(selected ? kFontBodyBold : kFontBody, 20, r.y + 12, left, selected ? 0xFFFFFF : kGrey);
    fb.TextRight(kFontBody, r.x + r.w - 6, r.y + 12, right, selected ? accent : kDim);
}

void DrawPresets(Framebuffer& fb, const UiState& s) {
    const FontPresets& font = StateOf(s).font;
    const PresetRows rows = VisiblePresets(s);
    const bool playing = s.engine == EngineId::SoundFont;
    for (int i = rows.first; i < rows.end; ++i) {
        char number[24];
        std::snprintf(number, sizeof number, "%03d:%03d", int(font.entries[i].bank), int(font.entries[i].number));
        ListRow(fb, i - rows.first, playing && i == rows.selected, font.entries[i].name, number,
                s.muted ? kDim : Accent(s));
    }
}

double Megabytes(uint32_t bytes) { return double(bytes) / (1024.0 * 1024.0); }
}  // namespace

void Header(Framebuffer& fb, const char* left, const char* right, Color accent) {
    fb.Fill(kHeader, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, accent);
    fb.Text(kFontHeader, 12, 18, left, kText);
    fb.TextRight(kFontBody, kScreenW - 12, 18, right, accent);
}

void FileRow(Framebuffer& fb, int row, bool selected, const SamplerState::Row& file, Color accent) {
    char size[16];
    if (file.bytes >= 100000)
        std::snprintf(size, sizeof size, "%.1f MB", Megabytes(file.bytes));
    else if (file.bytes > 0)
        std::snprintf(size, sizeof size, "%d KB", int((file.bytes + 1023) / 1024));
    else
        size[0] = 0;
    ListRow(fb, row, selected, file.name, size, accent);
}

PresetRows VisiblePresets(const UiState& s) {
    constexpr int kRows = 7;
    const FontPresets& font = StateOf(s).font;
    const bool playing = s.engine == EngineId::SoundFont;  // another engine's knobs mean something else
    const int selected = playing ? FontPresetIndex(font, s.params[0], s.params[1]) : 0;
    const int first = std::max(0, std::min(selected - kRows / 2, font.count - kRows));
    return {first, std::min(font.count, first + kRows), selected};
}

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& sampler = StateOf(s);
    char left[64], right[40];
    if (sampler.font.count > 0) {
        std::snprintf(left, sizeof left, "TRK %d " MONAD_BULLET " %s", s.track + 1, sampler.name);
        if (s.engine == EngineId::SoundFont)
            std::snprintf(right, sizeof right, "%d PRESET%s", sampler.font.count, sampler.font.count == 1 ? "" : "S");
        else
            std::snprintf(right, sizeof right, "PRESS ENGINE TO PLAY");
    } else if (sampler.frames == 0) {
        std::snprintf(left, sizeof left, "TRK %d " MONAD_BULLET " NO SAMPLE", s.track + 1);
        right[0] = 0;
    } else {
        std::snprintf(left, sizeof left, "TRK %d " MONAD_BULLET " %s", s.track + 1, sampler.name);
        const int slices = SampleSlices(s.params[2]);
        std::snprintf(right, sizeof right, "%s " MONAD_BULLET " %d SLICE%s", sampler.channels == 2 ? "STEREO" : "MONO",
                      slices, slices == 1 ? "" : "S");
        if (s.engine != EngineId::Sampler) right[0] = 0;
    }
    Header(fb, left, s.muted ? "MUTED" : right, Accent(s));
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    Header(fb, StateOf(s).folder, "PUSH: LOAD  SHIFT: MONO", Accent(s));
    sound::DrawAutoBadge(fb, s);
}

void DrawWave(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& sampler = StateOf(s);
    if (sampler.font.count > 0) {
        fb.Fill(kWave, 0x090A0F);
        DrawPresets(fb, s);
        return;
    }
    fb.Fill(kWave, kPanel);
    fb.Outline(kWave, kPanelEdge);
    constexpr int kLeft = 16, kMiddle = 110, kHalf = 68;
    if (sampler.frames == 0) {
        fb.TextCentered(kFontBody, kScreenW / 2, 106, "PICK A FILE WITH THE 4D ENCODER", kDim);
        fb.TextCentered(kFontBody, kScreenW / 2, 122, "AND PUSH IT TO LOAD", kDim);
        return;
    }
    // Another engine plays this track, so its knobs say nothing about the sample.
    const bool playing = s.engine == EngineId::Sampler;
    const auto column = [&](uint32_t frame) {
        return kLeft + int(uint64_t(frame) * uint64_t(kOverviewColumns - 1) / uint64_t(sampler.frames));
    };
    const int slices = playing ? SampleSlices(s.params[2]) : 1;
    const auto slice = [&](int i) { return SliceRegion(sampler.frames, s.params[0], s.params[1], slices, i); };
    const int start = playing ? column(slice(0).start) : kLeft;
    const int end = playing ? column(slice(slices - 1).end) : kLeft + kOverviewColumns - 1;
    const Color wave = playing && !s.muted ? Accent(s) : kDim;

    if (playing) fb.Fill({start, 40, end - start, 140}, Accent(s), 18);
    for (int i = 0; i < kOverviewColumns; ++i) {
        const int x = kLeft + i;
        const int top = kMiddle - int(sampler.overview.high[i]) * kHalf / 127;
        const int bottom = kMiddle - int(sampler.overview.low[i]) * kHalf / 127;
        fb.Fill({x, top, 1, std::max(1, bottom - top + 1)}, x >= start && x <= end ? wave : kOutside);
    }
    if (!playing) {
        fb.Text(kFontSmall, 20, 52, "PRESS ENGINE TO PLAY THIS SAMPLE", kGrey);
        return;
    }
    if (slices > 1) {
        for (int i = 0; i < slices; ++i) {
            const int x = column(slice(i).start);
            fb.Fill({x, 40, 1, 140}, kSliceColor, 136);
            const int width = column(slice(i).end) - x;
            if (width >= 14) {
                char label[12];
                std::snprintf(label, sizeof label, "%d", i + 1);
                fb.Text(kFontSmall, x + 3, 50, label, kSliceColor);
            }
        }
    }
    fb.Fill({start, 39, 2, 142}, kStartColor);
    fb.Fill({end, 39, 2, 142}, kEndColor);
}

void DrawFiles(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& sampler = StateOf(s);
    fb.Fill(kFiles, 0x090A0F);
    if (sampler.rowCount == 0) {
        const char* text = !sampler.listRead      ? "READING FOLDER"
                           : !sampler.folderFound ? "FOLDER NOT FOUND"
                                                  : "NO WAV OR SF2 FILES IN THIS FOLDER";
        fb.TextCentered(kFontBody, kScreenW / 2, 98, text, kDim);
        return;
    }
    for (int i = 0; i < sampler.rowCount; ++i) FileRow(fb, i, i == sampler.selectedRow, sampler.rows[i], Accent(s));
}

void DrawPool(Framebuffer& fb, const UiState& s, int browser) {
    const SamplerState& sampler = StateOf(s);
    const BrowserState& b = sampler.browser;
    const int files = browser ? b.count[b.type] : sampler.fileCount;
    fb.Fill(kPool, 0x090A0F);
    char text[64];
    std::snprintf(text, sizeof text, "SAMPLE RAM: %.1f / %.1f MB", Megabytes(sampler.poolUsed),
                  Megabytes(sampler.poolLimit));
    fb.Text(kFontSmall, 12, 166, text, kGrey);
    if (sampler.status == SamplerState::Status::Loading) {
        std::snprintf(text, sizeof text, "LOADING TRK %d  %d%%", int(sampler.loadTrack) + 1, int(sampler.percent));
        fb.TextRight(kFontSmall, kScreenW - 12, 166, text, kSliceColor);
    } else if (sampler.status == SamplerState::Status::Error) {
        fb.TextRight(kFontSmall, kScreenW - 12, 166, sampler.message, kEndColor);
    } else if (files > 0) {
        std::snprintf(text, sizeof text, "FILE %d / %d", (browser ? b.selected : sampler.selectedFile) + 1, files);
        fb.TextRight(kFontSmall, kScreenW - 12, 166, text, kDim);
    }
    const double used = std::min(1.0, double(sampler.poolUsed) / double(std::max(1u, sampler.poolLimit)));
    fb.Fill({12, 171, 456, 12}, 0x161A26);
    fb.Fill({12, 171, int(456.0 * used + 0.5), 12}, used > 0.85 ? kEndColor : kStartColor);
}

}  // namespace sampler
}  // namespace monad
