// Step sequencer state, Euclidean generator, parameter formatting, and audio-thread clock.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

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

struct SeqStep {
    uint8_t note = 48;
    uint8_t velocity = 108;
    uint8_t prob = 100;
    uint16_t gate = 8;  // 1..kMaxGate
    uint8_t condA = 1; // 1..4 cycle condition numerator
    uint8_t condB = 1; // 1..4 cycle condition denominator (1:1 = always)
    uint8_t ratchet = 1; // 1..4 sub-step triggers
    StepLock locks[kStepLocks];  // the used ones come first
    bool active = false;
    StepTrick trick = StepTrick::None;
};

// Without the locks. Of an empty step nothing is heard.
inline bool SoundsSame(const SeqStep& a, const SeqStep& b) {
    if (!a.active || !b.active) return a.active == b.active;
    return a.note == b.note && a.velocity == b.velocity && a.prob == b.prob && a.gate == b.gate && a.condA == b.condA &&
           a.condB == b.condB && a.ratchet == b.ratchet && a.trick == b.trick;
}

// What a step gets when it is added. played: the note that was played last, or -1. held: what the step has.
inline uint8_t NoteForNewStep(EngineId engine, int played, uint8_t held) {
    if (played >= 0) return uint8_t(played);
    return engine == EngineId::Kit && held == SeqStep{}.note ? uint8_t(36) : held;  // a kit starts with its kick
}

