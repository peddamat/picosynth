#include "hal/linux/MidiPort.h"

#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace monad {

namespace {
constexpr char kCardName[] = "picosynth";  // given by S50usbdevice
constexpr int kLookMs = 1000, kPollMs = 200;
}  // namespace

MidiPort::MidiPort(Receive receive, Closed closed, void* user, std::string procRoot, std::string devRoot)
    : receive_(receive), closed_(closed), user_(user), procRoot_(std::move(procRoot)), devRoot_(std::move(devRoot)) {}

bool MidiPort::Start() {
    Stop();
    running_.store(true, std::memory_order_relaxed);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 128 * 1024);
    started_ = pthread_create(&thread_, &attr, &MidiPort::ThreadEntry, this) == 0;
    pthread_attr_destroy(&attr);
    if (started_) {
        // Above everything but the sound, because a late note is heard. It only copies a few bytes.
        sched_param sp{};
        sp.sched_priority = 80;
        pthread_setschedparam(thread_, SCHED_FIFO, &sp);
    }
    return started_;
}

void MidiPort::Stop() {
    running_.store(false, std::memory_order_relaxed);
    if (!started_) return;
    pthread_join(thread_, nullptr);
    started_ = false;
}

void* MidiPort::ThreadEntry(void* arg) {
    static_cast<MidiPort*>(arg)->Run();
    return nullptr;
}

// Not the MIDI socket of a controller that is plugged into us: those cards have another name.
std::string MidiPort::Find() const {
    for (int card = 0; card < 8; ++card) {
        const std::string folder = procRoot_ + "/card" + std::to_string(card);
        char name[32] = {};
        if (FILE* f = std::fopen((folder + "/id").c_str(), "r")) {
            if (!std::fgets(name, sizeof name, f)) name[0] = 0;
            std::fclose(f);
        }
        if (std::strncmp(name, kCardName, sizeof kCardName - 1) != 0) continue;
        const std::string port = devRoot_ + "/midiC" + std::to_string(card) + "D0";
        if (access(port.c_str(), R_OK) == 0) return port;
    }
    return {};
}

void MidiPort::Run() {
    while (running_.load(std::memory_order_relaxed)) {
        const std::string port = Find();
        const int fd = port.empty() ? -1 : open(port.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            for (int ms = 0; ms < kLookMs && running_.load(std::memory_order_relaxed); ms += 100)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        open_.store(true, std::memory_order_relaxed);
        while (running_.load(std::memory_order_relaxed)) {
            pollfd p{fd, POLLIN, 0};
            const int ready = poll(&p, 1, kPollMs);
            if (ready == 0 || (ready < 0 && errno == EINTR)) continue;
            unsigned char bytes[256];
            const ssize_t n = ready < 0 ? -1 : read(fd, bytes, sizeof bytes);
            if (n > 0)
                receive_(user_, bytes, size_t(n));
            else if (n == 0 || (errno != EAGAIN && errno != EINTR) || (p.revents & (POLLERR | POLLHUP | POLLNVAL)))
                break;
        }
        close(fd);
        open_.store(false, std::memory_order_relaxed);
        closed_(user_);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));  // one that fails at once must not take the CPU
    }
}

}  // namespace monad
