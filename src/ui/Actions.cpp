#include "ui/Actions.h"

#include <cstdio>

#include "ui/SamplerView.h"
#include "ui/Theme.h"

namespace monad {

namespace {

struct Page {
    Action plain[kActionKeys];
    Action shifted[kActionKeys];
};

constexpr Page kDefault = {{Action::Play, Action::Engine, Action::Mute, Action::None}, {}};
constexpr Page kFile = {{Action::OpenProject, Action::SaveProject, Action::None, Action::None},
                        {Action::MakeBundle, Action::SaveAsNew, Action::None, Action::None}};
constexpr Page kStep = {{Action::CopyStep, Action::PasteStep, Action::ClearStep, Action::CloseStep}, {}};
constexpr Page kPattern = {{Action::MixPatterns, Action::None, Action::None, Action::None}, {}};

const Page& PageOf(Overlay overlay, uint8_t patternFocus) {
    if (overlay == Overlay::File) return kFile;
    if (overlay == Overlay::Step) return kStep;
    if (overlay == Overlay::Pattern && patternFocus == 0) return kPattern;
    return kDefault;
}

const char* NameOf(Action action) {
    switch (action) {
        case Action::Play: return "PLAY";
        case Action::Engine: return "ENGINE";
        case Action::Mute: return "MUTE";
        case Action::OpenProject: return "OPEN";
        case Action::SaveProject: return "SAVE";
        case Action::MakeBundle: return "BUNDLE";
        case Action::SaveAsNew: return "SAVE AS NEW";
        case Action::MixPatterns: return "MIX";
        case Action::CopyStep: return "COPY";
        case Action::PasteStep: return "PASTE";
        case Action::ClearStep: return "CLEAR";
        case Action::CloseStep: return "DONE";
        case Action::None:
        case Action::Count: break;
    }
    return "";
}

}  // namespace

bool HasOwnActions(Overlay overlay, uint8_t patternFocus) { return &PageOf(overlay, patternFocus) != &kDefault; }

bool HasShiftActions(Overlay overlay, uint8_t patternFocus) {
    for (const Action action : PageOf(overlay, patternFocus).shifted)
        if (action != Action::None) return true;
    return false;
}

Action ActionOf(Overlay overlay, uint8_t patternFocus, int key, bool shift) {
    const Page& page = PageOf(overlay, patternFocus);
    return (shift && HasShiftActions(overlay, patternFocus) ? page.shifted : page.plain)[key & (kActionKeys - 1)];
}

ActionKey ActionKeyOf(const UiState& s, int key) {
    ActionKey k;
    k.action = ActionOf(s.overlay, s.patternFocus, key, s.shiftHeld);
    std::snprintf(k.name, sizeof k.name, "%s", NameOf(k.action));
    bool works = k.action != Action::None, on = false;
    switch (k.action) {
        case Action::None:
        case Action::Count:
        case Action::Engine: break;
        case Action::Play: on = theme::Playing(s); break;
        case Action::Mute:
            on = s.muted;
            if (on) std::snprintf(k.name, sizeof k.name, "MUTED");
            break;
        case Action::OpenProject:
        case Action::SaveProject:
        case Action::MakeBundle:
        case Action::SaveAsNew: {
            const ProjectState& p = sampler::StateOf(s).project;
            works = p.status != ProjectState::Status::Loading && p.status != ProjectState::Status::Saving &&
                    p.status != ProjectState::Status::Bundling;
            if (k.action == Action::OpenProject) works = works && p.count > 0;
            break;
        }
        case Action::CopyStep:
        case Action::ClearStep: {
            const SeqStep& step = theme::PatternOf(s).tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)];
            works = StepUsed(step);
            break;
        }
        case Action::PasteStep: works = s.stepCopied; break;
        case Action::CloseStep: works = !s.stepHeld; break;  // the pad closes the page
        case Action::MixPatterns: {
            const int active = s.bank.activePat[s.track] & 3, other = MixSource(active);
            works = TrackPatternHasSteps(theme::PatternOf(s).tracks[s.track]) &&
                    (s.bank.filledMask[s.track] >> other & 1) != 0;
            std::snprintf(k.name, sizeof k.name, "MIX %d+%d TO %d", active + 1, other + 1, (s.bank.dupTarget & 3) + 1);
            break;
        }
    }
    k.state = !works ? ActionKey::Off : s.asked == k.action ? ActionKey::Asks : on ? ActionKey::On : ActionKey::Ready;
    return k;
}

}  // namespace monad
