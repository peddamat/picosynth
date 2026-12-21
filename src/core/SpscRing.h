// Lock-free single-producer / single-consumer ring buffer.
// One thread may call Push, one other thread may call Pop. Neither blocks or allocates.
#pragma once
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace monad {

template <typename T, size_t Capacity>
class SpscRing {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(std::is_trivially_copyable<T>::value, "T must be trivially copyable");

public:
    // Returns false when the ring is full. Nothing is overwritten.
    bool Push(const T& item) {
        const size_t head = head_.load(std::memory_order_relaxed);
        if (head - cachedTail_ == Capacity) {
            cachedTail_ = tail_.load(std::memory_order_acquire);
            if (head - cachedTail_ == Capacity) return false;
        }
        items_[head & (Capacity - 1)] = item;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Returns false when the ring is empty.
    bool Pop(T& item) {
        const size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == cachedHead_) {
            cachedHead_ = head_.load(std::memory_order_acquire);
            if (tail == cachedHead_) return false;
        }
        item = items_[tail & (Capacity - 1)];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    // Producer and consumer fields sit on separate cache lines.
    alignas(64) std::atomic<size_t> head_{0};
    size_t cachedTail_ = 0;
    alignas(64) std::atomic<size_t> tail_{0};
    size_t cachedHead_ = 0;
    alignas(64) T items_[Capacity];
};

}  // namespace monad
