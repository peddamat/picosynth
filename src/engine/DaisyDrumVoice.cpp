#include "engine/DaisyDrumVoice.h"

#include <cmath>
#include <cstring>

#include "core/Config.h"
#include "engine/Params.h"

namespace monad {

namespace {
constexpr float kSilence = 0.0001f;  // -80 dB
constexpr int kMinActiveBlocks = 8;
constexpr int kSilentHoldBlocks = 150;  // ~50 ms of silence before gating sub-voice off

// Per-sample multiplier to fall by 60 dB in `seconds`.
float DecayCoef(float sampleRate, float seconds) {
    return std::exp(-6.907755f / (sampleRate * std::fmax(0.01f, seconds)));
}
}  // namespace

void DaisyDrumVoice::Init(float sampleRate) {
    sampleRate_ = sampleRate;
    kickVoice_.Init();
    snareVoice_.Init(sampleRate);
    snareDc_.Init(sampleRate);
    hatVoice_.Init();

    snareVoice_.SetSustain(false);

    kick_ = {};
    snare_ = {};
    hat_ = {};

    tune_ = 0.50f;
    decay_ = 0.45f;
    punch_ = 0.60f;
    noise_ = 0.55f;
    kickToneOffset_ = 0.0f;
    snareToneOffset_ = 0.0f;
    hatOpen_ = false;
    ApplyParams();
}

void DaisyDrumVoice::ApplyParams() {
    const float pitch = std::exp2(DrumTuneSemitones(tune_) / 12.0f);

    kickF0_ = 52.0f * pitch / sampleRate_;

    snareVoice_.SetFreq(195.0f * pitch);
    snareVoice_.SetDecay(0.10f + 0.68f * decay_);
    snareVoice_.SetTone(std::fmin(1.0f, 0.20f + 0.70f * punch_ + snareToneOffset_));
    snareVoice_.SetSnappy(0.15f + 0.85f * noise_);
    snare_.envCoef = DecayCoef(sampleRate_, 0.07f + 0.65f * decay_);

    hatF0_ = 207.0f * pitch / sampleRate_;  // puts the six squares where the 808 has them
}

void DaisyDrumVoice::NoteOn(uint8_t note, float velocity) {
    const float vel = std::fmin(1.0f, std::fmax(0.05f, velocity));
    const int pc = int(note) % 12;
    if (pc <= 1) {
        // C, C#: 808 kick (C# slightly brighter click / accent).
        kickToneOffset_ = pc == 1 ? 0.15f : 0.0f;
        kickAccent_ = std::fmin(1.0f, 0.25f + 0.75f * vel + (pc == 1 ? 0.10f : 0.0f));
        ApplyParams();
        kick_.active = true;
        kick_.trig = true;
        kick_.env = 1.0f;
        kick_.envCoef = 1.0f;  // the resonator decays by itself. Only Panic fades it
        kick_.minBlocks = kMinActiveBlocks;
        kick_.silentBlocks = 0;
    } else if (pc <= 4) {
        // D, D#, E: 808 snare (D#/E slightly brighter).
        snareToneOffset_ = pc == 2 ? 0.0f : 0.15f;
        snareVoice_.SetAccent(std::fmin(1.0f, 0.25f + 0.75f * vel));
        ApplyParams();
        snare_.active = true;
        snare_.trig = true;
        snare_.env = 1.0f;
        snare_.minBlocks = kMinActiveBlocks;
        snare_.silentBlocks = 0;
    } else if (pc <= 8) {
        // F..G#: closed hi-hat (retriggers hatVoice_ with short decay, choking any open hat).
        hatOpen_ = false;
        hatAccent_ = std::fmin(1.0f, 0.25f + 0.75f * vel);
        ApplyParams();
        hat_.active = true;
        hat_.trig = true;
        hat_.env = 1.0f;
        hat_.envCoef = 1.0f;
        hat_.minBlocks = kMinActiveBlocks;
        hat_.silentBlocks = 0;
    } else {
        // A..B: open hi-hat.
        hatOpen_ = true;
        hatAccent_ = std::fmin(1.0f, 0.25f + 0.75f * vel);
        ApplyParams();
        hat_.active = true;
        hat_.trig = true;
        hat_.env = 1.0f;
        hat_.envCoef = 1.0f;
        hat_.minBlocks = kMinActiveBlocks;
        hat_.silentBlocks = 0;
    }
}

void DaisyDrumVoice::NoteOff(uint8_t) {}

void DaisyDrumVoice::SetParam(int slot, float v) {
    switch (slot) {
        case 0: tune_ = v; break;
        case 1: decay_ = v; break;
        case 2: punch_ = v; break;
        case 3: noise_ = v; break;
        default: return;
    }
    ApplyParams();
}

// The snare dies away quickly by itself. A long kick or open hat has to be cut.
void DaisyDrumVoice::Panic() { kick_.envCoef = hat_.envCoef = DecayCoef(sampleRate_, 0.02f); }

void DaisyDrumVoice::Process(float* out, size_t frames) {
    std::memset(out, 0, frames * sizeof(float));
    if (!IsActive()) return;

    auto runVoice = [&](SubState& st, float gain, auto&& sampleFn) {
        if (!st.active) return;
        float peak = 0.0f;
        for (size_t i = 0; i < frames; ++i) {
            const float s = sampleFn(st.trig && i == 0) * gain * st.env;
            st.env *= st.envCoef;
            out[i] += s;
            peak = std::fmax(peak, std::fabs(s));
        }
        st.trig = false;
        if (st.minBlocks > 0) {
            --st.minBlocks;
            st.silentBlocks = 0;
        } else if (peak < kSilence) {
            if (++st.silentBlocks >= kSilentHoldBlocks) st.active = false;
        } else {
            st.silentBlocks = 0;
        }
    };

    float kick[kControlFrames] = {};
    if (kick_.active) {
        const float tone = std::fmin(1.0f, 0.08f + 0.45f * punch_ + 0.30f * noise_ + kickToneOffset_);
        kickVoice_.Render(false, kick_.trig, kickAccent_, kickF0_, tone, 0.25f + 0.55f * decay_,
                          0.15f + 0.85f * punch_, 0.30f + 0.70f * punch_, kick, frames);
    }
    size_t at = 0;
    runVoice(kick_, 0.85f, [&](bool) { return kick[at++]; });
    // DcBlock strips DaisySP AnalogSnareDrum's stuck pulse_lp_ DC offset.
    runVoice(snare_, 0.80f, [&](bool trig) { return snareDc_.Process(snareVoice_.Process(trig)); });
    float hat[kControlFrames] = {};
    if (hat_.active) {
        float temp1[kControlFrames], temp2[kControlFrames];
        const float decay = hatOpen_ ? 0.45f + 0.35f * decay_ : 0.05f + 0.30f * decay_;
        hatVoice_.Render(false, hat_.trig, hatAccent_, hatF0_, 0.55f + 0.40f * punch_, decay, 0.15f + 0.85f * noise_,
                         temp1, temp2, hat, frames);
    }
    at = 0;
    runVoice(hat_, 0.65f, [&](bool) { return hat[at++]; });
}

}  // namespace monad
