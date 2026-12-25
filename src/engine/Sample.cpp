#include "engine/Sample.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace monad {

const char* LoadErrorText(LoadError error) {
    switch (error) {
        case LoadError::None: return "OK";
        case LoadError::CannotOpen: return "CANNOT OPEN FILE";
        case LoadError::NotWav: return "NOT A WAV FILE";
        case LoadError::NotSoundFont: return "NOT A GOOD SF2 FILE";
        case LoadError::NotDx7Bank: return "NOT A DX7 BANK";
        case LoadError::BadProject: return "DAMAGED PROJECT";
        case LoadError::Unsupported: return "UNSUPPORTED FORMAT";
        case LoadError::Empty: return "NO AUDIO IN FILE";
        case LoadError::PoolFull: return "NOT ENOUGH SAMPLE RAM";
        case LoadError::ReadFailed: return "READ ERROR";
        case LoadError::WriteFailed: return "CANNOT WRITE FILE";
        case LoadError::FileMissing: return "A SAMPLE IS MISSING";
        case LoadError::Cancelled: return "CANCELLED";
        case LoadError::NoCard: return "THERE IS NO CARD";
    }
    return "";
}

void BuildOverview(Sample& sample) { BuildOverview(sample, sample.frames, sample.overview); }

void BuildOverview(const Sample& sample, uint32_t frames, SampleOverview& overview) {
    const int channels = sample.channels;
    for (int c = 0; c < kOverviewColumns; ++c) {
        const uint32_t from = uint32_t(uint64_t(frames) * uint64_t(c) / kOverviewColumns);
        const uint32_t to = uint32_t(uint64_t(frames) * uint64_t(c + 1) / kOverviewColumns);
        const int16_t* p = sample.Data() + size_t(from) * size_t(channels);
        const int16_t* end = sample.Data() + size_t(std::max(to, from + 1)) * size_t(channels);
        int low = *p, high = *p;
        for (; p < end; ++p) {
            low = std::min<int>(low, *p);
            high = std::max<int>(high, *p);
        }
        overview.low[c] = int8_t(low * 127 / 32768);
        overview.high[c] = int8_t(high * 127 / 32768);
    }
}

uint64_t SamplePool::BytesFor(uint32_t frames, int channels) {
    if (frames == 0 || channels < 1 || channels > 2) return 0;
    return (uint64_t(frames) + kSamplePadBefore + kSamplePadAfter) * uint64_t(channels) * sizeof(int16_t);
}

bool SamplePool::Take(uint64_t bytes) {
    if (bytes > limit_) return false;
    size_t used = used_->load(std::memory_order_relaxed);
    do {
        if (size_t(bytes) > limit_ - used) return false;
    } while (!used_->compare_exchange_weak(used, used + size_t(bytes), std::memory_order_relaxed));
    return true;
}

std::shared_ptr<void> SamplePool::Reserve(uint64_t bytes) {
    if (!Take(bytes)) return nullptr;
    return std::shared_ptr<void>(this, [used = used_, bytes](void*) {
        used->fetch_sub(size_t(bytes), std::memory_order_relaxed);
    });
}

std::shared_ptr<Sample> SamplePool::Allocate(uint32_t frames, int channels) {
    const uint64_t wanted = BytesFor(frames, channels);
    if (wanted == 0 || !Take(wanted)) return nullptr;
    const size_t bytes = size_t(wanted);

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
