#include "engine/Sequencer.h"

#include <cstdio>

namespace monad {

namespace {

int ClampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(hi, v));
}

float Clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

}  // namespace

void Sequencer::Reset() {
    wasPlaying_ = false;
    globalStep_ = 0;
    stepDisplay_ = 0;
    lastRestartCounter_ = 0;
    sampleCursor_ = 0.0;
    nextStepSample_ = 0.0;
    rngState_ = 0x9E3779B9u;
    for (int t = 0; t < kNumTracks; ++t) {
        gateRemaining_[t] = 0;
        activeNote_[t] = 255;
        ratchetLeft_[t] = 0;
        ratchetCountdown_[t] = 0.0;
        ratchetPeriod_[t] = 0.0;
        ratchetGate_[t] = 0;
        ratchetNote_[t] = 0;
        ratchetVel_[t] = 0.0f;
    }
    repeatWasActive_ = false;
    repeatCursor_ = 0.0;
    repeatNextSample_ = 0.0;
    repeatGateRemaining_ = 0;
    repeatActiveTrack_ = 0;
    repeatActiveCount_ = 0;
    for (int i = 0; i < 4; ++i) repeatActiveNotes_[i] = 0;
}

void InitDefaultPatterns(PatternState& state) {
    state.playing = false;
    state.bpm = 124.0f;
    state.swing = 0.0f;
    state.revision = 0;
    state.restartCounter = 0;
    state.repeat = NoteRepeatState{};

    for (int t = 0; t < kNumTracks; ++t) {
        SeqTrackPattern& trk = state.tracks[t];
        trk.length = 16;
        trk.euclidK = 0;
        trk.euclidRotate = 0;
        for (int s = 0; s < kSeqSteps; ++s) {
            trk.steps[s] = SeqStep{};
        }
    }

    // Track 0: bass / VA line.
    static constexpr int kBassSteps[6] = {0, 3, 6, 8, 12, 14};
    static constexpr uint8_t kBassNotes[6] = {36, 36, 43, 39, 41, 43};
    for (int i = 0; i < 6; ++i) {
        SeqStep& st = state.tracks[0].steps[kBassSteps[i]];
        st.active = true;
        st.note = kBassNotes[i];
        st.velocity = 110;
    }

    // Track 1: synth / Plaits stabs.
    state.tracks[1].steps[4].active = true;
    state.tracks[1].steps[4].note = 55;
    state.tracks[1].steps[4].velocity = 96;
    state.tracks[1].steps[4].gate = 6;

    state.tracks[1].steps[12].active = true;
    state.tracks[1].steps[12].note = 58;
    state.tracks[1].steps[12].velocity = 96;
    state.tracks[1].steps[12].gate = 6;

    // Track 2: 808 kit matching DaisyDrumVoice MIDI pitch classes.
    static constexpr int kKickSteps[2] = {0, 8};
    for (int s : kKickSteps) {
        state.tracks[2].steps[s].active = true;
        state.tracks[2].steps[s].note = 36;
        state.tracks[2].steps[s].velocity = 118;
    }
    static constexpr int kSnareSteps[2] = {4, 12};
    for (int s : kSnareSteps) {
        state.tracks[2].steps[s].active = true;
        state.tracks[2].steps[s].note = 38;
        state.tracks[2].steps[s].velocity = 118;
    }
    static constexpr int kClosedHatSteps[4] = {2, 6, 10, 14};
    for (int s : kClosedHatSteps) {
        state.tracks[2].steps[s].active = true;
        state.tracks[2].steps[s].note = 42;
        state.tracks[2].steps[s].velocity = 100;
    }
    state.tracks[2].steps[15].active = true;
    state.tracks[2].steps[15].note = 46;
    state.tracks[2].steps[15].velocity = 85;

    // Track 3: Euclidean 5/16 lead with subtle melodic movement.
    static constexpr uint8_t kLeadNotes[kSeqSteps] = {
        60, 62, 63, 65, 67, 63, 60, 65, 67, 63, 70, 67, 65, 63, 62, 60,
    };
    for (int s = 0; s < kSeqSteps; ++s) {
        state.tracks[3].steps[s].note = kLeadNotes[s];
    }
    state.tracks[3].euclidK = 5;
    state.tracks[3].euclidRotate = 0;
    ApplyEuclidean(state.tracks[3]);
}