struct SeqTrackPattern {
    SeqStep steps[kSeqSteps];
    uint8_t length = 16;
    uint8_t euclidK = 0;
    uint8_t euclidRotate = 0;
};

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
struct PatternState {
    SeqTrackPattern tracks[kNumTracks];
    float bpm = 124.0f;
    float swing = 0.0f;
    bool playing = false;
    uint32_t revision = 0;
    uint32_t restartCounter = 0;
    uint32_t switchId = 0;  // the last PatternSwitch that is part of this
    uint8_t source[kNumTracks] = {};  // changes when a track gets another pattern, which ends its note
    NoteRepeatState repeat{};
    BrainPlay brain{};
    ThrowLane lane;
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
            for (int t = 0; t < kNumTracks; ++t) {
                ratchetCountdown_[t] *= ratio;
                ratchetPeriod_[t] *= ratio;
            }
        }
        stepSamples_ = stepSamples;

        if (pattern.restartCounter != lastRestartCounter_) {
            lastRestartCounter_ = pattern.restartCounter;
            ReleaseAllTracks(emit);
            globalStep_ = 0;
            stepDisplay_ = 0;
            sampleCursor_ = 0.0;
            nextStepSample_ = 0.0;
        }

        blockStart_ = -1.0;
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
            sampleCursor_ = 0.0;
            nextStepSample_ = 0.0;
        }

        const double blockSteps = double(frames) / stepSamples;  // so a held note follows the tempo
        for (int t = 0; t < kNumTracks; ++t) {
            EndOrphan(pattern, next, t, emit);
            if (activeNote_[t] != 255) {
                gateRemaining_[t] -= blockSteps;
                if (gateRemaining_[t] <= 1e-9) {
                    emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
                    activeNote_[t] = 255;
                    gateRemaining_[t] = 0.0;
                }
            }
            if (ratchetLeft_[t] > 0) {
                ratchetCountdown_[t] -= double(frames);
                if (ratchetCountdown_[t] <= 0.0) {
                    if (activeNote_[t] != 255) {
                        emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
                    }
                    emit(Trigger{uint8_t(t), ratchetNote_[t], ratchetVel_[t], true, nullptr, true, true});
                    activeNote_[t] = ratchetNote_[t];
                    gateRemaining_[t] = ratchetGate_[t];
                    --ratchetLeft_[t];
                    ratchetCountdown_[t] += ratchetPeriod_[t];
                }
            }
        }

        while (sampleCursor_ >= nextStepSample_) {
            stepDisplay_ = globalStep_;
            if (next.id != switchedId_ && int32_t(next.id - pattern.switchId) > 0 && globalStep_ >= next.atStep) {
                switchedId_ = next.id;
                for (int t = 0; t < kNumTracks; ++t) EndOrphan(pattern, next, t, emit);
            }
            if (next.muteId != switchedMuteId_ && globalStep_ >= next.muteAtStep) switchedMuteId_ = next.muteId;
            for (int t = 0; t < kNumTracks; ++t) {
                const SeqTrackPattern& trk = TrackOf(pattern, next, t);
                const int len = std::max(1, std::min(kSeqSteps, int(trk.length)));
                const int s = PlayedStep(t, trk, len);
                const SeqStep& step = trk.steps[s];
                if (step.active) {
                    const uint32_t condB = std::max<uint32_t>(1u, std::min<uint32_t>(4u, step.condB));
                    const uint32_t condA = std::max<uint32_t>(1u, std::min<uint32_t>(condB, step.condA));
                    const uint32_t cycle = globalStep_ / uint32_t(len);
                    const bool condPass = ((cycle % condB) + 1u) == condA;
                    const bool probPass = (step.prob >= 100) || ((NextRand() % 100u) < uint32_t(step.prob));
                    if (condPass && probPass) {
                        if (activeNote_[t] != 255) {
                            emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
                        }
                        float vel = float(step.velocity) / 127.0f;
                        const uint8_t note = Heard(pattern.brain, t, DoTrick(t, step, len, pattern.brain.key, vel));
                        const double length = double(std::max(1, std::min(kMaxGate, int(step.gate)))) / kGateUnits;
                        const int rCount = std::max(1, std::min(4, int(step.ratchet)));
                        emit(Trigger{uint8_t(t), note, vel, true, step.locks});
                        activeNote_[t] = note;
                        noteStep_[t] = uint8_t(s);
                        if (rCount > 1) {
                            const double subPeriod = stepSamples / double(rCount);
                            const double subGate = std::min(length, 0.65 / double(rCount));
                            gateRemaining_[t] = subGate;
                            ratchetLeft_[t] = uint8_t(rCount - 1);
                            ratchetPeriod_[t] = subPeriod;
                            ratchetCountdown_[t] = subPeriod;
                            ratchetGate_[t] = subGate;
                            ratchetNote_[t] = note;
                            ratchetVel_[t] = vel;
                        } else {
                            gateRemaining_[t] = length;
                            ratchetLeft_[t] = 0;
                        }
                    }
                } else if (step.locks[0].slot >= 0) {
                    emit(Trigger{uint8_t(t), 0, 0.0f, false, step.locks, false});
                }
            }
            ++globalStep_;
            nextStepSample_ = double(globalStep_) * stepSamples;
            // Delay odd-numbered 16th steps by up to 50% of a step to add swing.
            if ((globalStep_ & 1u) != 0u) {
                nextStepSample_ += double(swing) * 0.5 * stepSamples;
            }
        }

        blockStart_ = sampleCursor_;
        sampleCursor_ += double(frames);
        position_ = sampleCursor_ / stepSamples;
    }

    // In steps from the first one, without swing. 0 while stopped.
    double Position() const { return position_; }
    uint32_t StepCount() const { return stepDisplay_; }
    bool Playing() const { return wasPlaying_; }
    int Shift(int track) const { return shift_[track]; }  // from the step of the clock to the one that plays
    // Samples from the first step to the start of the last block, without swing. Negative while stopped.
    double BlockStart() const { return blockStart_; }

