#include "ui/Actions.h"

#include <cstdio>

#include "ui/MixView.h"
#include "ui/SamplerView.h"
#include "ui/SamplingView.h"
#include "ui/SnapshotView.h"
#include "ui/Theme.h"

namespace monad {

namespace {

struct Page {
    Action plain[kActionKeys];
    Action shifted[kActionKeys];
};

// UNDO is always the last key, so that it can be hit without looking.
constexpr Page kSoundKeys = {{Action::OpenSounds, Action::Engine, Action::MoreKnobs, Action::UndoTrackSound},
                             {Action::None, Action::None, Action::None, Action::RedoTrackSound}};
constexpr Page kSeqKeys = {{Action::DoubleSteps, Action::ClearNotes, Action::RedoChange, Action::UndoChange}, {}};
constexpr Page kSamplerKeys = {{Action::RecordSample, Action::None, Action::None, Action::UndoTrackSound},
                               {Action::None, Action::None, Action::None, Action::RedoTrackSound}};
constexpr Page kMixKeys = {{Action::FxClouds, Action::FxDelay, Action::FxMaster, Action::FxPump}, {}};
constexpr Page kEngines = {{Action::OpenSounds, Action::Engine, Action::None, Action::CancelEngine}, {}};
constexpr Page kDefault = {{Action::Play, Action::Engine, Action::Mute, Action::None}, {}};
constexpr Page kPad = {{Action::Play, Action::Engine, Action::Mute, Action::Lead}, {}};
constexpr Page kFile = {{Action::OpenProject, Action::SaveProject, Action::NewProject, Action::ShowVersions},
                        {Action::ShowExport, Action::SaveAsNew, Action::RenameProject, Action::DeleteProject}};
constexpr Page kExport = {{Action::MakeBundle, Action::ExportMidi, Action::ExportStems, Action::CloseExport}, {}};
constexpr Page kVersions = {{Action::OpenVersion, Action::None, Action::None, Action::BackToFiles}, {}};
constexpr Page kName = {{Action::NameOk, Action::NameSpace, Action::NameDelete, Action::NameCancel}, {}};
constexpr Page kSnapshot = {{Action::RestoreSnapshot, Action::RestoreTrack, Action::NewSnapshot, Action::KeepKnobs},
                            {}};
constexpr Page kStep = {{Action::CopyStep, Action::PasteStep, Action::ClearStep, Action::CloseStep}, {}};
constexpr Page kSong = {{Action::StoreScene, Action::CopyScene, Action::ClearScene, Action::PlaySong}, {}};
constexpr Page kPattern = {{Action::MixPatterns, Action::SavePattern, Action::LoadPattern, Action::None}, {}};
constexpr Page kMissing = {{Action::UseFile, Action::SkipFile, Action::SkipAllFiles, Action::None}, {}};
constexpr Page kSampling = {{Action::KeepTake, Action::DiscardTake, Action::None, Action::CloseSampling}, {}};
constexpr Page kRecording = {{Action::RecAdds, Action::RecReplaces, Action::None, Action::CloseRecording}, {}};
constexpr Page kHeldMix = {{Action::AllOn, Action::ChangeNow, Action::ChangeNextBar, Action::None}, {}};

constexpr Page kHeldCopy = {{Action::CopyPatternOnly, Action::CopySoundOnly, Action::CopyBoth, Action::None}, {}};
constexpr Page kHeldErase = {};
constexpr Page kMessage = {};
constexpr Page kSettings = {{Action::TestTone, Action::DefaultSettings, Action::ShutDown, Action::CloseSettings}, {}};

constexpr Page kSounds = {{Action::UseSound, Action::SaveSound, Action::UndoSound, Action::CloseSounds},
                          {Action::FavouriteSound, Action::DeleteSound, Action::None, Action::None}};

constexpr Page kLearn = {{Action::StartLesson, Action::None, Action::None, Action::CloseLearn}, {}};
constexpr Action kLesson[kActionKeys] = {Action::ShowStep, Action::SkipStep, Action::RestartLesson, Action::EndLesson};

constexpr Page kAutomation = {
    {Action::ClearKnob, Action::ClearKnobs, Action::UndoChange, Action::CloseAutomation}, {}};

constexpr Page kStrip = {{Action::None, Action::None, Action::None, Action::CloseStrip}, {}};

const Page& PageOf(Overlay overlay, View view) {
    if (overlay == Overlay::None)
        return view == View::Seq ? kSeqKeys : view == View::Sampler ? kSamplerKeys : view == View::Mix ? kMixKeys : kSoundKeys;
    if (overlay == Overlay::Engines) return kEngines;
    if (overlay == Overlay::Copy) return kHeldCopy;
    if (overlay == Overlay::Erase) return kHeldErase;
    if (overlay == Overlay::Pad) return kPad;
    if (overlay == Overlay::File) return kFile;
    if (overlay == Overlay::Export) return kExport;
    if (overlay == Overlay::Versions) return kVersions;
    if (overlay == Overlay::Step) return kStep;
    if (overlay == Overlay::Name) return kName;
    if (overlay == Overlay::Snapshot) return kSnapshot;
    if (overlay == Overlay::Song) return kSong;
    if (overlay == Overlay::Pattern) return kPattern;
    if (overlay == Overlay::Mute || overlay == Overlay::Solo) return kHeldMix;
    if (overlay == Overlay::Missing) return kMissing;
    if (overlay == Overlay::NoCard || overlay == Overlay::Goodbye) return kMessage;
    if (overlay == Overlay::Settings) return kSettings;
    if (overlay == Overlay::Automation) return kAutomation;
    if (overlay == Overlay::Browser) return kSounds;
    if (overlay == Overlay::Sampling) return kSampling;
    if (overlay == Overlay::Recording) return kRecording;
    if (overlay == Overlay::Learn) return kLearn;
    if (overlay == Overlay::StripEffects) return kStrip;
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
        case Action::NewProject: return "NEW";
        case Action::ShowVersions: return "VERSIONS";
        case Action::OpenVersion: return "OPEN COPY";
        case Action::BackToFiles: return "BACK";
        case Action::RenameProject: return "RENAME";
        case Action::DeleteProject: return "DELETE";
        case Action::NameOk: return "OK";
        case Action::NameSpace: return "SPACE";
        case Action::NameDelete: return "DELETE";
        case Action::NameCancel: return "CANCEL";
        case Action::RestoreSnapshot: return "RESTORE";
        case Action::RestoreTrack: return "TRACK ONLY";
        case Action::NewSnapshot: return "NEW";
        case Action::KeepKnobs: return "KEEP";
        case Action::MixPatterns: return "MIX";
        case Action::SavePattern: return "SAVE FILE";
        case Action::LoadPattern: return "LOAD FILE";
        case Action::ShowExport: return "EXPORT";
        case Action::ExportMidi: return "MIDI";
        case Action::ExportStems: return "STEMS";
        case Action::CloseExport: return "BACK";
        case Action::CopyStep: return "COPY";
        case Action::PasteStep: return "PASTE";
        case Action::ClearStep: return "CLEAR";
        case Action::CloseStep: return "DONE";
        case Action::StoreScene: return "STORE NOW";
        case Action::CopyScene: return "COPY";
        case Action::ClearScene: return "CLEAR";
        case Action::PlaySong: return "SONG";
        case Action::AllOn: return "ALL ON";
        case Action::ChangeNow: return "NOW";
        case Action::ChangeNextBar: return "NEXT BAR";
        case Action::UseFile: return "USE THIS";
        case Action::SkipFile: return "SKIP";
        case Action::SkipAllFiles: return "SKIP ALL";
        case Action::ClearKnob: return "CLEAR KNOB";
        case Action::ClearKnobs: return "CLEAR ALL";
        case Action::UndoChange: return "UNDO";
        case Action::CloseAutomation:
        case Action::CloseStrip: return "DONE";
        case Action::CopyPatternOnly: return "PATTERN";
        case Action::CopySoundOnly: return "SOUND";
        case Action::CopyBoth: return "BOTH";
        case Action::UseSound: return "USE IT";
        case Action::SaveSound: return "SAVE MINE";
        case Action::UndoSound: return "UNDO";
        case Action::CloseSounds: return "DONE";
        case Action::FavouriteSound: return "FAVOURITE";
        case Action::DeleteSound: return "DELETE";
        case Action::TestTone: return "TEST TONE";
        case Action::DefaultSettings: return "DEFAULTS";
        case Action::ShutDown: return "SHUT DOWN";
        case Action::CloseSettings: return "DONE";
        case Action::Lead: return "LEAD";
        case Action::KeepTake: return "KEEP";
        case Action::DiscardTake: return "DISCARD";
        case Action::CloseSampling:
        case Action::CloseRecording: return "DONE";
        case Action::RecAdds: return "ADD";
        case Action::RecReplaces: return "REPLACE";
        case Action::OpenSounds: return "SOUNDS";
        case Action::CancelEngine: return "CANCEL";
        case Action::MoreKnobs: return "MORE KNOBS";
        case Action::UndoTrackSound: return "UNDO";
        case Action::RedoTrackSound:
        case Action::RedoChange: return "REDO";
        case Action::DoubleSteps: return "DOUBLE";
        case Action::ClearNotes: return "CLEAR";
        case Action::ClearTrack: return "THIS TRACK";
        case Action::ClearTracks: return "ALL TRACKS";
        case Action::KeepNotes: return "CANCEL";
        case Action::RecordSample: return "RECORD";
        case Action::FxClouds: return "CLOUDS";
        case Action::FxDelay: return "DELAY";
        case Action::FxMaster: return "MASTER";
        case Action::FxPump: return "PUMP";
        case Action::StartLesson: return "START";
        case Action::CloseLearn: return "DONE";
        case Action::ShowStep: return "SHOW ME";
        case Action::SkipStep: return "SKIP";
        case Action::RestartLesson: return "START OVER";
        case Action::EndLesson: return "END LESSON";
        case Action::CopySound:
        case Action::None:
        case Action::Count: break;
    }
    return "";
}

}  // namespace

