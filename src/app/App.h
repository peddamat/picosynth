// Wires the threads together.
//
//   input thread --(AudioEvent ring)--> audio thread
//   audio thread --(AudioSnapshot)----> UI thread
//   input thread --(Model atomics)----> UI thread
//   input thread <--(rings, FileList)-> sample loader thread (see SampleLoader.h)
#pragma once
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "app/ButtonHold.h"
#include "app/Lessons.h"
#include "app/MidiInput.h"
#include "app/PatternHistory.h"
#include "app/Project.h"
#include "app/SampleLoader.h"
#include "app/StemRender.h"
#include "app/Sounds.h"
#include "app/UseLog.h"
#include "engine/AudioCore.h"
#include "engine/Sample.h"
#include "hal/AudioBackend.h"
#include "hal/AudioInput.h"
#include "hal/Mk3Backend.h"
#include "ui/Actions.h"
#include "ui/Ui.h"

namespace monad {

// A knob for a value that has steps, see App.cpp.
float TurnStepped(float& knob, float value, int steps, float change);

class App {
    friend struct AppProbe;  // tests/app_test.cpp
    // The knobs that each engine keeps while another one is on the track, see GoesWithEngine: 0-3, those of the
    // second page, and the filter with its decay.
    static constexpr int kNumEngineKnobs = 11;
    static constexpr int EngineKnob(int i) { return i < 4 ? i : i < 8 ? kEnvAmt + i - 4 : kCutoff + i - 8; }
    static constexpr int EngineKnobIndex(int slot) {
        return slot < 4 ? slot : slot >= kEnvAmt ? 4 + slot - kEnvAmt : 8 + slot - kCutoff;
    }
    static constexpr uint8_t kRepeatFocus = 3;  // of transportFocus: NOTE REPEAT opened the page

public:
    explicit App(Mk3Backend& mk3, size_t samplePoolBytes = SamplePool::kDefaultLimit);
    ~App() { Stop(); }

    void Start();  // input, UI and loader threads
    void Stop();

    // Before Start only. The loader's setup function runs on its own thread.
    void SetSampleFolder(const std::string& utf8) { loader_.SetFolder(utf8); }
    void SetFactoryFolder(const std::string& utf8) { loader_.SetFactoryFolder(utf8); }  // files of the factory sounds
    void SetProjectFolder(const std::string& utf8) { loader_.SetProjectFolder(utf8); }
    // Saved sounds and favourites, read now. Before Start. Without it they last until the program ends.
    void SetSoundFolder(const std::string& utf8);
    void SetExportFolder(const std::string& utf8) { loader_.SetExportFolder(utf8); }
    void SetPatternFolder(const std::string& utf8) { loader_.SetPatternFolder(utf8); }
    void SetBundleFolder(const std::string& utf8) { loader_.SetBundleFolder(utf8); }
    void SetDemoFolder(const std::string& utf8) { loader_.SetDemoFolder(utf8); }  // copied to the bundles, each once
    void SetAudioInput(AudioInput* input) { audioInput_ = input; }  // for SAMPLING. Before Start, and it outlives this
    void SetLoaderFlush(void (*flush)()) { loader_.SetFlush(flush); }
    void SetLoaderThreadSetup(void (*setup)()) { loader_.SetThreadSetup(setup); }

    // Before Start only: open the project that was last loaded or saved. Not if LoadFile has put something on a track.
    void SetContinueLast(bool on) { continueLast_ = on; }
    // Before Start only: keep unsaved work in a file, and go on with it at the next start. See Recovery.cpp.
    void SetKeepUnsaved(bool on) { keepUnsaved_ = on; }
    // Before Start only: says if a folder is on a card. If the one for projects is not, a page says so and nothing is
    // saved.
    void SetCardCheck(bool (*onCard)(const std::string& folder)) { onCard_ = onCard; }

    // Before Start only: reads the settings of the device from a file, and keeps them there. False if there is none that
    // can be read, and then they are the defaults.
    bool SetSettingsFile(const std::string& utf8);
    // LEARN opens by itself at the first start without a project, once. Only for a controller with pads, which the lessons
    // need, and only with a settings file, or it would open every time.
    void SetWelcome(bool on) { welcome_ = on; }
    // Writes down what is done and shown, and lets SHIFT + SETTINGS mark a moment. See UseLog.h. version: its first line.
    void SetUseLog(const std::string& file, const std::string& marks, const std::string& version);

    // Main thread: what the settings ask of the sound card and the controller, and how these are.
    int WantedPeriods() const { return model_.periods.load(std::memory_order_relaxed); }
    int WantedBacklight() const { return model_.backlight.load(std::memory_order_relaxed); }
    bool DeviceShown() const;  // SETTINGS is open, so SetDevice is worth the work
    void SetDevice(const DeviceStatus& status);

    // From one thread of its own: what comes in on the MIDI port. No bytes: the port is gone, held notes end.
    // The notes go straight to the audio thread, because the input thread looks only every 20 ms.
    void Midi(const uint8_t* bytes, size_t count);

    // SHUT DOWN was confirmed. Then call Stop, let go of the card, and show with SayGoodbye that it is safe to unplug.
    // The controller must still be there.
    bool ShutDownAsked() const { return model_.shutDown.load(std::memory_order_acquire); }
    void SayGoodbye();

    // Before Start only: reads a WAV or SF2 file and puts it on a track. On failure error says why.
    bool LoadFile(int track, const std::string& path, bool downmix, std::string& error);

    // Give this to AudioBackend::Start, with the App as user pointer.
    static void AudioCallback(void* app, float* stereo, size_t frames);