private:
    bool FromSwitch(const PatternState& pattern, const PatternSwitch& next, int track) const {
        return next.id == switchedId_ && int32_t(next.id - pattern.switchId) > 0 && (next.trackMask >> track & 1);
    }

    // Without tricks that move the playhead, all tracks are where the clock is.
    int PlayedStep(int t, const SeqTrackPattern& trk, int len) {
        const int plain = int(globalStep_ % uint32_t(len));
        bool moves = false;
        for (int i = 0; i < len; ++i) moves |= trk.steps[i].active && MovesPlayhead(trk.steps[i].trick);
        int at = plain;
        if (moves && plain != 0 && headAt_[t] == globalStep_)
            at = head_[t] % len;
        else
            headBack_[t] = false;
        head_[t] = uint8_t((at + (headBack_[t] ? len - 1 : 1)) % len);
        headAt_[t] = globalStep_ + 1;
        shift_[t] = int8_t(at - plain);
        return at;
    }

    // The note that the step plays now. Everything random comes from the same generator as CHANCE.
    uint8_t DoTrick(int t, const SeqStep& step, int len, const BrainKey& key, float& velocity) {
        int note = step.note & 127;
        switch (step.trick) {
            case StepTrick::Octave: {
                const int moved = note + 12 * (int(NextRand() % 3u) - 1);
                if (moved >= 0 && moved <= 127) note = moved;
                break;
            }
            case StepTrick::InKey:
                note = FollowNote(uint8_t(note), {key.root, key.scale, uint8_t(NextRand() % uint32_t(ScaleSize(key.scale)))});
                break;
            case StepTrick::Loudness:
                velocity = std::max(1.0f / 127.0f, std::min(1.0f, velocity * (0.6f + float(NextRand() % 801u) * 0.001f)));
                break;
            case StepTrick::SkipNext: head_[t] = uint8_t((head_[t] + (headBack_[t] ? len - 1 : 1)) % len); break;
            case StepTrick::ToStart: head_[t] = 0; break;
            case StepTrick::TurnBack:
                headBack_[t] = !headBack_[t];
                head_[t] = uint8_t((head_[t] + (headBack_[t] ? 2 * len - 2 : 2)) % len);
                break;
            case StepTrick::None:
            case StepTrick::Count: break;
        }
        return uint8_t(note);
    }

    uint8_t Heard(const BrainPlay& brain, int track, uint8_t note) const {
        if ((brain.tracks >> track & 1) == 0) return note;
        return FollowNote(note, globalStep_ >= brain.nextAt ? brain.next : brain.key);
    }

    // A note can outlast its step by a long time, but not the step itself or the pattern it is in.
    template <typename EmitFn>
    void EndOrphan(const PatternState& pattern, const PatternSwitch& next, int t, EmitFn&& emit) {
        const uint8_t source = FromSwitch(pattern, next, t) ? next.source[t] : pattern.source[t];
        const SeqTrackPattern& trk = TrackOf(pattern, next, t);
        const bool gone = source != source_[t] || noteStep_[t] >= trk.length || !trk.steps[noteStep_[t]].active;
        source_[t] = source;
        if (!gone) return;
        if (activeNote_[t] != 255) emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
        activeNote_[t] = 255;
        gateRemaining_[t] = 0.0;
        ratchetLeft_[t] = 0;
    }

    template <typename EmitFn>
    void ReleaseAllTracks(EmitFn&& emit) {
        for (int t = 0; t < kNumTracks; ++t) {
            if (activeNote_[t] != 255) {
                emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
                activeNote_[t] = 255;
            }
            gateRemaining_[t] = 0;
            ratchetLeft_[t] = 0;
            ratchetCountdown_[t] = 0.0;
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
    uint32_t rngState_ = 0x9E3779B9u;
    double gateRemaining_[kNumTracks]{};  // in steps
    uint8_t noteStep_[kNumTracks]{};      // the step that started the note
    uint8_t source_[kNumTracks]{};
    uint8_t activeNote_[kNumTracks]{};

    uint8_t head_[kNumTracks]{};  // the step that comes next, if the clock is at headAt_ then
    uint32_t headAt_[kNumTracks]{};
    bool headBack_[kNumTracks]{};
    int8_t shift_[kNumTracks]{};
    uint8_t ratchetLeft_[kNumTracks]{};
    double ratchetCountdown_[kNumTracks]{};
    double ratchetPeriod_[kNumTracks]{};
    double ratchetGate_[kNumTracks]{};
    uint8_t ratchetNote_[kNumTracks]{};
    float ratchetVel_[kNumTracks]{};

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
