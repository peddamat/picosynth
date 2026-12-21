// Everything that runs on the audio thread: 8 tracks, the mix and the scope capture.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "core/Config.h"
#include "core/Events.h"
#include "core/Snapshot.h"
#include "core/SpscRing.h"
#include "engine/DaisyVoice.h"
#include "engine/TrackStrip.h"

namespace monad {

constexpr int kScopePoints = 448;

// What the UI may know about the audio thread.
struct AudioSnapshot {
    uint32_t sequence = 0;         // changes with every publish
    uint8_t activeVoices = 0;      // bit per track
    uint8_t scopeTrack = 0;
    float scope[kScopePoints] = {};
};

class AudioCore {
public:
    AudioCore();

    // Input thread only. False means the queue is full: wait and retry.
    bool Send(const AudioEvent& event) { return events_.Push(event); }

    // Audio thread only. Interleaved stereo, any number of frames.
    void Process(float* stereo, size_t frames);

    // UI thread only.
    const AudioSnapshot& ReadSnapshot() { return snapshot_.Read(); }

private:
    void Apply(const AudioEvent& event);
    void CaptureScope(const float* block, size_t frames);
    void PublishScope();

    struct Track {
        DaisyVoice engine;  // replaced by a slot for any VoiceEngine in Milestone 3
        TrackStrip strip;
        uint8_t held[8] = {};  // held notes, newest last
        int heldCount = 0;
        uint8_t note = 45;
    };

    SpscRing<AudioEvent, 1024> events_;
    Snapshot<AudioSnapshot> snapshot_;
    Track tracks_[kNumTracks];

    // Output of a whole control block, handed out in whatever sizes the sound card asks for.
    float mix_[kControlFrames] = {};
    size_t mixRead_ = kControlFrames;

    int scopeTrack_ = 0;
    int scopeFill_ = -1;  // -1 = waiting for a trigger
    float scopeClock_ = 0.0f;
    float scopeFilter_ = 0.0f;
    float scopePrevious_ = 0.0f;
    int scopeWait_ = 0;
    bool scopeWasSilent_ = false;
    uint32_t sequence_ = 0;
    float scopeBuffer_[kScopePoints] = {};
};

// Call once at the start of the audio thread. Very small floats are slow on many CPUs.
void EnableFlushToZero();

}  // namespace monad
