#include "ui/SamplerView.h"

#include <algorithm>
#include <cstdio>

#include "engine/Params.h"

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

void Header(Framebuffer& fb, const char* left, const char* right, Color accent) {
    fb.Fill(kHeader, 0x11131B);
    fb.Fill({0, 27, kScreenW, 1}, accent);
    fb.Text(kFontHeader, 12, 18, left, kText);
    fb.TextRight(kFontBody, kScreenW - 12, 18, right, accent);
}

double Megabytes(uint32_t bytes) { return double(bytes) / (1024.0 * 1024.0); }
}  // namespace

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& sampler = StateOf(s);
    char left[64], right[40];
    if (sampler.frames == 0) {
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
}

void DrawWave(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kWave, kPanel);
    fb.Outline(kWave, kPanelEdge);
    const SamplerState& sampler = StateOf(s);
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
                                                  : "NO WAV FILES IN THIS FOLDER";
        fb.TextCentered(kFontBody, kScreenW / 2, 98, text, kDim);
        return;
    }
    for (int i = 0; i < sampler.rowCount; ++i) {
        const SamplerState::Row& row = sampler.rows[i];
        const bool selected = i == sampler.selectedRow;
        const Rect r{kFiles.x, 40 + i * 19, kFiles.w, 17};
        fb.Fill(r, i % 2 == 0 ? 0x0E1018 : 0x0B0D14);
        if (selected) {
            fb.Fill(r, Accent(s), 38);
            fb.Fill({r.x, r.y, 3, r.h}, Accent(s));
        }
        fb.Text(selected ? kFontBodyBold : kFontBody, 20, r.y + 12, row.name, selected ? 0xFFFFFF : kGrey);
        char size[16];
        std::snprintf(size, sizeof size, "%.1f MB", Megabytes(row.bytes));
        fb.TextRight(kFontBody, r.x + r.w - 6, r.y + 12, size, selected ? Accent(s) : kDim);
    }
}

void DrawPool(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& sampler = StateOf(s);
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
    } else if (sampler.fileCount > 0) {
        std::snprintf(text, sizeof text, "FILE %d / %d", sampler.selectedFile + 1, sampler.fileCount);
        fb.TextRight(kFontSmall, kScreenW - 12, 166, text, kDim);
    }
    const double used = std::min(1.0, double(sampler.poolUsed) / double(std::max(1u, sampler.poolLimit)));
    fb.Fill({12, 171, 456, 12}, 0x161A26);
    fb.Fill({12, 171, int(456.0 * used + 0.5), 12}, used > 0.85 ? kEndColor : kStartColor);
}

}  // namespace sampler
}  // namespace monad
