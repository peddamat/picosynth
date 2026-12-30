// Step sequencer state, Euclidean generator, parameter formatting, and audio-thread clock.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "core/Config.h"
#include "engine/Harmony.h"
#include "engine/Params.h"
#include "engine/Throws.h"

namespace monad {

constexpr int kSeqSteps = 64;   // a power of two
constexpr int kPageSteps = 16;  // what the pads and the step grid show at a time
constexpr int kPatternSlots = 4;
constexpr int kNumScenes = 8;
constexpr float kSeqMinBpm = 60.0f;
constexpr float kSeqMaxBpm = 200.0f;
constexpr float kSeqMaxSwing = 0.75f;

enum class QuantizeMode : uint8_t {
    Off = 0,
    Bar = 1,
    Half = 2,
    Quarter = 3,
    Count = 4
};

// Changes that wait start at a multiple of this. Without waiting, only the song asks, and it moves on at a bar.
constexpr uint32_t QuantizeSteps(QuantizeMode mode) {
    return mode == QuantizeMode::Quarter ? 4u : mode == QuantizeMode::Half ? 8u : 16u;
}

struct SceneSlot {
    uint8_t mutedMask = 0;
    uint8_t patternIdx[kNumTracks] = {};
    uint8_t bars = 4;
    bool inChain = true;
};
constexpr int kMaxSceneBars = 64;  // on the knob. A project file can have up to 255
SceneSlot EmptyScene();
bool SceneUsed(const SceneSlot& scene);  // differs from an empty one
// Moves a scene to another place, and the ones between make room. Returns where the scene that was at `index` is now.
void MoveScene(SceneSlot (&scenes)[kNumScenes], int from, int to);
int MovedScene(int index, int from, int to);

// How two patterns of a track, a and b, become one. Notes: the steps of a with the notes of b. Steps and Bars: turn by
// turn. Merge: a, and b where a has nothing. Either: steps that only one of them has.
enum class WeaveMode : uint8_t { Notes, Steps, Bars, Merge, Either, Count };

struct PatternBankSummary {
    uint8_t activePat[kNumTracks] = {};
    int8_t queuedPat[kNumTracks] = {-1, -1, -1, -1, -1, -1, -1, -1};
    uint8_t filledMask[kNumTracks] = {};
    uint8_t activeScene = 0;
    int8_t queuedScene = -1;
    QuantizeMode quantize = QuantizeMode::Bar;
    bool songChain = false;
    uint8_t dupTarget = 1;
    WeaveMode weave = WeaveMode::Notes;
    float mutateAmount = 0.25f;
    uint8_t undoCount = 0, redoCount = 0;  // changes of the selected track that can be taken back, or done again
    uint8_t noteUndoCount = 0, noteRedoCount = 0;  // notes of its last recording
    uint8_t soundUndoCount = 0, soundRedoCount = 0;  // the same for its sound
    bool canPaste = false;                 // a copied pattern that is not the same as this one
    uint8_t sceneFilledMask = 0x0F;
    uint8_t sceneInSong = 0x0F;  // one bit per scene
    uint8_t editScene = 0;       // the one that the knobs of the Song page change
    uint32_t sceneStartStep = 0;  // when the active one started
    uint8_t sceneBars[kNumScenes] = {4, 4, 4, 4, 4, 4, 4, 4};
    uint8_t sceneMuted[kNumScenes] = {};  // bit per track
    uint8_t scenePattern[kNumScenes][kNumTracks] = {};
    uint64_t stepMask[kNumTracks][kPatternSlots] = {};  // the active steps of every pattern
    uint8_t pages[kNumTracks][kPatternSlots] = {};      // how many pages of steps it has
};

enum class RepeatRate : uint8_t {
    Quarter = 0,
    Eighth = 1,
    EighthTriplet = 2,
    Sixteenth = 3,
    SixteenthTriplet = 4,
    ThirtySecond = 5,
    Count = 6
};

enum class StripMode : uint8_t {
    Pitch = 0,
    Mod = 1,
    Perform = 2,
    Notes = 3,
    Count = 4
};

// What a step can lock: the 8 parameters of the track, then its mixer.
enum LockSlot { kLockLevel = kNumParams, kLockPan, kLockSendB, kNumLockSlots };
constexpr int kStepLocks = 4;

struct StepLock {
    int8_t slot = -1;   // -1 = none, else a ParamSlot or LockSlot
    uint8_t value = 0;  // 0..255 -> 0.0..1.0
    float Value01() const { return float(value) / 255.0f; }
};

constexpr int kGateUnits = 16;      // note lengths are held in sixteenths of a step
constexpr int kMaxNoteSteps = 64;   // the longest note, which may be longer than its pattern
constexpr int kMaxGate = kMaxNoteSteps * kGateUnits;

// Something that a step does when it plays, on top of its note. The last three move the playhead of the track, which is
// back in time with the others when the pattern starts again.
enum class StepTrick : uint8_t { None, Octave, InKey, Loudness, SkipNext, ToStart, TurnBack, Count };
const char* StepTrickName(StepTrick trick);
constexpr bool MovesPlayhead(StepTrick trick) { return trick >= StepTrick::SkipNext && trick < StepTrick::Count; }

constexpr int kStepNotes = 4;       // that a step can hold
constexpr int kOffsetUnits = 256;   // how far a note is from its step is held in 1/256 of a step
constexpr int kMaxOffset = 176;     // 11/16, where full swing moves two steps apart
struct StepNote {
    uint8_t note = 48;
    uint8_t velocity = 108;
    uint16_t gate = 8;   // 1..kMaxGate
    int16_t offset = 0;  // -kMaxOffset..kMaxOffset, as it was played
};

// The first note is part of the step itself, because most steps have only that one. See NoteAt.
struct SeqStep : StepNote {
    StepNote more[kStepNotes - 1];
    uint8_t extra = 0;  // how many of them are used
    uint8_t prob = 100;
    uint8_t condA = 1; // 1..4 cycle condition numerator
    uint8_t condB = 1; // 1..4 cycle condition denominator (1:1 = always)
    uint8_t ratchet = 1; // 1..4 sub-step triggers
    StepLock locks[kStepLocks];  // the used ones come first
    bool active = false;
    StepTrick trick = StepTrick::None;
};
static_assert(sizeof(SeqStep) == 40, "each edit copies 512 of them");

inline int NoteCount(const SeqStep& step) { return 1 + std::min(kStepNotes - 1, int(step.extra)); }
inline StepNote& NoteAt(SeqStep& step, int i) { return i == 0 ? static_cast<StepNote&>(step) : step.more[i - 1]; }
inline const StepNote& NoteAt(const SeqStep& step, int i) {
    return i == 0 ? static_cast<const StepNote&>(step) : step.more[i - 1];
}
bool SameNotes(const SeqStep& a, const SeqStep& b);
void SetNote(SeqStep& step, int note);                    // instead of all that the step has
bool AddNote(SeqStep& step, const StepNote& note);        // in place of the same note. False if the step is full
bool RemoveNote(SeqStep& step, int note);                 // not the last one. False if it stays
bool TransposeNotes(SeqStep& step, int semitones);        // all or none, so a chord keeps its shape
// Turning a knob changes all notes by the same amount, until one of them is at its limit.
void ChangeVelocity(SeqStep& step, int by);
void ChangeGate(SeqStep& step, int positions);  // of the NOTE LENGTH knob
void ChangeOffset(SeqStep& step, int by);

// What the knobs show of a step: the lowest note, and the largest value where its notes differ. picked: which note the
// knobs are about, or -1 for all of them.
struct ShownNote : StepNote {
    int count = 1;  // of the notes this stands for
    bool mixedVelocity = false, mixedGate = false, mixedOffset = false;
};
ShownNote Shown(const SeqStep& step, int picked = -1);
inline bool IsPicked(const SeqStep& step, int picked) {
    return step.active && step.extra > 0 && picked >= 0 && picked < NoteCount(step);
}

// What a step gets when it is added. played: the note that was played last, or -1. held: what the step has.
inline uint8_t NoteForNewStep(EngineId engine, int played, uint8_t held) {
    if (played >= 0) return uint8_t(played);
    return engine == EngineId::Kit && held == SeqStep{}.note ? uint8_t(36) : held;  // a kit starts with its kick
}

// The note for a step that is added. One that was played replaces a chord from before, otherwise the step keeps it.
inline void GiveNote(SeqStep& step, EngineId engine, int played) {
    const uint8_t note = NoteForNewStep(engine, played, step.note);
    if (played >= 0 || note != step.note) {
        step.note = note;
        step.extra = 0;
    }
}

struct SeqTrackPattern {
    SeqStep steps[kSeqSteps];
    uint8_t length = 16;
    uint8_t euclidK = 0;
    uint8_t euclidRotate = 0;
    uint8_t tight = 0;    // percent, from as played to all notes on the grid
    bool overlap = true;  // a note rings on when a later step plays, on engines that play several notes
};

// Whether a note goes on when a later step plays. These two engines have a single voice.
inline bool RingsOn(const SeqTrackPattern& pattern, EngineId engine) {
    return pattern.overlap && engine != EngineId::DaisyVa && engine != EngineId::Plaits;
}

// The notes of held pads one after the other, at the rate of NOTE REPEAT. And how the notes of a chord are spread when
// a pad plays them all.
enum class ArpOrder : uint8_t { Up, Down, UpDown, Random, Played, Count };
constexpr int kMaxArpOctaves = 4;
constexpr int kMaxStrumMs = 80;  // from one note to the next
struct ArpSettings {
    bool on = false;
    ArpOrder order = ArpOrder::Up;
    uint8_t octaves = 1;  // 1..kMaxArpOctaves
    bool hold = false;    // goes on after the pads were let go
    uint8_t strumMs = 0;
    bool strumDown = false;  // the highest note first
    uint8_t unused[2] = {};  // 8 bytes, so std::atomic needs no lock
};
bool operator==(const ArpSettings& a, const ArpSettings& b);
inline bool operator!=(const ArpSettings& a, const ArpSettings& b) { return !(a == b); }
const char* ArpOrderName(ArpOrder order);
// The note that the arpeggio plays at a step, counted from its start.
uint8_t ArpNote(const uint8_t* notes, int count, const ArpSettings& arp, uint32_t step);

constexpr int kRepeatNotes = 8;  // as many as a track holds at once
struct NoteRepeatState {
    bool enabled = false;
    RepeatRate rate = RepeatRate::Sixteenth;
    float gate = 0.65f;
    float velocity = 0.88f;
    uint8_t track = 0;
    uint8_t noteCount = 0;
    uint8_t notes[kRepeatNotes] = {};  // in the order they were played
    ArpSettings arp;
};

// The key that patterns are heard in. The patterns themselves keep their notes.
struct BrainPlay {
    uint8_t tracks = 0;  // bit per track that follows
    BrainKey key;
    BrainKey next;                 // takes over at nextAt, exactly on the step
    uint32_t nextAt = UINT32_MAX;  // never
};

// Plain-data pattern snapshot shared from UI/input to the audio thread via Snapshot<PatternState>.
// Notes that were recorded and are still to come, because the pad was hit early. They were just heard, so they do not
// play once. They travel with the pattern that has them, so there is no moment with only one of the two.
struct PlayedByHand {
    static constexpr int kNotes = 16;
    struct Note {
        uint32_t step = 0;  // since PLAY
        uint8_t track = 0, note = 0;
        bool on = false;
    };
    Note notes[kNotes];
    uint8_t next = 0;

