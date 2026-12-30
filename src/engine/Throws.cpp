#include "engine/Throws.h"

#include <algorithm>
#include <cmath>

namespace monad {

namespace {
constexpr float kFadeStep = 1.0f / 96.0f;  // 2 ms
constexpr int kEdgeIn = 24, kEdgeOut = 64;  // samples. Hide the jump from the end of a repeat to its start
constexpr float kDamping = 0.8f;            // of the sweeps, a little resonance

float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
}  // namespace

const char* ThrowName(int id) {
    static const char* const names[kNumThrows] = {
        "REPEAT 1/4", "REPEAT 1/8", "REPEAT 1/16", "REPEAT 1/32", "LOW PASS", "HIGH PASS", "OCTAVE -", "OCTAVE +",
        "DRUM BREAK", "BITCRUSH", "FREEZE", "DELAY", "REPEAT 1/8T", "REPEAT 1/16T", "SOLO", "CLOUDS",
        "TAPE STOP", "REVERSE", "GATE", "REPEAT 1/16", "LOW PASS", "HIGH PASS", "BITCRUSH", "CUT",
        "TAPE STOP", "REVERSE", "GATE", "REPEAT 1/16", "LOW PASS", "HIGH PASS", "BITCRUSH", "CUT"};
    return names[id >= 0 && id < kNumThrows ? id : 0];
}

const char* StripEffectName(int choice) {
    if (choice <= 0 || choice >= kNumStripEffects) return "ALL FILTERS";
    return ThrowName(kStripEffects[choice]);
}

float StutterSteps(int id) {
    switch (id) {
        case kStutter4: return 4.0f;
        case kStutter8: return 2.0f;
        case kStutter8T: return 4.0f / 3.0f;
        case kStutter16T: return 2.0f / 3.0f;
        case kStutter32: return 0.5f;
        default: return 1.0f;
    }
}

uint32_t ThrowLane::Any() const {
    uint32_t any = 0;
    for (int i = 0; i < length; ++i) any |= held[i];
    return any;
}

void ThrowLane::Record(uint32_t step, int id, uint8_t tracksOf, float amount01) {
    if (length == 0) return;
    if (id >= kDrumThrows) drums = tracksOf;
    else if (ThrowNeedsTracks(id)) tracks[id] = tracksOf;
    held[step % length] |= 1u << id;
    amount[step % length] = uint8_t(Clamp01(amount01) * 255.0f + 0.5f);
}

bool ThrowLane::Remove(int id) {
    if (!(Any() >> id & 1)) return false;
    for (int i = 0; i < kLaneSteps; ++i) {
        held[i] &= ~(1u << id);
        if (held[i] == 0) amount[i] = 0;
    }
    if (id < kThrowPads) tracks[id] = 0;
    if (Any() >> kDrumThrows == 0) drums = 0;
    if (Any() == 0) *this = ThrowLane();
    return true;
}

bool operator==(const ThrowLane& a, const ThrowLane& b) {
    return a.length == b.length && a.drums == b.drums && std::equal(a.tracks, a.tracks + kThrowPads, b.tracks) &&
           std::equal(a.held, a.held + kLaneSteps, b.held) && std::equal(a.amount, a.amount + kLaneSteps, b.amount);
}

uint32_t GroupHeld(uint32_t held, int group) {
    static constexpr uint32_t kBits[8] = {kTapeBit,           kReverseBit,         kGateBit,        1u << kStutter16,
                                          1u << kLowPassThrow, 1u << kHighPassThrow, 1u << kBitcrush, kCutBit};
    uint32_t out = 0;
    for (int i = 0; i < 8; ++i)
        if (held >> ((group == 0 ? kDrumThrows : kRestThrows) + i) & 1) out |= kBits[i];
    return out;
}

float ThrowStrength(float amount) { return std::min(1.0f, Clamp01(amount) / kThrowAmount); }
float ThrowLowPassHz(float amount) { return 20000.0f * std::pow(0.004f, Clamp01(amount)); }  // down to 80 Hz
float ThrowHighPassHz(float amount) { return 20.0f * std::pow(400.0f, Clamp01(amount)); }    // up to 8 kHz

float MasterThrows::Fade::Step(bool on) {
    wet = on ? std::min(1.0f, wet + kFadeStep) : std::max(0.0f, wet - kFadeStep);
    return wet;
}

MasterThrows::MasterThrows() {
    for (auto& m : memory_) m.assign(size_t(kSize), 0.0f);
}

void MasterThrows::SetHeld(uint32_t held) {
    for (int id = 0; id < kThrowPads; ++id)
        if (IsStutter(id) && (held & ~held_) >> id & 1) {  // the newest pad wins
            rate_ = id;
            newRate_ = true;
        }
    held_ = held;
    if (rate_ < 0 || (held >> rate_ & 1)) return;
    rate_ = -1;  // let go. Another one that is still held takes over
    newRate_ = true;
    for (int id = 0; id < kThrowPads; ++id)
        if (IsStutter(id) && held >> id & 1) rate_ = id;
}

void MasterThrows::Clear() {
    held_ = 0;
    valid_ = length_ = next_ = wait_ = at_ = 0;
    rate_ = -1;
    newRate_ = false;
    stutter_ = Fade();
    crush_ = Fade();
    lowPass_ = highPass_ = Filter();
    tape_ = reverse_ = gate_ = cut_ = Fade();
}

void MasterThrows::Process(float mix[2][kControlFrames], double samplesPerStep, double position) {
    Stutter(mix, samplesPerStep, position);
    // While the sequencer is stopped these two count for themselves, from when the pad was hit.
    const double beat = position >= 0.0 ? position : freeClock_;
    if (position >= 0.0 || (reverse_.Idle(held_ & kReverseBit) && gate_.Idle(held_ & kGateBit)))
        freeClock_ = 0.0;
    else
        freeClock_ += double(kControlFrames);
    Reverse(mix, (held_ & kReverseBit) != 0, samplesPerStep, beat);
    Tape(mix, (held_ & kTapeBit) != 0);
    Gate(mix, (held_ & kGateBit) != 0, samplesPerStep, beat);
    Sweep(mix, lowPass_, held_ >> kLowPassThrow & 1, false);
    Sweep(mix, highPass_, held_ >> kHighPassThrow & 1, true);
    Crush(mix, held_ >> kBitcrush & 1);
    Cut(mix, (held_ & kCutBit) != 0);
}

// The last eighth note backwards, again and again on the beat. A smaller amount cuts each one shorter.
void MasterThrows::Reverse(float mix[2][kControlFrames], bool on, double samplesPerStep, double position) {
    if (reverse_.Idle(on)) return;
    const int length = std::min(kMaxRepeat / 2, std::max(4 * kEdgeOut, int(samplesPerStep * 2.0)));
    const int end = std::max(2 * kEdgeOut, int(float(length) * (0.1f + 0.9f * ThrowStrength(amount_))));
    int at = int(std::fmod(position, double(length)));
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = reverse_.Step(on);
        float edge = std::min(1.0f, float(at) / float(kEdgeIn));
        edge = std::min(edge, float(std::max(0, end - at)) / float(kEdgeOut));
        const int lag = 2 * at + 1;  // time goes on while the sound goes back
        int from = write_ - int(kControlFrames) + int(n) - lag;
        while (from < 0) from += kSize;
        for (int c = 0; c < 2; ++c) {
            const float back = lag < valid_ ? memory_[c][size_t(from)] : 0.0f;
            mix[c][n] += (back * edge - mix[c][n]) * wet;
        }
        if (++at >= length) at = 0;
    }
}

