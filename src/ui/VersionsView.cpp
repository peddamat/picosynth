#include "ui/VersionsView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SamplerView.h"

namespace monad {
namespace versions {

using namespace theme;

namespace {
const VersionState& VersionsOf(const UiState& s) { return sampler::StateOf(s).versions; }

// Null while the files are being read.
const VersionState::Row* Chosen(const VersionState& v) {
    return v.selected < v.count ? &v.rows[v.selected] : nullptr;
}
bool Compared(const VersionState& v) {
    const VersionState::Row* row = Chosen(v);
    return row && row->ago > 0 && row->good;
}

template <size_t Size>
void AgeText(char (&to)[Size], const VersionState::Row& row, bool unsaved) {
    if (row.ago == 0)
        std::snprintf(to, Size, "%s", unsaved ? "Now, not saved" : "Now");
    else if (row.ago == 1)
        std::snprintf(to, Size, "Last save");
    else
        std::snprintf(to, Size, "%d saves ago", row.ago);
}
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    const VersionState& v = VersionsOf(s);
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "%s", v.name);
        std::snprintf(t.detail, sizeof t.detail, "older versions");
        return t;
    }
    const VersionState::Row* row = Chosen(v);
    if (!row) return t;
    if (row->ago <= 1)
        std::snprintf(t.text, sizeof t.text, "%s", row->ago == 0 ? "NOW" : "LAST SAVE");
    else
        std::snprintf(t.text, sizeof t.text, "%d SAVES AGO", row->ago);
    if (s.asked == Action::OpenVersion)
        std::snprintf(t.detail, sizeof t.detail, "Changes are not saved! Press again."), t.color = kNotice;
    else if (row->ago > 0 && !row->good)
        std::snprintf(t.detail, sizeof t.detail, "cannot be read"), t.color = kRecord;
    else if (row->ago > 0)
        std::snprintf(t.detail, sizeof t.detail, "compared with now");
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const VersionState& v = VersionsOf(s);
    const VersionState::Row* row = Chosen(v);
    if (slot != 0) return {};
    Knob k = MakeKnob("VERSION", v.count > 1 ? float(v.selected) / float(v.count - 1) : 0.0f, std::max(1, v.count));
    if (!row)
        std::snprintf(k.text, sizeof k.text, "-");
    else if (row->ago <= 1)
        std::snprintf(k.text, sizeof k.text, "%s", row->ago == 0 ? "Now" : "Last");
    else
        std::snprintf(k.text, sizeof k.text, "%d ago", row->ago);
    return k;
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    const VersionState& v = VersionsOf(s);
    fb.Fill(kList, kBlack);
    if (v.count == 0) {
        sampler::Empty(fb, kList, "READING THE SAVES", "");
        return;
    }
    for (int i = 0; i < v.count; ++i) {
        char age[24], tempo[16];
        AgeText(age, v.rows[i], v.unsaved);
        std::snprintf(tempo, sizeof tempo, "%.0f BPM", double(v.rows[i].bpm));
        const bool good = v.rows[i].ago == 0 || v.rows[i].good;
        ListRow(fb, {kList.x, kList.y + i * kRowH, kList.w, kRowH}, i == v.selected, age, good ? tempo : "damaged", Accent(s));
    }
}

void DrawTracks(Framebuffer& fb, const UiState& s, int) {
    const VersionState& v = VersionsOf(s);
    fb.Fill(kTracks, kBlack);
    if (!Compared(v)) {
        if (Chosen(v) && Chosen(v)->ago == 0)
            sampler::Empty(fb, kTracks, "THIS IS WHAT PLAYS", "Choose a save to see what is different.");
        return;
    }
    for (int t = 0; t < kNumTracks; ++t) {
        const int base = kTracks.y + 14 + t * 16;
        const char number[2] = {TrackLetter(t), 0};
        const bool same = v.tracks[t][0] == 0;
        fb.RoundFill({kLeft, base - 12, 14, 14}, 3, same ? kRaised : kTrackColors[t]);
        fb.TextCentered(kFontLabel, kLeft + 7, base, number, same ? kFaint : kBlack);
        fb.TextFit(kFontBody, kLeft + 26, base, kWidth - 26, same ? "same" : v.tracks[t], same ? kFaint : kText);
    }
}

void DrawSong(Framebuffer& fb, const UiState& s, int) {
    const VersionState& v = VersionsOf(s);
    fb.Fill(kSong, kBlack);
    if (!Compared(v)) return;
    fb.Fill({kLeft, kSong.y + 8, kWidth, 1}, kRaised);
    Caption(fb, kLeft, kSong.y + 28, "SONG");
    const bool same = v.song[0] == 0;
    fb.TextFit(kFontBody, kLeft + 48, kSong.y + 28, kWidth - 48, same ? "same" : v.song, same ? kFaint : kText);
    Hint(fb, kLeft, kSong.y + 58, "OPEN COPY", "opens it as a new project. No file is replaced.");
}

}  // namespace versions
}  // namespace monad
