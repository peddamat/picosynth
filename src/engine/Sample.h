// One sample in RAM: 16-bit, mono or interleaved stereo. Never changes after loading, so any number
// of tracks can read it without locks. The audio thread only reads. Loading and freeing happen elsewhere.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace monad {

// The outline of the whole sample for the screen: lowest and highest value of each column, +-127.
constexpr int kOverviewColumns = 448;
struct SampleOverview {
    int8_t low[kOverviewColumns] = {}, high[kOverviewColumns] = {};
};

// Silent frames around the audio, so interpolation needs no bounds checks at the ends.
constexpr uint32_t kSamplePadBefore = 1, kSamplePadAfter = 2;

struct Sample {
    Sample() = default;
    ~Sample() {
        if (poolUsed) poolUsed->fetch_sub(bytes, std::memory_order_relaxed);
    }
    Sample(const Sample&) = delete;
    Sample& operator=(const Sample&) = delete;

    const int16_t* Data() const { return storage.get() + size_t(kSamplePadBefore) * channels; }
    int16_t* Data() { return storage.get() + size_t(kSamplePadBefore) * channels; }

    std::string name;
    uint32_t frames = 0;
    uint32_t sampleRate = 48000;
    uint8_t channels = 1;
    size_t bytes = 0;
    SampleOverview overview;

    std::unique_ptr<int16_t[]> storage;
    std::shared_ptr<std::atomic<size_t>> poolUsed;
};

void BuildOverview(Sample& sample);  // after the audio data is complete
void BuildOverview(const Sample& sample, uint32_t frames, SampleOverview& overview);  // of its first frames

using SamplePtr = std::shared_ptr<const Sample>;

// For everything that reads or writes files.
enum class LoadError {
    None,
    CannotOpen,
    NotWav,
    NotSoundFont,
    NotDx7Bank,
    BadProject,
    Unsupported,
    Empty,
    PoolFull,
    ReadFailed,
    WriteFailed,
    FileMissing,
    Cancelled,
    NoCard
};
const char* LoadErrorText(LoadError error);

struct LoadOptions {
    bool downmix = false;  // stereo to mono, for half the RAM. WAV files only
    std::string name;      // for the screen
    int maxSeconds = 0;    // if not 0, read no more than the start. WAV files only
    // Optional, for a caller on another thread.
    const std::atomic<bool>* keepGoing = nullptr;  // reading stops when this turns false
    std::atomic<int>* percent = nullptr;
    size_t* bytesNeeded = nullptr;  // set as soon as it is known, also when the pool is full
};

// Limits how much RAM all samples together may take. The board has 64 MB and no swap, so a file that
// does not fit has to be refused before it is allocated.
class SamplePool {
public:
    static constexpr size_t kDefaultLimit = size_t(28) * 1024 * 1024;

    explicit SamplePool(size_t limitBytes = kDefaultLimit)
        : limit_(limitBytes), used_(std::make_shared<std::atomic<size_t>>(0)) {}

    // Any thread except audio. Returns null when it does not fit. The audio data is not initialised.
    std::shared_ptr<Sample> Allocate(uint32_t frames, int channels);

    // For other things that count as samples. The bytes are free again when the last copy is gone.
    // Returns null when it does not fit.
    std::shared_ptr<void> Reserve(uint64_t bytes);

    // RAM such a sample takes, 0 if it is not possible at all.
    static uint64_t BytesFor(uint32_t frames, int channels);

    size_t Used() const { return used_->load(std::memory_order_relaxed); }
    size_t Limit() const { return limit_; }

private:
    bool Take(uint64_t bytes);

    size_t limit_;
    std::shared_ptr<std::atomic<size_t>> used_;  // shared, because samples may outlive the pool
};

// The part of a sample that one slice plays, in frames. The UI draws its markers from this too.
struct SampleRegion {
    uint32_t start = 0, end = 0;
};
constexpr uint32_t kMinSampleRegion = 256;

inline SampleRegion SliceRegion(uint32_t frames, float start01, float end01, int slices, int slice) {
    const auto clamp01 = [](float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; };
    const uint32_t shortest = frames < kMinSampleRegion ? frames : kMinSampleRegion;
    uint32_t start = uint32_t(double(clamp01(start01)) * double(frames));
    uint32_t end = uint32_t(double(clamp01(end01)) * double(frames));
    if (start > frames - shortest) start = frames - shortest;
    if (end < start + shortest) end = start + shortest;  // also when a step lock puts END before START
    if (end > frames) end = frames;
    if (slices < 1) slices = 1;
    slice = slice < 0 ? 0 : slice >= slices ? slices - 1 : slice;
    const uint64_t length = end - start;
    return {start + uint32_t(length * uint64_t(slice) / uint64_t(slices)),
            start + uint32_t(length * uint64_t(slice + 1) / uint64_t(slices))};
}

}  // namespace monad
