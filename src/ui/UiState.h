#pragma once
#include <cstdint>

#include "core/Config.h"
#include "engine/AudioCore.h"
#include "engine/Harmony.h"
#include "engine/Macros.h"
#include "engine/Params.h"
#include "engine/Sequencer.h"
#include "engine/Throws.h"
#include "ui/DeviceState.h"
#include "ui/LearnState.h"
#include "ui/SamplerState.h"
#include "ui/SamplingState.h"
#include "ui/SnapshotState.h"

namespace monad {

enum class View : int { Sound, Seq, Sampler, Mix };
enum class Overlay : uint8_t { None = 0, Pad = 1, Transport = 2, Pattern = 3, Browser = 4, File = 5, Macro = 6, Step = 7, Song = 8,
                               Versions = 9, Name = 10,
                               Mute = 11, Solo = 12,  // only while their button is held
                               Snapshot = 13, Automation = 14,
                               Copy = 15, Erase = 16,  // only while their button is held
                               Missing = 17,
                               NoCard = 18,  // a message, see ui/MessageView.h
                               Export = 19,    // a part of FILE
                               Settings = 20,
                               Goodbye = 21,  // a message too
                               Arpeggio, Sampling, Engines, Learn,
                               StripEffects, Recording };
constexpr int kNumOverlays = int(Overlay::Recording) + 1;
// What the last message says: still at it, all work is in its project, it is kept beside it, or it is lost.
enum class Goodbye : uint8_t { Wait, Saved, Kept, Lost };
// < and > turn the pages where the steps of a longer pattern can be seen, on the pads or on the screen. Everywhere
// else, and with SHIFT, they are the octave.
// On SEQ, up and down on the 4D encoder go through the rows that are drawn there. Elsewhere they change the octave.
inline bool UpAndDownAreTracks(View view, Overlay overlay) { return view == View::Seq && overlay == Overlay::None; }

// In MIX / FX turning the 4D encoder goes along the tracks, as they lie there, and its sides through the effects.
inline bool SidesAreEffects(View view, Overlay overlay) { return view == View::Mix && overlay == Overlay::None; }

inline bool ArrowsTurnPages(View view, Overlay overlay, PadMode pads, int pages) {
    const bool shown = overlay == Overlay::Step || overlay == Overlay::Automation ||
                       (overlay == Overlay::None && view == View::Seq);
    return pages > 1 && (shown || pads == PadMode::Step);
}
// Of the keys above the right screen, see ui/Actions.h.
enum class Action : uint8_t {
    None, Play, Engine, Mute, OpenProject, SaveProject, MakeBundle, SaveAsNew, MixPatterns,
    CopyStep, PasteStep, ClearStep, CloseStep,
    SavePattern, LoadPattern, ShowExport, ExportMidi, ExportStems, CloseExport,
    StoreScene, CopyScene, ClearScene, PlaySong,
    NewProject, ShowVersions, OpenVersion, BackToFiles,
    AllOn, ChangeNow, ChangeNextBar,
    RenameProject, DeleteProject, NameOk, NameSpace, NameDelete, NameCancel,
    RestoreSnapshot, RestoreTrack, NewSnapshot, KeepKnobs,
    ClearKnob, ClearKnobs, UndoChange, CloseAutomation, CloseStrip,
    CopyPatternOnly, CopySoundOnly, CopyBoth,  // what the page of DUPLICATE copies to a group
    CopySound,                                 // not a key: a group button waits for its second press
    UseFile, SkipFile, SkipAllFiles,
    UseSound, SaveSound, UndoSound, CloseSounds, FavouriteSound, DeleteSound,
    TestTone, DefaultSettings, ShutDown, CloseSettings,
    KeepTake, DiscardTake, CloseSampling,
    RecAdds, RecReplaces, CloseRecording,
    Lead,  // the pads choose the chord that the tracks follow
    OpenSounds, MoreKnobs, UndoTrackSound, RedoTrackSound, DoubleSteps, ClearNotes, RedoChange, RecordSample,
    AskClear,  // not a key: CLEAR was held, and the keys ask what to empty
    ClearTrack, ClearTracks, KeepNotes,
    FxClouds, FxDelay, FxMaster, FxPump, CancelEngine,
    StartLesson, CloseLearn, ShowStep, SkipStep, RestartLesson, EndLesson,  // LEARN
    Count
};

// Changes to MUTE and SOLO that wait for the next bar: which tracks, and what they will be.
struct MixWait {
    uint8_t muteMask = 0, muteValue = 0, soloMask = 0, soloValue = 0;

