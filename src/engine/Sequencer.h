// Step sequencer state, Euclidean generator, parameter formatting, and audio-thread clock.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/Config.h"
#include "engine/Params.h"

namespace monad {

constexpr int kSeqSteps = 16;
constexpr float kSeqMinBpm = 60.0f;
constexpr float kSeqMaxBpm = 200.0f;
constexpr float kSeqMaxSwing = 0.75f;

struct SeqStep {
    uint8_t note = 48;
    uint8_t velocity = 108;
    uint8_t prob = 100;
    uint8_t gate = 8;  // 1..16 sixteenths of a step (8 = 50% gate)
    bool active = false;
};

struct SeqTrackPattern {
    SeqStep steps[kSeqSteps];
    uint8_t length = 16;
    uint8_t euclidK = 0;
    uint8_t euclidRotate = 0;
};

// Plain-data pattern snapshot shared from UI/input to the audio thread via Snapshot<PatternState>.
struct PatternState {
    SeqTrackPattern tracks[kNumTracks];
    float bpm = 124.0f;
    float swing = 0.0f;
    bool playing = false;
    uint32_t revision = 0;
};

void InitDefaultPatterns(PatternState& state);
void ApplyEuclidean(SeqTrackPattern& track);

const char* SeqParamName(int slot);
void FormatSeqParam(int slot, const PatternState& pattern, int track, int selectedStep, char* text, size_t size);
void FormatNoteName(uint8_t note, EngineId engine, char* text, size_t size);
float SeqEncoderValue(int slot, const PatternState& pattern, int track, int selectedStep);

// Sample-accurate drift-free step clock driven from the audio thread (no allocation or locks).
class Sequencer {
public:
    struct Trigger {
        uint8_t track;
        uint8_t note;
        float velocity;
        bool noteOn;
    };

    Sequencer() { Reset(); }

    void Reset();

    template <typename EmitFn>
    void AdvanceBlock(const PatternState& pattern, size_t frames, EmitFn&& emit) {
        if (!pattern.playing) {
            if (wasPlaying_) {
                for (int t = 0; t < kNumTracks; ++t) {
                    if (activeNote_[t] != 255) {
                        emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
                        activeNote_[t] = 255;
                    }
                    gateRemaining_[t] = 0;
                }
            }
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

        const float bpm = std::max(kSeqMinBpm, std::min(kSeqMaxBpm, pattern.bpm));
        const float swing = std::max(0.0f, std::min(kSeqMaxSwing, pattern.swing));
        const double stepSamples = double(kSampleRate) * 60.0 / (double(bpm) * 4.0);

        for (int t = 0; t < kNumTracks; ++t) {
            if (activeNote_[t] != 255) {
                gateRemaining_[t] -= int(frames);
                if (gateRemaining_[t] <= 0) {
                    emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
                    activeNote_[t] = 255;
                    gateRemaining_[t] = 0;
                }
            }
        }

        while (sampleCursor_ >= nextStepSample_) {
            stepDisplay_ = globalStep_;
            for (int t = 0; t < kNumTracks; ++t) {
                const SeqTrackPattern& trk = pattern.tracks[t];
                const int len = std::max(1, std::min(kSeqSteps, int(trk.length)));
                const int s = int(globalStep_ % uint32_t(len));
                const SeqStep& step = trk.steps[s];
                if (step.active) {
                    const bool fire = (step.prob >= 100) || ((NextRand() % 100u) < uint32_t(step.prob));
                    if (fire) {
                        if (activeNote_[t] != 255) {
                            emit(Trigger{uint8_t(t), activeNote_[t], 0.0f, false});
                        }
                        const uint8_t note = uint8_t(step.note & 127);
                        emit(Trigger{uint8_t(t), note, float(step.velocity) / 127.0f, true});
                        activeNote_[t] = note;
                        gateRemaining_[t] = std::max(
                            int(kControlFrames),
                            int(stepSamples * double(std::max<uint8_t>(1, step.gate)) / 16.0));
                    }
                }
            }
            ++globalStep_;
            nextStepSample_ = double(globalStep_) * stepSamples;
            // Delay odd-numbered 16th steps by up to 50% of a step to add swing.
            if ((globalStep_ & 1u) != 0u) {
                nextStepSample_ += double(swing) * 0.5 * stepSamples;
            }
        }

        sampleCursor_ += double(frames);
    }

    uint32_t StepCount() const { return stepDisplay_; }
    bool Playing() const { return wasPlaying_; }

private:
    uint32_t NextRand() {
        uint32_t x = rngState_;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rngState_ = x;
        return x;
    }

    bool wasPlaying_ = false;
    uint32_t globalStep_ = 0;
    uint32_t stepDisplay_ = 0;
    double sampleCursor_ = 0.0;
    double nextStepSample_ = 0.0;
    uint32_t rngState_ = 0x9E3779B9u;
    int gateRemaining_[kNumTracks]{};
    uint8_t activeNote_[kNumTracks]{};
};

}  // namespace monad