bool HasOwnActions(Overlay overlay) { return &PageOf(overlay, View::Sound) != &kDefault; }

bool HasShiftActions(Overlay overlay, View view) {
    for (const Action action : PageOf(overlay, view).shifted)
        if (action != Action::None) return true;
    return false;
}

Action ActionOf(Overlay overlay, View view, int key, bool shift) {
    const Page& page = PageOf(overlay, view);
    return (shift && HasShiftActions(overlay, view) ? page.shifted : page.plain)[key & (kActionKeys - 1)];
}

Action ClearKey(int key) {
    static constexpr Action kKeys[kActionKeys] = {Action::ClearTrack, Action::ClearTracks, Action::None, Action::KeepNotes};
    return kKeys[key & (kActionKeys - 1)];
}

Action LessonKey(int key) { return kLesson[key & (kActionKeys - 1)]; }

bool AllowedInLesson(Action action, int lesson) {
    switch (action) {
        case Action::NewProject:
        case Action::ShowVersions:
        case Action::OpenVersion:
        case Action::RenameProject:
        case Action::DeleteProject: return false;
        case Action::OpenProject: return lesson == 0;  // which is about opening one
        default: return true;
    }
}

// Notes or automation in any pattern of a track. -1: of any track.
static bool AnyNotes(const UiState& s, int track) {
    for (int t = 0; t < kNumTracks; ++t)
        if ((track < 0 || track == t) && s.bank.filledMask[t] != 0) return true;
    return false;
}

