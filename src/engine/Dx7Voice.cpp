#include "engine/Dx7Voice.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <new>

#include "engine/Params.h"

// Keep all MSFA headers isolated to this translation unit because synth.h defines global N, min, and max.
#include "synth.h"
#include "controllers.h"
#include "dx7note.h"
#include "exp2.h"
#include "freqlut.h"
#include "lfo.h"
#include "patch.h"
#include "pitchenv.h"
#include "sin.h"

extern char epiano[];  // Built-in Rhodes patch from MSFA's synth_unit.cc.

namespace monad {

static_assert(N == 64, "MSFA block size N must be 64");

namespace {

constexpr float kSilence = 0.0001f;  // -80 dB
constexpr float kMaxBend = 14.0f;    // an octave from the pads plus the strip
constexpr int kMinActiveBlocks = 6;
constexpr int kSilentHoldBlocks = 38;  // ~50 ms at 64-sample blocks / 48 kHz
// MSFA's synth_unit shifts >> 4 and clips at +/-(1 << 24), making +/-(1 << 28) full scale.
constexpr float kMsfaScale = 1.0f / float(1 << 28);

// Bitmask of carrier operators (bits 0..5 correspond to ops[0]..ops[5] with (flags & 7) == OUT_BUS_ADD).
constexpr uint8_t kCarrierMask[32] = {
    0x28, 0x28, 0x24, 0x24, 0x2a, 0x2a, 0x28, 0x28,
    0x28, 0x24, 0x24, 0x28, 0x28, 0x28, 0x28, 0x20,
    0x20, 0x20, 0x26, 0x34, 0x36, 0x2e, 0x36, 0x3e,
    0x3e, 0x34, 0x34, 0x29, 0x3a, 0x39, 0x3e, 0x3f,
};

int ClampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

}  // namespace

struct Dx7Voice::Impl {
    struct Voice {
        Dx7Note note{};
        uint8_t midiNote = 0;
        bool active = false;
        bool held = false;
        int minBlocks = 0;
        int silentBlocks = 0;
        uint32_t age = 0;
    };