    // Share of the audio period spent computing, 0..1. Smoothed.
    float AudioLoad() const { return load_.load(std::memory_order_relaxed); }

private:
    // Written by the input thread only.
    struct Model {
        std::atomic<int> view{0}, track{0}, touched{-1};
        std::atomic<int> soundPage{0};  // of the knobs of DAISY VA
        std::atomic<uint8_t> muted{0}, solo{0};
        std::atomic<uint8_t> holding{0};  // the page of the held button: Mute, Solo, Copy or Erase
        std::atomic<uint8_t> copyWhat{0};  // CopyWhat, which stays
        std::atomic<uint8_t> copyTargets{0};
        std::atomic<bool> pickHeld{false};  // the page of the engines
        std::atomic<uint8_t> pickChoice{0}, pickBefore{0};
        std::atomic<int8_t> copyAsks{-1};
        std::atomic<bool> holdShown{false}, mixAtBar{false};
        std::atomic<uint8_t> missing{0};  // tracks whose file waits to be chosen or skipped
        std::atomic<bool> shiftShown{false};  // the Shift page
        std::atomic<MixWait> waiting{MixWait{}};
        std::atomic<uint8_t> engine[kNumTracks];
        std::atomic<int> selectedStep[kNumTracks];
        std::atomic<uint16_t> newNote[kNumTracks];  // see SetNewNote
        std::atomic<int> seqPage{0};
        std::atomic<uint8_t> padMode{0};
        std::atomic<uint8_t> overlay{0};
        std::atomic<bool> fixedVel{false};
        std::atomic<float> fixedVelocity{110.0f / 127.0f};
        std::atomic<float> padSensitivity{kDefaultPadSensitivity};
        std::atomic<int> octave{2};
        std::atomic<bool> rec{false};
        std::atomic<bool> recReplaces{false};  // REPLACE instead of ADD, see Recording.cpp
        std::atomic<int> click{1}, clickLevel{60}, countIn{1}, noteLength{0};  // see DeviceSettings
        std::atomic<bool> follow{true};
        std::atomic<bool> shiftHeld{false};
        std::atomic<bool> eraseHeld{false};
        std::atomic<bool> noteRepeat{false};
        std::atomic<uint8_t> repeatRate{uint8_t(RepeatRate::Sixteenth)};
        std::atomic<float> repeatGate{0.65f};
        std::atomic<float> repeatVel{0.88f};
        std::atomic<ArpSettings> arp{ArpSettings{}};
        std::atomic<uint8_t> stripMode{uint8_t(StripMode::Pitch)};
        std::atomic<uint8_t> stripEffect{0};  // of kStripEffects
        std::atomic<float> stripPos{-1.0f};
        std::atomic<float> masterVolume{1.0f};
        std::atomic<uint8_t> transportFocus{0};  // TEMPO, SWING, VOLUME or kRepeatFocus: who opened the page
        std::atomic<bool> lockActive{false};
        std::atomic<int> snapshotRow{0}, snapshotRowTrack{0};  // the list of another track starts at its top
        std::atomic<bool> eventsMode{false};
        std::atomic<bool> stepHeld{false}, stepCopied{false};
        std::atomic<uint8_t> noteMode{0};  // the PadMode before STEP, for choosing the note of a step
        std::atomic<bool> automation{false};
        std::atomic<int> autoSlot{0};  // of the Automation page
        std::atomic<bool> stepFull{false};
        std::atomic<int8_t> pickedNote{-1};  // of the selected step, for the knobs of the Step page. -1 = all
        std::atomic<bool> dupHeld{false};
        std::atomic<uint8_t> asked{0};  // Action
        std::atomic<uint8_t> notice{0};  // Notice
        std::atomic<bool> tracksShown{false};  // UiState::tracksShown
        std::atomic<uint8_t> noticeScene{0};
        std::atomic<int> noticeMark{0};
        std::atomic<uint8_t> activePat{0};
        std::atomic<uint8_t> activeScene{0};
        std::atomic<bool> songChain{false};
        std::atomic<float> params[kNumTracks][kNumParams];
        std::atomic<float> level[kNumTracks], pan[kNumTracks], sendB[kNumTracks], pump[kNumTracks];
        std::atomic<float> trim[kNumTracks];  // dB
        std::atomic<float> fx[kNumFxParams];
        std::atomic<int> fxPage{0};
        std::atomic<int> settingsPage{0};
        std::atomic<int> settingsTurning{-1};  // the knob that the 4D encoder turns
        std::atomic<bool> shutDown{false};
        std::atomic<int> periods{0}, backlight{-1}, midiChannel{1};  // DeviceSettings
        std::atomic<int> lessonsDone{0};       // a bit per lesson
        std::atomic<bool> learnShown{false};  // LEARN has been open once
        // From the main thread.
        std::atomic<int> deviceBacklight{-1};
        std::atomic<bool> setsBuffer{false};
        std::atomic<bool> perform{false}, performHeld{false};
        std::atomic<uint16_t> padsHeld{0};
        std::atomic<int8_t> padNewest{-1};  // of those that play a note, the one that was hit last
        std::atomic<uint32_t> taps{0};
        std::atomic<uint32_t> throwHeld{0};
        std::atomic<uint8_t> throwPage{0};
        std::atomic<float> throwAmount{kThrowAmount};
    };

    void InputLoop();
    void Service();
    void UiLoop();
    void ReadUi(UiState& s);
    PanelState PanelFor(const UiState& s);
    void Handle(const InputEvent& event);
    void SendToAudio(const AudioEvent& event);
    void SetTrim(int track, float db);
    void SyncTrackMutes();
    // The Shift page, see ShiftPage.cpp.
    void WatchShift(const InputEvent& e);
    void ServiceShift();

    // LEARN: Learn.cpp. What the user is asked to do now:
    struct LearnHint {
        LearnTarget target;
        const char* say;
        const char* why;
        int held;  // the Button that has to be held with it, or -1
    };
    bool InLesson() const { return learn_.phase == LearnState::Phase::Do || learn_.phase == LearnState::Phase::Done; }
    bool LessonAllows(Action action) const { return !InLesson() || AllowedInLesson(action, learn_.lesson); }
    LearnFacts LearnNow();
    LearnHint HintNow(const LearnFacts& now) const;
    void PublishLearn(const LearnFacts* now);
    std::unique_ptr<ProjectData> LessonSong(int lesson) const;
    void KeepSong();
    void RestoreSong();
    void QuietModes();
    void StartLesson(int lesson);
    void EnterStep(int step);
    void FinishLesson(bool finished);
    void OpenLearn();
    void SelectLesson(int direction);
    void LearnAction(Action action);
    bool HandleLearn(const InputEvent& event);
    void WatchLearn(const InputEvent& event);
    void ServiceLearn();
    void Pretend(const InputEvent& event);
    void StopShow();
    void ShowStep(const LearnHint& hint);
    // Of the song that is the user's own, which waits during a lesson.
    bool SongUnsaved() const;

