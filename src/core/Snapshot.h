// Lock-free "latest value" exchange from one writer thread to one reader thread.
// Three buffers: the writer never waits, and the reader always sees a whole value.
#pragma once
#include <atomic>
#include <cstdint>

namespace monad {

template <typename T>
class Snapshot {
public:
    // Writer: fill this, then call Publish().
    T& Back() { return buffers_[back_]; }

    void Publish() {
        back_ = middle_.exchange(uint8_t(back_ | kFresh), std::memory_order_acq_rel) & kIndexMask;
    }

    // Reader: returns the newest published value. The reference stays valid until the next call.
    const T& Read() {
        if (middle_.load(std::memory_order_relaxed) & kFresh)
            front_ = middle_.exchange(front_, std::memory_order_acq_rel) & kIndexMask;
        return buffers_[front_];
    }

private:
    static constexpr uint8_t kFresh = 4, kIndexMask = 3;
    T buffers_[3]{};
    uint8_t back_ = 0;                // writer only
    uint8_t front_ = 2;               // reader only
    std::atomic<uint8_t> middle_{1};  // shared
};

}  // namespace monad
