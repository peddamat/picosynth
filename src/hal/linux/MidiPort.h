// The MIDI port that a computer sees on our USB cable (image/overlay/etc/init.d/S50usbdevice). Reads it on a thread of its
// own and gives the bytes to a function. The port may come and go.
#pragma once
#include <pthread.h>

#include <atomic>
#include <string>

namespace monad {

class MidiPort {
public:
    // Both on the thread of the port. closed: nothing more comes for now.
    using Receive = void (*)(void* user, const unsigned char* bytes, size_t count);
    using Closed = void (*)(void* user);

    // procRoot, devRoot: for tests.
    MidiPort(Receive receive, Closed closed, void* user, std::string procRoot = "/proc/asound",
             std::string devRoot = "/dev/snd");
    ~MidiPort() { Stop(); }

    MidiPort(const MidiPort&) = delete;
    MidiPort& operator=(const MidiPort&) = delete;

    bool Start();
    void Stop();
    bool Open() const { return open_.load(std::memory_order_relaxed); }

private:
    static void* ThreadEntry(void* arg);
    void Run();
    std::string Find() const;

    Receive receive_;
    Closed closed_;
    void* user_;
    std::string procRoot_, devRoot_;
    pthread_t thread_{};
    bool started_ = false;
    std::atomic<bool> running_{false}, open_{false};
};

}  // namespace monad
