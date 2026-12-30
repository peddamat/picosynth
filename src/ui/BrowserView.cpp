#include "ui/BrowserView.h"

#include <algorithm>
#include <cstdio>

#include "ui/SamplerView.h"

namespace monad {
namespace browser {

using namespace theme;
using sampler::StateOf;

namespace {
constexpr const char* kTabNames[] = {"ALL",   "KITS",    "PERC",  "BASS",  "SUB", "KEYS", "ORGAN",
                                     "BELLS", "PLUCK",   "STRINGS", "BRASS", "VOICE", "PAD", "LEAD",
                                     "STAB",  "CHIP",    "FX",    "START", "MINE", "BANKS", "FILES"};
static_assert(sizeof kTabNames / sizeof kTabNames[0] == BrowserState::kTabs, "a name for each tab");
constexpr EngineId kFilterEngines[BrowserState::kFilters] = {EngineId::Count, EngineId::Kit,    EngineId::Poly,
                                                             EngineId::DaisyVa, EngineId::Plaits, EngineId::MsfaDx7,
                                                             EngineId::SoundFont, EngineId::Sampler};
constexpr int kTabH = 19, kRowsTop = kTop + 22;
constexpr int kTabsShown = 8, kTabsEdge = 12;  // the strip moves along, and its ends say that there is more
static_assert(kRowsTop + kSoundRows * kRowH <= kBottom, "the list must end above the knobs");

const BrowserState::Row* SelectedRow(const BrowserState& b) {
    return b.selectedRow >= 0 && b.selectedRow < b.rowCount ? &b.rows[b.selectedRow] : nullptr;
}

void DrawTabs(Framebuffer& fb, const BrowserState& b, Color accent) {
    const int first = std::max(0, std::min(b.tab - kTabsShown / 2, BrowserState::kTabs - kTabsShown));
    Segments(fb, {kList.x + kTabsEdge, kList.y, kList.w - 2 * kTabsEdge, kTabH}, kTabNames + first, kTabsShown, b.tab - first,
             accent, b.filled >> first);
    for (int row = 0; row < 7; ++row) {
        const int w = row < 4 ? row + 1 : 7 - row, y = kList.y + kTabH / 2 - 3 + row;
        if (first > 0) fb.Fill({kList.x + 6 - w, y, w, 1}, kDim);
        if (first + kTabsShown < BrowserState::kTabs) fb.Fill({kList.x + kList.w - 6, y, w, 1}, kDim);
    }
}

void DrawFile(Framebuffer& fb, const UiState& s) {
    const SamplerState& state = StateOf(s);
    const BrowserState& b = state.browser;
    constexpr int kHalf = kDetails.x + 2 * kColumnW;
    fb.Fill(kDetails, kBlack);

    const BrowserState::Row* const row = SelectedRow(b);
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

    fb.Fill({kDetails.x, kDetails.y + 55, kDetails.w, 1}, kRaised);
    Hint(fb, kDetails.x, kDetails.y + 74, "PUSH 4D", "load");
    Hint(fb, kHalf, kDetails.y + 74, "SHIFT + PUSH 4D", "load as mono");
    sampler::DrawPool(fb, s, 1);
}

void DrawSound(Framebuffer& fb, const UiState& s) {
    const BrowserState& b = StateOf(s).browser;
    fb.Fill(kDetails, kBlack);
    if (b.count == 0 || !b.name[0]) return;
    char line[64];
    std::snprintf(line, sizeof line, "%s SOUND%s", EngineTitle(EngineId(b.engine)),
                  b.pending ? "  -  NOT KEPT YET" : "");
    fb.Text(kFontBodyBold, kDetails.x, kDetails.y + 12, line, b.pending ? kNotice : kDim);
    fb.TextFit(kFontBody, kDetails.x, kDetails.y + 30, kDetails.w, b.about, kDim);
    for (int i = 0; i < 4; ++i) {
        if (!b.knobs[i][0]) continue;
        constexpr int kStep = (kDetails.w + 8) / 4;
        const Rect card{kDetails.x + i * kStep, kDetails.y + 42, kStep - 8, 42};
        fb.RoundFill(card, kRadius, kPanel);
        fb.TextFit(kFontSmall, card.x + 8, card.y + 16, card.w - 12, b.knobs[i], kDim);
        fb.TextFit(kFontBody, card.x + 8, card.y + 34, card.w - 12, b.values[i], kText);
    }
    Hint(fb, kDetails.x, kDetails.y + 104, "PADS", "play it before you take it");
    if (b.message[0])
        fb.Text(kFontBody, kDetails.x, kDetails.y + 124, b.message, kNotice);
    else if (b.locksWarn) {
        std::snprintf(line, sizeof line, "Locks on track %c will now move %s knobs.", TrackLetter(s.track),
                      EngineTitle(EngineId(b.engine)));
        fb.Text(kFontBody, kDetails.x, kDetails.y + 124, line, kNotice);
    }
}
}  // namespace

const char* TabName(int tab) { return tab >= 0 && tab < BrowserState::kTabs ? kTabNames[tab] : ""; }

int TabOfCategory(const char* category) {
    for (int tab = BrowserState::Kits; tab <= BrowserState::Start; ++tab) {
        const char *name = kTabNames[tab], *c = category;
        while (*name && *c == *name - 'A' + 'a') ++name, ++c;
        if (!*name && !*c) return tab;
    }
    return -1;
}

EngineId FilterEngine(int filter) { return kFilterEngines[filter > 0 && filter < BrowserState::kFilters ? filter : 0]; }

Title TitleOf(const UiState& s, int screen) {
    const BrowserState& b = StateOf(s).browser;
    Title t;
    if (screen == 1) {
        if (b.tab == BrowserState::Files)
            std::snprintf(t.text, sizeof t.text, "LOAD TO TRACK %c", TrackLetter(s.track));
        else
            std::snprintf(t.text, sizeof t.text, "%s", b.count > 0 ? b.name : "");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "CHOOSE A SOUND");
    if (b.tab == BrowserState::Banks)
        std::snprintf(t.detail, sizeof t.detail, "%s", b.bank);
    else if (b.tab == BrowserState::Files)
        std::snprintf(t.detail, sizeof t.detail, "%s", StateOf(s).folder);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const BrowserState& b = StateOf(s).browser;
    const bool files = b.tab == BrowserState::Files;
    Knob k;
    switch (slot) {
        case kTab:
            k = MakeKnob("KIND", float(b.tab) / float(BrowserState::kTabs - 1), BrowserState::kTabs);
            std::snprintf(k.text, sizeof k.text, "%s", TabName(b.tab));
            break;
        case kEngine:
            if (!HasFilter(b.tab)) break;
            k = MakeKnob("ENGINE", float(b.filter) / float(BrowserState::kFilters - 1), BrowserState::kFilters);
            std::snprintf(k.text, sizeof k.text, "%s", b.filter ? EngineTitle(FilterEngine(b.filter)) : "ALL");
            break;
        case kEntry:
            k = MakeKnob(files ? "FILE" : "SOUND", b.count > 1 ? float(b.selected) / float(b.count - 1) : 0.0f);
            std::snprintf(k.text, sizeof k.text, "%d/%d", b.count > 0 ? b.selected + 1 : 0, b.count);
            break;
        case kHear:
            k = MakeKnob("HEAR IT", b.autoPreview ? 1.0f : 0.0f, 2);
            std::snprintf(k.text, sizeof k.text, "%s", b.autoPreview ? "AUTO" : "OFF");
            break;
        case kLoad:
            if (files) {
                k = MakeKnob("LOAD AS", b.mono ? 1.0f : 0.0f, 2);
                std::snprintf(k.text, sizeof k.text, "%s", b.mono ? "MONO" : "STEREO");
            } else {
                k = MakeKnob("KNOBS", b.loadKnobs ? 1.0f : 0.0f, 2);
                std::snprintf(k.text, sizeof k.text, "%s", b.loadKnobs ? "FROM THE SOUND" : "KEEP MINE");
            }
            break;
        case kLevel:
            if (!files) break;
            k = MakeKnob("LEVEL", b.level);
            std::snprintf(k.text, sizeof k.text, "%d%%", int(b.level * 100.0f + 0.5f));
            break;
    }
    return k;
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    const SamplerState& state = StateOf(s);
    const BrowserState& b = state.browser;
    fb.Fill(kList, kBlack);
    DrawTabs(fb, b, Accent(s));
    const bool files = b.tab == BrowserState::Files;
    if (b.rowCount > 0) {
        for (int i = 0; i < b.rowCount; ++i) {
            const BrowserState::Row& row = b.rows[i];
            const Rect r{kList.x + 10, kRowsTop + i * kRowH, kList.w - 10, kRowH};  // room for the dot
            if (files)
                ListRow(fb, r, i == b.selectedRow, row.name, "", Accent(s), true);
            else
                ListRow(fb, r, i == b.selectedRow, row.name, row.note, Accent(s));
            if (row.mark) fb.Disc(float(kList.x) + 4.0f, float(r.y) + 9.0f, 3.0f, kPlay);
        }
        return;
    }
    const Rect area{kList.x, kRowsTop, kList.w, kBottom - kRowsTop};
    if (files && !state.listRead)
        sampler::Empty(fb, area, "READING THE FOLDER");
    else if (files && !state.folderFound)
        sampler::Empty(fb, area, "FOLDER NOT FOUND", state.folder);
    else if (files)
        sampler::Empty(fb, area, "NO WAV OR SF2 FILES", "Copy some into this folder.");
    else if (b.tab == BrowserState::Banks && b.count == 0)
        sampler::Empty(fb, area, "NO DX7 BANKS", "Copy SYX files into the sample folder.");
    else if (b.tab == BrowserState::Banks)
        sampler::Empty(fb, area, b.preview == BrowserState::Preview::Error ? b.message : "READING THE BANK");
    else if (b.filter) {
        char title[32];
        std::snprintf(title, sizeof title, "%s HAS NONE HERE", EngineTitle(FilterEngine(b.filter)));
        sampler::Empty(fb, area, title, "Turn KIND for the kinds it has.");
    } else
        sampler::Empty(fb, area, "NOTHING SAVED YET", "SAVE MINE keeps a sound here.");
}

void DrawDetails(Framebuffer& fb, const UiState& s, int) {
    if (StateOf(s).browser.tab == BrowserState::Files)
        DrawFile(fb, s);
    else
        DrawSound(fb, s);
}

}  // namespace browser
}  // namespace monad