    // DUPLICATE and ERASE, held: CopyHold.cpp.
    Overlay HeldPage() const;
    bool HandleCopyErase(const InputEvent& event);
    void ServiceCopy();
    bool AnswersCopy(const InputEvent& event) const;
    void CopyToTrack(int to);
    void CopyPatternTo(int from, int to);
    void CopySoundTo(int from, int to);
    bool SameSound(int a, int b) const;
    bool PlainSound(int track) const;
    const SeqTrackPattern& PatternIn(int track, int slot) const;
    void KeepOverwritten(int track, int slot, const SeqTrackPattern& old);
    // Sampling.cpp.
    RecordSettings RecordNow() const;
    void ToggleSamplingPage();
    void RecordTake();
    void KeepTake();
    void DiscardTake();
    void TakeEnded();
    void SliceTake(int track, uint32_t serial);
    void TurnSamplingKnob(int slot, float change);
    void ServiceSampling();
    static void LineInCallback(void* user, const float* stereo, size_t frames);
    // Arpeggio.cpp.
    void RepeatPadDown(int pad, float velocity);
    void RepeatPadUp(int pad);
    void CollectRepeatNotes();
    void PublishArp();
    void ToggleRepeat(bool arp);
    void TurnArpKnob(int slot, float change);
    void StartChord(int pad, float velocity);
    void EndChord(int pad);
    void ServiceStrum();
    // MUTE and SOLO, see MixHold.cpp.
    bool HandleHold(const InputEvent& event);
    void ServiceHold();
    bool PageHeld(Button b) const;
    int HeldPageButton() const;  // once it is more than a tap, or -1
    void StartPageHold(Button b);
    void EndPageHold();
    void OpenWaitingPage();
    void ServicePageHold();
    bool HandlePageHold(const InputEvent& event);
    void ToggleNow(int track, bool solo);
    void ToggleHeld(int track, bool solo);
    void AllOn();
    uint32_t NextBar() const;
    void TakeSwitchedMutes();
    void ServiceMutes();
    void PublishPattern();
    void PublishBrain();
    void PublishBank();
    void SyncActiveTrackToBank(int track);
    void RequestPatternSlot(int track, int slot);
    void KeepHistory(const InputEvent* event);
    PatternHistory* HistoryOf(int track);  // null if it belongs to another pattern slot
    void Undo(int track, bool redo = false);
    void UndoNote(int track, bool redo = false);
    void KeepNotes(int track, bool recorded);
    void ShiftPadHit(int pad);
    void SlotOverwritten(int track, int slot);
    void TakePatternSlot(int track, int slot);
    void ApplyPatternSlot(int track, int slot);
    void RequestScene(int sceneIdx);
    void ApplyScene(int sceneIdx, uint32_t startStep);
    void SelectScene(int sceneIdx);
    void StoreScene(int sceneIdx);
    void ClearScene(int sceneIdx);
    void MoveScene(int from, int to);
    void CopyScene();
    void ToggleSong();
    void ScenesChanged();
    void TurnSceneKnob(int slot, float change);
    // Patterns or a scene that start at a later step.
    struct PlannedSwitch {
        uint32_t atStep = 0;
        uint32_t revision = 0;  // of the patterns and scenes, because an edit has to be sent again
        uint8_t solo = 0;       // decides with the scene what is silent
        int8_t scene = -1;
        int8_t pattern[kNumTracks] = {-1, -1, -1, -1, -1, -1, -1, -1};
        // Mutes that wait for their bar.
        bool mutes = false;
        uint32_t muteStep = 0;
        uint8_t silent = 0;

