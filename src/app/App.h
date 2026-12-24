// Wires the three threads together.
//
//   input thread --(AudioEvent ring)--> audio thread
//   audio thread --(AudioSnapshot)----> UI thread
//   input thread --(Model atomics)----> UI thread
#pragma once
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "engine/AudioCore.h"
#include "engine/Sample.h"
#include "hal/AudioBackend.h"
#include "hal/Mk3Backend.h"
#include "ui/Ui.h"

namespace monad {

class App {
public:
    explicit App(Mk3Backend& mk3);
    ~App() { Stop(); }

    void Start();  // input and UI threads
    void Stop();

    // Before Start only: reads a WAV file and puts it on a track. On failure error says why.
    bool LoadWav(int track, const std::string& path, bool downmix, std::string& error);

    // Give this to AudioBackend::Start, with the App as user pointer.
    static void AudioCallback(void* app, float* stereo, size_t frames);

    // Share of the audio period spent computing, 0..1. Smoothed.
    float AudioLoad() const { return load_.load(std::memory_order_relaxed); }

private:
    // Written by the input thread only.
    struct Model {
        std::atomic<int> view{0}, track{0}, touched{-1};
        std::atomic<uint8_t> muted{0}, solo{0};
        std::atomic<uint8_t> engine[kNumTracks];
        std::atomic<int> selectedStep[kNumTracks];
        std::atomic<uint8_t> padMode{0};
        std::atomic<uint8_t> overlay{0};
        std::atomic<bool> fixedVel{false};
        std::atomic<float> fixedVelocity{110.0f / 127.0f};
        std::atomic<int> octave{2};
        std::atomic<bool> rec{false};
        std::atomic<bool> follow{true};
        std::atomic<bool> eraseHeld{false};
        std::atomic<bool> noteRepeat{false};
        std::atomic<uint8_t> repeatRate{uint8_t(RepeatRate::Sixteenth)};
        std::atomic<float> repeatGate{0.65f};
        std::atomic<float> repeatVel{0.88f};
        std::atomic<uint8_t> stripMode{uint8_t(StripMode::Pitch)};
        std::atomic<float> stripPos{-1.0f};
        std::atomic<float> masterVolume{1.0f};
        std::atomic<uint8_t> transportFocus{0};
        std::atomic<bool> lockActive{false};
        std::atomic<bool> eventsMode{false};
        std::atomic<bool> dupHeld{false};
        std::atomic<uint8_t> patternFocus{0};
        std::atomic<uint8_t> activePat{0};
        std::atomic<uint8_t> activeScene{0};
        std::atomic<bool> songChain{false};
        std::atomic<float> params[kNumTracks][kNumParams];
    };

    void InputLoop();
    void UiLoop();
    void Handle(const InputEvent& event);
    void SendToAudio(const AudioEvent& event);
    void SyncTrackMutes();
    void PublishPattern();
    void PublishBrain();
    void PublishBank();
    void SyncActiveTrackToBank(int track);
    void RequestPatternSlot(int track, int slot);
    void ApplyPatternSlot(int track, int slot);
    void RequestScene(int sceneIdx);
    void ApplyScene(int sceneIdx);
    void ServicePatternQueue();
    void ServiceEngineSwaps();
    void RequestEngineSwap(int track, EngineId engine);
    bool StartEngineSwap(int track, EngineId engine);
    EngineId NextEngine(int track, EngineId current) const;
    void HandlePadHit(int pad, float velocity);
    void HandleStripTouch(float pos);
    void ReleaseStripState();
    void HandleTapTempo();

    Mk3Backend& mk3_;
    SamplePool samplePool_;
    SamplePtr trackSample_[kNumTracks];  // input thread, null = no sample
    AudioCore core_;
    Ui ui_;
    Model model_;
    PatternState pattern_;
    Snapshot<PatternState> uiPattern_;
    BrainState brain_;
    Snapshot<BrainState> uiBrain_;
    SeqTrackPattern patternBank_[kNumTracks][kPatternSlots];
    SeqTrackPattern undoPattern_[kNumTracks];
    bool hasUndo_[kNumTracks] = {};
    SceneSlot scenes_[kNumScenes];
    PatternBankSummary bank_;
    Snapshot<PatternBankSummary> uiBank_;
    float lockParams_[kNumTracks][kNumParams] = {};
    bool lockActive_ = false;
    bool dupHeld_ = false;
    uint32_t rngState_ = 0xC0FFEE11u;
    uint32_t lastQuantStep_ = 0;
    uint32_t sceneStartStep_ = 0;
    float seqEnc_[kNumTracks][4] = {};
    float seqGlobalEnc_[4] = {};
    uint8_t noteTrack_[128] = {};       // input thread: the track each held note was started on
    uint8_t padHeldNotes_[16][4] = {};  // input thread: MIDI notes started by each held pad
    uint8_t padHeldCount_[16] = {};
    uint8_t padHeldTrack_[16] = {};
    bool shiftHeld_ = false;
    bool eraseHeld_ = false;
    std::chrono::steady_clock::time_point lastStopTime_{};
    bool hasLastStop_ = false;
    std::chrono::steady_clock::time_point tapTimes_[4]{};
    int tapCount_ = 0;
    int stripStrumNote_ = -1;
    uint8_t stripStrumTrack_ = 0;
    int pendingEngine_[kNumTracks];  // input thread: coalesced engine swap waiting for spare buffer
    std::atomic<bool> running_{false};
    std::atomic<float> load_{0.0f};
    bool audioThreadReady_ = false;
    std::thread inputThread_, uiThread_;
};

}  // namespace monad
