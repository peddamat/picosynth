#include "ui/MissingView.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "ui/SamplerView.h"

namespace monad {
namespace missing {

using namespace theme;

namespace {
constexpr int kShownFiles = 4;  // more of them scroll, so that the text below stays

const MissingState& MissingOf(const UiState& s) { return sampler::StateOf(s).missing; }

const MissingState::File* Chosen(const MissingState& m) {
    return m.selected >= 0 && m.selected < m.count ? &m.files[m.selected] : nullptr;
}

// "track E" or "tracks E, F".
template <size_t Size>
void TrackText(char (&to)[Size], uint8_t tracks) {
    int count = 0;
    for (int t = 0; t < kNumTracks; ++t) count += tracks >> t & 1;
    int at = std::snprintf(to, Size, count == 1 ? "track " : "tracks ");
    const char* between = "";
    for (int t = 0; t < kNumTracks && at < int(Size); ++t)
        if (tracks >> t & 1) {
            at += std::snprintf(to + at, Size - size_t(at), "%s%c", between, TrackLetter(t));
            between = ", ";
        }
}
}  // namespace

Title TitleOf(const UiState& s, int screen) {
    const MissingState& m = MissingOf(s);
    Title t;
    if (screen == 0) {
        int changed = 0, failed = 0;
        for (int i = 0; i < m.count; ++i) changed += m.files[i].changed, failed += m.files[i].failed;
        const char* const files = m.count == 1 ? "FILE" : "FILES";
        if (changed == 0 && failed == 0)
            std::snprintf(t.text, sizeof t.text, "%d %s NOT FOUND", m.count, files);
        else if (changed == m.count)
            std::snprintf(t.text, sizeof t.text, "%d %s NOT THE SAME", m.count, files);
        else
            std::snprintf(t.text, sizeof t.text, "%d %s TO CHECK", m.count, files);
        return t;
    }
    const MissingState::File* file = Chosen(m);
    if (!file) return t;
    const char* slash = std::strrchr(file->name, '/');
    std::snprintf(t.text, sizeof t.text, "%s", slash ? slash + 1 : file->name);
    char size[16] = "", tracks[40];
    if (file->bytes) FormatBytes(file->bytes, size, sizeof size);
    TrackText(tracks, file->tracks);
    std::snprintf(t.detail, sizeof t.detail, "%s%sfor %s", size, size[0] ? ", " : "", tracks);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const MissingState& m = MissingOf(s);
    if (slot == kFile) {
        Knob k = MakeKnob("FILE", m.count > 1 ? float(m.selected) / float(m.count - 1) : 0.0f);
        std::snprintf(k.text, sizeof k.text, "%d/%d", m.count ? m.selected + 1 : 0, m.count);
        return k;
    }
    const int choices = m.choiceCount + 1;  // with the way to the browser
    if (slot == kChoice) {
        Knob k = MakeKnob("CHOICE", choices > 1 ? float(m.choice) / float(choices - 1) : 0.0f, choices);
        std::snprintf(k.text, sizeof k.text, "%d/%d", m.choice + 1, choices);
        return k;
    }
    if (slot == kHear) {
        const bool on = sampler::StateOf(s).browser.autoPreview;
        Knob k = MakeKnob("HEAR IT", on ? 1.0f : 0.0f, 2);
        std::snprintf(k.text, sizeof k.text, "%s", on ? "AUTO" : "OFF");
        return k;
    }
    return {};
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    const MissingState& m = MissingOf(s);
    fb.Fill(kList, kBlack);
    const int rows = std::min(kShownFiles, m.count);
    const int top = std::max(0, std::min(m.selected - rows / 2, m.count - rows));
    for (int i = 0; i < rows; ++i) {
        const MissingState::File& file = m.files[top + i];
        char tracks[40], right[64];
        TrackText(tracks, file.tracks);
        std::snprintf(right, sizeof right, "%s%s", file.changed ? "not the same, " : file.failed ? "cannot be loaded, " : "", tracks);
        ListRow(fb, {kLeft, kTop + i * kRowH, kWidth, kRowH}, top + i == m.selected, file.name, right, Accent(s), true);
    }
    const int below = kTop + rows * kRowH + 30;
    fb.Text(kFontBody, kLeft, below, "The rest of the song is loaded and plays.", kDim);
    fb.Text(kFontBody, kLeft, below + 18, "Saving keeps the names, so nothing is lost if you skip.", kDim);
}

void DrawChoices(Framebuffer& fb, const UiState& s, int) {
    const MissingState& m = MissingOf(s);
    fb.Fill(kChoices, kBlack);
    if (m.count == 0) return;
    const char* caption = m.choiceCount > 0 ? "ON THE CARD WITH A SIMILAR NAME" : "NOTHING ON THE CARD HAS A SIMILAR NAME";
    Color color = kDim;
    const BrowserState& b = sampler::StateOf(s).browser;
    if (m.loading)
        caption = "LOADING", color = kNotice;
    else if (m.message[0])
        caption = m.message, color = kRecord;
    else if (!m.listRead)
        caption = "READING THE CARD", color = kNotice;
    else if (b.preview == BrowserState::Preview::Error)
        caption = b.message, color = kRecord;
    Caption(fb, kLeft, kTop + 12, caption, color);
    for (int i = 0; i <= m.choiceCount; ++i) {
        const Rect row{kLeft, kTop + 20 + i * kRowH, kWidth, kRowH};
        if (i == m.choiceCount) {
            ListRow(fb, row, i == m.choice, "Look through all files", "BROWSER", Accent(s));
            continue;
        }
        char size[16];
        FormatBytes(m.choices[i].bytes, size, sizeof size);
        ListRow(fb, row, i == m.choice, m.choices[i].name, size, Accent(s), true);
    }
}

}  // namespace missing
}  // namespace monad