    bool Any() const { return (muteMask | soloMask) != 0; }
    uint8_t Muted(uint8_t muted) const { return uint8_t((muted & ~muteMask) | (muteValue & muteMask)); }
    uint8_t Solo(uint8_t solo) const { return uint8_t((solo & ~soloMask) | (soloValue & soloMask)); }
};

// What a group button copies while DUPLICATE is held.
enum class CopyWhat : uint8_t { Pattern, Sound, Both };

struct CopyState {
    CopyWhat what = CopyWhat::Pattern;
    uint8_t changes = 0;  // bit per track: its group button would change something
    int8_t asks = -1;     // the track whose sound is only replaced after a second press
};

// Which knob of the track an encoder turns. Some engines have a second page of them on the left of the SOUND view.
inline int SoundSlot(View view, EngineId engine, int soundPage, int encoder) {
    const bool second = view == View::Sound && HasSecondPage(engine) && soundPage == 1 && encoder < 4;
    return second ? kEnvAmt + encoder : encoder;
}

// The knob or fader of a track that ERASE + this knob clears the recording of, -1 if it does nothing of the kind.
// under: the overlay below the page of ERASE.
inline int EraseSlotOf(View view, Overlay under, EngineId engine, int soundPage, int knob) {
    if (under != Overlay::None || view == View::Seq || knob < 0 || knob >= 8) return -1;
    if (view == View::Sampler && engine != EngineId::Sampler && engine != EngineId::SoundFont) return -1;
    if (view != View::Mix) return SoundSlot(view, engine, soundPage, knob);
    constexpr int kMixSlots[4] = {kLockLevel, kLockPan, kFxSend, kLockSendB};
    return knob < 4 ? kMixSlots[knob] : -1;
}

// Bit per track that cannot be heard. SOLO goes before MUTE.
constexpr uint8_t SilentTracks(uint8_t muted, uint8_t solo) { return solo != 0 ? uint8_t(~solo) : muted; }

// Everything the screens depend on. The same state always gives the same pixels.
// Something that was done and has no page of its own to say so. Stands in the title for a moment.
// A track has the letter of its button everywhere. Patterns and scenes have numbers.
inline char TrackLetter(int track) { return char('A' + (track & (kNumTracks - 1))); }

// Pads: what they are now. SongNext and SongNow come from the song itself, see song::NoticeOf.
enum class Notice : uint8_t { None, Saving, Saved, SamePatterns, Marked, Pads, Click, RecMode, AfterEnd, NoNote, SongOff, Octave, Steps,
                              SongNext, SongNow };

struct UiState {
    View view = View::Sound;
    int track = 0;
    EngineId engine = EngineId::DaisyVa;
    EngineId engines[kNumTracks] = {};
    // The page of the engines: opened by holding the 4D encoder, what is marked, and what the track had.
    bool pickHeld = false;
    EngineId pickChoice = EngineId::DaisyVa, pickBefore = EngineId::DaisyVa;
    int touchedEncoder = -1;
    uint16_t padsHeld = 0;  // bit per pad that plays a note
    float params[kNumParams] = {};  // of the selected track
    bool muted = false;
    uint8_t mutedTracks = 0;
    uint8_t soloTracks = 0;
    uint8_t missingTracks = 0;  // wait for a file to be chosen or skipped
    Overlay holding = Overlay::None;  // MUTE or SOLO is down. overlay follows a moment later, or with the first use
    MixWait waiting{};
    bool mixAtBar = false;  // a change from that page waits for the next bar
    float level[kNumTracks] = {}, pan[kNumTracks] = {}, sendB[kNumTracks] = {}, pump[kNumTracks] = {};
    float fx[kNumFxParams] = {};
    bool tracksShown = false;  // SOUND: left or right has just changed the track, so the right screen shows all of them
    int soundPage = 0;  // of the knobs of an engine that has two, 0 or 1
    int fxPage = 0;  // of the MIX / FX view, 0 to kNumFxPages - 1
    PadMode padMode = PadMode::Pad;  // on the Step page that stays open: the one before STEP
    Overlay overlay = Overlay::None;
    bool fixedVel = false;
    float fixedVelocity = 110.0f / 127.0f;
    float padSensitivity = kDefaultPadSensitivity;
    int octave = 2;
    BrainState brain{};
    int selectedStep = 0;
    int newNote = -1;  // that a new step of the track gets. -1: the one it holds
    int seqPage = 0;  // the 16 steps that the step grid, the matrix and the pads show
    bool rec = false;
    bool follow = true;
    bool shiftHeld = false;
    bool shiftPage = false;  // SHIFT was held for a while: the Shift page lies over the pictures of overlay
    bool eraseHeld = false;
    bool noteRepeat = false;
    RepeatRate repeatRate = RepeatRate::Sixteenth;
    float repeatGate = 0.65f;
    float repeatVel = 0.88f;
    ArpSettings arp{};
    StripMode stripMode = StripMode::Pitch;
    int stripEffect = 0;  // of kStripEffects, for StripMode::Perform
    float stripPos = -1.0f;
    bool perform = false;    // the right screen shows the pad effects
    uint32_t throwHeld = 0;  // bit per ThrowId. By a pad or by the lane
    uint8_t throwPage = 0;
    float throwAmount = kThrowAmount;
    float masterVolume = 1.0f;
    uint8_t transportFocus = 0;
    bool lockActive = false;
    KnobState stored{}, knobs{};  // what LOCK kept and what the knobs are now, while lockActive
    int snapshotRow = 0;          // where the list of the Snapshot page was moved to
    bool eventsMode = false;  // knobs lock to the selected step, and its page stays open
    bool stepHeld = false;    // a step pad is held, which does the same until it is let go
    bool stepCopied = false;
    bool automation = false;  // AUTO records knobs into the steps while the sequencer plays
    bool stepFull = false;    // the last knob or note found no room in a step
    uint8_t click = 1;        // see DeviceSettings
    bool recReplaces = false;
    int8_t pickedNote = -1;   // the note of the selected step that the knobs of the Step page change, or -1 for all
    bool dupHeld = false;
    int autoSlot = 0;  // the knob that the Automation page is about, see automation::ShownSlot
    CopyState copy{};
    Overlay under = Overlay::None;  // what a page of a held button lies on
    MacroState macros{};
    float macroKnobs[kMacroTargets] = {};  // positions of the knobs the selected macro moves
    Action asked = Action::None;  // destroys something, and waits for a second press
    Notice notice = Notice::None;
    int noticeScene = 0;  // of SamePatterns: the scene that was copied
    int noticeMark = 0;   // of Marked: its number
    bool canMark = false;  // SHIFT + SETTINGS keeps a picture of the screens
    DeviceState device{};
    Goodbye goodbye = Goodbye::Wait;
    PatternBankSummary bank{};
    const PatternState* pattern = nullptr;
    const SamplerState* sampler = nullptr;
    const SamplingState* sampling = nullptr;
    const AudioSnapshot* audio = nullptr;
    LearnState learn;
    bool learnBlink = false;  // the lit half of the blinking that says what comes next
};

// A lesson waits for this, and it is lit right now. The screens and the lights of the controller blink together.
inline bool LearnLit(const UiState& s) { return s.learnBlink && s.learn.phase == LearnState::Phase::Do; }

inline bool LocksKnobs(const UiState& s) { return s.eventsMode || s.stepHeld; }
// The Step page that stays open: a pad gives the step its note.
inline bool PadsChoose(const UiState& s) { return s.eventsMode && s.overlay == Overlay::Step; }

// Some step of the selected track locks this knob. slot: a ParamSlot or LockSlot.
inline bool Automated(const UiState& s, int slot) {
    return s.pattern && slot >= 0 && (LockedSlots(s.pattern->tracks[s.track]) >> slot & 1) != 0;
}

// Far enough apart to be told from each other at a glance. Red is left out: it means recording.
constexpr uint32_t kTrackColors[kNumTracks] = {0x38B8FF, 0xFF8838, 0xA888FF, 0x38E090,
                                               0xFFD038, 0xFF68B0, 0x5878FF, 0x30E0D0};

}  // namespace monad
