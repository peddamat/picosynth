#include "ui/FileView.h"

#include <cstdio>

#include "ui/BrowserView.h"
#include "ui/SamplerView.h"

namespace monad {
namespace file {

namespace {
constexpr Color kPanel = 0x0C0E15, kPanelEdge = 0x1B2030, kText = 0xF1F5F9, kDim = 0x64748B, kGrey = 0x94A3B8;
constexpr Color kBusy = 0xFBBF24, kError = 0xFB7185, kGood = 0x34D399;

const ProjectState& StateOf(const UiState& s) {
    static const ProjectState none;
    return s.sampler ? s.sampler->project : none;
}
}  // namespace

const char* ParamName(int slot) { return slot == 0 ? "PROJECT" : "-"; }

float EncoderValue(int slot, const ProjectState& p) {
    return slot == 0 && p.count > 1 ? float(p.selected) / float(p.count - 1) : 0.0f;
}

void DrawHeaderLeft(Framebuffer& fb, const UiState& s, int) {
    const ProjectState& p = StateOf(s);
    Color color = kTrackColors[s.track];
    char count[24];
    std::snprintf(count, sizeof count, "%d PROJECT%s", p.count, p.count == 1 ? "" : "S");
    const char* right = count;
    switch (p.status) {
        case ProjectState::Status::Idle: break;
        case ProjectState::Status::Loading: right = "LOADING", color = kBusy; break;
        case ProjectState::Status::Saving: right = "SAVING", color = kBusy; break;
        case ProjectState::Status::Loaded: right = "LOADED", color = kGood; break;
        case ProjectState::Status::LoadedPart: right = "PARTLY LOADED. SAVES AS NEW", color = kBusy; break;
        case ProjectState::Status::Saved: right = "SAVED", color = kGood; break;
        case ProjectState::Status::Confirm: right = "NOT SAVED! PUSH AGAIN TO LOAD", color = kBusy; break;
        case ProjectState::Status::Bundling: right = "MAKING A BUNDLE", color = kBusy; break;
        case ProjectState::Status::Bundled: right = "BUNDLE MADE", color = kGood; break;
        case ProjectState::Status::Error: right = p.message, color = kError; break;
    }
    sampler::Header(fb, "FILE " MONAD_BULLET " PROJECTS", right, color);
}

void DrawHeaderRight(Framebuffer& fb, const UiState& s, int) {
    const ProjectState& p = StateOf(s);
    sampler::Header(fb, p.name[0] ? p.name : "NEW PROJECT", p.folder, kTrackColors[s.track]);
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    const ProjectState& p = StateOf(s);
    fb.Fill(kList, 0x090A0F);
    if (p.rowCount == 0) {
        fb.TextCentered(kFontBody, kScreenW / 2, 112, p.listRead ? "NO PROJECTS YET" : "READING FOLDER", kDim);
        return;
    }
    for (int i = 0; i < p.rowCount; ++i)
        sampler::FileRow(fb, i, i == p.selectedRow, p.rows[i], kTrackColors[s.track]);
}

void DrawTracks(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kTracks, kPanel);
    fb.Outline(kTracks, kPanelEdge);
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectState::Track& track = StateOf(s).tracks[t];
        const int y = 54 + t * 17;
        char number[8];
        std::snprintf(number, sizeof number, "T%d", t + 1);
        fb.Text(kFontBodyBold, 20, y, number, kTrackColors[t]);
        fb.Text(kFontBody, 48, y, EngineName(track.engine), kText);
        fb.Text(kFontBody, 170, y, track.file, kGrey);
        if (track.load == ProjectState::Load::Waiting)
            fb.TextRight(kFontSmall, 460, y, "LOADING", kBusy);
        else if (track.load == ProjectState::Load::Missing)
            fb.TextRight(kFontSmall, 460, y, "NOT LOADED", kError);
        else if (track.load == ProjectState::Load::Changed)
            fb.TextRight(kFontSmall, 460, y, "NOT THE SAME FILE", kBusy);
    }
}

void DrawEncoder(Framebuffer& fb, const UiState& s, int slot) {
    const ProjectState& p = StateOf(s);
    char text[16];
    std::snprintf(text, sizeof text, "%d/%d", p.count > 0 ? p.selected + 1 : 0, p.count);
    browser::DrawKnob(fb, s, slot, slot == 0, EncoderValue(slot, p), text, ParamName(slot));
}

void DrawHelp(Framebuffer& fb, const UiState&, int) {
    fb.Fill(kHelp, 0x0D0F16);
    fb.Fill({0, kHelp.y, kScreenW, 1}, 0x1D2230);
    static constexpr const char* const kLines[5][2] = {{"SHIFT + FILE", "SAVE"},
                                                      {"SHIFT + PUSH 4D", "SAVE AS A NEW PROJECT"},
                                                      {"PUSH 4D", "LOAD THE SELECTED PROJECT"},
                                                      {"DUPLICATE", "PUT PROJECT AND SAMPLES INTO A BUNDLE"},
                                                      {"FILE", "CLOSE"}};
    for (int i = 0; i < 5; ++i) {
        fb.Text(kFontBodyBold, 20, 208 + i * 15, kLines[i][0], kText);
        fb.Text(kFontBody, 170, 208 + i * 15, kLines[i][1], kGrey);
    }
}

}  // namespace file
}  // namespace monad