    void Add(uint32_t step, int track, int note) {
        notes[next] = {step, uint8_t(track), uint8_t(note), true};
        next = uint8_t((next + 1) % kNotes);
    }
    bool Has(uint32_t step, int track, int note) const {
        for (const Note& n : notes)
            if (n.on && n.step == step && n.track == track && n.note == note) return true;
        return false;
    }
};

struct PatternState {
    SeqTrackPattern tracks[kNumTracks];
    float bpm = 124.0f;
    float swing = 0.0f;
    bool playing = false;
    uint32_t revision = 0;
    uint32_t restartCounter = 0;
    uint8_t countIn = 0;    // steps that are counted before the first one, when it starts
    uint32_t switchId = 0;  // the last PatternSwitch that is part of this
    uint8_t source[kNumTracks] = {};  // changes when a track gets another pattern, which ends its note
    NoteRepeatState repeat{};
    BrainPlay brain{};
    ThrowLane lane;
    PlayedByHand played;  // counts from the last start, so PLAY and RESTART empty it
};

// Patterns that take over at a step that has not come yet. The input thread hands them over ahead of time, because
// it only notices a step after the step has started. The audio thread switches exactly there and plays these until a
// PatternState with the same switchId arrives.
struct PatternSwitch {
    uint32_t id = 0;  // counts up, 0 = never used
    uint32_t atStep = 0;
    uint8_t trackMask = 0;  // which tracks change
    bool setMutes = false;
    uint8_t muted = 0;  // what is silent from then on, with solo taken into account
    SeqTrackPattern tracks[kNumTracks];
    uint8_t source[kNumTracks] = {};  // as PatternState has it once the switch is part of it
    // Mutes that wait for their bar. Apart from the patterns, which can switch at an earlier step.
    uint32_t muteId = 0;  // counts up when they change
    uint32_t muteAtStep = UINT32_MAX;
    uint8_t silent = 0;  // what is silent from then on, with solo taken into account
};

// Pages of a pattern. Its last page may be partly beyond its length. Steps after the end cannot be selected.
inline int PageCount(const SeqTrackPattern& track) {
    return (std::max(1, std::min(kSeqSteps, int(track.length))) + kPageSteps - 1) / kPageSteps;
}
inline int SelectableSteps(const SeqTrackPattern& track) { return std::max(1, std::min(kSeqSteps, int(track.length))); }

const StepLock* FindLock(const SeqStep& step, int slot);  // null if there is none
bool SetLock(SeqStep& step, int slot, float value01);     // false if the step already has 4 other locks
bool ClearLock(SeqStep& step, int slot);                  // false if there was none
void ClearLocks(SeqStep& step);
int LockCount(const SeqStep& step);
bool SameLocks(const SeqStep& a, const SeqStep& b);
inline bool StepUsed(const SeqStep& step) { return step.active || step.locks[0].slot >= 0; }
void ClearStep(SeqStep& step);  // keeps its note, velocity and length for the next time
uint16_t LockedSlots(const SeqTrackPattern& track);  // bit per slot that some step within the length locks
const char* LockName(EngineId engine, int slot);

void InitDefaultPatterns(PatternState& state);
void ApplyEuclidean(SeqTrackPattern& track);
void MutatePattern(SeqTrackPattern& track, float amount, uint32_t& rngState);
const char* WeaveModeName(WeaveMode mode);
void WeavePatterns(const SeqTrackPattern& a, const SeqTrackPattern& b, SeqTrackPattern& dst,
                   WeaveMode mode = WeaveMode::Notes);
bool TrackPatternHasSteps(const SeqTrackPattern& track);
bool HasTiming(const SeqTrackPattern& track);  // a note that is not on its step

const char* QuantizeModeName(QuantizeMode q);
const char* RepeatRateName(RepeatRate rate);
double RepeatRateSteps(RepeatRate rate);
const char* StripModeName(StripMode mode);

// Plays the pattern twice in one pass. Returns false if there is no room for that.
bool DoublePattern(SeqTrackPattern& track);

bool SamePattern(const SeqTrackPattern& a, const SeqTrackPattern& b);  // all 64 steps, also those beyond the length
// These return false if there is nothing to change.
bool NudgePattern(SeqTrackPattern& track, int steps);  // +1 or -1. What falls off one end comes back in at the other
bool TransposePattern(SeqTrackPattern& track, int semitones);  // all notes or none, so the intervals stay
bool ClearNotes(SeqTrackPattern& track);                       // the locks stay, and still move their knobs
bool ClearAllLocks(SeqTrackPattern& track);

// In which passes of the pattern a step plays: always, 1 of 2, 2 of 2, 1 of 4 to 4 of 4.
constexpr int kNumConditions = 7;
int ConditionOf(const SeqStep& step);  // 0 for one that is not in the list
void SetCondition(SeqStep& step, int condition);
constexpr int kMaxRatchet = 4;

const char* SeqParamName(int slot);
// The positions of the NOTE knob: fine up to one step, then quarters of a step, then whole steps.
constexpr int kGatePositions = 88;
int GateAt(int position);
int GatePosition(int gate);  // the nearest
float BpmEncoderValue(const PatternState& pattern);
void FormatSeqParam(int slot, const PatternState& pattern, int track, int selectedStep, char* text, size_t size);
void FormatNoteName(uint8_t note, EngineId engine, char* text, size_t size);
float SeqEncoderValue(int slot, const PatternState& pattern, int track, int selectedStep);

const char* TransportOverlayParamName(int slot);
float TransportOverlayEncoderValue(int slot, const PatternState& pattern, float masterVolume, bool follow,
                                   StripMode stripMode);
void FormatTransportOverlayParam(int slot, const PatternState& pattern, float masterVolume, bool follow,
                                 StripMode stripMode, char* text, size_t size);

// It has what plays now, so storing would change nothing.
bool SceneIsWhatPlays(const PatternBankSummary& bank, int scene, uint8_t mutedTracks);
// An unused scene for a copy of the chosen one, the nearest after it if there is one. -1: all are in use.
int FreeSceneForCopy(const PatternBankSummary& bank);

// The knobs of the Song page. The PATTERN page has the PatternOverlay ones.
enum SceneKnob {
    kSceneSelect, kSceneBars, kSceneInSong, kSceneQuantize, kSceneTrack, kScenePattern, kSceneMuted, kSceneMove
};
const char* SceneParamName(int slot);
float SceneEncoderValue(int slot, const PatternBankSummary& bank, int track);
void FormatSceneParam(int slot, const PatternBankSummary& bank, int track, char* text, size_t size);
const char* PatternOverlayParamName(int slot);
float PatternOverlayEncoderValue(int slot, const PatternState& pat, const PatternBankSummary& bank, int track);
void FormatPatternOverlayParam(int slot, const PatternState& pat, const PatternBankSummary& bank, int track,
                               char* text, size_t size);

// Sample-accurate drift-free step clock driven from the audio thread (no allocation or locks).
class Sequencer {
public:
    struct Trigger {
        uint8_t track;
        uint8_t note;
        float velocity;
        bool noteOn;
        const StepLock* locks = nullptr;  // kStepLocks of them, only valid during the call
        bool hasNote = true;              // false: only the locks of a step without a note
        bool again = false;               // another hit of a step with REPEATS, which keeps the locks of the step
    };

