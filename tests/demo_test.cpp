// Checks the songs in demos/: every one is read and its files loaded. Playing a song through the whole program, from
// the first to the last scene, takes long, so without a FOLDER only the songs in kPlayed are played.
//
//   demo_test                 checks them, as CI does
//   demo_test FOLDER          plays every song and writes it as a WAV file, for listening
//   demo_test FOLDER tracks   writes every track by itself too, with its level
//   demo_test FOLDER tracks "SONG"   only this song
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "app/App.h"
#include "check.h"

using namespace monad;
namespace fs = std::filesystem;

namespace {

std::string TextOf(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// Events from the test. Counts how often the input thread has come round, so that the audio can wait for it.
struct DemoMk3 final : Mk3Backend {
    SpscRing<InputEvent, 64> events;
    std::atomic<uint32_t> rounds{0};
    std::atomic<int> scene{-1};
    std::atomic<uint32_t> shown{0};
    std::atomic<bool> chain{false}, files{false};  // files: the FILE page shows

    void Press(Button b) {
        CHECK(events.Push({InputEvent::Type::Button, uint8_t(b), 1.0f}));
        CHECK(events.Push({InputEvent::Type::Button, uint8_t(b), 0.0f}));  // on FILE, a push that is held plays
    }
    bool ReadInput(InputEvent& e, int) override {
        ++rounds;
        if (events.Pop(e)) return true;
        std::this_thread::yield();
        return false;
    }
    bool Blit(int, const Rect&, const uint16_t*, int) override { return true; }
    void ShowPanel(const PanelState& p) override {
        scene = int(p.activeScene), chain = p.songChain, files = p.overlay == Overlay::File;
        ++shown;
    }
};

struct Song {
    std::string name, text;
    fs::path folder;  // the bundle
    ProjectData project;
    int steps = 0;  // of all scenes in the chain
};

// Both the file and what is in it have to be as this program would write them, or a demo would load as "partly".
void CheckFiles(const Song& song) {
    SamplePool pool;
    const auto loader = std::make_unique<SampleLoader>(pool);
    loader->SetFolder((song.folder / "no such folder").u8string());
    loader->SetBundleFolder(song.folder.parent_path().u8string());
    loader->Start();
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectTrack& track = song.project.tracks[t];
        const bool plays = track.engine == EngineId::Sampler || track.engine == EngineId::SoundFont;
        CHECK(plays == (track.file[0] != 0), "%s, track %d", song.name.c_str(), t + 1);
        if (!plays) continue;
        CHECK(track.check.known && loader->RequestLoad(t, 1, track.file, track.downmix, track.check));
        LoadResult result{};
        for (int i = 0; i < 20000 && !loader->PopResult(result); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        const std::unique_ptr<LoadedFile> file(result.file);
        CHECK(file && !result.changed && result.check == track.check, "%s: %s", song.name.c_str(), track.file);
        CHECK(bool(file->font) == (track.engine == EngineId::SoundFont), "%s: %s", song.name.c_str(), track.file);
    }
    loader->Stop();
}

// A checksum of all notes and locks that the sequencer sends for a song, block by block: every scene, for 128 steps.
uint32_t NotesOf(const ProjectData& p) {
    uint32_t sum = 2166136261u;
    const auto add = [&](uint32_t value) {
        for (int i = 0; i < 4; ++i) sum = (sum ^ (value >> (8 * i) & 0xFF)) * 16777619u;
    };
    const auto pattern = std::make_unique<PatternState>();
    for (const SceneSlot& scene : p.scenes) {
        Sequencer sequencer;
        pattern->bpm = p.bpm;
        pattern->swing = p.swing;
        pattern->playing = true;
        for (int t = 0; t < kNumTracks; ++t) pattern->tracks[t] = p.tracks[t].patterns[scene.patternIdx[t] % kPatternSlots];
        for (uint32_t block = 0; sequencer.StepCount() < 128; ++block)
            sequencer.AdvanceBlock(*pattern, kControlFrames, [&](const Sequencer::Trigger& tr) {
                const uint32_t velocity = uint32_t(std::lround(tr.velocity * 1000.0f));  // the same on every computer
                add(block), add(tr.track), add(tr.note), add(velocity), add(tr.noteOn), add(tr.hasNote);
                for (int l = 0; tr.locks && l < kStepLocks; ++l) add(uint32_t(tr.locks[l].slot + 1) << 8 | tr.locks[l].value);
            });
    }
    return sum;
}

// What NotesOf gives for each song, from before a step could hold several notes. The songs must go on playing the same
// notes. After a change to a song itself, take the number that the test prints.
const struct {
    const char* song;
    uint32_t notes;
} kNotes[] = {
    {"Concrete Halo", 0x1DE534B4u},
    {"Corner Suite", 0x8F26A2E3u},
    {"Glitter Tax", 0xBE93A379u},
    {"Gold Dust Taxi", 0x2734DB64u},
    {"Kite Season", 0xFEC96DF8u},
    {"Laundromat Moon", 0x030B6782u},
    {"Mango Pulse", 0x0AA1485Bu},
    {"Masquerade of Moths", 0x499D454Fu},
    {"Neon Overpass", 0x4A0AA5ADu},
    {"Ninety-Cent Strut", 0xE0461F0Du},
    {"Paper Weather", 0xB35940DFu},
    {"Platform Nine", 0xBEC1DB4Eu},
    {"Save Point Sprint", 0x12E915BFu},
    {"Slow Lanterns", 0x91525A6Cu},
    {"Solder and Salt", 0xBEED2CD5u},
    {"Tidal Shelf", 0xC0803BC6u},
    {"Velvet Turnstile", 0x6DCE6B7Fu},
    {"Veranda Season", 0xE22F5FE5u},
    {"Zero Voltage", 0xB1ABA990u},
    {"Zinc Roof Relay", 0x28DE3A26u},
};

float Decibels(double sum, size_t count) { return float(10.0 * std::log10(sum / double(std::max<size_t>(1, count)) + 1e-12)); }

// Plays the bundle in `bundles`, as fast as the computer can. The input thread, which switches the scenes, comes
// round between any two periods, so the result does not depend on the speed. The UI thread, which tells the scenes,
// comes round for every second of music.
std::vector<float> Render(const fs::path& bundles, int steps, double stepFrames, int* scenesSeen) {
    DemoMk3 mk3;
    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder((bundles / "none").u8string());
    app->SetFactoryFolder(MONAD_FACTORY_SAMPLES);
    app->SetProjectFolder((bundles / "none").u8string());
    app->SetBundleFolder(bundles.u8string());
    app->Start();
    float period[kAudioFrames * 2];
    const auto play = [&] {
        App::AudioCallback(app.get(), period, kAudioFrames);
        const uint32_t from = mk3.rounds;
        while (mk3.rounds - from < 2) std::this_thread::yield();
    };
    const auto playFor = [&](int milliseconds) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
        while (std::chrono::steady_clock::now() < end) play();
    };
    mk3.Press(Button::File);
    for (int i = 0; i < 200 && !mk3.chain; ++i) {  // every demo has the song chain on, a new project has not
        if (mk3.files) mk3.Press(Button::NavPush);  // it closes when the demo is there
        playFor(50);
    }
    CHECK(mk3.chain, "the demo did not load");
    playFor(1500);  // its samples

    mk3.Press(Button::Play);
    std::vector<float> out;
    const size_t frames = size_t(steps * stepFrames);
    out.reserve(frames * 2 + kAudioFrames * 2);
    int seen = 0;
    for (size_t n = 0; out.size() < frames * 2; ++n) {
        play();
        if (n % (size_t(kSampleRate) / kAudioFrames) == 0) {
            const uint32_t from = mk3.shown;
            while (mk3.shown - from < 2) std::this_thread::yield();  // the second one has read the state after this
        }
        out.insert(out.end(), period, period + kAudioFrames * 2);
        if (mk3.scene >= 0) seen |= 1 << mk3.scene;
    }
    if (scenesSeen) *scenesSeen = seen;
    app->Stop();
    return out;
}

void WriteWav(const fs::path& path, const std::vector<float>& samples) {
    std::string s = "RIFF";
    const auto put = [&s](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) s.push_back(char(v >> (8 * i) & 255));
    };
    const uint32_t bytes = uint32_t(samples.size() * 2);
    put(36 + bytes, 4), s += "WAVEfmt ";
    put(16, 4), put(1, 2), put(2, 2), put(48000, 4), put(192000, 4), put(4, 2), put(16, 2);
    s += "data", put(bytes, 4);
    for (float v : samples) put(uint16_t(int16_t(std::lrint(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f))), 2);
    std::ofstream(path, std::ios::binary).write(s.data(), std::streamsize(s.size()));
}

