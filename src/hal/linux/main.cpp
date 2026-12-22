#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include "app/App.h"
#include "hal/linux/AlsaBackend.h"
#include "hal/linux/WebMk3.h"

using namespace monad;

namespace {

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
                 "  --port N      web UI port (default 8080)\n"
                 "  --card N      ALSA card index (default auto)\n"
                 "  --no-audio    run without an ALSA device\n"
                 "  --help        show this help\n");
    return out == stdout ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    int port = 8080;
    int card = -1;
    bool noAudio = false;

    for (int i = 1; i < argc; ++i) {
        const auto is = [&](const char* flag) { return std::strcmp(argv[i], flag) == 0; };
        if (is("--help") || is("-h")) {
            return Usage(stdout);
        } else if (is("--port") && i + 1 < argc) {
            port = std::atoi(argv[++i]);
            if (port <= 0 || port > 65535) return Usage(stderr);
        } else if (is("--card") && i + 1 < argc) {
            card = std::atoi(argv[++i]);
            if (card < 0) return Usage(stderr);
        } else if (is("--no-audio")) {
            noAudio = true;
        } else {
            return Usage(stderr);
        }
    }

    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);
    std::signal(SIGPIPE, SIG_IGN);

    CpuGovernorGuard governor;

    WebMk3 web(port);
    std::string webError;
    if (!web.Start(webError)) {
        std::fprintf(stderr, "Cannot start WebMk3 on port %d: %s\n", port, webError.c_str());
        std::fflush(stderr);
        return 1;
    }

    auto app = std::make_unique<App>(web);

    std::unique_ptr<AudioBackend> audio;
    if (!noAudio) {
        auto alsa = std::make_unique<AlsaBackend>(card);
        if (alsa->Start(App::AudioCallback, app.get())) {
            audio = std::move(alsa);
        } else {
            std::fprintf(stderr, "ALSA open failed: %s (falling back to null audio)\n", alsa->Error());
            std::fflush(stderr);
        }
    }
    if (!audio) {
        auto nullAudio = std::make_unique<LinuxNullAudioBackend>();
        if (!nullAudio->Start(App::AudioCallback, app.get())) {
            std::fprintf(stderr, "Null audio failed: %s\n", nullAudio->Error());
            std::fflush(stderr);
            web.Stop();
            return 1;
        }
        audio = std::move(nullAudio);
    }

    app->Start();

    std::printf("MONAD-PICO listening on http://0.0.0.0:%d/\n", port);
    std::printf("Audio: %s\n", audio->Description());
    std::fflush(stdout);

    while (!g_stop) {
        web.SetStatus(app->AudioLoad(), audio->Description());
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    app->Stop();
    audio->Stop();
    web.Stop();
    return 0;
}
