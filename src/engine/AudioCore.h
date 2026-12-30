// Everything that runs on the audio thread: 8 tracks, the mix and the scope capture.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

#include "core/Config.h"
#include "core/Events.h"
#include "core/Snapshot.h"
#include "core/SpscRing.h"
#include "engine/CloudsFx.h"
#include "engine/EngineSlot.h"
#include "engine/Limiter.h"
#include "engine/Params.h"
#include "engine/Recorder.h"
#include "engine/HitTime.h"
#include "engine/Sequencer.h"
#include "engine/StereoDelay.h"
#include "engine/Throws.h"
#include "engine/TrackStrip.h"

namespace monad {

constexpr int kScopePoints = 448;
// 2 ms linear fade-out (6 control blocks = 96 samples) matches kAttackSeconds and completes within
// one 128-frame audio period while keeping low-frequency swap steps well below the click bound.
constexpr int kSwapFadeFrames = int(kControlFrames) * 6;

constexpr int kPreviewTrack = kNumTracks;  // stands for the preview voice where a track number is expected

// What the UI may know about the audio thread.
struct AudioSnapshot {
    uint32_t sequence = 0;         // changes with every new scope picture
    uint32_t seqStep = 0;          // monotonic step index from sequencer clock
    bool seqPlaying = false;
    uint8_t beatsToGo = 0;         // of the count-in, 0 when it is over
    int8_t trackShift[kNumTracks] = {};  // from there to the step that a track plays, see StepTrick
    uint8_t activeVoices = 0;      // bit per track
    uint8_t oneVoice = 0;          // bit per track: only its last note sounds
    uint8_t scopeTrack = 0;
    float scope[kScopePoints] = {};
    // Peak meters, 1 = full scale. They fall slowly, so the UI misses nothing between two frames.
    float meter[kNumTracks] = {};  // after level and mute, before the master volume
    float output[2] = {};          // what goes to the sound card
    float limiterGain = 1.0f;      // 1 = not limiting
};

class AudioCore {
public:
    AudioCore();
    ~AudioCore();

    AudioCore(const AudioCore&) = delete;
    AudioCore& operator=(const AudioCore&) = delete;

    // Input thread only. False means the queue is full: wait and retry.
    bool Send(const AudioEvent& event) { return events_.Push(event); }
    // The same for the thread of the MIDI port, with a queue of its own. Notes and PitchBend only: the state of everything
    // else belongs to the input thread.
    bool SendMidi(const AudioEvent& event) { return midi_.Push(event); }

    // Input thread only. Publishes the latest sequencer pattern snapshot lock-free.
    void SetPattern(const PatternState& pattern);

    // Input thread only. Constructs EngineT in the track's spare buffer and queues a lock-free
    // swap. Returns false if a previous swap on this track has not retired yet or the queue is full.
    template <typename EngineT, typename... Args>
    bool BeginSwap(int track, const float params[kNumParams], Args&&... args) {
        static_assert(std::is_base_of<VoiceEngine, EngineT>::value, "EngineT must inherit VoiceEngine");
        static_assert(sizeof(EngineT) <= kEngineStorageSize, "EngineStorage too small for EngineT");
        static_assert(alignof(EngineT) <= kEngineStorageAlign, "EngineT alignment exceeds EngineStorage");
        if (track < 0 || track >= kNumTracks || swapInFlight_[track]) return false;

        const uint8_t bank = spareBank_[track];
        VoiceEngine* next = new (tracks_[track].storage[bank].data) EngineT(std::forward<Args>(args)...);
        next->Init(float(kSampleRate));
        for (int p = 0; p < kNumParams; ++p) next->SetParam(p, params[p]);
        tracks_[track].slotPtr[bank] = next;
        if (!events_.Push({AudioEvent::Type::SwapEngine, uint8_t(track), bank, 0.0f})) {
            next->~VoiceEngine();
            tracks_[track].slotPtr[bank] = nullptr;
            return false;
        }
        swapInFlight_[track] = true;
        return true;
    }

    // Input thread only. Constructs the selected shipping engine and queues a swap.
    // patch: the voice or kit it plays, if there is one and it is of this engine.
    bool SwapEngine(int track, EngineId engine, const float params[kNumParams], const EnginePatch* patch = nullptr);