// Together they use every engine and most of the sequencer and effects.
const char* const kPlayed[] = {"Paper Weather", "Solder and Salt", "Tidal Shelf"};

// One bit for each thing that docs/PROJECT_FORMAT.md wants to hear in the demos.
const char* const kFeatures[] = {"slices", "locks", "conditions", "ratchets", "swing", "GRANULAR", "STRETCH", "LOOP DLY",
                                 "delay", "pump", "macros", "polymeter", "probability", "Euclidean", "a DX7 voice",
                                 "mono loading", "trim", "scenes outside the chain", "64 steps"};
unsigned FeaturesOf(const ProjectData& p) {
    unsigned found = 0;
    const auto add = [&](int bit, bool on) { found |= on ? 1u << bit : 0u; };
    add(4, p.swing > 0.0f);
    add(5 + FxModeIndex(p.fx[kFxMode]), true);
    for (const Macro& macro : p.macros) add(10, macro.count > 0);
    for (const SceneSlot& scene : p.scenes) add(17, SceneUsed(scene) && !scene.inChain);
    for (const ProjectTrack& track : p.tracks) {
        add(0, track.engine == EngineId::Sampler && SampleSlices(track.params[2]) > 1);
        add(8, track.sendB > 0.0f);
        add(9, track.pump > 0.0f);
        add(14, track.hasPatch);
        add(15, track.downmix);
        add(16, track.trim != 0.0f);
        for (const SeqTrackPattern& pattern : track.patterns) {
            if (TrackPatternHasSteps(pattern)) add(11, pattern.length != 16);
            add(13, pattern.euclidK > 0);
            add(18, TrackPatternHasSteps(pattern) && pattern.length == kSeqSteps);
            for (const SeqStep& step : pattern.steps) {
                if (!step.active) continue;
                add(1, LockCount(step) > 0);
                add(2, step.condB > 1);
                add(3, step.ratchet > 1);
                add(12, step.prob < 100);
            }
        }
    }
    return found;
}

