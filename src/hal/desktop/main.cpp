#define SDL_MAIN_HANDLED
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "app/App.h"
#include "hal/desktop/PortAudioBackend.h"
#include "hal/desktop/SdlMk3.h"

using namespace monad;

static int Usage() {
    std::printf(
        "monad-pico simulator\n"
        "  --list-audio      show sound outputs and their numbers\n"
        "  --audio N         use sound output N\n"
        "  --no-audio        run without a sound card\n"
        "  --mk3-speed       send screens as slowly as the real controller (7.7 MB/s)\n"
        "  --scale X         window size, for example 1.5\n");
    return 1;
}

int main(int argc, char** argv) {
    SdlMk3::Options options;
    int device = -1;
    bool silent = false;
    for (int i = 1; i < argc; ++i) {
        const auto is = [&](const char* name) { return std::strcmp(argv[i], name) == 0; };
        if (is("--list-audio")) {
            PortAudioBackend::ListDevices();
            return 0;
        } else if (is("--audio") && i + 1 < argc) {
            device = std::atoi(argv[++i]);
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
    app->Start();

    char status[160];
    do {
        std::snprintf(status, sizeof status, "AUDIO LOAD %4.1f%%   %s", double(app->AudioLoad() * 100.0f),
                      audio->Description());
        mk3.SetStatus(status);
    } while (mk3.Pump());

    app->Stop();
    audio->Stop();
    return 0;
}
