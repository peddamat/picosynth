// Measures whether the groovebox fits on a Luckfox Pico Mini B. See boardtest/README.md.
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "Load.h"
#include "Report.h"
#include "Screens.h"
#include "app/SampleLoader.h"
#include "engine/AudioCore.h"
#include "hal/Mk3Backend.h"
#include "ui/Ui.h"

using namespace monad;

namespace {

constexpr double kPeriodNs = 1e9 * double(kAudioFrames) / double(kSampleRate);

int64_t Now(clockid_t clock) {
    timespec t;
    clock_gettime(clock, &t);
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}

struct Cost {
    double average = 0, peak = 0;  // percent of one audio period
    bool silent = false;
};

// Counts only this thread's CPU time, so other programs do not disturb the result.
Cost Measure(Load& load) {
    float loudest = 0.0f;
    for (int i = 0; i < 200; ++i) {
        load.Run();
        loudest = std::max(loudest, load.Peak());
    }
    std::vector<int64_t> times;
    times.reserve(1500);
    int64_t sum = 0;
    while (times.size() < 1500 && sum < 1000000000) {
        const int64_t start = Now(CLOCK_THREAD_CPUTIME_ID);
        load.Run();
        times.push_back(Now(CLOCK_THREAD_CPUTIME_ID) - start);
        sum += times.back();
    }
    std::sort(times.begin(), times.end());
    Cost c;
    c.silent = !(loudest > 0.0f) || !std::isfinite(loudest);
    c.average = 100.0 * double(sum) / double(times.size()) / kPeriodNs;
    c.peak = 100.0 * double(times[times.size() * 995 / 1000]) / kPeriodNs;
    return c;
}

void SayCost(const char* name, const Cost& c) { Say("  %-28s %6.1f %%   peak %6.1f %%%s\n", name, c.average, c.peak, c.silent ? "   NO SOUND, do not trust" : ""); }

// ---- Screens: drawing cost, without USB ----------------------------------------------------

struct MemoryPanel final : Mk3Backend {
    std::vector<uint16_t> out = std::vector<uint16_t>(size_t(kScreenW) * kScreenH);
    bool ReadInput(InputEvent&, int) override { return false; }
    void ShowPanel(const PanelState&) override {}
    bool Blit(int, const Rect& r, const uint16_t* pixels, int stride) override {
        // The MK3 wants the other byte order, so the copy cannot be avoided.
        uint16_t* to = out.data();
        for (int y = 0; y < r.h; ++y)
            for (int x = 0; x < r.w; ++x) *to++ = __builtin_bswap16(pixels[y * stride + x]);
        return true;
    }
};

// ---- Real-time test --------------------------------------------------------------------------

struct Timing {
    double lateAverageUs = 0, lateWorstUs = 0;  // how late the thread woke up
    double workAverage = 0, workWorst = 0;      // percent of the period
    int missed = 0, periods = 0;
    int frames = 0, seconds = 0;
    bool realTime = false, stopped = false;
};

// Runs the loads the way the audio thread will, once per 2.67 ms, with the screens behind it.
Timing RunRealTime(std::vector<LoadPtr>& loads, int seconds, bool drawScreens) {
    Timing t;
    t.seconds = seconds;
    std::atomic<bool> running{true};
    auto screensFn = [&] {
        Screens ui;
        MemoryPanel panel;
        auto next = std::chrono::steady_clock::now();
        while (running) {
            if (drawScreens) ui.Frame(panel), ++t.frames;
            next = std::max(next + std::chrono::milliseconds(33), std::chrono::steady_clock::now());
            std::this_thread::sleep_until(next);
        }
    };
    auto audioFn = [&] {
        t.realTime = RealTime(85);
        EnableFlushToZero();
        mlockall(MCL_CURRENT | MCL_FUTURE);
        const int total = int(seconds * 1e9 / kPeriodNs);
        double lateSum = 0, workSum = 0;
        int inARow = 0;
        double next = double(Now(CLOCK_MONOTONIC)) + kPeriodNs;
        for (int i = 0; i < total; ++i, next += kPeriodNs) {
            timespec until{time_t(next / 1e9), long(std::fmod(next, 1e9))};
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, nullptr);
            const double start = double(Now(CLOCK_MONOTONIC));
            for (auto& load : loads) load->Run();
            const double end = double(Now(CLOCK_MONOTONIC));
            const double late = std::max(0.0, start - next), work = end - start;
            lateSum += late, workSum += work;
            t.lateWorstUs = std::max(t.lateWorstUs, late / 1000.0);
            t.workWorst = std::max(t.workWorst, 100.0 * work / kPeriodNs);
            ++t.periods;
            if (end > next + kPeriodNs) {
                ++t.missed;
                next = end - kPeriodNs;  // a real sound card would drop out here, then carry on
                if (++inARow >= 100) {   // hopeless, and it starves everything else
                    t.stopped = true;
                    break;
                }
                usleep(500);
            } else {
                inARow = 0;
            }
        }
        munlockall();
        t.lateAverageUs = lateSum / t.periods / 1000.0;
        t.workAverage = 100.0 * workSum / t.periods / kPeriodNs;
    };
    pthread_t screens = StartSmallThread(screensFn);
    pthread_t audio = StartSmallThread(audioFn);
    pthread_join(audio, nullptr);
    running = false;
    pthread_join(screens, nullptr);
    return t;
}

