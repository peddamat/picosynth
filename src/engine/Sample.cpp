#include "engine/Sample.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace monad {

void BuildOverview(Sample& sample) {
    const int channels = sample.channels;
    for (int c = 0; c < kOverviewColumns; ++c) {
        const uint32_t from = uint32_t(uint64_t(sample.frames) * uint64_t(c) / kOverviewColumns);
        const uint32_t to = uint32_t(uint64_t(sample.frames) * uint64_t(c + 1) / kOverviewColumns);
        const int16_t* p = sample.Data() + size_t(from) * size_t(channels);
        const int16_t* end = sample.Data() + size_t(std::max(to, from + 1)) * size_t(channels);
        int low = *p, high = *p;
        for (; p < end; ++p) {
            low = std::min<int>(low, *p);
            high = std::max<int>(high, *p);
        }
        sample.overview.low[c] = int8_t(low * 127 / 32768);
        sample.overview.high[c] = int8_t(high * 127 / 32768);
    }
}

uint64_t SamplePool::BytesFor(uint32_t frames, int channels) {
    if (frames == 0 || channels < 1 || channels > 2) return 0;
    return (uint64_t(frames) + kSamplePadBefore + kSamplePadAfter) * uint64_t(channels) * sizeof(int16_t);
}

std::shared_ptr<Sample> SamplePool::Allocate(uint32_t frames, int channels) {
    const uint64_t wanted = BytesFor(frames, channels);
    if (wanted == 0 || wanted > limit_) return nullptr;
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
    sample->storage.reset(new (std::nothrow) int16_t[bytes / sizeof(int16_t)]);
    if (!sample->storage) return nullptr;
    std::memset(sample->storage.get(), 0, size_t(kSamplePadBefore) * size_t(channels) * sizeof(int16_t));
    std::memset(sample->Data() + size_t(frames) * size_t(channels), 0,
                size_t(kSamplePadAfter) * size_t(channels) * sizeof(int16_t));
    return sample;
}

}  // namespace monad
