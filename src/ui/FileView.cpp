#include "ui/FileView.h"

#include <cstdio>

#include "ui/SamplerView.h"

namespace monad {
namespace file {

using namespace theme;

namespace {
const ProjectState& ProjectOf(const UiState& s) { return sampler::StateOf(s).project; }
}  // namespace

const char* ParamName(int slot) { return slot == 0 ? "PROJECT" : "-"; }

Title TitleOf(const UiState& s, int screen) {
    const ProjectState& p = ProjectOf(s);
    Title t;
    if (screen == 1) {
        std::snprintf(t.text, sizeof t.text, "%s", p.name[0] ? p.name : "NEW PROJECT");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "PROJECTS");
    const char* status = p.folder;
    switch (p.status) {
        case ProjectState::Status::Idle: break;
        case ProjectState::Status::Loading: status = "Loading", t.color = kNotice; break;
        case ProjectState::Status::Saving: status = "Saving", t.color = kNotice; break;
        case ProjectState::Status::Loaded: status = "Loaded", t.color = kPlay; break;
        case ProjectState::Status::LoadedPart: status = "Partly loaded. Saves as a new project.", t.color = kNotice; break;
        case ProjectState::Status::Saved: status = "Saved", t.color = kPlay; break;
        case ProjectState::Status::Bundling: status = "Making a bundle", t.color = kNotice; break;
        case ProjectState::Status::Bundled: status = "Bundle made", t.color = kPlay; break;
        case ProjectState::Status::Exporting: status = "Exporting", t.color = kNotice; break;
        case ProjectState::Status::Exported: status = "Exported", t.color = kPlay; break;
        case ProjectState::Status::New: status = "New project", t.color = kPlay; break;
        case ProjectState::Status::OpenedCopy: status = "Older version. Saves as a new project.", t.color = kPlay; break;
        case ProjectState::Status::Renaming: status = "Renaming", t.color = kNotice; break;
        case ProjectState::Status::Renamed: status = "Renamed", t.color = kPlay; break;
        case ProjectState::Status::Deleting: status = "Deleting", t.color = kNotice; break;
        case ProjectState::Status::Deleted: status = "Deleted", t.color = kPlay; break;
        case ProjectState::Status::Recovered: status = "Unsaved changes are back. SAVE keeps them.", t.color = kNotice; break;
        case ProjectState::Status::Error: status = p.message, t.color = kRecord; break;
    }
    if (p.stays) status = "Yours is not saved, so it plays on.", t.color = kNotice;
    if (s.asked == Action::OpenProject) status = "Changes are not saved! Press OPEN again.", t.color = kNotice;
    if (s.asked == Action::NewProject) status = "Changes are not saved! Press NEW again.", t.color = kNotice;
    std::snprintf(t.detail, sizeof t.detail, "%s", status);
    if (s.asked == Action::DeleteProject && p.selectedRow < p.rowCount) {  // the key first: a long name is cut off
        std::snprintf(t.detail, sizeof t.detail, "Press DELETE again: %.30s", p.rows[p.selectedRow].name);
        t.color = kNotice;
    }
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const ProjectState& p = ProjectOf(s);
    if (slot == 1 && p.missing != 0) {  // the way back to the page for them
        int tracks = 0;
        for (int t = 0; t < kNumTracks; ++t) tracks += p.missing >> t & 1;
        Knob k = MakeKnob("TAP: MISSING", 1.0f, 1);
        std::snprintf(k.text, sizeof k.text, "%d track%s", tracks, tracks == 1 ? "" : "s");
        return k;
    }
    if (slot != 0) return {};
    Knob k = MakeKnob(ParamName(0), p.count > 1 ? float(p.selected) / float(p.count - 1) : 0.0f);
    std::snprintf(k.text, sizeof k.text, "%d/%d", p.count > 0 ? p.selected + 1 : 0, p.count);
    return k;
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    const ProjectState& p = ProjectOf(s);
    fb.Fill(kList, kBlack);
    if (p.rowCount == 0) {
        if (p.listRead)
            sampler::Empty(fb, kList, "NO PROJECTS YET", "SAVE keeps this one.");
        else
            sampler::Empty(fb, kList, "READING THE FOLDER");
        return;
    }
    for (int i = 0; i < p.rowCount; ++i) sampler::FileRow(fb, i, i == p.selectedRow, p.rows[i], Accent(s));
}

void DrawTracks(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kTracks, kBlack);
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectState::Track& track = ProjectOf(s).tracks[t];
        const int base = kTracks.y + 14 + t * 16;
        const char number[2] = {TrackLetter(t), 0};
        fb.RoundFill({kLeft, base - 12, 14, 14}, 3, kTrackColors[t]);
        fb.TextCentered(kFontLabel, kLeft + 7, base, number, kBlack);
        fb.Text(kFontBodyBold, kLeft + 26, base, EngineTitle(track.engine), kText);
        fb.TextFit(kFontBody, ColumnX(1), base, 2 * kColumnW - 12, track.file, kDim);
        if (track.load == ProjectState::Load::Waiting)
            fb.TextRight(kFontBody, kRight, base, "loading", kNotice);
        else if (track.load == ProjectState::Load::Missing)
            fb.TextRight(kFontBody, kRight, base, "not found", kRecord);
        else if (track.load == ProjectState::Load::Changed)
            fb.TextRight(kFontBody, kRight, base, "not the same file", kNotice);
    }
}

void DrawHelp(Framebuffer& fb, const UiState&, int) {
    fb.Fill(kHelp, kBlack);
    fb.Fill({kLeft, kHelp.y + 8, kWidth, 1}, kRaised);
    Caption(fb, kLeft, kHelp.y + 28, "THE KEYS WITH SHIFT");
    Hint(fb, kLeft + 2 * kColumnW, kHelp.y + 28, "HOLD 4D", "opens and plays");
    ShiftKeys(fb, kHelp.y + 49, Overlay::File);
}

}  // namespace file
}  // namespace monad