ActionKey ActionKeyOf(const UiState& s, int key) {
    ActionKey k;
    const bool lesson = s.learn.On() && s.learn.keys;
    k.action = lesson                          ? LessonKey(key)
               : s.asked == Action::AskClear ? ClearKey(key)
                                             : ActionOf(s.overlay, s.view, key, s.shiftHeld);
    if (k.action == Action::MoreKnobs && !HasSecondPage(s.engine)) k.action = Action::None;
    std::snprintf(k.name, sizeof k.name, "%s", NameOf(k.action));
    bool works = k.action != Action::None, on = false;
    switch (k.action) {
        case Action::None:
        case Action::Count:
        case Action::AskClear:
        case Action::KeepNotes:
        case Action::CopySound:
        case Action::BackToFiles:
        case Action::OpenSounds:
        case Action::CancelEngine:
        case Action::RecordSample:
        case Action::TestTone:
        case Action::ShutDown:
        case Action::CloseSettings:
        case Action::CloseSampling:
        case Action::CloseRecording:
        case Action::CloseStrip:
        case Action::CloseAutomation:
        case Action::CloseLearn:
        case Action::SkipStep:
        case Action::RestartLesson:
        case Action::EndLesson: break;
        case Action::StartLesson: on = true; break;
        case Action::ShowStep: on = true, works = s.learn.phase == LearnState::Phase::Do; break;
        case Action::DefaultSettings: works = !s.device.settings.Same({}); break;
        case Action::KeepTake: works = on = sampling::StateOf(s).take == SamplingState::Take::Taken; break;
        case Action::DiscardTake: {
            const SamplingState::Take take = sampling::StateOf(s).take;
            works = take != SamplingState::Take::None && take != SamplingState::Take::Saving;
            break;
        }
        case Action::ClearKnob:
        case Action::ClearKnobs: works = LockedSlots(theme::PatternOf(s).tracks[s.track]) != 0; break;
        case Action::UndoChange: works = s.bank.undoCount > 0; break;
        case Action::UseSound: {
            const BrowserState& b = sampler::StateOf(s).browser;
            // A file is loaded at once. A sound that is only tried out waits, and its key blinks.
            const bool other = b.rowCount > 0 && b.selectedRow >= 0 && b.selectedRow < b.rowCount && !b.rows[b.selectedRow].mark;
            works = b.tab == BrowserState::Files ? b.count > 0 : b.pending || other;
            if (b.tab != BrowserState::Files && b.pending) return k.state = ActionKey::Asks, k;
            break;
        }
        case Action::SaveSound: works = sampler::StateOf(s).browser.canSave; break;
        case Action::UndoSound: works = sampler::StateOf(s).browser.canUndo; break;
        case Action::CloseSounds: break;
        case Action::FavouriteSound: {
            const BrowserState& b = sampler::StateOf(s).browser;
            // Saved sounds are on MINE anyway, and the voices of a bank have to be saved.
            works = b.tab != BrowserState::Files && b.count > 0 && b.canFavourite;
            on = works && b.favourite;
            break;
        }
        case Action::DeleteSound: {
            const BrowserState& b = sampler::StateOf(s).browser;
            works = b.tab == BrowserState::Mine && b.count > 0 && b.mine;
            break;
        }
        case Action::Engine: on = s.overlay == Overlay::Engines; break;
        case Action::MoreKnobs: on = s.soundPage == 1; break;
        case Action::UndoTrackSound: works = s.bank.soundUndoCount > 0; break;
        case Action::RedoTrackSound: works = s.bank.soundRedoCount > 0; break;
        case Action::RedoChange: works = s.bank.redoCount > 0; break;
        case Action::DoubleSteps: works = theme::PatternOf(s).tracks[s.track].length * 2 <= kSeqSteps; break;
        case Action::ClearNotes: {
            SeqTrackPattern tried = theme::PatternOf(s).tracks[s.track];
            works = ClearNotes(tried) || AnyNotes(s, -1);  // without notes here it asks about the others
            break;
        }
        case Action::ClearTrack: works = AnyNotes(s, s.track); break;
        case Action::ClearTracks: works = AnyNotes(s, -1); break;
        case Action::FxClouds:
            on = s.fxPage < mix::kDelayPage;
            if (on) std::snprintf(k.name, sizeof k.name, "CLOUDS %d", s.fxPage + 1);
            break;
        case Action::FxDelay: on = s.fxPage == mix::kDelayPage; break;
        case Action::FxMaster: on = s.fxPage == mix::kReturnsPage; break;
        case Action::FxPump: on = s.fxPage == mix::kPumpPage; break;
        case Action::Play: on = theme::Playing(s); break;
        case Action::Lead: on = s.brain.leading; break;
        case Action::RecAdds: on = !s.recReplaces; break;
        case Action::RecReplaces: on = s.recReplaces; break;
        // One press is enough: the page shows what it does, and it is used while playing.
        case Action::RestoreSnapshot: works = on = snapshot::Moved(s) > 0; break;
        case Action::RestoreTrack: works = snapshot::MovedOnTrack(s, s.track) > 0; break;
        case Action::NewSnapshot: works = snapshot::Differs(s); break;
        case Action::KeepKnobs: break;
        case Action::Mute:
            on = s.muted;
            if (on) std::snprintf(k.name, sizeof k.name, "MUTED");
            break;
        case Action::SavePattern: works = TrackPatternHasSteps(theme::PatternOf(s).tracks[s.track]); break;
        case Action::LoadPattern:
        case Action::ShowExport:
        case Action::ExportMidi:
        case Action::ExportStems:
        case Action::CloseExport: break;
        case Action::OpenProject:
        case Action::SaveProject:
        case Action::MakeBundle:
        case Action::SaveAsNew:
        case Action::NewProject:
        case Action::ShowVersions:
        case Action::OpenVersion:
        case Action::RenameProject:
        case Action::DeleteProject: {
            const ProjectState& p = sampler::StateOf(s).project;
            works = p.status != ProjectState::Status::Loading && p.status != ProjectState::Status::Saving &&
                    p.status != ProjectState::Status::Bundling && p.status != ProjectState::Status::Renaming &&
                    p.status != ProjectState::Status::Deleting;
            if (k.action == Action::OpenProject || k.action == Action::RenameProject ||
                k.action == Action::DeleteProject)
                works = works && p.count > 0;
            if (k.action == Action::ShowVersions) works = works && p.hasVersions;
            if (k.action == Action::OpenVersion) {
                const VersionState& v = sampler::StateOf(s).versions;
                works = works && v.selected < v.count && v.rows[v.selected].good;
            }
            break;
        }
        case Action::NameOk:
        case Action::NameSpace:
        case Action::NameDelete: {
            const NameState& n = sampler::StateOf(s).naming;
            works = !n.busy;
            if (k.action == Action::NameOk) works = on = works && n.text[0] != 0;
            if (k.action == Action::NameSpace) works = works && NameLength(n) < kNameChars;
            if (k.action == Action::NameDelete) works = works && n.place > 0;
            break;
        }
        case Action::NameCancel: break;
        case Action::CopyStep:
        case Action::ClearStep: {
            const SeqStep& step = theme::PatternOf(s).tracks[s.track].steps[s.selectedStep & (kSeqSteps - 1)];
            works = StepUsed(step);
            break;
        }
        case Action::PasteStep: works = s.stepCopied; break;
        case Action::CloseStep: works = !s.stepHeld; break;  // the pad closes the page
        case Action::StoreScene: works = !SceneIsWhatPlays(s.bank, s.bank.editScene & 7, s.mutedTracks); break;
        case Action::CopyScene:
            works = (s.bank.sceneFilledMask >> (s.bank.editScene & 7) & 1) != 0 && FreeSceneForCopy(s.bank) >= 0;
            break;
        case Action::ClearScene: works = (s.bank.sceneFilledMask >> (s.bank.editScene & 7) & 1) != 0; break;
        case Action::PlaySong:
            on = s.bank.songChain;
            if (on) std::snprintf(k.name, sizeof k.name, "SONG ON");
            break;
        case Action::AllOn: works = (s.mutedTracks | s.soloTracks) != 0 || s.waiting.Any(); break;
        case Action::ChangeNow: on = !s.mixAtBar; break;
        case Action::ChangeNextBar: on = s.mixAtBar; break;
        case Action::UseFile:
        case Action::SkipFile:
        case Action::SkipAllFiles: {
            const MissingState& m = sampler::StateOf(s).missing;
            works = m.count > 0 && (k.action == Action::SkipAllFiles || !m.loading);
            if (k.action == Action::UseFile) on = works;
            break;
        }
        case Action::CopyPatternOnly: on = s.copy.what == CopyWhat::Pattern; break;
        case Action::CopySoundOnly: on = s.copy.what == CopyWhat::Sound; break;
        case Action::CopyBoth: on = s.copy.what == CopyWhat::Both; break;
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
