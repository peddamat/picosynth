#define SDL_MAIN_HANDLED
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "app/App.h"
#include "hal/desktop/PortAudioBackend.h"
#include "hal/desktop/PortAudioInput.h"
#include "hal/desktop/SdlMk3.h"

using namespace monad;

static int Usage() {
    std::printf(
        "monad-pico simulator\n"
        "  --list-audio      show sound outputs and their numbers\n"
        "  --audio N         use sound output N\n"
        "  --no-audio        run without a sound card\n"
        "  --samples FOLDER  where the SAMPLER view looks for WAV and SF2 files (default: samples)\n"
        "  --factory FOLDER  the files of the factory sounds (default: presets/samples)\n"
        "  --projects FOLDER where projects are saved (default: projects)\n"
        "  --export FOLDER   where MIDI and stems are exported to (default: exports)\n"
        "  --patterns FOLDER where pattern files are (default: patterns)\n"
        "  --sounds FOLDER   where saved sounds are kept (default: sounds)\n"
        "  --bundles FOLDER  where bundles are made: a project with its samples (default: bundles)\n"
        "  --settings FILE   where the settings of the SETTINGS page are kept (default: monad-pico.conf)\n"
        "  --new             start with a new project, not with the last one\n"
        "  --wav FILE        play a WAV or SF2 file on the next track, up to 8 times\n"
        "  --downmix         turn stereo WAV files into mono, for half the RAM\n"
        "  --mk3-speed       send screens as slowly as the real controller (7.7 MB/s)\n"
        "  --scale X         window size, for example 1.5\n");
    return 1;
}

int main(int argc, char** argv) {
    SdlMk3::Options options;
    int device = -1;
    bool silent = false, downmix = false;
    std::vector<std::string> wavs;
    std::string samples = "samples", factory = "presets/samples";
    std::string projects = "projects";
    std::string sounds = "sounds";
    std::string exports = "exports";
    std::string patterns = "patterns";
    bool continueLast = true;
    std::string bundles = "bundles", settings = "monad-pico.conf";
    for (int i = 1; i < argc; ++i) {
        const auto is = [&](const char* name) { return std::strcmp(argv[i], name) == 0; };
        if (is("--list-audio")) {
            PortAudioBackend::ListDevices();
            return 0;
        } else if (is("--audio") && i + 1 < argc) {
            device = std::atoi(argv[++i]);
        } else if (is("--samples") && i + 1 < argc) {
            samples = argv[++i];
        } else if (is("--factory") && i + 1 < argc) {
            factory = argv[++i];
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
        } else if (is("--settings") && i + 1 < argc) {
            settings = argv[++i];
        } else if (is("--wav") && i + 1 < argc && wavs.size() < size_t(kNumTracks)) {
            wavs.push_back(argv[++i]);
        } else if (is("--new")) {
            continueLast = false;
        } else if (is("--downmix")) {
            downmix = true;
        } else if (is("--no-audio")) {
            silent = true;
        } else if (is("--mk3-speed")) {
            options.mk3Speed = true;
        } else if (is("--scale") && i + 1 < argc) {
            options.scale = float(std::atof(argv[++i]));
        } else {
            return Usage();
        }
    }

    SdlMk3 mk3(options);
    std::string error;
    if (!mk3.Open(error)) {
        std::fprintf(stderr, "Cannot open the window: %s\n", error.c_str());
        return 1;
    }

    auto app = std::make_unique<App>(mk3);
    app->SetSampleFolder(samples);
    app->SetFactoryFolder(factory);
    app->SetProjectFolder(projects);
    app->SetSoundFolder(sounds);
    app->SetExportFolder(exports);
    app->SetPatternFolder(patterns);
    app->SetBundleFolder(bundles);
    app->SetContinueLast(continueLast);
    app->SetKeepUnsaved(continueLast);
    app->SetSettingsFile(settings);
    for (size_t i = 0; i < wavs.size(); ++i) {
        std::string why;
        if (!app->LoadFile(int(i), wavs[i], downmix, why)) std::fprintf(stderr, "%s: %s\n", wavs[i].c_str(), why.c_str());
    }
    std::unique_ptr<AudioBackend> audio;
    if (!silent) {
        audio = std::make_unique<PortAudioBackend>(device);
        if (!audio->Start(App::AudioCallback, app.get())) {
            std::fprintf(stderr, "No sound: %s. Try --list-audio and --audio N.\n", audio->Error());
            audio.reset();
        }
    }
    if (!audio) {
        audio = std::make_unique<NullAudioBackend>();
        audio->Start(App::AudioCallback, app.get());
    }
    PortAudioInput lineIn;
    if (!silent) app->SetAudioInput(&lineIn);
    app->Start();

    DeviceStatus about;
    std::snprintf(about.sound, sizeof about.sound, "%s", silent ? "" : audio->Description());
    std::snprintf(about.version, sizeof about.version, "%s", MONAD_VERSION);
    std::snprintf(about.commit, sizeof about.commit, "%s", MONAD_COMMIT);
    std::snprintf(about.program, sizeof about.program, "Simulator");
    app->SetDevice(about);

    char status[160];
    do {
        std::snprintf(status, sizeof status, "AUDIO LOAD %4.1f%%   %s", double(app->AudioLoad() * 100.0f),
                      audio->Description());
        mk3.SetStatus(status);
    } while (mk3.Pump() && !app->ShutDownAsked());

    app->Stop();
    if (app->ShutDownAsked()) {  // the message, for as long as it takes to read it
        app->SayGoodbye();
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (mk3.Pump() && std::chrono::steady_clock::now() < until) {}
    }
    audio->Stop();
    return 0;
}
