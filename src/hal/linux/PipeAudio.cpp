#include "hal/linux/PipeAudio.h"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>

#include "core/Config.h"
#include "engine/AudioCore.h"

namespace monad {

bool PipeAudioBackend::Start(Callback callback, void* user) {
    Stop();
    error_.clear();
    callback_ = callback;
    user_ = user;
    pipe_ = popen(command_.c_str(), "w");
    if (!pipe_) {
        error_ = "cannot run " + command_;
        return false;
    }
    // The smallest pipe Linux has, 21 ms. The usual 64 KB would be a third of a second of delay.
    fcntl(fileno(pipe_), F_SETPIPE_SZ, 4096);
    fcntl(fileno(pipe_), F_SETFL, O_NONBLOCK);  // so that Stop works when the command takes nothing
    description_ = "pipe to " + command_;
    lost_.store(false, std::memory_order_relaxed);
    running_.store(true, std::memory_order_release);
    thread_ = std::thread([this] { Run(); });
    return true;
}

void PipeAudioBackend::Stop() {
    running_.store(false, std::memory_order_release);
    if (thread_.joinable()) thread_.join();
    if (pipe_) {
        pclose(pipe_);
        pipe_ = nullptr;
    }
}

bool PipeAudioBackend::Write(const void* data, size_t bytes) {
    const char* next = static_cast<const char*>(data);
    while (bytes > 0 && running_.load(std::memory_order_acquire)) {
        const ssize_t written = write(fileno(pipe_), next, bytes);
        if (written > 0) {
            next += written;
            bytes -= size_t(written);
        } else if (written < 0 && errno != EAGAIN && errno != EINTR) {
            return false;  // EPIPE: the command has ended. SIGPIPE is ignored by main
        } else {
            pollfd ready{fileno(pipe_), POLLOUT, 0};
            poll(&ready, 1, 100);
        }
    }
    return true;
}

void PipeAudioBackend::Run() {
    EnableFlushToZero();

    float mix[kAudioFrames * 2] = {};
    int16_t out[kAudioFrames * 2] = {};
    while (running_.load(std::memory_order_acquire)) {
        callback_(user_, mix, kAudioFrames);
        for (size_t i = 0; i < kAudioFrames * 2; ++i)
            out[i] = int16_t(std::max(-1.0f, std::min(1.0f, mix[i])) * 32767.0f);
        if (!Write(out, sizeof out)) {
            lost_.store(true, std::memory_order_release);
            return;
        }
    }
}

}  // namespace monad