    // Input thread only. The preview is one extra voice for the browser, outside the 8 tracks: it has no
    // filter and does not show on the scope. EngineT needs its own envelope. Returns false until the
    // engine of the preview before has been retired, so call StopPreview first and wait for !PreviewBusy.
    template <typename EngineT, typename... Args>
    bool StartPreview(const float params[kNumParams], uint8_t note, float seconds, Args&&... args) {
        static_assert(sizeof(EngineT) <= kEngineStorageSize, "EngineStorage too small for EngineT");
        static_assert(alignof(EngineT) <= kEngineStorageAlign, "EngineT alignment exceeds EngineStorage");
        if (previewUse_ != PreviewUse::Free) return false;
        VoiceEngine* engine = new (preview_.storage.data) EngineT(std::forward<Args>(args)...);
        engine->Init(float(kSampleRate));
        for (int p = 0; p < kNumParams; ++p) engine->SetParam(p, params[p]);
        preview_.engine = engine;
        if (!events_.Push({AudioEvent::Type::PreviewStart, 0, note, seconds})) {
            engine->~VoiceEngine();
            preview_.engine = nullptr;
            return false;
        }
        previewUse_ = PreviewUse::Playing;
        return true;
    }
    void StopPreview();  // input thread only. Fades out, then DrainRetired frees the engine and its file
    bool PreviewBusy() const { return previewUse_ != PreviewUse::Free; }  // input thread only

    // Input thread only. Destroys any old engines the audio thread has retired and frees their
    // spare buffers for future swaps. Returns the number of retired engines destroyed.
    int DrainRetired();

    // Input thread only.
    bool SwapInFlight(int track) const {
        return track >= 0 && track < kNumTracks && swapInFlight_[track];
    }

    // Audio thread only. Interleaved stereo, any number of frames. now: when it is called, which tests choose.
    void Process(float* stereo, size_t frames, SeqTime::Clock::time_point now = SeqTime::Clock::now());

    // Input thread only: where the sequencer was after the last call of Process.
    const SeqTime& ReadTime() { return time_.Read(); }

    // Audio thread only, and for tests: what all notes together cost, after the limit. See VoiceEngine::Load.
    float NotesLoad() const { return notesLoad_; }

    // Input thread safe: latest sequencer step index published by the audio thread.
    uint32_t SeqStep() const { return seqStep_.load(std::memory_order_acquire); }
    // How far the sequencer has played, in kGateUnits per step and without swing. 0 while stopped.
    uint32_t SeqPosition() const { return seqPosition_.load(std::memory_order_relaxed); }
    // Hands over patterns ahead of their step. SwitchedId says when they play, and is never behind SeqStep.
    void SetPatternSwitch(const PatternSwitch& next);
    uint32_t SwitchedId() const { return switchedId_.load(std::memory_order_acquire); }
    uint32_t SwitchedMuteId() const { return switchedMuteId_.load(std::memory_order_acquire); }  // of its mutes

    // Records what this plays, or the line input. See Recorder.h for who may call what.
    Recorder& Tape() { return tape_; }

    // UI thread only.
    const AudioSnapshot& ReadSnapshot() { return snapshot_.Read(); }

private:
    void Apply(const AudioEvent& event);
    void CompleteSwap(int trackIndex);
    void RenderPreview();
    void AddTestTone();
    void AddClick(float gain);
    void CaptureScope(const float* block, size_t frames);
    void Publish();
    void PublishScope();

    struct Track {
        EngineStorage storage[2];
        VoiceEngine* slotPtr[2] = {};
        TrackStrip strip;
        float level = kDefaultLevel, pan = kDefaultPan;
        float trimGain = 1.0f;            // of the sound, on top of the level
        Smoother mixGain[2];              // left, right
        float mixGainCur[2] = {1.0f, 1.0f};
        Smoother send[2];                 // SEND A and SEND B, after the level
        float sendCur[2] = {};
        float sendB = 0.0f;
        float pump = 0.0f;                // how far the pump takes it down
        Smoother breakGain;               // DRUM BREAK and SOLO
        float duckFrom = 1.0f, duckTo = 1.0f;  // pump and breaks together, over this control block
        float bend = 0.0f;                // from the strip
        float vibrato = 0.0f;             // from the strip, 0..1
        float meter = 0.0f;
        uint8_t activeBank = 0;
        int8_t pendingBank = -1;     // >= 0 while fading out old engine before switching
        int swapFadeRemaining = 0;   // samples left in linear fade-out
        int swapFadeTotal = 0;
        int8_t retirePending = -1;   // defensive retry if retired_ ring were ever full
        bool hasDeferredNote = false;
        bool hearsStep = false;  // see AudioEvent::Type::HearStep
        uint8_t deferredNote = 0;
        float deferredVel = 0.0f;
        uint8_t held[Sequencer::kSounding] = {};  // held notes, newest last
        int heldCount = 0;
        uint8_t note = 45;
    };

    float notesLoad_ = 0.0f;
    float vibratoPhase_ = 0.0f, vibratoNow_ = 0.0f;  // the same for all tracks. Now: in semitones