    Sequencer() { Reset(); }

    void Reset();

    static constexpr int kSounding = 16;  // notes of a track, more than any engine plays

    // Bit per track with an engine that plays only one note. There a note always ends the one before it, and of a chord
    // the last note is played.
    void SetOneVoice(uint8_t tracks) { oneVoice_ = tracks; }

    // The pattern that plays on a track: the one of the switch between its step and its PatternState.
    const SeqTrackPattern& TrackOf(const PatternState& pattern, const PatternSwitch& next, int track) const {
        return FromSwitch(pattern, next, track) ? next.tracks[track] : pattern.tracks[track];
    }
    uint32_t SwitchedId() const { return switchedId_; }  // of the last switch that took place
    uint32_t SwitchedMuteId() const { return switchedMuteId_; }

    template <typename EmitFn>
    void AdvanceBlock(const PatternState& pattern, size_t frames, EmitFn&& emit) {
        static const PatternSwitch none;
        AdvanceBlock(pattern, none, frames, emit);
    }

    template <typename EmitFn>
    void AdvanceBlock(const PatternState& pattern, const PatternSwitch& next, size_t frames, EmitFn&& emit) {
        const float bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pattern.bpm));
        const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern.swing));
        const double stepSamples = double(kSampleRate) * 60.0 / (double(bpm) * 4.0);

        // Clock-synced Note Repeat runs independently of sequencer playback.
        AdvanceRepeat(pattern.repeat, stepSamples, frames, emit);

        // The clock counts samples since the first step. At another tempo those stand for another number of steps,
        // so the count is converted. Otherwise the next step waits for everything played so far at the new tempo.
        if (stepSamples != stepSamples_ && stepSamples_ > 0.0) {
            const double ratio = stepSamples / stepSamples_;
            sampleCursor_ *= ratio;
            nextStepSample_ *= ratio;
            for (int t = 0; t < kNumTracks; ++t)
                for (int i = 0; i < waitingCount_[t]; ++i) waiting_[t][i].due *= ratio, waiting_[t][i].period *= ratio;
        }
        stepSamples_ = stepSamples;

        if (pattern.restartCounter != lastRestartCounter_) {
            lastRestartCounter_ = pattern.restartCounter;
            ReleaseAllTracks(emit);
            wasPlaying_ = false;
        }

        blockStart_ = -1.0;
        beat_ = -1;
        position_ = 0.0;
        if (!pattern.playing) {
            if (wasPlaying_) ReleaseAllTracks(emit);
            wasPlaying_ = false;
            globalStep_ = 0;
            stepDisplay_ = 0;
            sampleCursor_ = 0.0;
            nextStepSample_ = 0.0;
            return;
        }

        if (!wasPlaying_) {
            wasPlaying_ = true;
            globalStep_ = 0;
            stepDisplay_ = 0;
            // Before the first step nothing is due, so the count is only a clock that starts earlier.
            sampleCursor_ = -double(pattern.countIn) * stepSamples;
            nextStepSample_ = 0.0;
            nextBeat_ = -int(pattern.countIn / 4);
            counting_ = pattern.countIn > 0;
            began_ = !counting_;
        }

        const double blockSteps = double(frames) / stepSamples;  // so a held note follows the tempo
        for (int t = 0; t < kNumTracks; ++t) {
            EndOrphan(pattern, next, t, emit);
            EndNotes(t, emit, [&](Sounding& note) { return (note.left -= blockSteps) <= 1e-9; });
            StartDue(t, TrackOf(pattern, next, t), emit);
        }

        while (sampleCursor_ >= nextStepSample_) {
            counting_ = false;
            began_ = true;
            stepDisplay_ = globalStep_;
            if (next.id != switchedId_ && int32_t(next.id - pattern.switchId) > 0 && globalStep_ >= next.atStep) {
                switchedId_ = next.id;
                for (int t = 0; t < kNumTracks; ++t) EndOrphan(pattern, next, t, emit);
            }
            if (next.muteId != switchedMuteId_ && globalStep_ >= next.muteAtStep) switchedMuteId_ = next.muteId;
            for (int t = 0; t < kNumTracks; ++t) {
                const SeqTrackPattern& trk = TrackOf(pattern, next, t);
                const uint8_t source = SourceOf(pattern, next, t);
                // Decided early, but then another pattern was chosen at the last moment: that one plays.
                if (!early_[t].decided || early_[t].source != source) Decide(pattern, trk, source, t, emit);
                early_[t].decided = false;
                shift_[t] = nextShift_[t];
                StartDue(t, trk, emit);
            }
            ++globalStep_;
            nextStepSample_ = double(globalStep_) * stepSamples;
            // Delay odd-numbered 16th steps by up to 50% of a step to add swing.
            if ((globalStep_ & 1u) != 0u) {
                nextStepSample_ += double(swing) * 0.5 * stepSamples;
            }
        }

        if (sampleCursor_ >= nextStepSample_ - kMaxLead * stepSamples)
            for (int t = 0; t < kNumTracks; ++t) DecideEarly(pattern, next, t, emit);

        if (sampleCursor_ >= 0.0) blockStart_ = sampleCursor_;
        const double beatSample = double(nextBeat_) * 4.0 * stepSamples;
        if (sampleCursor_ + double(frames) > beatSample) {
            beat_ = nextBeat_ & 3;
            beatCounts_ = nextBeat_ < 0;
            beatOffset_ = int(std::max(0.0, beatSample - sampleCursor_));
            ++nextBeat_;
        }
        sampleCursor_ += double(frames);
        position_ = sampleCursor_ / stepSamples;
    }

    // In steps from the first one, without swing. 0 while stopped, negative while counting in.
    double Position() const { return position_; }
    bool Running() const { return wasPlaying_; }
    bool CountingIn() const { return wasPlaying_ && counting_; }
    // The pattern plays, perhaps only a note that comes before step 1 while it still counts.
    bool Began() const { return wasPlaying_ && began_; }
    int BeatsToGo() const { return CountingIn() ? int(std::ceil(-position_ / 4.0)) : 0; }
    // The beat of its bar that began in the last block, 0 to 3, or -1. And how many frames into the block.
    int Beat() const { return beat_; }
    int BeatOffset() const { return beatOffset_; }
    bool BeatCounts() const { return beatCounts_; }  // it belongs to the count-in
    double SamplesPerStep() const { return stepSamples_ > 0.0 ? stepSamples_ : 6000.0; }
    uint32_t Restart() const { return lastRestartCounter_; }
    uint32_t StepCount() const { return stepDisplay_; }
    bool Playing() const { return wasPlaying_ && !CountingIn(); }
    int Shift(int track) const { return shift_[track]; }  // from the step of the clock to the one that plays
    // Samples from the first step to the start of the last block, without swing. Negative while stopped or counting in.
    double BlockStart() const { return blockStart_; }