void ApplyEuclidean(SeqTrackPattern& track) {
    const int n = ClampInt(int(track.length), 1, kSeqSteps);
    const int k = ClampInt(int(track.euclidK), 0, n);
    const int rot = int(track.euclidRotate) % n;

    for (int s = 0; s < kSeqSteps; ++s) {
        track.steps[s].active = false;
    }
    for (int i = 0; i < n; ++i) {
        const int idx = (i + rot) % n;
        track.steps[idx].active = (k > 0) && (((i * k) % n) < k);
    }
}

const char* SeqParamName(int slot) {
    static const char* const names[kNumEncoders] = {
        "STEP", "VELOCITY", "PROB %", "LENGTH", "BPM", "SWING", "EUCLID K", "ROTATE",
    };
    return (slot >= 0 && slot < kNumEncoders) ? names[slot] : "";
}

void FormatSeqParam(int slot, const PatternState& pattern, int track, int selectedStep, char* text, size_t size) {
    if (!text || size == 0) return;

    const int t = ClampInt(track, 0, kNumTracks - 1);
    const int s = ClampInt(selectedStep, 0, kSeqSteps - 1);
    const SeqTrackPattern& trk = pattern.tracks[t];
    const SeqStep& step = trk.steps[s];
    const int len = ClampInt(int(trk.length), 1, kSeqSteps);

    switch (slot) {
        case 0:
            std::snprintf(text, size, "S%d", s + 1);
            break;
        case 1:
            std::snprintf(text, size, "%d", int(step.velocity));
            break;
        case 2:
            std::snprintf(text, size, "%d%%", int(step.prob));
            break;
        case 3:
            std::snprintf(text, size, "%d STP", len);
            break;
        case 4: {
            const float bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pattern.bpm));
            std::snprintf(text, size, "%d", int(bpm + 0.5f));
            break;
        }
        case 5: {
            const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern.swing));
            std::snprintf(text, size, "%d%%", int(swing * 100.0f + 0.5f));
            break;
        }
        case 6:
            std::snprintf(text, size, "%d/%d", int(trk.euclidK), len);
            break;
        case 7:
            std::snprintf(text, size, "+%d", int(trk.euclidRotate));
            break;
        default:
            text[0] = '\0';
            break;
    }
}

void FormatNoteName(uint8_t note, EngineId engine, char* text, size_t size) {
    if (!text || size == 0) return;

    const int n = int(note & 127);
    const int pc = n % 12;
    if (engine == EngineId::DaisyDrum) {
        const char* label = "OH HAT";
        switch (pc) {
            case 0:
                label = "KICK";
                break;
            case 1:
                label = "KICK+";
                break;
            case 2:
                label = "SNARE";
                break;
            case 3:
            case 4:
                label = "SNARE+";
                break;
            case 5:
            case 6:
            case 7:
            case 8:
                label = "CH HAT";
                break;
            default:
                label = "OH HAT";
                break;
        }
        std::snprintf(text, size, "%s", label);
        return;
    }

    static const char* const noteNames[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
    };
    const int octave = n / 12 - 1;
    std::snprintf(text, size, "%s%d", noteNames[pc], octave);
}

float SeqEncoderValue(int slot, const PatternState& pattern, int track, int selectedStep) {
    const int t = ClampInt(track, 0, kNumTracks - 1);
    const int s = ClampInt(selectedStep, 0, kSeqSteps - 1);
    const SeqTrackPattern& trk = pattern.tracks[t];
    const SeqStep& step = trk.steps[s];
    const int len = ClampInt(int(trk.length), 1, kSeqSteps);

    switch (slot) {
        case 0:
            return Clamp01(float(s) / float(kSeqSteps - 1));
        case 1:
            return Clamp01(float(step.velocity) / 127.0f);
        case 2:
            return Clamp01(float(step.prob) / 100.0f);
        case 3:
            return Clamp01(float(len - 1) / float(kSeqSteps - 1));
        case 4:
            return Clamp01((pattern.bpm - kSeqMinBpm) / (kSeqMaxBpm - kSeqMinBpm));
        case 5:
            return Clamp01(pattern.swing / kSeqMaxSwing);
        case 6:
            return Clamp01(float(trk.euclidK) / float(kSeqSteps));
        case 7:
            return Clamp01(float(trk.euclidRotate) / float(kSeqSteps - 1));
        default:
            return 0.0f;
    }
}