// One bit for each Plaits model that a track starts with or a step switches to.
unsigned ModelsOf(const ProjectData& p) {
    unsigned found = 0;
    for (const ProjectTrack& track : p.tracks) {
        if (track.engine != EngineId::Plaits) continue;
        found |= 1u << PlaitsModelIndex(track.params[0]);
        for (const SeqTrackPattern& pattern : track.patterns)
            for (const SeqStep& step : pattern.steps)
                if (const StepLock* lock = step.active ? FindLock(step, 0) : nullptr)
                    found |= 1u << PlaitsModelIndex(lock->Value01());
    }
    return found;
}

}  // namespace

// demo_test OUT bundles FOLDER: plays the bundles of a folder into WAV files, for tools/make_loops.py.
static int RenderBundles(const fs::path& out, const fs::path& from) {
    fs::create_directories(out);
    for (const auto& entry : fs::directory_iterator(from)) {
        const std::string name = entry.path().filename().u8string();
        const auto projectMemory = std::make_unique<ProjectData>();  // too large for the stack on Windows
        ProjectData& project = *projectMemory;
        const std::string text = TextOf(entry.path() / fs::u8path(name + ".monad"));
        CHECK(ReadProject(text, project) == LoadError::None && !project.fromNewer, "%s", name.c_str());
        const fs::path card = fs::temp_directory_path() / ("monad_bundles_" + std::to_string(std::random_device()()));
        fs::create_directories(card);
        fs::copy(entry.path(), card / entry.path().filename(), fs::copy_options::recursive);
        WriteWav(out / fs::u8path(name + ".wav"),
                 Render(card, project.scenes[0].bars * 16, 48000.0 * 60.0 / double(project.bpm) / 4.0, nullptr));
        fs::remove_all(card);
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 4 && std::strcmp(argv[2], "bundles") == 0) return RenderBundles(fs::u8path(argv[1]), fs::u8path(argv[3]));
    const std::string folder = argc > 1 ? argv[1] : "";
    const bool eachTrack = argc > 2 && std::strcmp(argv[2], "tracks") == 0;
    std::vector<fs::path> bundles;
    for (const auto& entry : fs::directory_iterator(fs::u8path(MONAD_DEMOS)))
        if (entry.is_directory()) bundles.push_back(entry.path());
    std::sort(bundles.begin(), bundles.end());
    CHECK(bundles.size() >= 3);
    const bool one = argc > 3;
    if (one) bundles = {fs::u8path(MONAD_DEMOS) / fs::u8path(argv[3])};

    const fs::path card = fs::temp_directory_path() / ("monad_demo_test_" + std::to_string(std::random_device()()));
    unsigned features = 0, engines = 0, models = 0, delayTimes = 0;
    for (const fs::path& bundle : bundles) {
        const auto songMemory = std::make_unique<Song>();  // too large for the stack on Windows
        Song& song = *songMemory;
        song.folder = bundle;
        song.name = bundle.filename().u8string();
        song.text = TextOf(bundle / fs::u8path(song.name + ".monad"));
        CHECK(ReadProject(song.text, song.project) == LoadError::None && !song.project.fromNewer, "%s", song.name.c_str());
        CHECK(song.project.songChain && song.project.activeScene == 0);
        for (int t = 0; t < kNumTracks; ++t)  // a project starts on the patterns of its tracks, not of its scene
            CHECK(song.project.tracks[t].activePattern == song.project.scenes[0].patternIdx[t], "%s, track %d",
                  song.name.c_str(), t + 1);
        int chained = 0;
        for (int i = 0; i < kNumScenes; ++i)
            if (song.project.scenes[i].inChain) song.steps += song.project.scenes[i].bars * 16, chained |= 1 << i;
        const uint32_t notes = NotesOf(song.project);
        bool same = false;
        for (const auto& known : kNotes) same = same || (song.name == known.song && notes == known.notes);
        CHECK(same, "%s plays other notes than before: {\"%s\", 0x%08Xu}", song.name.c_str(), song.name.c_str(), notes);
        CheckFiles(song);
        features |= FeaturesOf(song.project);
        models |= ModelsOf(song.project);
        delayTimes |= 1u << DelayTimeIndex(song.project.fx[kDelayTime]);
        for (const ProjectTrack& track : song.project.tracks)
            for (const SeqTrackPattern& pattern : track.patterns)
                if (TrackPatternHasSteps(pattern)) engines |= 1u << int(track.engine);

        if (folder.empty() && std::find(std::begin(kPlayed), std::end(kPlayed), song.name) == std::end(kPlayed)) continue;

        const double stepFrames = 48000.0 * 60.0 / double(song.project.bpm) / 4.0;
        const auto render = [&](const std::string& text, int* scenes) {
            fs::remove_all(card);
            fs::create_directories(card);
            fs::copy(bundle, card / bundle.filename(), fs::copy_options::recursive);
            std::ofstream(card / bundle.filename() / fs::u8path(song.name + ".monad"), std::ios::binary | std::ios::trunc) << text;
            return Render(card, song.steps, stepFrames, scenes);
        };
        const auto start = std::chrono::steady_clock::now();
        int scenes = 0;
        const std::vector<float> mix = render(song.text, &scenes);
        CHECK(scenes == chained, "%s: scenes %x of %x were played", song.name.c_str(), unsigned(scenes), unsigned(chained));
        double all = 0.0, quietest = 0.0;
        float peak = 0.0f;
        const size_t bar = size_t(stepFrames * 16.0) * 2;
        for (size_t from = 0; from + bar <= mix.size(); from += bar) {
            double sum = 0.0;
            for (size_t i = from; i < from + bar; ++i) {
                CHECK(std::isfinite(mix[i]));
                sum += double(mix[i]) * mix[i], peak = std::max(peak, std::fabs(mix[i]));
            }
            all += sum;
            const double level = Decibels(sum, bar);
            quietest = from == 0 ? level : std::min(quietest, level);
        }
        std::printf("%-16s %4.0f s, %.1f dB RMS, quietest bar %.1f dB, peak %.2f, played in %.1f s\n", song.name.c_str(),
                    double(mix.size()) / 96000.0, double(Decibels(all, mix.size())), quietest, double(peak),
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
        std::fflush(stdout);
        CHECK(quietest > -40.0 && peak <= 1.0f, "%s", song.name.c_str());
        if (!folder.empty()) {
            fs::create_directories(fs::u8path(folder));
            WriteWav(fs::u8path(folder) / fs::u8path(song.name + ".wav"), mix);
        }
        for (int t = 0; eachTrack && t < kNumTracks; ++t) {
            bool notes = false;
            for (const SeqTrackPattern& pattern : song.project.tracks[t].patterns) notes = notes || TrackPatternHasSteps(pattern);
            if (!notes) continue;
            const auto solo = std::make_unique<ProjectData>(song.project);
            solo->muted |= uint8_t(~(1u << t));
            for (SceneSlot& scene : solo->scenes) scene.mutedMask |= uint8_t(~(1u << t));
            const std::vector<float> alone = render(WriteProject(*solo), nullptr);
            double sum = 0.0;
            size_t loud = 0;  // samples that are not silence, so a track that rests is not judged by its rests
            for (float v : alone)
                if (std::fabs(v) > 0.001f) sum += double(v) * v, ++loud;
            std::printf("    track %d %-10s %6.1f dB, sounds %2.0f %% of the time\n", t + 1, EngineName(solo->tracks[t].engine),
                        double(Decibels(sum, loud)), 100.0 * double(loud) / double(alone.size()));
            std::fflush(stdout);
            WriteWav(fs::u8path(folder) / fs::u8path(song.name + " " + std::to_string(t + 1) + ".wav"), alone);
        }
    }
    fs::remove_all(card);
    if (one) return 0;
    CHECK(engines == (1u << kNumEngines) - 1u, "engines %x", engines);
    CHECK(models == (1u << kNumPlaitsModels) - 1u, "Plaits models %x", models);
    CHECK(delayTimes == (1u << kNumDelayTimes) - 1u, "delay times %x", delayTimes);
    for (size_t i = 0; i < sizeof kFeatures / sizeof kFeatures[0]; ++i) CHECK(features >> i & 1u, "no demo uses %s", kFeatures[i]);
    std::printf("demo_test: OK\n");
    return 0;
}
