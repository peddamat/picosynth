#pragma once
#include <cstdint>

#include "core/Config.h"
#include "engine/AudioCore.h"
#include "engine/Harmony.h"
#include "engine/Macros.h"
#include "engine/Params.h"
#include "engine/Sequencer.h"
#include "engine/Throws.h"
#include "ui/SamplerState.h"
#include "ui/SnapshotState.h"

namespace monad {

enum class View : int { Sound, Seq, Sampler, Mix };
enum class Overlay : uint8_t { None = 0, Pad = 1, Transport = 2, Pattern = 3, Browser = 4, File = 5, Macro = 6, Step = 7, Song = 8,
                               Versions = 9, Snapshot = 10 };
// < and > turn the pages where the steps of a longer pattern can be seen, on the pads or on the screen. Everywhere
// else, and with SHIFT, they are the octave.
inline bool ArrowsTurnPages(View view, Overlay overlay, PadMode pads, int pages) {
    const bool shown = overlay == Overlay::Step || (overlay == Overlay::None && view == View::Seq);
    return pages > 1 && (shown || pads == PadMode::Step);
}
// Of the keys above the right screen, see ui/Actions.h.
enum class Action : uint8_t {
    None, Play, Engine, Mute, OpenProject, SaveProject, MakeBundle, SaveAsNew, MixPatterns,
    CopyStep, PasteStep, ClearStep, CloseStep,
    StoreScene, CopyScene, ClearScene, PlaySong,
    NewProject, ShowVersions, OpenVersion, BackToFiles,
    RestoreSnapshot, RestoreTrack, NewSnapshot, KeepKnobs,
    Count
};

// Everything the screens depend on. The same state always gives the same pixels.
struct UiState {
    View view = View::Sound;
    int track = 0;
    EngineId engine = EngineId::DaisyVa;
    EngineId engines[kNumTracks] = {};
    int touchedEncoder = -1;
    float params[kNumParams] = {};  // of the selected track
    bool muted = false;
    uint8_t mutedTracks = 0;
    uint8_t soloTracks = 0;
    float level[kNumTracks] = {}, pan[kNumTracks] = {}, sendB[kNumTracks] = {}, pump[kNumTracks] = {};
    float fx[kNumFxParams] = {};
    int fxPage = 0;  // of the MIX / FX view, 0 to kNumFxPages - 1
    PadMode padMode = PadMode::Pad;  // on the Step page that stays open: the one before STEP
    Overlay overlay = Overlay::None;
    bool fixedVel = false;
    float fixedVelocity = 110.0f / 127.0f;
    int octave = 2;
    BrainState brain{};
    int selectedStep = 0;
    int seqPage = 0;  // the 16 steps that the step grid, the matrix and the pads show
    bool rec = false;
    bool follow = true;
    bool shiftHeld = false;
    bool eraseHeld = false;
    bool noteRepeat = false;
    RepeatRate repeatRate = RepeatRate::Sixteenth;
    float repeatGate = 0.65f;
    float repeatVel = 0.88f;
    StripMode stripMode = StripMode::Pitch;
    float stripPos = -1.0f;
    bool perform = false;    // the right screen shows the pad effects
    uint16_t throwHeld = 0;  // bit per ThrowId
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
    bool stepFull = false;    // the last knob found no room in a step
    bool dupHeld = false;
    MacroState macros{};
    float macroKnobs[kMacroTargets] = {};  // positions of the knobs the selected macro moves
    Action asked = Action::None;  // destroys something, and waits for a second press
    PatternBankSummary bank{};
    const PatternState* pattern = nullptr;
    const SamplerState* sampler = nullptr;
    const AudioSnapshot* audio = nullptr;
};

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