    Voice voices[kDx7Voices] = {};
    alignas(16) char basePatch[156] = {};
    alignas(16) char patch[156] = {};
    alignas(16) float blockOut[N] = {};
    Lfo lfo{};
    Controllers controllers{};
    size_t blockRead = N;
    uint32_t ageCounter = 0;
};

Dx7Voice::~Dx7Voice() {
    static_assert(sizeof(Impl) <= kImplSize, "kImplSize too small for Dx7Voice::Impl");
    static_assert(alignof(Impl) <= 16, "Dx7Voice::Impl alignment exceeds 16");
    if (impl_ != nullptr) {
        impl_->~Impl();
        impl_ = nullptr;
    }
}

void Dx7Voice::Init(float sampleRate) {
    static std::once_flag once;
    std::call_once(once, [sr = double(sampleRate)] {
        Freqlut::init(sr);
        Exp2::init();
        Tanh::init();
        Sin::init();
        Lfo::init(sr);
        PitchEnv::init(sr);
    });

    if (impl_ != nullptr) {
        impl_->~Impl();
        impl_ = nullptr;
    }
    impl_ = new (implStorage_) Impl();

    char packed[kDx7PatchBytes];
    if (custom_) {
        LimitDx7Patch(patch_);
        std::memcpy(packed, patch_.bytes, sizeof packed);
    } else {
        std::memcpy(packed, epiano, sizeof packed);
    }
    UnpackPatch(packed, impl_->basePatch);
    std::memset(&impl_->controllers, 0, sizeof(impl_->controllers));
    impl_->controllers.values_[kControllerPitch] = 0x2000;
    impl_->lfo.reset(impl_->basePatch + 137);

    algo_ = 4.0f / 31.0f;
    ratio_ = 0.50f;
    index_ = 0.50f;
    feedback_ = 6.0f / 7.0f;
    decay_ = 0.55f;
    pitchBend_ = 0.0f;
    RebuildPatch();
}

void Dx7Voice::RebuildPatch() {
    if (impl_ == nullptr) return;

    std::memcpy(impl_->patch, impl_->basePatch, 156);
    const int algo = Dx7AlgoIndex(algo_);
    impl_->patch[134] = char(algo);
    impl_->patch[135] = char(Dx7FeedbackIndex(feedback_));

    const float ratioMult = Dx7RatioMult(ratio_);
    const uint8_t carriers = kCarrierMask[algo];

    for (int op = 0; op < 6; ++op) {
        const int off = op * 21;
        const bool isCarrier = (carriers & (1u << op)) != 0;
        if (!isCarrier) {
            // Coarse 0 represents 0.5x in the DX7 table; values < 0.75 round back to 0.5x.
            const int baseCoarse = int(uint8_t(impl_->basePatch[off + 18]));
            const float scaledCoarse = (baseCoarse == 0 ? 0.5f : float(baseCoarse)) * ratioMult;
            const int newCoarse =
                scaledCoarse < 0.75f ? 0 : ClampInt(int(std::floor(scaledCoarse + 0.5f)), 1, 31);
            impl_->patch[off + 18] = char(newCoarse);

            const int baseLvl = int(uint8_t(impl_->basePatch[off + 16]));
            const int newLvl = index_ <= 0.5f
                                   ? int(std::floor(float(baseLvl) * index_ * 2.0f + 0.5f))
                                   : int(std::floor(float(baseLvl) + float(99 - baseLvl) *
                                                                         (index_ - 0.5f) * 2.0f +
                                                    0.5f));
            impl_->patch[off + 16] = char(ClampInt(newLvl, 0, 99));
        }

        // Higher DX7 R4 means faster release, so invert decay_ relative to the 0.55 default.
        const int baseR4 = int(uint8_t(impl_->basePatch[off + 3]));
        const int delta = int(std::floor((0.55f - decay_) * 60.0f + 0.5f));
        impl_->patch[off + 3] = char(ClampInt(baseR4 + delta, 0, 99));
    }
}

void Dx7Voice::SetParam(int slot, float value01) {
    const float v = Clamp01(value01);
    switch (slot) {
        case 0: algo_ = v; break;
        case 1: ratio_ = v; break;
        case 2: index_ = v; break;
        case 3: feedback_ = v; break;
        case kDecay: decay_ = v; break;
        default: return;
    }
    RebuildPatch();
}

void Dx7Voice::SetPitchBend(float semitones) {
    pitchBend_ = std::max(-kMaxBend, std::min(kMaxBend, semitones));
    if (impl_ == nullptr) return;
    // MSFA shifts the bend by 9 bits and adds it to a pitch that has 1 << 24 per octave. It does not need the
    // value to fit into MIDI's 14 bits, which would end at 3 semitones.
    constexpr float kPerSemitone = float(1 << 15) / 12.0f;
    impl_->controllers.values_[kControllerPitch] = 0x2000 + int(std::floor(pitchBend_ * kPerSemitone + 0.5f));
}

bool Dx7Voice::IsActive() const {
    if (impl_ == nullptr) return false;
    for (int i = 0; i < kDx7Voices; ++i) {
        if (impl_->voices[i].active) return true;
    }
    return false;
}

void Dx7Voice::NoteOn(uint8_t note, float velocity) {
    if (impl_ == nullptr) return;

    const bool anyActive = IsActive();
    int slot = -1;
    for (int i = 0; i < kDx7Voices; ++i) {
        if (impl_->voices[i].active && impl_->voices[i].midiNote == note) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        for (int i = 0; i < kDx7Voices; ++i) {
            if (!impl_->voices[i].active) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        int oldestReleased = -1;
        int oldestHeld = 0;
        for (int i = 0; i < kDx7Voices; ++i) {
            const Impl::Voice& candidate = impl_->voices[i];
            if (!candidate.held &&
                (oldestReleased < 0 ||
                 int32_t(candidate.age - impl_->voices[oldestReleased].age) < 0)) {
                oldestReleased = i;
            }
            if (int32_t(candidate.age - impl_->voices[oldestHeld].age) < 0) {
                oldestHeld = i;
            }
        }
        slot = oldestReleased >= 0 ? oldestReleased : oldestHeld;
    }

    // Start the first voice immediately at sample 0 instead of finishing an empty block.
    if (!anyActive) {
        impl_->blockRead = N;
    }

    Impl::Voice& v = impl_->voices[slot];
    std::memset(static_cast<void*>(&v.note), 0, sizeof(v.note));
    const int vel = ClampInt(int(std::floor(velocity * 127.0f + 0.5f)), 1, 127);
    v.note.init(impl_->patch, int(note), vel);
    impl_->lfo.keydown();

    v.midiNote = note;
    v.active = true;
    v.held = true;
    v.minBlocks = kMinActiveBlocks;
    v.silentBlocks = 0;
    v.age = ++impl_->ageCounter;
}

void Dx7Voice::NoteOff(uint8_t note) {
    if (impl_ == nullptr) return;
    for (int i = 0; i < kDx7Voices; ++i) {
        Impl::Voice& v = impl_->voices[i];
        if (v.active && v.held && v.midiNote == note) {
            v.held = false;
            v.note.keyup();
        }
    }
}

void Dx7Voice::Process(float* out, size_t frames) {
    if (impl_ == nullptr || !IsActive()) {
        std::memset(out, 0, frames * sizeof(float));
        return;
    }

    size_t written = 0;
    while (written < frames) {
        if (impl_->blockRead >= size_t(N)) {
            const int32_t lfoVal = impl_->lfo.getsample();
            const int32_t lfoDelay = impl_->lfo.getdelay();
            std::memset(impl_->blockOut, 0, sizeof(impl_->blockOut));
            alignas(16) int32_t voiceBuf[N];

            for (int i = 0; i < kDx7Voices; ++i) {
                Impl::Voice& v = impl_->voices[i];
                if (!v.active) continue;

                std::memset(voiceBuf, 0, sizeof(voiceBuf));
                v.note.compute(voiceBuf, lfoVal, lfoDelay, &impl_->controllers);

                float peak = 0.0f;
                for (int s = 0; s < N; ++s) {
                    const float sample = float(voiceBuf[s]) * kMsfaScale;
                    impl_->blockOut[s] += sample;
                    peak = std::fmax(peak, std::fabs(sample));
                }

                if (v.minBlocks > 0) {
                    --v.minBlocks;
                    v.silentBlocks = 0;
                } else if (!v.held && peak < kSilence) {
                    if (++v.silentBlocks >= kSilentHoldBlocks) {
                        v.active = false;
                    }
                } else {
                    v.silentBlocks = 0;
                }
            }
            impl_->blockRead = 0;
        }

        const size_t avail = size_t(N) - impl_->blockRead;
        const size_t take = std::min(frames - written, avail);
        std::memcpy(out + written, impl_->blockOut + impl_->blockRead, take * sizeof(float));
        impl_->blockRead += take;
        written += take;
    }
}

}  // namespace monad