// Prints the name before the test runs, so a crash shows which test it was in.
void SayTiming(const char* name, std::vector<LoadPtr>& loads, int seconds, bool drawScreens) {
    Say("%s\n", name);
    const Timing t = RunRealTime(loads, seconds, drawScreens);
    if (!t.realTime) Say("  NOT real-time: run as root\n");
    Say("  wakes up late   average %.0f us, worst %.0f us\n", t.lateAverageUs, t.lateWorstUs);
    if (t.workAverage > 0.5) Say("  audio work      average %.0f %%, worst %.0f %%\n", t.workAverage, t.workWorst);
    Say("  missed          %d of %d periods%s\n", t.missed, t.periods, t.stopped ? ", STOPPED EARLY: far too slow" : "");
    if (t.frames) Say("  screens         %.1f frames per second\n", t.frames / (t.periods * kPeriodNs / 1e9));
}

// ---- Tests -------------------------------------------------------------------------------------

int TestCpu(bool quick) {
    Say("\n== CPU COST, one voice or effect, percent of the audio time\n");
    EnableFlushToZero();
    SayCost("DAISY VA + FILTER", Measure(*MakeDaisyVoice()));
    for (int i = 0; i < 3; ++i) SayCost((std::string("DAISY ") + DaisyDrumName(i)).c_str(), Measure(*MakeDaisyDrum(i)));
    SayCost("MSFA DX7, 1 NOTE", Measure(*MakeMsfa()));
    SayCost("SOUNDFONT, 1 NOTE", Measure(*MakeSoundFont(1)));
    SayCost("SOUNDFONT, 4 NOTES", Measure(*MakeSoundFont(4)));
    SayCost("SAMPLER, 4 STEREO VOICES", Measure(*MakeSampler()));
    for (int i = 0; i < kNumSoundLoads; ++i) SayCost(SoundLoadName(i), Measure(*MakeSoundLoad(i)));
    SayCost("FULL SONG, 8 TRACKS", Measure(*MakeSong()));

    int heaviest = 0;
    double most = 0, sum = 0;
    for (int e = 0; e < kNumPlaitsEngines; ++e) {
        const Cost c = Measure(*MakePlaits(e));
        SayCost((std::string("PLAITS ") + PlaitsEngineName(e)).c_str(), c);
        sum += c.average;
        if (c.average > most) most = c.average, heaviest = e;
    }
    for (int m = 0; m < kNumCloudsModes; ++m)
        SayCost((std::string("CLOUDS ") + CloudsModeName(m)).c_str(), Measure(*MakeClouds(m)));
    Say("  Plaits average %.1f %%, heaviest is %s. Clouds excludes 32/48 kHz conversion.\n", sum / kNumPlaitsEngines, PlaitsEngineName(heaviest));

    Screens screens;
    MemoryPanel panel;
    screens.Frame(panel);
    int64_t bytes = 0;
    const int frames = quick ? 30 : 150;
    const int64_t start = Now(CLOCK_THREAD_CPUTIME_ID);
    for (int i = 0; i < frames; ++i) bytes += screens.Frame(panel);
    const double ms = double(Now(CLOCK_THREAD_CPUTIME_ID) - start) / 1e6 / frames;
    Say("  screens: %.1f ms to draw a frame, %.0f %% of the CPU at 30 frames per second, %.0f KB each\n", ms, ms * 3.0, double(bytes) / frames / 1024);
    return heaviest;
}

