#include "ui/ShiftButtons.h"

#include "ui/SamplerView.h"
#include "ui/Theme.h"

namespace monad {

namespace {

bool Always(const UiState&) { return true; }

// Where < and > turn pages, SHIFT makes them the octave. Elsewhere SHIFT changes nothing about them.
bool Pages(const UiState& s) {
    return ArrowsTurnPages(s.view, s.overlay, s.padMode, PageCount(theme::PatternOf(s).tracks[s.track]));
}

bool InBrowser(const UiState& s) {
    const BrowserState& b = sampler::StateOf(s).browser;
    return s.overlay == Overlay::Browser && b.count > 0;
}

}  // namespace

const ShiftButton& ShiftButtonAt(int i) {
    static const ShiftButton kButtons[kNumShiftButtons] = {
        {Button::File, "FILE", "save", Always},
        {Button::Duplicate, "DUPLICATE", "double length",
         [](const UiState& s) { return theme::PatternOf(s).tracks[s.track].length * 2 <= kSeqSteps; }},
        {Button::Lock, "LOCK", "restore now", [](const UiState& s) { return s.lockActive; }},
        {Button::Auto, "AUTO", "see automation", Always},
        {Button::StripPerform, "PERFORM", "keep on the pads", Always},
        {Button::Macro, "MACRO", "assign knobs", Always},
        {Button::NoteRepeat, "NOTE REPEAT", "arpeggio", Always},
        {Button::Rec, "REC", "count-in, click", Always},
        {Button::Tap, "TAP", "click on, off", Always},
        {Button::Erase, "ERASE", "REC adds, replaces", Always},
        {Button::Browser, "BROWSER", "hear the file", InBrowser},
        {Button::Settings, "SETTINGS", "mark this moment", [](const UiState& s) { return s.canMark; }},
        {Button::Select, "SELECT", "learn, in ten lessons",
         [](const UiState& s) { return s.overlay != Overlay::Learn; }},  // there it closes the page anyway
        {Button::PagePrev, "< >", "octave", [](const UiState& s) { return Pages(s) && s.octave > 0; }},
        {Button::PageNext, "< >", "octave", [](const UiState& s) { return Pages(s) && s.octave < 7; }},
        {Button::NavPush, "4D PUSH", "load as mono",
         [](const UiState& s) {
             const SamplerState& p = sampler::StateOf(s);
             if (s.overlay == Overlay::None) return s.view == View::Sampler && p.fileCount > 0;
             return InBrowser(s) && p.browser.tab == BrowserState::Files && !p.browser.mono;
         }},
        {Button::NavPush, "4D PUSH", "save as new", [](const UiState& s) { return s.overlay == Overlay::File; }},
    };
    return kButtons[i];
}

uint32_t WorkingShiftButtons(const UiState& s) {
    uint32_t rows = 0;
    for (int i = 0; i < kNumShiftButtons; ++i)
        if (ShiftButtonAt(i).works(s)) rows |= 1u << i;
    return rows;
}

}  // namespace monad
