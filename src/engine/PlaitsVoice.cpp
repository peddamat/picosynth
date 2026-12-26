#include "engine/PlaitsVoice.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "engine/Params.h"
#include "plaits/resources.h"
#include "stmlib/utils/buffer_allocator.h"

namespace monad {

static_assert(plaits::kBlockSize == kControlFrames, "Plaits kBlockSize patch must match kControlFrames");

namespace {
constexpr float kSilence = 0.0001f;  // -80 dB
constexpr int kMinActiveBlocks = 24; // clears Plaits' 5-block trigger delay before silence check
constexpr int kSilentHoldBlocks = 150;  // ~50 ms of silence before marking voice idle
constexpr int kChiptuneModel = 7;
constexpr float kChiptuneRelease = 0.1f;  // seconds to fall by 60 dB after a held note is let go

// CHIPTUNE has its own envelope instead of the low-pass gate, and takes its speed from the amount of TIMBRE
// modulation: per sample it falls by 2 * shape * 2^(5 * shape) / 48000. This gives the shape that falls by
// 60 dB in the given time. Left at 0, a note never ends.
float ChiptuneShape(float seconds) {
    const float target = 3.4539f / seconds;  // shape * 2^(5 * shape)
    float low = 0.0f, high = 2.0f;
    for (int i = 0; i < 20; ++i) {
        const float mid = 0.5f * (low + high);
        (mid * std::exp2(5.0f * mid) < target ? low : high) = mid;
    }
    return high;
}

// The string machine and the plucked string come out of Plaits 8 dB or more below the other models. The rest is
// uneven too, but there a change would upset the balance of songs that exist.
constexpr int kStringMachine = 6, kPluckedString = 19;
float ModelGain(int model) { return model == kStringMachine || model == kPluckedString ? 2.5f : 1.0f; }  // 8 dB
}  // namespace

// The patches are packed as in a DX7 bank dump, with the name in the last ten bytes. The patch that
// HARMONICS picks is found the way SixOpEngine does it (without its hysteresis).
bool SixOpPatchName(int model, float harmonics, char name[11]) {
    constexpr int kFirstModel = 2, kModels = 3, kPatchBytes = 128, kNameAt = 118;
    if (model < kFirstModel || model >= kFirstModel + kModels) return false;
    const int patch = std::min(kSixOpPatches - 1, std::max(0, int(harmonics * 1.02f * float(kSixOpPatches))));
    const uint8_t* bytes = plaits::fm_patches_table[model - kFirstModel] + patch * kPatchBytes + kNameAt;
    int length = 0;
    for (int i = 0; i < 10; ++i) {
        const char c = char(bytes[i] & 0x7f);
        name[i] = c >= 32 && c < 127 ? c : ' ';
        if (name[i] != ' ') length = i + 1;
    }
    name[length] = 0;
    return true;
}

void PlaitsVoice::Init(float) {
    std::memset(memory_, 0, sizeof memory_);
    stmlib::BufferAllocator allocator(memory_, sizeof memory_);
    voice_.Init(&allocator);

    std::memset(&patch_, 0, sizeof patch_);
    std::memset(&mod_, 0, sizeof mod_);
    patch_.engine = 8;  // VA
    patch_.note = 45.0f;
    patch_.harmonics = 0.35f;
    patch_.timbre = 0.50f;
    patch_.morph = 0.35f;
    patch_.decay = 0.55f;
    patch_.lpg_colour = 0.5f;
    mod_.trigger_patched = true;

    decay_ = 0.55f;
    velocity_ = 0.8f;
    pitchBend_ = 0.0f;
    lastNote_ = 45;
    held_ = false;
    released_ = false;
    active_ = false;
    retriggerDip_ = false;
    lastTriggerHigh_ = false;
    triggerPulse_ = 0;
    minActiveBlocks_ = 0;
    silentBlocks_ = 0;
    glide_ = 0.0f;
    gliding_ = 45.0f;
    played_ = false;
    if (patched_) tone_.Init(tonePatch_);
}

void PlaitsVoice::NoteOn(uint8_t note, float velocity) {
    lastNote_ = note;
    if (!played_ || GlideSeconds(glide_) <= 0.0f) gliding_ = float(note);
    played_ = true;
    if (patched_) tone_.NoteOn(velocity);
    patch_.note = gliding_ + pitchBend_;
    velocity_ = 0.15f + 0.85f * std::fmin(1.0f, std::fmax(0.0f, velocity));
    if (lastTriggerHigh_) retriggerDip_ = true;
    triggerPulse_ = 2;
    held_ = true;
    released_ = false;
    active_ = true;
    minActiveBlocks_ = kMinActiveBlocks;
    silentBlocks_ = 0;
}

void PlaitsVoice::NoteOff(uint8_t note) {
    if (note != lastNote_) return;
    held_ = false;
    released_ = true;
    tone_.NoteOff();
}

void PlaitsVoice::SetParam(int slot, float v) {
    if (patched_) tone_.SetParam(slot, v);
    if (slot >= 1 && slot <= 3) knobs_[slot - 1] = v;
    switch (slot) {
        case 0: patch_.engine = PlaitsModelIndex(v); break;
        case 1: patch_.harmonics = v; break;
        case 2: patch_.timbre = v; break;
        case 3: patch_.morph = v; break;
        case kDecay: decay_ = v; break;
        case kGlide: glide_ = v; break;
        default: break;
    }
}

void PlaitsVoice::SetPitchBend(float semitones) {
    pitchBend_ = semitones;
    patch_.note = gliding_ + pitchBend_;
}

float PlaitsVoice::Glided() {
    const float target = float(lastNote_);
    if (gliding_ != target) {
        const float seconds = GlideSeconds(glide_);
        gliding_ += (target - gliding_) *
                    (seconds > 0.0f ? 1.0f - std::exp(-3.0f * float(kControlFrames) / (seconds * float(kSampleRate))) : 1.0f);
        if (std::fabs(target - gliding_) < 0.01f) gliding_ = target;
    }
    return gliding_ + pitchBend_;
}

void PlaitsVoice::Process(float* out, size_t frames) {
    if (!active_) {
        std::memset(out, 0, frames * sizeof(float));
        return;
    }
    patch_.note = Glided();
    const bool hold = DecayHolds(decay_);
    Render(frames, hold);

    const float scale = ModelGain(patch_.engine) * (hold ? 1.0f : velocity_) / 32768.0f;
    float peak = 0.0f;
    for (size_t i = 0; i < frames; ++i) {
        const float s = float(frames_[i].out) * scale;
        out[i] = s;
        peak = std::fmax(peak, std::fabs(s));
    }

    if (minActiveBlocks_ > 0) {
        --minActiveBlocks_;
        silentBlocks_ = 0;
    } else if (!held_ && !retriggerDip_ && triggerPulse_ == 0 && peak < kSilence) {
        if (++silentBlocks_ >= kSilentHoldBlocks) active_ = false;
    } else {
        silentBlocks_ = 0;
    }
}

void PlaitsVoice::Render(size_t frames, bool hold) {
    // Hold trigger high while the key is held (needed by 6-OP FM gate), dipping low for one block
    // on retrigger so Plaits always sees a clean rising edge.
    if (retriggerDip_) {
        mod_.trigger = 0.0f;
        retriggerDip_ = false;
    } else if (held_ || triggerPulse_ > 0) {
        mod_.trigger = 1.0f;
        if (triggerPulse_ > 0) --triggerPulse_;
    } else {
        mod_.trigger = 0.0f;
    }
    lastTriggerHigh_ = mod_.trigger > 0.5f;

    mod_.trigger_patched = true;
    if (hold) {
        // HOLD: sustain via Plaits' LPG level input while held, then release cleanly on NoteOff.
        mod_.level_patched = true;
        mod_.level = held_ ? velocity_ : 0.0f;
        patch_.decay = held_ ? 0.35f : 0.12f;
    } else {
        mod_.level_patched = false;
        mod_.level = 0.0f;
        patch_.decay = released_ ? std::fmin(decay_, 0.25f) : decay_;
    }

    // Only for CHIPTUNE: for the other models this amount would sweep TIMBRE at every note.
    patch_.timbre_modulation_amount = 0.0f;
    if (patch_.engine == kChiptuneModel) {
        if (released_)
            patch_.timbre_modulation_amount = ChiptuneShape(hold ? kChiptuneRelease
                                                                 : std::min(kChiptuneRelease, DecaySeconds(decay_)));
        else if (!hold)
            patch_.timbre_modulation_amount = ChiptuneShape(DecaySeconds(decay_));
    }

    voice_.Render(patch_, mod_, frames_, frames);
}

// With a patch. The gate of Plaits stays open until the envelope of ToneStage has closed, but for plucks: there its own
// envelope runs as well.
void PlaitsVoice::ProcessStereo(float* left, float* right, size_t frames) {
    if (!patched_) {
        VoiceEngine::ProcessStereo(left, right, frames);
        return;
    }
    active_ = tone_.Active();
    if (!active_) {
        std::memset(left, 0, frames * sizeof(float));
        std::memset(right, 0, frames * sizeof(float));
        return;
    }
    tone_.Step();
    patch_.note = Glided() + tone_.Pitch();
    float* const knob[3] = {&patch_.harmonics, &patch_.timbre, &patch_.morph};
    for (int n = 0; n < 3; ++n) *knob[n] = shapes::Clamp01(knobs_[n] + tone_.Knob(n));
    // ToneStage ends the note, so Plaits is told that the key is still down.
    const bool struck = tone_.Unit(kToneStruck) > 0.0f, held = held_, released = released_;
    const float velocity = velocity_;
    held_ = !struck || held;
    released_ = false;
    velocity_ = 1.0f;
    Render(frames, !struck);
    velocity_ = velocity;
    held_ = held;
    released_ = released;

    const float scale = ModelGain(patch_.engine) / 32768.0f, aux = tone_.Unit(kToneAux), wide = tone_.Unit(kToneWide);
    for (size_t i = 0; i < frames; ++i) {
        const float a = float(frames_[i].out) * scale, b = float(frames_[i].aux) * scale;
        const float middle = a + (b - a) * aux;
        left[i] = middle + (a - middle) * wide;
        right[i] = middle + (b - middle) * wide;
    }
    tone_.Process(left, right, wide > 0.0f, gliding_, frames);
}

}  // namespace monad