        bool Any() const {  // patterns or a scene
            bool any = scene >= 0;
            for (int8_t p : pattern) any = any || p >= 0;
            return any;
        }
        bool operator!=(const PlannedSwitch& o) const {
            return atStep != o.atStep || revision != o.revision || solo != o.solo || scene != o.scene ||
                   mutes != o.mutes || muteStep != o.muteStep || silent != o.silent ||
                   std::memcmp(pattern, o.pattern, sizeof pattern) != 0;
        }
    };
    PlannedSwitch PlanSwitch() const;
    void PlanMutes(PlannedSwitch& plan) const;
    void SendSwitch(const PlannedSwitch& plan);
    void ServicePatternQueue();
    // The key that tracks follow, see Brain.cpp.
    void ServiceBrain();
    void SetLeading(bool on);
    void LeadTo(int pad);
    void ReadStepKnobs(int track, int step);
    void SelectStep(int track, int step);
    void ToggleStep(int track, int step);
    bool AfterEnd(int track, int step);  // then the title says so
    // The note that new steps of a track get: the last one played there. -1: none yet, so steps get what they held.
    static constexpr uint16_t kNoNewNote = 0xFFFF, kOnDrums = 0x80;
    int NewNote(int track) const;
    void SetNewNote(int track, int note);
    bool ChoosesDrum(int track) const;
    void TurnDrum(int track, float turn);
    void EndDrum();
    struct {
        bool on = false;
        uint8_t track = 0, count = 0, notes[kStepNotes] = {};
        std::chrono::steady_clock::time_point off{};
    } drum_;  // that DRUM lets one hear, or the 4D encoder
    void TurnToStep(int track, int direction);
    void NewStepsTakeNote(int track, const SeqTrackPattern& before);
    SeqStep& SelectedStep(int track);
    void StepPadDown(int pad);
    void StepPadUp(int pad);
    void OpenHeldStep();
    void EndStepHold();
    void ServiceStepHold();
    void SetEventsMode(bool on);
    bool LocksKnobs() const { return model_.eventsMode || model_.stepHeld; }
    bool PadsChoose() const { return model_.eventsMode && Overlay(model_.overlay.load()) == Overlay::Step; }
    PadMode PadModeNow() const;
    void TurnStepKnob(int slot, float change);
    void PickNote(int direction);
    void EventPadDown(int pad, int track, const uint8_t notes[4], int count);
    void EventPadUp(int pad);
    void TurnPage(int direction);
    void ServicePage();
    void SetRec(bool on);
    void StepsStartNow(int countIn = 0);
    bool CountingIn();
    void ToggleClick();
    void ToggleRecordingPage();
    void SetRecReplaces(bool replaces);
    void TurnRecordingKnob(int slot, float change);
    void ServiceClick();
    double HeardAt(SeqTime::Clock::time_point when);
    SeqTrackPattern& PatternAt(int track, uint32_t step, uint8_t& source);
    void PublishRecorded(int track, uint8_t source);
    void RecordHit(int pad, int track, const uint8_t* notes, int count, float velocity);
    void EndRecordedNote(int pad);
    bool EmptySteps(int track, uint32_t last);
    void ServiceRecording();
    void ServiceEngineSwaps();
    void RequestEngineSwap(int track, EngineId engine);
    bool StartEngineSwap(int track, EngineId engine);
    EngineId NextEngine(int track, EngineId current) const;
    void AssignFile(int track, LoadedFile file, const char* name, bool downmix, const FileCheck& check);
    void SetTrackEngine(int track, EngineId engine);
    float EngineDefault(int track, EngineId engine, int slot) const;
    void SelectFile(int direction);
    void LoadSelectedFile(const char* name, bool downmix);
    // The sound page and the sound of each track, see SoundPage.cpp.
    struct TrackSound {
        EngineId engine = EngineId::DaisyVa;
        float params[kNumParams] = {};
        float trim = 0.0f;
        bool hasPatch = false;
        Dx7Patch patch;
        char name[kMaxSoundName] = {};
        LoadedFile loaded;  // empty while the file is on its way, or if it is missing
        char file[kMaxFileName] = {};
        FileCheck check;
        bool changed = false, downmix = false;  // as in TrackSource
    };
    // For UNDO. The file only by its name, because the sample RAM is small: going back loads it again.
    using SoundStep = TrackSound;  // with `loaded` empty
    SoundStep SoundStepOf(int track) const;
    static bool SameStep(const SoundStep& a, const SoundStep& b);
    void KeepSounds(const InputEvent* event);
    void ForgetSounds(int track);
    void UndoTrackSound(bool redo);
    void RestoreSound(int track, const SoundStep& step);
    // The page of the engines, see EnginePopup.cpp.
    struct EnginePick {
        bool open = false, held = false;
        bool changed = false;  // the track is not as it was
        int track = 0;
        Overlay back = Overlay::None;
        EngineId choice = EngineId::DaisyVa, now = EngineId::DaisyVa;  // now: on the track. Not the same without a file
        SoundStep before;
        float knobs[kNumEngines][kNumEngineKnobs] = {};
        bool kept[kNumEngines] = {};
    };
    bool CanHoldEncoder() const;
    bool HasEngine(int track, EngineId engine) const;
    void OpenEngines(bool held);
    void PublishPick();
    void TryEngine(EngineId engine);
    void PutBackEngine();
    void CloseEngines();
    void CancelEngines();
    void TakeEngine();
    void ToggleEngines();
    void SyncEngines();
    void ServiceEngines();
    bool HandleEngines(const InputEvent& e);
    void PushEncoder();
    struct Audition {
        bool open = false;
        int track = 0;
        bool haveBase = false;  // opened and kept are filled in
        bool pending = false;   // the track has a sound that is not kept
        bool wanted = false;    // the highlighted one is not on the track yet
        bool hear = false, noteOn = false;
        uint8_t slices = 0;                     // still to be heard
        std::chrono::milliseconds length{};     // of a note
        uint8_t note = 60;
        std::chrono::steady_clock::time_point due{}, noteOff{};
        TrackSound opened, kept;  // when the page opened, and after the last USE IT
    };
    void LoadFactorySounds();
    TrackSound CaptureSound(int track) const;
    void ApplySound(int track, const TrackSound& sound);
    TrackSound WithSound(const TrackSound& base, const Sound& sound) const;
    static bool SameSounds(const TrackSound& a, const TrackSound& b);
    std::vector<const Sound*> SoundsOfTab(int tab) const;
    int SoundCount(int tab) const;
    uint32_t FilledTabs() const;
    bool IsMine(const Sound* sound) const;
    bool HighlightSound(EngineId engine, const char* name);
    int SelectedEntry() const;
    bool SoundAt(int tab, int index, Sound& out) const;
    const Sound* FindSound(EngineId engine, const char* name) const;
    bool IsFavourite(const Sound& sound) const;
    void ChooseBank();
    void AuditionSoon(std::chrono::milliseconds rest);
    void ToggleSoundPage();
    void CloseChoice(Overlay page);
    void SyncSoundPage();
    void EndAudition();
    void AuditionNow();
    void StopHearing();
    void HearAgain();
    bool HighlightedOnTrack() const;
    void KeepSound();
    void ServiceSounds();
    void SetSoundTab(int tab);
    void StepSoundTab(int direction);
    void SetSoundFilter(int filter);
    void SelectSound(int direction);
    void UseSound();
    void UndoSound();
    void SoundPageKnob(int slot, float change);
    void FillSoundState(SamplerState& s);
    void CycleEngine(int direction = 1);
    int TurnInList(int slot, float change);
    int listKnob_ = -1;  // the knob that listTurn_ belongs to
    float listTurn_ = 0.0f;
    void SetEngine(int track, EngineId engine);
    std::string ExportName() const;
    void ExportMidi();
    void ExportStems();
    void StopStems();  // gives up on an export and waits for its thread
    void SavePatternFile();
    void LoadPatternFile();
    void ServiceFiles();
    bool CanSaveSound(int track) const;
    void SaveSound();
    void SaveNamed(Action action);
    void DeleteSound();
    void FavouriteSound();
    void WriteSoundFiles(bool favourites);
    void LoadFileOnto(int track, const char* name, bool downmix);
    void SelectBrowserFile(int direction);
    void RequestPreview(std::chrono::milliseconds delay);
    void DropPreview();
    bool PreviewInTheWay(const char* name);
    void ServicePreview();
    bool RefreshFileList();
    void UpdateBrowserLists();
    const char* BrowserFile() const;
    bool BankReady() const;
    void ServiceBank();
    ProjectData CollectProject() const;
    void ApplyProject(const ProjectData& project);
    void SelectProject(int direction);
    void SaveProject(bool asNew);
    void MakeBundle();
    void LoadSelectedProject();
    // ProjectAudition.cpp
    bool MusicOn() const;
    bool HighlightedIsOpen() const;
    bool ReadingProject() const;
    void ListenSoon();
    void StopListening();
    void ServiceListening();
    void PlayFromTop();
    bool Unsaved() const { return WriteProject(CollectProject()) != savedProject_; }
    bool MayLose() const { return !InLesson() && Unsaved(); }  // the song of a lesson is no loss
    void NewProject();
    void ServiceRecovery();
    // SETTINGS, see SettingsPage.cpp.
    DeviceSettings SettingsNow() const;
    void ApplySettings(const DeviceSettings& settings);
    void ServiceSettings();
    void SelectSettingsPage(int direction);
    void TurnSettingsKnob(int slot, float change);
    void ChangeSetting(int slot, int steps);
    bool HasSetting(int slot) const;
    void PushSettings();
    void TurnSettings(int direction);
    void SettingsAction(Action action);
    static void SendMidi(void* app, const AudioEvent& event);
    std::unique_ptr<Recovery> MakeRecovery() const;
    void StartUnnamed(const ProjectData& project, ProjectState::Status status);
    const char* VersionsName() const;
    void ShowVersions();
    void SelectVersion(int direction);
    void OpenVersion();
    void ServiceVersions();
    void CompareVersion();
    // The Name page, RENAME and DELETE: AppNames.cpp.
    void ShowNamePage();
    void NamePad(int pad);
    void NameKnob(int slot, float change);
    void NameArrow(int direction);
    void NameAction(Action action);
    void DeleteProject();
    void HandleNameResult(const ProjectResult& result);
    void RunAction(Action action);
    // The page for missing files: AppMissing.cpp.
    uint8_t BrokenTracks() const;
    void ForgetMissing();
    void ShowMissing();
    void OpenMissing();
    bool ServiceMissing();
    bool FillMissing(uint8_t waiting);
    void SelectMissing(int direction);
    void SelectChoice(int direction);
    void MissingKnob(int slot, float change);
    void MissingAction(Action action);
    const char* PreviewFile() const;
    bool Confirmed(Action action);
    void ShowNotice(Notice notice, std::chrono::milliseconds time);
    void ServiceNotice();
    bool HandleClearKey(const InputEvent& event);
    void ServiceClearKey();
    void AskClear();
    void ClearPatterns(uint8_t tracks);
    bool ClearIsLast(int track, bool redo) const;
    bool UndoClear(int track, bool redo);
    void StepTrack(int direction);
    void TurnToSounds(int direction);
    void SaveFromAnywhere();
    void SelectTrack(int track);
    void CloseSampling();
    void MixPatterns();
    void ServiceProjects();
    void PublishProject();
    void ServiceLoader();
    void HandleLoadResult(const LoadResult& result);
    void PublishSampler();
    void HandlePadHit(int pad, float velocity);
    void HandleStripTouch(float pos);
    void ReleaseStripState();
    void HandlePerform(bool down);
    bool PerformActive() const { return performHeld_ || performLatched_; }
    void SetThrowAmount(float amount);
    void StartThrow(int pad, int id);
    void TapPerform();
    void SelectStripEffect(int by);
    void EndThrow(int pad);
    void ServicePerform();
    void HandleTapTempo();
    void WatchKnobTap(const InputEvent& e);
    void LockKnobs();
    void RestoreKnobs(int only = -1);  // only: one track, without the effects and macros
    void ReadKnobs(KnobState& knobs) const;  // all but the macros
    void FillSnapshot(UiState& s) const;     // the knobs as they are now, with s.track and s.macros set
    UiState SnapshotNow() const;             // for the input thread: what the Snapshot page would show
    void HandleLockButton();
    void SetLockActive(bool on);
    void RunSnapshotAction(Action action);
    void ScrollSnapshot(int step);
    void TurnSnapshotKnob(int slot, float change);
    bool ArrowsTurnPages() const;
    bool MoveInList(Button direction);
    void SetMod(int track, float offset, float vibrato);
    void TurnTrackKnob(int slot, int encoder, float change);
    int SoundKnob(int encoder) const;  // the slot that an encoder turns on the SOUND view
    void EraseAutomation(int track, int slot);
    void StopAutomation();
    void ServiceAutomation();
    // The Automation page, see AutomationPage.cpp.
    void ToggleAutomationPage();
    int ShownAutomation() const;  // the slot, -1 if nothing is recorded
    void ChooseAutomationKnob(int direction);
    void TurnAutomationKnob(int knob, float change);
    void AutomationPadDown(int pad);
    void AutomationPadErase(int pad);
    bool AutomationStrip(float pos);
    void EraseTouched(int encoder);
    // The knobs that steps can lock and macros can move: the 8 parameters of the track, LEVEL, PAN and SEND B.
    template <typename AnyModel>
    static auto& KnobOf(AnyModel& model, int track, int slot) {
        return slot < kNumParams    ? model.params[track][slot]
               : slot == kLockLevel ? model.level[track]
               : slot == kLockPan   ? model.pan[track]
                                    : model.sendB[track];
    }
    float Knob(int track, int slot) const { return KnobOf(model_, track, slot).load(std::memory_order_relaxed); }
    void SetKnob(int track, int slot, float value);
    void UpdateRests(Macro (&macros)[kNumMacros]) const;
    void HoldMacros();
    void MoveTargets(const Macro& macro);
    void AssignMacro(int slot);
    void RemoveMacroTarget(Macro& macro, int index);
    void TurnMacroKnob(int slot, float change);
    void HandleMacroButton();
    void PublishMacros();

