// Queue and snapshot under two real threads. Run it under ThreadSanitizer with -DMONAD_TSAN=ON.
#include <atomic>
#include <memory>
#include <thread>

#include "check.h"
#include "core/Snapshot.h"
#include "core/SpscRing.h"

struct Item {
    uint32_t number, check;
};
struct Big {
    uint32_t values[256];
};

int main() {
    {
        monad::SpscRing<Item, 4> ring;
        Item item;
        CHECK(!ring.Pop(item));
        for (uint32_t i = 0; i < 4; ++i) CHECK(ring.Push({i, ~i}));
        CHECK(!ring.Push({9, 9}), "a full ring must refuse");
        for (uint32_t i = 0; i < 4; ++i) CHECK(ring.Pop(item) && item.number == i);
        CHECK(!ring.Pop(item));
    }
    {
        constexpr uint32_t kItems = 2000000;
        auto ring = std::make_unique<monad::SpscRing<Item, 256>>();
        std::thread producer([&] {
            for (uint32_t i = 0; i < kItems;) {
                if (ring->Push({i, ~i}))
                    ++i;
                else
                    std::this_thread::yield();
            }
        });
        for (uint32_t i = 0; i < kItems;) {
            Item item;
            if (!ring->Pop(item)) {
                std::this_thread::yield();
                continue;
            }
            CHECK(item.number == i && item.check == ~i, "at %u", i);
            ++i;
        }
        producer.join();
    }
    {
        auto snapshot = std::make_unique<monad::Snapshot<Big>>();
        std::atomic<bool> done{false};
        std::thread writer([&] {
            for (uint32_t i = 1; i <= 200000; ++i) {
                for (uint32_t& v : snapshot->Back().values) v = i;
                snapshot->Publish();
            }
            done = true;
        });
        uint32_t last = 0;
        bool finished = false;
        while (!finished) {
            finished = done;
            const Big& b = snapshot->Read();
            for (uint32_t v : b.values) CHECK(v == b.values[0], "torn snapshot");
            CHECK(b.values[0] >= last, "went back in time");
            last = b.values[0];
        }
        writer.join();
        CHECK(last == 200000, "the newest value must arrive, got %u", last);
    }
    std::puts("ring_test ok");
}