void TestRealTime(int heaviest, int seconds) {
    Say("\n== REAL-TIME, 128 frames at 48 kHz, audio priority 85\n");
    std::vector<LoadPtr> none;
    SayTiming("idle", none, seconds, false);
    SayTiming("drawing the screens", none, seconds, true);

    const auto song = [](std::vector<int> engines, bool clouds) {
        std::vector<LoadPtr> loads;
        for (int e : engines) loads.push_back(MakePlaits(e));
        if (clouds) loads.push_back(MakeClouds(0));
        return loads;
    };
    std::vector<LoadPtr> full;
    full.push_back(MakeSong());
    SayTiming("full song: 2 KIT and 6 POLY tracks, both effects + screens", full, seconds, true);
    auto four = song({21, 22, 8, 13}, true);
    SayTiming("4 Plaits tracks + Clouds + screens", four, seconds, true);
    auto eight = song({21, 22, 23, 8, 13, 10, 14, 19}, true);
    SayTiming("8 different Plaits tracks + Clouds + screens", eight, seconds, true);
    auto worst = song(std::vector<int>(8, heaviest), true);
    SayTiming((std::string("worst case: 8 x ") + PlaitsEngineName(heaviest) + " + Clouds + screens").c_str(), worst, seconds, true);
}

// What the largest patterns cost: 8 tracks of 64 steps with four notes. An edit copies all of them, which happens for
// each knob movement while AUTO records.
void TestPatterns() {
    Say("\n== PATTERNS, 8 tracks with 64 steps of 4 notes, %d bytes\n", int(sizeof(PatternState)));
    const auto pattern = std::make_unique<PatternState>();
    pattern->playing = true;
    pattern->bpm = 180.0f;
    pattern->swing = 0.5f;
    for (int t = 0; t < kNumTracks; ++t) {
        pattern->tracks[t].length = kSeqSteps;
        for (int s = 0; s < kSeqSteps; ++s) {
            SeqStep& step = pattern->tracks[t].steps[s];
            step.active = true;
            for (int n = 1; n < kStepNotes; ++n) AddNote(step, {uint8_t(48 + 4 * n), 100, 24, 0});
            for (int l = 0; l < kStepLocks; ++l) SetLock(step, l, 0.5f);
        }
    }

    // As App::PublishPattern does it: compare and keep each track, then one copy for the audio and one for the screens.
    const auto kept = std::make_unique<PatternState>();
    const auto core = std::make_unique<AudioCore>();
    const auto screens = std::make_unique<Snapshot<PatternState>>();
    std::vector<int64_t> times;
    int changed = 0;
    for (int i = 0; i < 2000; ++i) {
        pattern->tracks[i % kNumTracks].steps[i % kSeqSteps].locks[0].value = uint8_t(i);
        const int64_t start = Now(CLOCK_THREAD_CPUTIME_ID);
        for (int t = 0; t < kNumTracks; ++t)
            changed += !SamePattern(kept->tracks[t], pattern->tracks[t]), kept->tracks[t] = pattern->tracks[t];
        ++pattern->revision;
        core->SetPattern(*pattern);
        screens->Back() = *pattern;
        screens->Publish();
        times.push_back(Now(CLOCK_THREAD_CPUTIME_ID) - start);
    }
    std::sort(times.begin(), times.end());
    Say("  one edit   middle %.3f ms   slowest %.3f ms   (%d edits)\n", double(times[1000]) / 1e6, double(times.back()) / 1e6, changed);

    Sequencer sequencer;
    int notes = 0;
    times.clear();
    for (int i = 0; i < 8000; ++i) {
        const int64_t start = Now(CLOCK_THREAD_CPUTIME_ID);
        for (int b = 0; b < kAudioFrames / kControlFrames; ++b)
            sequencer.AdvanceBlock(*pattern, kControlFrames, [&](const Sequencer::Trigger& tr) { notes += tr.noteOn; });
        times.push_back(Now(CLOCK_THREAD_CPUTIME_ID) - start);
    }
    std::sort(times.begin(), times.end());
    Say("  sequencer, percent of the audio time   middle %.2f %%   peak %.2f %%   (%d notes)\n",
        100.0 * double(times[4000]) / kPeriodNs, 100.0 * double(times[7960]) / kPeriodNs, notes);
}