    Mk3Backend& mk3_;
    SamplePool samplePool_;
    SampleLoader loader_{samplePool_};
    LoadedFile trackFile_[kNumTracks];  // input thread
    struct TrackSource {  // what a project has to remember. The file may be missing
        char file[kMaxFileName] = {};
        FileCheck check;
        bool changed = false;  // what is loaded is not the file that check belongs to
        bool downmix = false;
        bool hasPatch = false;
        Dx7Patch patch;
    };
    TrackSource sources_[kNumTracks];
    struct TrackLoad {
        uint32_t serial = 0;       // of the newest request. Results of older ones are thrown away
        bool wanted = false;       // not sent to the loader yet
        bool unloadFirst = false;  // waiting for the old file to leave RAM
        bool downmix = false;
        bool keepEngine = false;  // for a project, where the track may play something else
        bool chosen = false;      // on the page for missing files, so it is a change of the project
        char name[kMaxFileName] = {};
        FileCheck check;  // of the file a project was made with
    };
    TrackLoad loads_[kNumTracks];
    int loadingTrack_ = -1;  // one file at a time, so that a newer pick replaces one that still waits
    int selectedFile_ = 0;
    char selectedName_[kMaxFileName] = {};
    uint32_t seenList_ = 0;
    // Listening to projects on the FILE page.
    struct Listening {
        bool wanted = false;  // the highlighted project is opened once it has rested
        bool next = false;    // the project that is being read will play
        bool plays = false;   // the open project starts when its files are there
        bool down = false;    // the 4D encoder was pushed to open one, and nobody knows yet for how long
        bool closes = false;  // FILE goes when that project is there, unless the push turns out to be for listening
        std::chrono::steady_clock::time_point due{}, since{};
    } listen_;
    enum class MissingCheck : uint8_t { None, Applied, Reading, Known };  // of the files of the last project
    MissingCheck missingState_ = MissingCheck::None;
    struct { int track = -1; uint32_t serial = 0; } fileCloses_;  // the load that closes the page of the sounds
    int missingView_ = 0;  // what was shown when it arrived
    Overlay missingOver_ = Overlay::None;
    uint8_t skipped_ = 0;     // tracks
    uint8_t loadFailed_ = 0;  // tracks whose file was there but could not be loaded
    int missingTrack_ = -1;   // the first track of the selected file
    char missingName_[kMaxFileName] = {};  // the file that the choices are for
    char missingChoices_[kSimilarFiles][kMaxFileName] = {};
    uint32_t missingBytes_[kSimilarFiles] = {};
    int missingCount_ = 0, missingChoice_ = 0;  // missingCount_ is the entry that leads to the browser
    uint32_t missingSeen_ = 0;  // the revision of the list that the choices are from
    char missingError_[32] = {};
    struct BrowserList {
        uint16_t files[kMaxFiles];  // indexes into the loader's list for this type
        int count = 0;
        int selected = 0;
        char name[kMaxFileName] = {};  // of the selected file
    };
    static constexpr int kFileList = 0, kBankList = 1;  // WAV and SF2 files, and DX7 banks
    BrowserList browserLists_[2];
    std::unique_ptr<Dx7Bank> dx7Bank_;     // the selected one, null if it could not be read
    char bankName_[kMaxFileName] = {};  // which file dx7Bank_ came from, empty if none was read
    char bankAsked_[kMaxFileName] = {};
    bool bankPending_ = false;
    int voice_ = 0;  // of the selected bank
    SoundList factory_, mine_;
    char soundName_[kNumTracks][kMaxSoundName] = {};  // empty: none was chosen for the track
    int soundAt_[BrowserState::kTabs] = {};
    std::vector<std::string> favourites_;
    char patternFile_[kMaxFileName] = {};  // the last one saved or loaded
    std::unique_ptr<StemJob> stems_;       // while stemThread_ reads it
    std::thread stemThread_;
    std::atomic<int> stemPercent_{0}, stemDone_{0};  // done: 0 = not, 1 = written, -1 = it failed
    std::atomic<bool> stemCancel_{false};
    Sound saveDraft_;
    char replaceAsked_[kMaxSoundName] = {};
    char deleteSound_[kMaxSoundName] = {};
    Audition audition_;
    uint32_t seenProjects_ = 0;
    int selectedProject_ = 0;
    char selectedProjectName_[kMaxFileName] = {};
    char projectName_[kMaxFileName] = {};  // where SHIFT + FILE saves, empty for a new project, or a bundle
    char projectTitle_[64] = {}, projectAuthor_[64] = {};
    bool projectFromNewer_ = false;  // saving over its file would lose what this version cannot read
    std::string savedProject_;             // as it was last saved or loaded, to notice changes
    std::string savingProject_;
    bool projectBusy_ = false;
    bool continueLast_ = false;
    bool keepUnsaved_ = false;
    bool opening_ = false;  // the last project is still being read
    bool (*onCard_)(const std::string&) = nullptr;
    struct RecoveryState {
        // Written this long after the last change, and this often while changes go on. The tests shorten them.
        std::chrono::milliseconds quiet{3000}, most{30000}, look{1000};
        std::chrono::steady_clock::time_point next{}, first{}, last{};
        bool pending = false;
        std::unique_ptr<unsigned char[]> seen, now;  // a ProjectData each, to compare byte by byte
    };
    RecoveryState recovery_;
    Goodbye goodbye_ = Goodbye::Saved;  // since Stop
    bool keepSettings_ = false, welcome_ = false;
    UseLog useLog_;
    int marks_ = 0;  // the number of the last one
    std::unique_ptr<std::string> mark_;  // waits for the loader
    void MarkMoment();
    void ServiceUseLog();
    DeviceSettings settingsKept_, settingsSeen_;  // in the file, and at the last look
    std::chrono::steady_clock::time_point settingsChanged_{};
    float settingsTurn_ = 0.0f;  // movement of a knob that has not made a full step yet
    int settingsTurnSlot_ = -1;
    int tones_ = 0;  // how often TEST TONE was used, for the tests
    Snapshot<DeviceStatus> uiDevice_;
    char versionsAsked_[kMaxFileName] = {};      // the project that the VERSIONS page is about
    std::unique_ptr<ProjectVersions> versions_;  // while the page is open and its files are read
    std::chrono::steady_clock::time_point versionsCompared_{};
    char renameFrom_[kMaxFileName] = {};   // what the Name page renames, as the list calls it
    char deleteAsked_[kMaxFileName] = {};  // what the first press of DELETE was about
    int namePad_ = -1;                     // the last letter pad, for the next letter of it
    std::chrono::steady_clock::time_point nameTapped_{};
    float nameTurn_[2] = {};  // LETTER and PLACE: movements that have not made a full step yet
    float browserTurn_ = 0.0f;     // movement of a knob that has not made a full step yet
    int browserTurnSlot_ = -1;
    struct PreviewRequest {
        bool wanted = false;  // not sent to the loader yet
        std::chrono::steady_clock::time_point due{};
        bool cancelled = false;           // the loader's result comes too late
        char current[kMaxFileName] = {};  // the file being loaded or played, empty if none
    };
    PreviewRequest preview_;
    SamplerState sampler_;
    Snapshot<SamplerState> uiSampler_;
    struct Learning {
        using Time = std::chrono::steady_clock::time_point;
        LearnState::Phase phase = LearnState::Phase::Off;
        int lesson = 0, step = 0;
        bool keys = false, after = false;
        LearnFacts start;  // when the step began
        Time doneAt{}, turnedAt{};
        uint32_t lastPosition = 0;
        // Since the step began, see LearnFacts.
        uint16_t hits = 0;
        int moves = 0, throwsDone = 0, heard = 0;
        int wrote = -1;  // see LearnFacts
        bool ownFile = false;  // the open file is one that this lesson has made, so SAVE goes there again