const char* RepeatRateName(RepeatRate rate) {
    static constexpr const char* const kNames[int(RepeatRate::Count)] = {
        "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32",
    };
    const int idx = ClampInt(int(rate), 0, int(RepeatRate::Count) - 1);
    return kNames[idx];
}

double RepeatRateSteps(RepeatRate rate) {
    static constexpr double kSteps[int(RepeatRate::Count)] = {
        4.0, 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5,
    };
    const int idx = ClampInt(int(rate), 0, int(RepeatRate::Count) - 1);
    return kSteps[idx];
}

const char* StripModeName(StripMode mode) {
    static constexpr const char* const kNames[int(StripMode::Count)] = {
        "PITCH", "MOD", "PERFORM", "NOTES",
    };
    const int idx = ClampInt(int(mode), 0, int(StripMode::Count) - 1);
    return kNames[idx];
}

const char* TransportOverlayParamName(int slot) {
    static constexpr const char* const kNames[kNumEncoders] = {
        "BPM", "SWING", "MASTER", "FOLLOW", "RATE", "GATE", "RPT VEL", "STRIP",
    };
    return (slot >= 0 && slot < kNumEncoders) ? kNames[slot] : "";
}

float TransportOverlayEncoderValue(int slot, const PatternState& pattern, float masterVolume, bool follow,
                                   StripMode stripMode) {
    switch (slot) {
        case 0:
            return Clamp01((pattern.bpm - kSeqMinBpm) / (kSeqMaxBpm - kSeqMinBpm));
        case 1:
            return Clamp01(pattern.swing / kSeqMaxSwing);
        case 2:
            return Clamp01(masterVolume);
        case 3:
            return follow ? 1.0f : 0.0f;
        case 4:
            return Clamp01(float(int(pattern.repeat.rate)) / float(int(RepeatRate::Count) - 1));
        case 5:
            return Clamp01(pattern.repeat.gate);
        case 6:
            return Clamp01(pattern.repeat.velocity);
        case 7:
            return Clamp01(float(int(stripMode)) / float(int(StripMode::Count) - 1));
        default:
            return 0.0f;
    }
}

void FormatTransportOverlayParam(int slot, const PatternState& pattern, float masterVolume, bool follow,
                                 StripMode stripMode, char* text, size_t size) {
    if (!text || size == 0) return;
    switch (slot) {
        case 0: {
            const float bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pattern.bpm));
            std::snprintf(text, size, "%.1f", double(bpm));
            break;
        }
        case 1: {
            const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern.swing));
            std::snprintf(text, size, "%d%%", int(swing * 100.0f + 0.5f));
            break;
        }
        case 2:
            std::snprintf(text, size, "%d%%", int(Clamp01(masterVolume) * 100.0f + 0.5f));
            break;
        case 3:
            std::snprintf(text, size, "%s", follow ? "ON" : "OFF");
            break;
        case 4:
            std::snprintf(text, size, "%s", RepeatRateName(pattern.repeat.rate));
            break;
        case 5:
            std::snprintf(text, size, "%d%%", int(Clamp01(pattern.repeat.gate) * 100.0f + 0.5f));
            break;
        case 6:
            std::snprintf(text, size, "%d", int(Clamp01(pattern.repeat.velocity) * 127.0f + 0.5f));
            break;
        case 7:
            std::snprintf(text, size, "%s", StripModeName(stripMode));
            break;
        default:
            text[0] = '\0';
            break;
    }
}

}  // namespace monad
