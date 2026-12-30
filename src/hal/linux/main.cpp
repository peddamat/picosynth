#include <sys/resource.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "app/App.h"
#include "hal/AudioFallback.h"
#include "hal/linux/AlsaBackend.h"
#include "hal/linux/AlsaInput.h"
#include "hal/linux/Card.h"
#include "hal/linux/DeviceInfo.h"
#include "hal/linux/MidiPort.h"
#include "hal/linux/PipeAudio.h"
#include "hal/linux/Mk3Usb.h"
#include "hal/linux/WebMk3.h"

using namespace monad;

namespace {

constexpr int kShutDownStatus = 3;  // asks the start script to switch the board off

volatile std::sig_atomic_t g_stop = 0;

void HandleSignal(int) { g_stop = 1; }

// Best-effort governor switch so single-core embedded CPUs do not downclock between periods.
class CpuGovernorGuard {
public:
    CpuGovernorGuard() {
        if (FILE* f = std::fopen(kGovernorPath, "r")) {
            char buf[64]{};
            if (std::fgets(buf, sizeof buf, f)) {
                previous_ = buf;
                while (!previous_.empty() &&
                       (previous_.back() == '\n' || previous_.back() == '\r' || previous_.back() == ' ')) {
                    previous_.pop_back();
                }
            }
            std::fclose(f);
        }
        if (!previous_.empty() && previous_ != "performance") {
            changed_ = WriteGovernor("performance");
        }
    }

    ~CpuGovernorGuard() {
        if (changed_ && !previous_.empty()) WriteGovernor(previous_.c_str());
    }

    CpuGovernorGuard(const CpuGovernorGuard&) = delete;
    CpuGovernorGuard& operator=(const CpuGovernorGuard&) = delete;

private:
    static constexpr const char* kGovernorPath = "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor";

    static bool WriteGovernor(const char* value) {
        FILE* f = std::fopen(kGovernorPath, "w");
        if (!f) return false;
        const bool ok = std::fputs(value, f) >= 0;
        return std::fclose(f) == 0 && ok;
    }

    std::string previous_;
    bool changed_ = false;
};

int Usage(FILE* out) {
    std::fprintf(out,
                 "monad-pico (Linux)\n"
                 "  --auto        use MK3 USB if connected, else web UI (default)\n"
                 "  --mk3         Maschine MK3 USB only (hidraw + usbdevfs), and wait until there is one\n"
                 "  --web         force web UI bridge\n"
                 "  --bgr565      swap R/B channels on MK3 screen packets\n"
                 "  --no-rle      disable run-length encoding on MK3 screens\n"
                 "  --no-btn-leds disable MK3 0x80 button LED output reports\n"
                 "  --dump-hid    hex-dump raw MK3 HID reports to stdout\n"
                 "  --port N      web UI port (default 8080)\n"
                 "  --card N      ALSA card index (default auto)\n"
                 "  --periods N   audio buffer, 2-8 periods of 128 frames (default: shortest that opens)\n"
                 "  --samples DIR where the SAMPLER view looks for WAV and SF2 files (default /mnt/sd/SAMPLES)\n"
                 "  --projects DIR where projects are saved (default /mnt/sd/PROJECTS)\n"
                 "  --export DIR  where MIDI and stems are exported to (default /mnt/sd/EXPORT)\n"
                 "  --patterns DIR where pattern files are (default /mnt/sd/PATTERNS)\n"
                 "  --sounds DIR  where saved sounds are kept (default /mnt/sd/SOUNDS)\n"
                 "  --bundles DIR where bundles are made: a project with its samples (default /mnt/sd/BUNDLES)\n"
                 "  --demos DIR   demo songs that are copied into the folder of the bundles once\n"
                 "                (default /usr/share/picosynth/demos, which only the image has)\n"
                 "  --factory DIR files of the factory sounds, for those that SAMPLES/FACTORY does not have\n"
                 "                (default /usr/share/picosynth/samples. The source code has them in presets/samples)\n"
                 "  --settings FILE  the settings of the SETTINGS page (default /userdata/picosynth.conf)\n"
                 "  --log FILE    what is done on the controller and shown, as text (default /tmp/picosynth-use.log)\n"
                 "  --marks DIR   where SHIFT + SETTINGS keeps a picture of the screens (default /mnt/sd/MARKS)\n"
                 "  --no-log      neither of these\n"
                 "  --new         start with a new project, not with the last one, and keep no copy of unsaved work\n"
                 "  --require-mount  save nothing unless the folder for projects is on a mounted card\n"
                 "  --wav FILE    play a WAV or SF2 file on the next track, up to 8 times\n"
                 "  --downmix     turn stereo WAV files into mono, for half the RAM\n"
                 "  --no-audio    run without an ALSA device\n"
                 "  --pipe-audio COMMAND  no ALSA device: raw S16 stereo at 48 kHz goes into this command\n"
                 "  --help        show this help\n");
    return out == stdout ? 0 : 1;
}

enum class Mode { Auto, Mk3, Web };

}  // namespace