// The platter slows down to a stop, which takes longer with a larger amount. Letting go is the way back.
void MasterThrows::Tape(float mix[2][kControlFrames], bool on) {
    if (tape_.Idle(on)) {
        tapeSpeed_ = 1.0f;
        tapeLag_ = 0.0f;
        return;
    }
    const float slower = 1.0f / ((0.15f + 1.35f * Clamp01(amount_)) * float(kSampleRate));
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = tape_.Step(on);
        tapeSpeed_ = std::max(0.0f, tapeSpeed_ - slower);
        tapeLag_ = std::min(float(kSize - 4 * int(kControlFrames)), tapeLag_ + 1.0f - tapeSpeed_);
        const int whole = int(tapeLag_);
        const float part = tapeLag_ - float(whole), gain = std::min(1.0f, tapeSpeed_ * 8.0f);
        int from = write_ - int(kControlFrames) + int(n) - whole;
        while (from < 1) from += kSize;
        for (int c = 0; c < 2; ++c) {
            const float a = memory_[c][size_t(from % kSize)], b = memory_[c][size_t(from - 1)];  // b is older
            const float x = whole + 1 < valid_ ? a + (b - a) * part : 0.0f;
            mix[c][n] += (x * gain - mix[c][n]) * wet;
        }
    }
}

// Sixteenth notes, open for the first half of each.
void MasterThrows::Gate(float mix[2][kControlFrames], bool on, double samplesPerStep, double position) {
    if (gate_.Idle(on)) {
        gateGain_ = 1.0f;
        return;
    }
    const double length = std::max(1.0, samplesPerStep);
    double at = std::fmod(position, length);
    const float closed = 1.0f - ThrowStrength(amount_);
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = gate_.Step(on);
        gateGain_ += ((at < length * 0.5 ? 1.0f : closed) - gateGain_) * 0.03f;  // 0.7 ms
        for (int c = 0; c < 2; ++c) mix[c][n] *= 1.0f + (gateGain_ - 1.0f) * wet;
        if (++at >= length) at -= length;
    }
}