    static bool TrackActive(const Track& tr);
    static void SetMixGains(Track& tr);
    static void SnapSends(Track& tr);
    void MixTrack(Track& tr, const float* left, const float* right);
    void SetFx(int slot, float value01);
    void SetThrows(uint32_t held);
    void ApplyBend(Track& tr);
    void StepVibrato();
    void SetSlot(int track, int slot, float value);
    void SetBase(int track, int slot, float value);
    void ApplyLocks(int track, const StepLock* locks);
    void RestoreSlots(int track, uint16_t slots);
    void StepDucking();
    void LimitNotes();
    void RenderEffects(float samplesPerStep);

    struct Preview {
        EngineStorage storage;
        VoiceEngine* engine = nullptr;
        // Audio thread only:
        bool playing = false;  // the engine may be used
        bool retire = false;   // to be reported as soon as the retired_ ring has room
        int fade = -1;         // samples left of the fade-out, -1 = not fading
        int untilNoteOff = 0;
        uint8_t note = 0;
        Smoother gain;
    };
    enum class PreviewUse : uint8_t { Free, Playing, Stopping };

    SpscRing<AudioEvent, 1024> events_;
    SpscRing<AudioEvent, 256> midi_;
    SpscRing<RetireEvent, 32> retired_;
    Snapshot<AudioSnapshot> snapshot_;
    Snapshot<PatternState> pattern_;
    Snapshot<SeqTime> time_;
    Snapshot<PatternSwitch> switch_;
    Sequencer seq_;
    Track tracks_[kNumTracks];
    Preview preview_;
    Recorder tape_;

    // Input thread only: tracks which buffer is free and whether a swap is awaiting retirement.
    uint8_t spareBank_[kNumTracks] = {};
    bool swapInFlight_[kNumTracks] = {};
    PreviewUse previewUse_ = PreviewUse::Free;

    // Audio thread only: base user parameter values restored after step parameter locks end.
    float baseParams_[kNumTracks][kNumLockSlots] = {};
    uint16_t lockMask_[kNumTracks] = {};  // slots that hold a locked value now

    // Output of a whole control block, handed out in whatever sizes the sound card asks for.
    float mix_[2][kControlFrames] = {};  // left, right
    size_t mixRead_ = kControlFrames;
    float bus_[2][2][kControlFrames] = {};  // SEND A and SEND B
    CloudsFx clouds_;
    StereoDelay delay_;
    float delaySteps_ = 1.0f;
    Smoother cloudsReturn_, delayReturn_, delayToClouds_;
    Smoother masterGain_;
    float pumpPhase_ = 1.0f;  // since the last note of the source: 0 at the note, 1 when the release is over
    float pumpStep_ = 0.0f;
    int pumpSource_ = 0;
    MasterThrows throws_;
    uint32_t throwHeld_ = 0;  // bit per ThrowId
    uint32_t throwPads_ = 0;  // the ones that a pad holds. The others come from the lane
    uint32_t laneHeld_ = 0;
    uint8_t laneAmount_ = 0;
    float throwAmount_ = kThrowAmount;  // of the strip
    void PlayLane(const ThrowLane& lane);
    void SetThrowAmount(float amount);
    uint8_t drumTracks_ = 0;  // which tracks the lower half of the second page is for
    MasterThrows groupThrows_[2];             // the drums and the rest
    float group_[2][2][kControlFrames] = {};  // their mix, before the effects
    uint8_t throwTracks_[kNumThrows] = {};
    float throwStrength_ = 1.0f;
    bool freezeKnob_ = false;
    Limiter limiter_;
    float outputMeter_[2] = {};
    bool clickOn_ = false;     // otherwise only the count-in is heard
    float clickLevel_ = 0.0f;
    int clickAt_ = 1 << 30;    // frames since the click began, or until it does if negative
    float clickHz_ = 0.0f;
    int toneFrames_ = 0, toneAt_ = 0;  // length of the test tone, 0 without one, and how far it is
    int meterClock_ = 0;
    bool metersShown_ = false;  // the snapshot holds a meter that is not zero
    std::atomic<uint32_t> seqStep_{0};
    std::atomic<uint32_t> seqPosition_{0};

    int scopeTrack_ = 0;
    int scopeFill_ = -1;  // -1 = waiting for a trigger
    float scopeClock_ = 0.0f;
    float scopeFilter_ = 0.0f;
    float scopePrevious_ = 0.0f;
    int scopeWait_ = 0;
    bool scopeWasSilent_ = false;
    uint32_t sequence_ = 0;
    uint32_t lastSeqStep_ = 0;
    std::atomic<uint32_t> switchedId_{0};
    std::atomic<uint32_t> switchedMuteId_{0};
    bool lastSeqPlaying_ = false;
    int lastBeatsToGo_ = 0;
    float scopeBuffer_[kScopePoints] = {};
    float scopeShown_[kScopePoints] = {};  // the last complete picture
};

// Call once at the start of the audio thread. Very small floats are slow on many CPUs.
void EnableFlushToZero();

}  // namespace monad