int main(int argc, char** argv) {
    int port = 8080;
    int card = -1;
    int periods = 0;
    bool noAudio = false, downmix = false, requireMount = false;
    std::vector<std::string> wavs;
    std::string pipeCommand;
    std::string samples = "/mnt/sd/SAMPLES";
    std::string projects = "/mnt/sd/PROJECTS";
    std::string sounds = "/mnt/sd/SOUNDS";
    std::string exports = "/mnt/sd/EXPORT";
    std::string patterns = "/mnt/sd/PATTERNS";
    bool continueLast = true;
    std::string bundles = "/mnt/sd/BUNDLES", settings = "/userdata/picosynth.conf";
    std::string log = "/tmp/picosynth-use.log", marks = "/mnt/sd/MARKS";
    std::string demos = "/usr/share/picosynth/demos", factory = "/usr/share/picosynth/samples";
    Mode mode = Mode::Auto;
    Mk3Usb::Options mk3Options;

    for (int i = 1; i < argc; ++i) {
        const auto is = [&](const char* flag) { return std::strcmp(argv[i], flag) == 0; };
        if (is("--help") || is("-h")) {
            return Usage(stdout);
        } else if (is("--auto")) {
            mode = Mode::Auto;
        } else if (is("--mk3")) {
            mode = Mode::Mk3;
        } else if (is("--web")) {
            mode = Mode::Web;
        } else if (is("--bgr565")) {
            mk3Options.bgr565 = true;
        } else if (is("--no-rle")) {
            mk3Options.useRle = false;
        } else if (is("--no-btn-leds")) {
            mk3Options.buttonLeds = false;
        } else if (is("--dump-hid")) {
            mk3Options.dumpHid = true;
        } else if (is("--port") && i + 1 < argc) {
            port = std::atoi(argv[++i]);
            if (port <= 0 || port > 65535) return Usage(stderr);
        } else if (is("--card") && i + 1 < argc) {
            card = std::atoi(argv[++i]);
            if (card < 0) return Usage(stderr);
        } else if (is("--periods") && i + 1 < argc) {
            periods = std::atoi(argv[++i]);
            if (periods < 2 || periods > 8) return Usage(stderr);
        } else if (is("--samples") && i + 1 < argc) {
            samples = argv[++i];
        } else if (is("--projects") && i + 1 < argc) {
            projects = argv[++i];
        } else if (is("--export") && i + 1 < argc) {
            exports = argv[++i];
        } else if (is("--patterns") && i + 1 < argc) {
            patterns = argv[++i];
        } else if (is("--sounds") && i + 1 < argc) {
            sounds = argv[++i];
        } else if (is("--bundles") && i + 1 < argc) {
            bundles = argv[++i];
        } else if (is("--demos") && i + 1 < argc) {
            demos = argv[++i];
        } else if (is("--factory") && i + 1 < argc) {
            factory = argv[++i];
        } else if (is("--settings") && i + 1 < argc) {
            settings = argv[++i];
        } else if (is("--log") && i + 1 < argc) {
            log = argv[++i];
        } else if (is("--marks") && i + 1 < argc) {
            marks = argv[++i];
        } else if (is("--no-log")) {
            log.clear();
        } else if (is("--wav") && i + 1 < argc && wavs.size() < size_t(kNumTracks)) {
            wavs.push_back(argv[++i]);
        } else if (is("--new")) {
            continueLast = false;
        } else if (is("--require-mount")) {
            requireMount = true;
        } else if (is("--downmix")) {
            downmix = true;
        } else if (is("--pipe-audio") && i + 1 < argc) {
            pipeCommand = argv[++i];
        } else if (is("--no-audio")) {
            noAudio = true;
        } else {
            return Usage(stderr);
        }
    }

    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);
    std::signal(SIGHUP, HandleSignal);  // a closed terminal must not cut off a screen transfer
    std::signal(SIGPIPE, SIG_IGN);

    CpuGovernorGuard governor;

    const bool wantMk3 = mode == Mode::Mk3 || (mode == Mode::Auto && Mk3Usb::IsConnected());
    std::unique_ptr<Mk3Usb> mk3Usb;
    std::unique_ptr<WebMk3> web;
    Mk3Backend* backend = nullptr;

    if (wantMk3) {
        mk3Usb = std::make_unique<Mk3Usb>(mk3Options);
        std::string err;
        if (mode == Mode::Mk3) {
            // Waits for one that is not there yet, so the start script has nothing to restart.
            while (!g_stop && !mk3Usb->TryOpen()) std::this_thread::sleep_for(std::chrono::milliseconds(300));
            if (g_stop) return 0;
            backend = mk3Usb.get();
        } else if (mk3Usb->Open(err)) {
            backend = mk3Usb.get();
        } else {
            std::fprintf(stderr, "Cannot open Maschine MK3 USB: %s\n", err.c_str());
            std::fflush(stderr);
            mk3Usb.reset();
        }
    }

    if (!backend) {
        if (mode == Mode::Auto) std::fprintf(stderr, "No Maschine MK3 on USB, starting the web page\n");
        web = std::make_unique<WebMk3>(port);
        web->ServeFiles({samples, projects, bundles, requireMount ? OnMountedCard : nullptr});
        std::string webError;
        if (!web->Start(webError)) {
            std::fprintf(stderr, "Cannot start WebMk3 on port %d: %s\n", port, webError.c_str());
            std::fflush(stderr);
            return 1;
        }
        backend = web.get();
    }

    auto app = std::make_unique<App>(*backend);
    app->SetSampleFolder(samples);
    app->SetProjectFolder(projects);
    app->SetSoundFolder(sounds);
    app->SetExportFolder(exports);
    app->SetPatternFolder(patterns);
    app->SetBundleFolder(bundles);
    app->SetDemoFolder(demos);
    app->SetFactoryFolder(factory);
    app->SetContinueLast(continueLast);
    app->SetKeepUnsaved(continueLast);
    app->SetSettingsFile(settings);
    app->SetWelcome(true);
    if (!log.empty()) app->SetUseLog(log, marks, "start of version " MONAD_VERSION ", commit " MONAD_COMMIT);
    if (requireMount) app->SetCardCheck(OnMountedCard);
    // On Linux this changes the calling thread only, not the whole process.
    app->SetLoaderThreadSetup([] { setpriority(PRIO_PROCESS, 0, 10); });
    app->SetLoaderFlush([] { sync(); });
    for (size_t i = 0; i < wavs.size(); ++i) {
        std::string why;
        if (!app->LoadFile(int(i), wavs[i], downmix, why)) std::fprintf(stderr, "%s: %s\n", wavs[i].c_str(), why.c_str());
    }

    int wantedPeriods = app->WantedPeriods();
    AlsaBackend alsa(card, unsigned(periods ? periods : wantedPeriods));
    LinuxNullAudioBackend silent;
    AudioFallback withCard(alsa, silent);
    PipeAudioBackend pipe(pipeCommand);
    AudioFallback withPipe(pipe, silent);
    const bool useCard = !noAudio && pipeCommand.empty();
    AudioFallback& output = pipeCommand.empty() ? withCard : withPipe;
    AudioBackend& audio = noAudio ? static_cast<AudioBackend&>(silent) : output;
    if (!audio.Start(App::AudioCallback, app.get())) {
        std::fprintf(stderr, "Null audio failed: %s\n", silent.Error());
        std::fflush(stderr);
        if (web) web->Stop();
        if (mk3Usb) mk3Usb->Close();
        return 1;
    }
    if (!noAudio && !output.OnCard()) {
        std::fprintf(stderr, "Audio output failed: %s (falling back to null audio)\n",
                     useCard ? alsa.Error() : pipe.Error());
        std::fflush(stderr);
    }

    AlsaInput lineIn(card);
    if (useCard) app->SetAudioInput(&lineIn);
    app->Start();

    // Only there while a computer is on the USB port, and only on the board.
    MidiPort midi([](void* user, const unsigned char* bytes, size_t count) { static_cast<App*>(user)->Midi(bytes, count); },
                  [](void* user) { static_cast<App*>(user)->Midi(nullptr, 0); }, app.get());
    midi.Start();

    if (mk3Usb) {
        std::printf("MONAD-PICO connected to Maschine MK3 USB (hidraw + usbdevfs%s%s)\n",
                    mk3Options.useRle ? ", RLE" : "", mk3Options.bgr565 ? ", BGR565" : "");
    } else {
        std::printf("MONAD-PICO listening on http://0.0.0.0:%d/\n", port);
    }
    std::printf("Audio: %s\n", audio.Description());
    std::fflush(stdout);

    DeviceStatus device;
    std::snprintf(device.version, sizeof device.version, "%s", MONAD_VERSION);
    std::snprintf(device.commit, sizeof device.commit, "%s", MONAD_COMMIT);
    ProgramPath(device.program, sizeof device.program);
    bool shown = false;

    int reported = 0;
    for (int round = 1; !g_stop && !app->ShutDownAsked(); ++round) {
        if (!noAudio && output.Service()) {
            std::printf("Audio: %s\n", output.OnCard() ? audio.Description() : "output lost, the song goes on silently");
            std::fflush(stdout);
        }
        if (useCard && app->WantedPeriods() != wantedPeriods) {
            wantedPeriods = app->WantedPeriods();
            alsa.SetPeriods(unsigned(wantedPeriods));
            withCard.Reopen();
            std::printf("Audio: %s\n", withCard.Description());
            std::fflush(stdout);
        }
        // Nothing is asked of the MK3 before somebody wants to see or change it.
        const int backlight = app->WantedBacklight();
        const bool showNow = app->DeviceShown();
        if (mk3Usb && (showNow || backlight >= 0 || mk3Usb->Backlight() >= 0)) mk3Usb->SetBacklight(backlight);
        if (showNow && (!shown || round % 4 == 0)) {
            const bool onCard = useCard && withCard.OnCard();
            std::snprintf(device.sound, sizeof device.sound, "%s", onCard ? alsa.CardId().c_str() : "");
            device.periods = onCard ? int(alsa.Periods()) : -1;
            device.setsBuffer = onCard;
            device.dropouts = useCard ? alsa.Xruns() : -1;
            device.backlight = mk3Usb ? mk3Usb->Backlight() : -1;
            device.freeMb = FreeMemoryMb();
            device.midi = midi.Open() ? 1 : 0;
            CardSpace(projects, device.cardFree, device.cardSize);
            app->SetDevice(device);
        }
        shown = showNow;
        if (web) web->SetStatus(app->AudioLoad(), audio.Description());
        const int dropouts = alsa.Xruns();
        if (round % 20 == 0 && dropouts != reported) {  // at most every 5 s
            std::printf("Audio: %d dropouts so far, load %.0f %%\n", dropouts, double(app->AudioLoad()) * 100.0);
            std::fflush(stdout);
            reported = dropouts;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    midi.Stop();
    app->Stop();
    audio.Stop();
    const bool shutDown = app->ShutDownAsked();
    if (shutDown) {
        if (web) web->StopFiles();  // an open file would keep the card in use
        sync();
        if (requireMount && !UnmountCard(projects))
            std::fprintf(stderr, "The card is still in use: %s\n", std::strerror(errno));
        app->SayGoodbye();
        if (web) std::this_thread::sleep_for(std::chrono::milliseconds(500));  // so that the page gets the message
    }
    if (web) web->Stop();
    if (mk3Usb) mk3Usb->Close();
    return shutDown ? kShutDownStatus : 0;
}
