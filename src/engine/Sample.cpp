#include "engine/Sample.h"

#include <cstring>
#include <new>

namespace monad {

std::shared_ptr<Sample> SamplePool::Allocate(uint32_t frames, int channels) {
    if (frames == 0 || channels < 1 || channels > 2) return nullptr;
    const uint64_t values = (uint64_t(frames) + kSamplePadBefore + kSamplePadAfter) * uint64_t(channels);
    const uint64_t wanted = values * sizeof(int16_t);
    if (wanted > limit_) return nullptr;
    const size_t bytes = size_t(wanted);

    size_t used = used_->load(std::memory_order_relaxed);
    do {
        if (bytes > limit_ - used) return nullptr;
    } while (!used_->compare_exchange_weak(used, used + bytes, std::memory_order_relaxed));

    // From here the destructor gives the bytes back.
    auto sample = std::make_shared<Sample>();
    sample->bytes = bytes;
    sample->poolUsed = used_;
    sample->frames = frames;
    sample->channels = uint8_t(channels);
    sample->storage.reset(new (std::nothrow) int16_t[size_t(values)]);
    if (!sample->storage) return nullptr;
    std::memset(sample->storage.get(), 0, size_t(kSamplePadBefore) * size_t(channels) * sizeof(int16_t));
    std::memset(sample->Data() + size_t(frames) * size_t(channels), 0,
                size_t(kSamplePadAfter) * size_t(channels) * sizeof(int16_t));
    return sample;
}

}  // namespace monad
