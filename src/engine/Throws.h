// The momentary effects on the 16 pads while PERFORM is held, on two pages. The list of them, which the screens use
// too, and the ones that work on a mix. AudioCore does the rest on each track.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/Config.h"
#include "engine/Smoother.h"

namespace monad {

// In pad order, from the bottom left.
enum ThrowId : uint8_t {
    kStutter4, kStutter8, kStutter16, kStutter32,
    kLowPassThrow, kHighPassThrow, kOctaveDown, kOctaveUp,
    kDrumBreak, kBitcrush, kFreezeThrow, kDelayThrow,
    kStutter8T, kStutter16T, kSoloThrow, kCloudsThrow,
    // The second page: the lower two rows for the drum tracks, the upper two for the rest.
    kDrumThrows, kRestThrows = kDrumThrows + 8,
    kNumThrows = kRestThrows + 8
};
constexpr int kThrowPads = 16, kThrowPages = kNumThrows / kThrowPads;
enum GroupThrow : uint8_t { kTapeStop, kReverse, kGateChop, kGroupRepeat, kGroupLowPass, kGroupHighPass, kGroupCrush, kCut };
const char* ThrowName(int id);
constexpr bool IsStutter(int id) { return id <= kStutter32 || id == kStutter8T || id == kStutter16T; }
// What the touch strip does once PERFORM was tapped. The first choice opens and closes the filters of all tracks from the
// middle. The others are effects of the pads, for as long as a finger is there, and its place is their amount.
constexpr int kNumStripEffects = 10;
constexpr int kStripEffects[kNumStripEffects] = {-1, kLowPassThrow, kHighPassThrow, kBitcrush, kDelayThrow,
                                                 kStutter4, kStutter8, kStutter16, kStutter32, kCloudsThrow};
const char* StripEffectName(int choice);
float StutterSteps(int id);  // length of a repeat in sixteenth notes

// What MasterThrows does for one of the two groups: bits of ThrowId, and these.
constexpr uint32_t kTapeBit = 1u << 16, kReverseBit = 1u << 17, kGateBit = 1u << 18, kCutBit = 1u << 19;
uint32_t GroupHeld(uint32_t held, int group);

// Effects that were recorded: what is held at each step, over and over while the sequencer plays. One lane for the
// whole project.
constexpr int kLaneSteps = 64;
struct ThrowLane {
    uint8_t length = 0;  // 0 = nothing recorded, else 1..kLaneSteps
    uint8_t drums = 0;   // tracks of the lower half of the second page, bit per track
    uint8_t tracks[kThrowPads] = {};  // of the effects that are for some tracks only
    uint32_t held[kLaneSteps] = {};   // bit per ThrowId
    uint8_t amount[kLaneSteps] = {};  // 0..255

    uint32_t At(uint32_t step) const { return length > 0 ? held[step % length] : 0u; }
    uint32_t Any() const;  // every effect that is in it somewhere
    // tracks is ignored for the effects that do not need it.
    void Record(uint32_t step, int id, uint8_t tracksOf, float amount01);
    bool Remove(int id);  // false if it was not in it. The last one empties the lane
};
bool operator==(const ThrowLane& a, const ThrowLane& b);
constexpr bool ThrowNeedsTracks(int id) {
    return id == kDrumBreak || id == kSoloThrow || id == kDelayThrow || id == kCloudsThrow;
}

constexpr float kThrowAmount = 0.7f;  // where the strip starts. Effects without a sweep are complete here
float ThrowStrength(float amount01);  // 0..1, for those
float ThrowLowPassHz(float amount01);
float ThrowHighPassHz(float amount01);

class MasterThrows {
public:
    MasterThrows();
    void SetHeld(uint32_t held);  // bit per ThrowId of the first page, or GroupHeld
    void SetAmount(float amount01) { amount_ = amount01; }
    void Clear();  // cheap: the old sound is skipped, not erased

    // One control block in place. samplesPerStep is a sixteenth note. position is how far the sequencer has
    // played, in samples, or negative if it is stopped.
    void Process(float mix[2][kControlFrames], double samplesPerStep, double position);

private:
    static constexpr int kMaxRepeat = kSampleRate;  // a quarter note at 60 BPM
    static constexpr int kSize = kMaxRepeat + int(kControlFrames);

    struct Fade {  // in and out of an effect without a click
        float wet = 0.0f;
        bool Idle(bool on) const { return !on && wet <= 0.0f; }
        float Step(bool on);
    };
    struct Filter {
        Fade fade;
        Smoother sweep;
        float low[2] = {}, band[2] = {};
    };

    void Stutter(float mix[2][kControlFrames], double samplesPerStep, double position);
    void Sweep(float mix[2][kControlFrames], Filter& filter, bool on, bool highPass);
    void Crush(float mix[2][kControlFrames], bool on);
    void Tape(float mix[2][kControlFrames], bool on);
    void Reverse(float mix[2][kControlFrames], bool on, double samplesPerStep, double position);
    void Gate(float mix[2][kControlFrames], bool on, double samplesPerStep, double position);
    void Cut(float mix[2][kControlFrames], bool on);

    uint32_t held_ = 0;
    float amount_ = kThrowAmount;

    // What was heard. While stuttering, that is the repeat itself, so the loop never runs out.
    std::vector<float> memory_[2];
    int write_ = 0, valid_ = 0;
    int rate_ = -1;    // the ThrowId that repeats or is about to
    bool newRate_ = false;
    int length_ = 0;   // of the running repeat, 0 = none
    int next_ = 0, wait_ = 0;  // another length, and the samples until it starts on the beat
    int at_ = 0;       // position in the repeat
    Fade stutter_;

    Filter lowPass_, highPass_;

    Fade crush_;
    float hold_[2] = {}, holdClock_ = 0.0f;

    Fade tape_, reverse_, gate_, cut_;
    float tapeSpeed_ = 1.0f, tapeLag_ = 0.0f;  // samples behind
    float gateGain_ = 1.0f;
    double freeClock_ = 0.0;  // samples, for the beat while the sequencer is stopped
};

}  // namespace monad