void MasterThrows::Cut(float mix[2][kControlFrames], bool on) {
    if (cut_.Idle(on)) return;
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = cut_.Step(on);
        for (int c = 0; c < 2; ++c) mix[c][n] *= 1.0f - wet;
    }
}

void MasterThrows::Stutter(float mix[2][kControlFrames], double samplesPerStep, double position) {
    if (newRate_) {
        newRate_ = false;
        next_ = 0;
        if (rate_ >= 0) {
            const double length = std::min(double(kMaxRepeat), samplesPerStep * double(StutterSteps(rate_)));
            next_ = std::max(2 * (kEdgeIn + kEdgeOut), int(length + 0.5));
            // Repeats start on the beat. Until then the part that will be repeated is still playing.
            wait_ = position < 0.0 ? 0 : int(length - std::fmod(position, length));
        }
    }
    const bool on = rate_ >= 0;
    if (!on && stutter_.Idle(false)) length_ = 0;
    if (length_ == 0 && next_ == 0 && write_ + int(kControlFrames) <= kSize) {  // only listening
        for (int c = 0; c < 2; ++c) std::copy(mix[c], mix[c] + kControlFrames, &memory_[c][size_t(write_)]);
        write_ = (write_ + int(kControlFrames)) % kSize;
        valid_ = std::min(kSize, valid_ + int(kControlFrames));
        return;
    }

    const int gate = std::max(2 * kEdgeOut, int(float(length_) * (0.1f + 0.9f * ThrowStrength(amount_))));
    for (size_t n = 0; n < kControlFrames; ++n) {
        if (next_ > 0 && wait_-- <= 0) {
            length_ = next_;
            next_ = at_ = 0;
        }
        const bool running = on && length_ > 0;
        if (length_ > 0) {
            const float wet = stutter_.Step(running);
            // The gate belongs to the running length, which may have changed within this block.
            const int end = std::min(gate, length_);
            float edge = std::min(1.0f, float(at_) / float(kEdgeIn));
            edge = std::min(edge, float(std::max(0, end - at_)) / float(kEdgeOut));
            int from = write_ - length_;
            if (from < 0) from += kSize;
            for (int c = 0; c < 2; ++c) {
                const float dry = mix[c][n], again = length_ <= valid_ ? memory_[c][size_t(from)] : 0.0f;
                memory_[c][size_t(write_)] = running ? again : dry;
                mix[c][n] = dry + (again * edge - dry) * wet;
            }
            if (++at_ >= length_) at_ = 0;
        } else {
            for (int c = 0; c < 2; ++c) memory_[c][size_t(write_)] = mix[c][n];
        }
        if (++write_ == kSize) write_ = 0;
        if (valid_ < kSize) ++valid_;
    }
}

// Two integrators, solved without a delay in the loop, so it stays stable while the frequency sweeps.
void MasterThrows::Sweep(float mix[2][kControlFrames], Filter& f, bool on, bool highPass) {
    if (f.fade.Idle(on)) {
        f = Filter();  // the next sweep starts open
        return;
    }
    f.sweep.Set(amount_);
    const float at = f.sweep.Step(0.04f);
    const float hz = highPass ? ThrowHighPassHz(at) : ThrowLowPassHz(at);
    const float g = std::tan(3.14159265f * std::min(hz, 20000.0f) / float(kSampleRate));
    const float a = 1.0f / (1.0f + g * (g + kDamping));
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = f.fade.Step(on);
        for (int c = 0; c < 2; ++c) {
            const float x = mix[c][n];
            const float high = (x - (g + kDamping) * f.band[c] - f.low[c]) * a;
            const float band = g * high + f.band[c], low = g * band + f.low[c];
            f.band[c] = g * high + band;
            f.low[c] = g * band + low;
            mix[c][n] = x + ((highPass ? high : low) - x) * wet;
        }
    }
}

void MasterThrows::Crush(float mix[2][kControlFrames], bool on) {
    if (crush_.Idle(on)) return;
    const float amount = Clamp01(amount_);
    const float slower = 1.0f / (1.0f + 23.0f * amount * amount);  // 48 kHz down to 2 kHz
    const float levels = std::exp2(13.0f - 10.0f * amount);        // 14 bits down to 4
    for (size_t n = 0; n < kControlFrames; ++n) {
        const float wet = crush_.Step(on);
        holdClock_ += slower;
        if (holdClock_ >= 1.0f) {
            holdClock_ -= 1.0f;
            for (int c = 0; c < 2; ++c) {
                const float x = mix[c][n] * levels;
                hold_[c] = float(int(x + (x < 0.0f ? -0.5f : 0.5f))) / levels;
            }
        }
        for (int c = 0; c < 2; ++c) mix[c][n] += (hold_[c] - mix[c][n]) * wet;
    }
}

}  // namespace monad