private:
    bool FromSwitch(const PatternState& pattern, const PatternSwitch& next, int track) const {
        return next.id == switchedId_ && int32_t(next.id - pattern.switchId) > 0 && (next.trackMask >> track & 1);
    }

    uint8_t SourceOf(const PatternState& pattern, const PatternSwitch& next, int track) const {
        return FromSwitch(pattern, next, track) ? next.source[track] : pattern.source[track];
    }
    static int LengthOf(const SeqTrackPattern& trk) { return std::max(1, std::min(kSeqSteps, int(trk.length))); }

    // Without tricks that move the playhead, all tracks are where the clock is.
    bool Follows(int t, const SeqTrackPattern& trk, int len) const {
        if (globalStep_ % uint32_t(len) == 0 || headAt_[t] != globalStep_) return true;
        for (int i = 0; i < len; ++i)
            if (trk.steps[i].active && MovesPlayhead(trk.steps[i].trick)) return false;
        return true;
    }
    int PlayedStep(int t, const SeqTrackPattern& trk, int len) {
        const int plain = int(globalStep_ % uint32_t(len));
        int at = plain;
        if (Follows(t, trk, len))
            headBack_[t] = false;
        else
            at = head_[t] % len;
        head_[t] = uint8_t((at + (headBack_[t] ? len - 1 : 1)) % len);
        headAt_[t] = globalStep_ + 1;
        nextShift_[t] = int8_t(at - plain);
        return at;
    }

    struct From {     // where a note comes from
        uint32_t at;  // steps since PLAY
        uint8_t step, source;
    };
    struct Waiting {  // a note of a step that was decided, until it starts
        double due, period;  // in samples of the clock. The period is that of REPEATS
        double length;       // in steps
        From from;
        float velocity;
        uint8_t note;
        uint8_t hits;    // how many are left, 0: it is done with
        bool repeated;   // one of them has played
        bool brings;     // the first note of a step brings its locks
        StepLock locks[kStepLocks];
    };
    struct Sounding {
        uint8_t note;
        From from;
        double left;  // in steps
    };
    static constexpr int kWaiting = 16;
    static constexpr double kMaxLead = double(kMaxOffset) / double(kOffsetUnits);

    // How early the first note of a step comes, in steps.
    static double LeadOf(const SeqTrackPattern& trk, const SeqStep& step) {
        int first = 0;
        for (int i = 0; step.active && i < NoteCount(step); ++i) first = std::min(first, int(NoteAt(step, i).offset));
        return double(-first) * Loose(trk) / double(kOffsetUnits);
    }
    static double Loose(const SeqTrackPattern& trk) { return double(100 - std::min(100, int(trk.tight))) * 0.01; }

    // The coming step, as soon as its first note is due. Steps of a track are always decided in order.
    template <typename EmitFn>
    void DecideEarly(const PatternState& pattern, const PatternSwitch& next, int t, EmitFn&& emit) {
        Early& early = early_[t];
        if (early.decided) return;
        const bool switches = next.id != switchedId_ && int32_t(next.id - pattern.switchId) > 0 && globalStep_ >= next.atStep &&
                              (next.trackMask >> t & 1) != 0;
        const SeqTrackPattern& trk = switches ? next.tracks[t] : TrackOf(pattern, next, t);
        // Looking for it takes long when done for each block.
        if (!early.known || early.at != globalStep_ || early.revision != pattern.revision || early.switchId != next.id) {
            const int len = LengthOf(trk);
            const int s = Follows(t, trk, len) ? int(globalStep_ % uint32_t(len)) : head_[t] % len;
            early = {LeadOf(trk, trk.steps[s]), globalStep_, pattern.revision, next.id, 0, true, false};
        }
        if (early.lead <= 0.0 || sampleCursor_ < nextStepSample_ - early.lead * stepSamples_) return;
        early.source = switches ? next.source[t] : SourceOf(pattern, next, t);
        early.decided = true;
        began_ = true;
        Decide(pattern, trk, early.source, t, emit);
        StartDue(t, trk, emit);
    }

    // Whether the step that comes now plays, and what. Its notes then wait for their moment.
    template <typename EmitFn>
    void Decide(const PatternState& pattern, const SeqTrackPattern& trk, uint8_t source, int t, EmitFn&& emit) {
        const int len = LengthOf(trk);
        const int s = PlayedStep(t, trk, len);
        const SeqStep& step = trk.steps[s];
        if (!step.active) {
            if (step.locks[0].slot >= 0) emit(Trigger{uint8_t(t), 0, 0.0f, false, step.locks, false});
            return;
        }
        const uint32_t condB = std::max<uint32_t>(1u, std::min<uint32_t>(4u, step.condB));
        const uint32_t condA = std::max<uint32_t>(1u, std::min<uint32_t>(condB, step.condA));
        const uint32_t cycle = globalStep_ / uint32_t(len);
        const bool condPass = ((cycle % condB) + 1u) == condA;
        const bool probPass = (step.prob >= 100) || ((NextRand() % 100u) < uint32_t(step.prob));
        if (condPass && probPass) TakeNotes(pattern, trk, {globalStep_, uint8_t(s), source}, t);
    }
    bool OneVoice(int t) const { return (oneVoice_ >> t & 1) != 0; }

    template <typename EmitFn, typename Which>
    void EndNotes(int t, EmitFn&& emit, Which&& ends) {
        int kept = 0;
        for (int i = 0; i < soundingCount_[t]; ++i) {
            Sounding& note = sounding_[t][i];
            if (ends(note))
                emit(Trigger{uint8_t(t), note.note, 0.0f, false});
            else
                sounding_[t][kept++] = note;
        }
        soundingCount_[t] = uint8_t(kept);
    }

    // What the step plays, tricks and all.
    void TakeNotes(const PatternState& pattern, const SeqTrackPattern& trk, From from, int t) {
        const SeqStep& step = trk.steps[from.step];
        const int count = NoteCount(step);
        uint8_t notes[kStepNotes];
        float velocities[kStepNotes];
        int order[kStepNotes];  // by their time. Those at the same time stay in the order of the step
        for (int i = 0; i < count; ++i) {
            notes[i] = NoteAt(step, i).note & 127;
            velocities[i] = float(NoteAt(step, i).velocity) / 127.0f;
            int at = i;
            for (; at > 0 && NoteAt(step, order[at - 1]).offset > NoteAt(step, i).offset; --at) order[at] = order[at - 1];
            order[at] = i;
        }
        DoTrick(t, step.trick, LengthOf(trk), pattern.brain.key, notes, velocities, count);
        const int repeats = std::max(1, std::min(4, int(step.ratchet)));
        bool brings = true;
        for (int o = OneVoice(t) ? count - 1 : 0; o < count && waitingCount_[t] < kWaiting; ++o) {
            const StepNote& from1 = NoteAt(step, order[o]);
            const uint8_t note = Heard(pattern.brain, t, notes[order[o]]);
            if (pattern.played.Has(from.at, t, from1.note)) continue;
            bool there = false;  // two notes can become the same one
            for (int i = 0; i < waitingCount_[t]; ++i) there |= waiting_[t][i].from.at == from.at && waiting_[t][i].note == note;
            if (there) continue;
            Waiting& w = waiting_[t][waitingCount_[t]++];
            w.due = nextStepSample_ + double(from1.offset) * Loose(trk) / double(kOffsetUnits) * stepSamples_;
            w.period = stepSamples_ / double(repeats);
            w.length = double(std::max(1, std::min(kMaxGate, int(from1.gate)))) / kGateUnits;
            if (repeats > 1) w.length = std::min(w.length, 0.65 / double(repeats));
            w.from = from;
            w.velocity = velocities[order[o]];
            w.note = note;
            w.hits = uint8_t(repeats);
            w.repeated = false;
            w.brings = std::exchange(brings, false);
            std::copy(step.locks, step.locks + kStepLocks, w.locks);
        }
    }

    // The notes whose moment has come.
    template <typename EmitFn>
    void StartDue(int t, const SeqTrackPattern& trk, EmitFn&& emit) {
        for (int i = 0; i < waitingCount_[t]; ++i) {
            Waiting& w = waiting_[t][i];
            if (w.hits == 0 || w.due > sampleCursor_) continue;
            if (!w.repeated)  // REPEATS of an earlier step do not go on over the next one
                for (int k = 0; k < waitingCount_[t]; ++k)
                    if (waiting_[t][k].repeated && waiting_[t][k].from.at != w.from.at) waiting_[t][k].hits = 0;
            EndNotes(t, emit, [&](const Sounding& note) {
                return note.note == w.note || OneVoice(t) || (!trk.overlap && note.from.at != w.from.at);
            });
            if (soundingCount_[t] == kSounding) {  // the oldest one makes room
                bool oldest = true;
                EndNotes(t, emit, [&](const Sounding&) { return std::exchange(oldest, false); });
            }
            const bool brings = w.brings && !w.repeated;
            emit(Trigger{uint8_t(t), w.note, w.velocity, true, brings ? w.locks : nullptr, true, !brings});
            sounding_[t][soundingCount_[t]++] = {w.note, w.from, w.length};
            w.due = (w.repeated ? w.due : sampleCursor_) + w.period;
            w.repeated = true;
            --w.hits;
        }
        int kept = 0;
        for (int i = 0; i < waitingCount_[t]; ++i)
            if (waiting_[t][i].hits > 0) {
                if (kept != i) waiting_[t][kept] = waiting_[t][i];
                ++kept;
            }
        waitingCount_[t] = uint8_t(kept);
    }

    // A chord rolls the dice once, so it keeps its shape. Everything random comes from the same generator as CHANCE.
    void DoTrick(int t, StepTrick trick, int len, const BrainKey& key, uint8_t* notes, float* velocities, int count) {
        switch (trick) {
            case StepTrick::Octave: {
                const int by = 12 * (int(NextRand() % 3u) - 1);
                bool fits = true;
                for (int i = 0; i < count; ++i) fits &= notes[i] + by >= 0 && notes[i] + by <= 127;
                for (int i = 0; fits && i < count; ++i) notes[i] = uint8_t(notes[i] + by);
                break;
            }
            case StepTrick::InKey: {
                const BrainKey to{key.root, key.scale, uint8_t(NextRand() % uint32_t(ScaleSize(key.scale)))};
                for (int i = 0; i < count; ++i) notes[i] = FollowNote(notes[i], to);
                break;
            }
            case StepTrick::Loudness: {
                const float by = 0.6f + float(NextRand() % 801u) * 0.001f;
                for (int i = 0; i < count; ++i)
                    velocities[i] = std::max(1.0f / 127.0f, std::min(1.0f, velocities[i] * by));
                break;
            }
            case StepTrick::SkipNext: head_[t] = uint8_t((head_[t] + (headBack_[t] ? len - 1 : 1)) % len); break;
            case StepTrick::ToStart: head_[t] = 0; break;
            case StepTrick::TurnBack:
                headBack_[t] = !headBack_[t];
                head_[t] = uint8_t((head_[t] + (headBack_[t] ? 2 * len - 2 : 2)) % len);
                break;
            case StepTrick::None:
            case StepTrick::Count: break;
        }
    }

    uint8_t Heard(const BrainPlay& brain, int track, uint8_t note) const {
        if ((brain.tracks >> track & 1) == 0) return note;
        return FollowNote(note, globalStep_ >= brain.nextAt ? brain.next : brain.key);
    }

    // A note can outlast its step by a long time, but not the step itself or the pattern it is in.
    template <typename EmitFn>
    void EndOrphan(const PatternState& pattern, const PatternSwitch& next, int t, EmitFn&& emit) {
        const uint8_t source = SourceOf(pattern, next, t);
        const SeqTrackPattern& trk = TrackOf(pattern, next, t);
        const auto gone = [&](const From& from) {
            if (early_[t].decided && from.at == globalStep_) return false;  // perhaps of the pattern that comes with this step
            return from.source != source || from.step >= trk.length || !trk.steps[from.step].active;
        };
        EndNotes(t, emit, [&](const Sounding& note) { return gone(note.from); });
        for (int i = 0; i < waitingCount_[t]; ++i)
            if (gone(waiting_[t][i].from)) waiting_[t][i].hits = 0;
    }

    template <typename EmitFn>
    void ReleaseAllTracks(EmitFn&& emit) {
        for (int t = 0; t < kNumTracks; ++t) {
            EndNotes(t, emit, [](const Sounding&) { return true; });
            waitingCount_[t] = 0;
            early_[t] = {};
        }
    }

    template <typename EmitFn>
    void ReleaseRepeatNotes(EmitFn&& emit) {
        for (uint8_t i = 0; i < repeatActiveCount_; ++i) {
            emit(Trigger{repeatActiveTrack_, repeatActiveNotes_[i], 0.0f, false});
        }
        repeatActiveCount_ = 0;
        repeatGateRemaining_ = 0;
    }

    template <typename EmitFn>
    void AdvanceRepeat(const NoteRepeatState& repeat, double stepSamples, size_t frames, EmitFn&& emit) {
        if (!repeat.enabled || repeat.noteCount == 0) {
            if (repeatActiveCount_ > 0) ReleaseRepeatNotes(emit);
            repeatWasActive_ = false;
            repeatCursor_ = 0.0;
            repeatNextSample_ = 0.0;
            return;
        }

        if (!repeatWasActive_) {
            repeatWasActive_ = true;
            repeatStep_ = 0;
            repeatCursor_ = 0.0;
            repeatNextSample_ = 0.0;
        }

        if (repeatActiveCount_ > 0) {
            repeatGateRemaining_ -= int(frames);
            if (repeatGateRemaining_ <= 0) {
                ReleaseRepeatNotes(emit);
            }
        }

        const double period = std::max(double(kControlFrames) * 2.0, stepSamples * RepeatRateSteps(repeat.rate));
        const float gate = std::max(0.1f, std::min(0.95f, repeat.gate));
        const float vel = std::max(0.05f, std::min(1.0f, repeat.velocity));
        const uint8_t held = std::min<uint8_t>(uint8_t(kRepeatNotes), repeat.noteCount);
        const uint8_t count = repeat.arp.on ? uint8_t(1) : held;
        const uint8_t trk = repeat.track & (kNumTracks - 1);

        if (repeatCursor_ >= repeatNextSample_) {
            if (repeatActiveCount_ > 0) ReleaseRepeatNotes(emit);
            repeatActiveTrack_ = trk;
            repeatActiveCount_ = count;
            for (uint8_t i = 0; i < count; ++i) {
                const uint8_t note = uint8_t((repeat.arp.on ? ArpNote(repeat.notes, held, repeat.arp, repeatStep_)
                                                         : repeat.notes[i]) & 127);
                repeatActiveNotes_[i] = note;
                emit(Trigger{trk, note, vel, true});
            }
            repeatGateRemaining_ = std::max(int(kControlFrames), int(period * double(gate)));
            repeatNextSample_ += period;
            if (repeatNextSample_ <= repeatCursor_) repeatNextSample_ = repeatCursor_ + period;
            if (repeat.arp.on && wasPlaying_) {
                // With the patterns, however late the pad was hit. Less than half a step would sound like a stumble.
                double wait = period - std::fmod(sampleCursor_, period);
                if (wait < period * 0.5) wait += period;
                repeatNextSample_ = repeatCursor_ + wait;
            }
            ++repeatStep_;
        }

        repeatCursor_ += double(frames);
    }

    uint32_t NextRand() {
        uint32_t x = rngState_;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rngState_ = x;
        return x;
    }

    bool wasPlaying_ = false;
    uint32_t switchedId_ = 0;  // stays when the sequencer is reset
    uint32_t switchedMuteId_ = 0;
    uint32_t globalStep_ = 0;
    uint32_t stepDisplay_ = 0;
    uint32_t lastRestartCounter_ = 0;
    double stepSamples_ = 0.0;  // at the tempo of the last block
    double sampleCursor_ = 0.0;
    double blockStart_ = -1.0;
    double position_ = 0.0;
    double nextStepSample_ = 0.0;
    int nextBeat_ = 0, beat_ = -1, beatOffset_ = 0;
    bool beatCounts_ = false, counting_ = false, began_ = false;
    uint32_t rngState_ = 0x9E3779B9u;
    uint8_t oneVoice_ = 0;
    Sounding sounding_[kNumTracks][kSounding]{};  // the oldest one first
    uint8_t soundingCount_[kNumTracks]{};
    Waiting waiting_[kNumTracks][kWaiting]{};
    uint8_t waitingCount_[kNumTracks]{};
    struct Early {  // what is known about the coming step
        double lead;
        uint32_t at, revision, switchId;  // what it was found for
        uint8_t source;
        bool known, decided;
    };
    Early early_[kNumTracks]{};

    uint8_t head_[kNumTracks]{};  // the step that comes next, if the clock is at headAt_ then
    uint32_t headAt_[kNumTracks]{};
    bool headBack_[kNumTracks]{};
    int8_t shift_[kNumTracks]{}, nextShift_[kNumTracks]{};

    bool repeatWasActive_ = false;
    double repeatCursor_ = 0.0;
    double repeatNextSample_ = 0.0;
    int repeatGateRemaining_ = 0;
    uint8_t repeatActiveTrack_ = 0;
    uint8_t repeatActiveCount_ = 0;
    uint8_t repeatActiveNotes_[kRepeatNotes]{};
    uint32_t repeatStep_ = 0;  // of the arpeggio
};

}  // namespace monad