        // SHOW ME. What it holds down is let go when it ends, or when the user does something.
        struct Show {
            bool on = false;
            int button = -1, pad = -1;            // held for the step
            int tapButton = -1, tapPad = -1;      // down for a moment
            Time next{}, up{};
            int turns = 0;
        } show;

        // The song of the user, as it was before the first lesson.
        struct Kept {
            ProjectData project;
            char name[kMaxFileName] = {};
            std::string saved;
            bool fromNewer = false;
            uint8_t skipped = 0;
            int view = 0, track = 0, fxPage = 0, soundPage = 0, octave = 2;
            uint8_t padMode = 0, noteMode = 0, stripMode = 0, solo = 0, copyWhat = 0;
            bool follow = true, mixAtBar = false, lockActive = false;
            KnobState lock;
        };
        std::unique_ptr<Kept> kept;
    };
    Learning learn_;
    Snapshot<LearnState> uiLearn_;
    AudioInput* audioInput_ = nullptr;
    bool inputOpen_ = false;
    SamplingState sampling_;
    Snapshot<SamplingState> uiSampling_;
    std::shared_ptr<Sample> takeRam_;  // while the page is open or there is a take
    bool takeSaving_ = false, takeDropped_ = false;
    int takeKept_ = -1;  // the track of the last one since the page was opened
    bool quietSave_ = false;  // SHIFT + FILE: the title says how it went
    std::chrono::steady_clock::time_point noticeEnds_{}, tracksEnd_{};
    int takeTrack_ = -1;  // whose file is on its way, with its load's serial and the slices it gets
    uint32_t takeSerial_ = 0;
    uint8_t takeSlices_ = 1;
    float samplingKnobs_[kNumEncoders]{};
    float weaveKnob_ = 0.0f;
    int samplerTrack_ = -1;      // what sampler_ was last filled for
    const void* samplerShown_ = nullptr;
    AudioCore core_;
    MidiInput midi_{SendMidi, this};  // thread of the MIDI port
    Ui ui_;
    Model model_;
    PatternState pattern_;
    Snapshot<PatternState> uiPattern_;
    BrainState brain_, shownBrain_;
    Snapshot<BrainState> uiBrain_;
    SeqTrackPattern patternBank_[kNumTracks][kPatternSlots];
    PatternHistory history_[kNumTracks];
    // The last CLEAR of all patterns, of one track or of all. One step of UNDO, although a history knows one pattern.
    struct Cleared {
        SeqTrackPattern patterns[kNumTracks][kPatternSlots];
        uint32_t position[kNumTracks] = {};  // of the history of the track after it
        uint8_t slot[kNumTracks] = {}, tracks = 0;
        bool added[kNumTracks] = {}, song = false, undone = false;
        uint32_t revision = 0;  // of the pattern when it was undone: REDO only as long as nothing else has changed
    };
    std::unique_ptr<Cleared> cleared_;
    int clearKey_ = -1;  // CLEAR is down: what it does depends on how long
    std::chrono::steady_clock::time_point clearSince_{};
    PatternHistory notes_[kNumTracks];  // the notes of the last recording one by one, until anything else changes
    SeqTrackPattern seen_[kNumTracks];  // as they were at the last KeepHistory
    History<SoundStep> soundHistory_[kNumTracks];
    SoundStep seenSound_[kNumTracks];
    EnginePick pick_;
    bool encoderDown_ = false;  // pushed, and nobody knows yet for how long
    std::chrono::steady_clock::time_point encoderSince_{};
    uint8_t seenSource_[kNumTracks] = {};
    uint32_t seenRevision_ = 0;
    SeqTrackPattern patternClipboard_;
    bool patternCopied_ = false;
    float engineKnobs_[kNumTracks][kNumEngines][kNumEngineKnobs] = {};
    bool engineKept_[kNumTracks][kNumEngines] = {};
    SceneSlot scenes_[kNumScenes];
    uint32_t scenesRevision_ = 0;
    float sceneKnobs_[kNumEncoders] = {};
    PatternBankSummary bank_;
    Snapshot<PatternBankSummary> uiBank_;
    KnobState lock_;  // what LOCK goes back to
    Snapshot<KnobState> uiLock_;
    bool lockActive_ = false;
    float snapshotKnobs_[2] = {};  // TRACK and LIST of the Snapshot page
    MacroState macros_;
    Snapshot<MacroState> uiMacros_;
    // Where a macro last put each knob. If the knob is somewhere else, something else has moved it since.
    float macroPut_[kNumTracks][kNumLockSlots] = {};
    bool dupHeld_ = false;
    struct KnobRecording {  // a knob that AUTO is writing into the steps
        bool on = false;
        int encoder = 0;
        float value = 0.0f;
        std::chrono::steady_clock::time_point lastTurn{};
    };
    KnobRecording recording_[kNumLockSlots];
    float autoTurn_[2] = {};     // KNOB and STEP of the Automation page, movements smaller than one choice
    bool stripEditing_ = false;  // a finger on the strip is setting the value of a held step
    uint32_t stripTouches_ = 0;
    int recordingTrack_ = 0;
    uint32_t recordedStep_ = 0;  // the last step they were written into
    uint32_t rngState_ = 0xC0FFEE11u;
    PatternSwitch nextSwitch_;  // the last one that went to the audio thread
    PlannedSwitch planned_;     // what it does. Empty once it is done
    ButtonHold hold_;
    struct PageHold {
        int button = -1;  // the last one that went down, see HasTapAndHold
        bool wasOpen = false, opened = false, used = false;
        bool waits = false;  // the page is still to come
        PadMode mode = PadMode::Pad;
        int view = 0;
        Overlay before = Overlay::None;
        ButtonHold::Clock::time_point since{};
    } pageHold_;
    ButtonHold shiftHold_;  // only SHIFT, see ShiftPage.cpp
    uint32_t waitStep_ = 0;  // the bar that Model::waiting is for
    uint32_t sceneStartStep_ = 0;
    float seqEnc_[kNumTracks][4] = {};
    float seqGlobalEnc_[2] = {};  // BPM and swing
    int pageTrack_ = 0;  // the track that seqPage was last shown for
    float stepKnobs_[8] = {};     // of the Step page, for whatever step they were turned
    float historyKnob_ = 0.0f;
    // What the track had when EUCLID or ROTATE began to turn, so that turning back brings all of its notes back.
    SeqTrackPattern beforeEuclid_;
    int euclidTrack_ = -1;
    uint32_t euclidRevision_ = 0;
    float noteKnobs_[3] = {};     // NOTE, EUCLID K and ROTATE, of whatever step and track they were turned for
    uint8_t noteTrack_[128] = {};       // input thread: the track each held note was started on
    uint8_t padHeldNotes_[16][4] = {};  // input thread: MIDI notes started by each held pad
    uint8_t padHeldCount_[16] = {};
    uint32_t padHeldSince_[16] = {};  // counts the hits
    uint32_t padHits_ = 0;
    void FindNewestPad();
    uint16_t PadThatSounds(uint16_t held) const;
    uint8_t padHeldTrack_[16] = {};
    // The notes that REC wrote when a pad was hit. They get their length when the pad is let go.
    struct RecordedNote {
        bool on = false;
        uint8_t track = 0, step = 0, source = 0;
        uint8_t count = 0, notes[kStepNotes] = {};
        uint32_t restart = 0;
        double start = 0.0;  // HeardAt
    };
    RecordedNote recorded_[16];
    // REPLACE goes once around the pattern, from the first hit on.
    struct Replacing {
        uint32_t next = 0, end = 0;  // steps since PLAY
        uint8_t source = 0;
        bool began = false;
    };
    Replacing replacing_[kNumTracks];
    SeqTime::Clock::time_point eventAt_{};      // input thread: now, when the last event has arrived
    SeqTime::Clock::time_point playStarted_{};  // and the one that started the pattern
    float recordingKnobs_[kNumEncoders] = {};
    int clickBefore_ = 1;       // what SHIFT + TAP goes back to
    int clickSent_ = -1;        // to the audio thread
    std::atomic<int> devicePeriods_{0};         // the buffer of the sound card, 0 if it is not known
    // A held step pad. The one that was hit last decides which step the knobs change.
    struct StepPad {
        bool on = false;
        bool remove = false;  // it was a hit on an existing step, which a short one removes
        bool opened = false;  // not a short hit any more
        uint8_t track = 0, step = 0, source = 0;
        std::chrono::steady_clock::time_point since{};
    };
    StepPad stepPads_[16];
    // A held pad while EVENTS is on: its notes are in the step now.
    struct EventPad {
        bool on = false;
        bool remove = false;  // they were there before, and a short hit takes them out
        uint8_t track = 0, step = 0, source = 0, count = 0;
        uint8_t notes[4] = {};
        std::chrono::steady_clock::time_point since{};
    };
    EventPad eventPads_[16];
    int eventOwner_ = -1;  // the pad that picked the note for the knobs
    int stepOwner_ = -1;
    bool stepPageOpened_ = false;  // by the held pad, so it goes back to stepBefore_
    int stepView_ = -1;  // the view that the held pad brought back while STEP is held
    Overlay stepBefore_ = Overlay::None;
    SeqStep stepClipboard_;
    bool shiftHeld_ = false;
    bool eraseHeld_ = false;
    bool eraseTap_ = false;  // SHIFT + ERASE, and nothing else since
    std::chrono::steady_clock::time_point eraseSince_{};
    std::chrono::steady_clock::time_point lastStopTime_{};
    bool hasLastStop_ = false;
    std::chrono::steady_clock::time_point tapTimes_[4]{};
    int tapCount_ = 0;
    bool performHeld_ = false, performLatched_ = false;
    bool performUsed_ = false;  // not a tap any more, so letting go does not select the strip mode
    std::chrono::steady_clock::time_point performDown_{};
    struct KnobTap {  // a knob that was touched and may be let go without turning it
        int knob = -1;
        float turned = 0.0f;
        int project = 0;
        Action asked = Action::None;
        std::chrono::steady_clock::time_point since{};
    };
    KnobTap tap_;
    static constexpr int kStripThrow = 16;  // the touch strip holds an effect like one more pad
    uint32_t throwPads_ = 0;    // pads whose release ends an effect instead of a note
    uint8_t throwId_[kStripThrow + 1]{};     // which one: the page may have changed since
    uint8_t throwTracks_[kStripThrow + 1]{};
    uint32_t throwRecorded_[kStripThrow + 1]{};  // the first step that is not recorded yet
    void RecordThrow(int pad, uint32_t step);
    void ServiceThrowLane();
    void EraseThrow(int pad);
    uint8_t padOrder_[16]{};  // pads of NOTE REPEAT, in the order they were hit
    int padOrderCount_ = 0;
    uint16_t padRepeats_ = 0;  // held pads whose notes come from NOTE REPEAT
    struct StrumNote {
        AudioEvent on;
        std::chrono::steady_clock::time_point at;
    };
    static constexpr int kStrumNotes = 16;
    StrumNote strum_[kStrumNotes];  // notes of chords that wait for their turn
    int strumCount_ = 0;
    float arpKnobs_[kNumEncoders]{};
    int stripStrumNote_ = -1;
    uint8_t stripStrumTrack_ = 0;
    int pendingEngine_[kNumTracks];  // input thread: coalesced engine swap waiting for spare buffer
    uint32_t shownTaps_ = 0;  // UI thread
    std::chrono::steady_clock::time_point tapShownUntil_{};
    std::atomic<bool> running_{false};
    std::atomic<float> load_{0.0f};
    bool audioThreadReady_ = false;
    std::thread inputThread_, uiThread_;
};

}  // namespace monad