// How much longer loading samples takes because of their checksums. Reads every file twice, both times from the
// card and not from the system's cache, and keeps none.
int TestFiles(const std::string& folder) {
    Say("\n== SAMPLE FILES in %s\n", folder.c_str());
    double seconds[2] = {}, cpu[2] = {}, megabytes = 0;
    int files = 0;
    bool cold = true;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const std::string path = it->path().string(), name = it->path().filename().string();
        const bool wav = path.size() > 4 && strcasecmp(path.c_str() + path.size() - 4, ".wav") == 0;
        if (name[0] == '.' || (!wav && !IsSoundFontName(name))) continue;
        LoadOptions options;
        options.name = name;
        FileCheck check;
        LoadError result = LoadError::None;
        double wall[2] = {}, busy[2] = {};
        for (int with = 0; with < 2 && result == LoadError::None; ++with) {
            sync();
            std::ofstream drop("/proc/sys/vm/drop_caches");
            cold = (drop << 3 << std::flush) && cold;
            const int64_t start = Now(CLOCK_MONOTONIC), startCpu = Now(CLOCK_THREAD_CPUTIME_ID);
            std::ifstream in(path, std::ios::binary);
            SamplePool pool;
            if (with) ReadSampleFile(in, pool, options, result, check);
            else ReadSampleFile(in, pool, options, result);
            wall[with] = double(Now(CLOCK_MONOTONIC) - start) / 1e9;
            busy[with] = double(Now(CLOCK_THREAD_CPUTIME_ID) - startCpu) / 1e9;
        }
        if (result != LoadError::None) {
            Say("  skipped %s: %s\n", name.c_str(), LoadErrorText(result));
            continue;
        }
        for (int with = 0; with < 2; ++with) seconds[with] += wall[with], cpu[with] += busy[with];
        megabytes += double(check.bytes) / 1048576.0;
        ++files;
    }
    if (files == 0) {
        Say("  no WAV or SF2 files that can be loaded\n");
        return 1;
    }
    Say("  %d files, %.1f MB\n", files, megabytes);
    for (int with = 0; with < 2; ++with)
        Say("  %-18s %6.2f s   %5.1f MB/s   %5.2f s of CPU time\n", with ? "with checksum" : "without checksum", seconds[with],
            megabytes / seconds[with], cpu[with]);
    if (!cold) Say("  NOT from the card: run as root to empty the cache\n");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string command = argc > 1 ? argv[1] : "all";
    if (command == "usb") {
        ShowSystem();
        ShowUsb();
    } else if (command == "sound") {
        const int seconds = argc > 2 ? std::max(2, std::atoi(argv[2])) : 15;
        FullSpeed speed;
        ShowUsb();
        const int result = PlaySound(seconds);
        Say("\nReport saved in /tmp/boardtest.txt\n");
        return result;
    } else if (command == "mk3") {
        FullSpeed speed;
        if (argc > 2 && std::strcmp(argv[2], "fake") == 0) return TestMk3Fake(argc > 3 ? argv[3] : "");
        ShowSystem();
        ShowUsb();
        const int result = TestMk3();
        Say("\nReport saved in /tmp/boardtest.txt\n");
        return result;
    } else if (command == "patterns") {
        FullSpeed speed;
        TestPatterns();
    } else if (command == "role") {
        return TestRole(argc > 2 ? std::max(1, std::atoi(argv[2])) : 10);
    } else if (command == "files") {
        FullSpeed speed;
        const int result = TestFiles(argc > 2 ? argv[2] : "/mnt/sd/SAMPLES");
        Say("\nReport saved in /tmp/boardtest.txt\n");
        return result;
    } else if (command == "all" || command == "quick") {
        const bool quick = command == "quick";
        Say("MONAD-PICO board test. Takes about %s.\n", quick ? "a minute" : "two minutes");
        ShowSystem();
        ShowMemory();
        ShowUsb();
        FullSpeed speed;
        const int heaviest = TestCpu(quick);
        TestRealTime(heaviest, quick ? 2 : 15);
    } else {
        std::printf("boardtest           measure CPU, memory and timing\n"
                    "boardtest quick     the same, shorter and less exact\n"
                    "boardtest usb       show what is on the USB port\n"
                    "boardtest sound [s] play quiet notes on a USB sound card and count dropouts\n"
                    "boardtest mk3       check a Maschine MK3 step by step, about 10 minutes\n"
                    "boardtest role [n]  change the USB port between host and device n times, and see who answers\n"
                    "boardtest patterns  time editing and playing the largest patterns\n"
                    "boardtest files [f] time loading the samples in a folder, with and without checksums\n");
        return 1;
    }
    Say("\nReport saved in /tmp/boardtest.txt\n");
}
