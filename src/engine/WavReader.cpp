#include "engine/WavReader.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>

#include "engine/ReadBytes.h"

namespace monad {

namespace {

struct Format {
    uint32_t tag = 0, channels = 0, rate = 0, blockAlign = 0, bits = 0;

    bool Supported() const {
        const bool known = (tag == 1 && (bits == 16 || bits == 24)) || (tag == 3 && bits == 32);
        return known && (channels == 1 || channels == 2) && rate >= 8000 && rate <= 192000 &&
               blockAlign == channels * bits / 8;
    }
};

// Full scale is +-32768, so 16-bit files come through unchanged.
float Decode(const uint8_t* p, uint32_t bits) {
    if (bits == 16) return float(int16_t(uint16_t(U16(p))));
    if (bits == 24) {
        const uint32_t high = uint32_t(p[0]) << 8 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 24;
        return float(int32_t(high) / 256) / 256.0f;
    }
    float v;
    const uint32_t raw = U32(p);
    std::memcpy(&v, &raw, sizeof v);
    return std::isfinite(v) ? v * 32768.0f : 0.0f;
}

int16_t ToInt16(float v) { return int16_t(std::lrintf(std::max(-32768.0f, std::min(32767.0f, v)))); }

}  // namespace

SamplePtr ReadWav(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error) {
    const auto fail = [&](LoadError e) {
        error = e;
        return SamplePtr();
    };
    in.seekg(0, std::ios::end);
    const int64_t fileSize = int64_t(in.tellg());
    in.seekg(0, std::ios::beg);
    if (!in || fileSize < 0) return fail(LoadError::ReadFailed);

    uint8_t head[40];
    if (!ReadExactly(in, head, 12) || std::memcmp(head, "RIFF", 4) != 0 || std::memcmp(head + 8, "WAVE", 4) != 0)
        return fail(LoadError::NotWav);

    Format format;
    bool haveFormat = false;
    int64_t at = 12;
    uint32_t dataSize = 0;
    for (;;) {
        in.seekg(std::streamoff(at), std::ios::beg);
        if (!in || !ReadExactly(in, head, 8)) return fail(haveFormat ? LoadError::Empty : LoadError::NotWav);
        const uint32_t size = U32(head + 4);
        at += 8;
        if (std::memcmp(head, "data", 4) == 0) {
            if (!haveFormat) return fail(LoadError::NotWav);
            dataSize = uint32_t(std::min<int64_t>(size, fileSize - at));
            break;
        }
        if (std::memcmp(head, "fmt ", 4) == 0) {
            const size_t wanted = std::min<size_t>(size, sizeof head);
            if (wanted < 16 || !ReadExactly(in, head, wanted)) return fail(LoadError::NotWav);
            format = {U16(head), U16(head + 2), U32(head + 4), U16(head + 12), U16(head + 14)};
            if (format.tag == 0xFFFE && wanted >= 26) format.tag = U16(head + 24);  // WAVE_FORMAT_EXTENSIBLE
            if (!format.Supported()) return fail(LoadError::Unsupported);
            haveFormat = true;
        }
        at += int64_t(size) + (size & 1);  // chunks are padded to an even length
    }

    uint32_t frames = dataSize / format.blockAlign;
    if (options.maxSeconds > 0) frames = std::min(frames, uint32_t(options.maxSeconds) * format.rate);
    if (frames == 0) return fail(LoadError::Empty);
    const bool mix = options.downmix && format.channels == 2;
    const int channels = mix ? 1 : int(format.channels);
    if (options.bytesNeeded) *options.bytesNeeded = size_t(SamplePool::BytesFor(frames, channels));
    std::shared_ptr<Sample> sample = pool.Allocate(frames, channels);
    if (!sample) return fail(LoadError::PoolFull);
    sample->sampleRate = format.rate;
    sample->name = options.name;

    constexpr uint32_t kChunkFrames = 512;
    uint8_t buffer[kChunkFrames * 8];  // small: this runs on a thread with a small stack
    const uint32_t width = format.bits / 8;
    int16_t* out = sample->Data();
    for (uint32_t done = 0; done < frames;) {
        if (options.keepGoing && !*options.keepGoing) return fail(LoadError::Cancelled);
        const uint32_t count = std::min(kChunkFrames, frames - done);
        if (!ReadExactly(in, buffer, size_t(count) * format.blockAlign)) return fail(LoadError::ReadFailed);
        const uint8_t* p = buffer;
        for (uint32_t i = 0; i < count; ++i, p += format.blockAlign) {
            const float left = Decode(p, format.bits);
            if (format.channels == 1) {
                *out++ = ToInt16(left);
                continue;
            }
            const float right = Decode(p + width, format.bits);
            if (mix) {
                *out++ = ToInt16(0.5f * left + 0.5f * right);
            } else {
                *out++ = ToInt16(left);
                *out++ = ToInt16(right);
            }
        }
        done += count;
        if (options.percent) options.percent->store(int(uint64_t(done) * 100 / frames), std::memory_order_relaxed);
    }
    BuildOverview(*sample);
    error = LoadError::None;
    return sample;
}

SamplePtr ReadWavFile(const std::string& path, SamplePool& pool, const LoadOptions& options, LoadError& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = LoadError::CannotOpen;
        return nullptr;
    }
    LoadOptions named = options;
    if (named.name.empty()) {
        const size_t slash = path.find_last_of("/\\");
        named.name = slash == std::string::npos ? path : path.substr(slash + 1);
    }
    return ReadWav(in, pool, named, error);
}

bool WriteWav(std::ostream& out, const Sample& sample, uint32_t frames, bool mono) {
    frames = std::min(frames, sample.frames);
    const int channels = mono ? 1 : int(sample.channels);
    const uint32_t bytes = frames * uint32_t(channels) * 2;
    std::string text;
    const auto number = [&text](uint32_t v, int size) {
        for (int i = 0; i < size; ++i) text += char(v >> (8 * i) & 0xFF);
    };
    text += "RIFF";
    number(36 + bytes, 4);
    text += "WAVEfmt ";
    number(16, 4);
    number(1, 2);  // PCM
    number(uint32_t(channels), 2);
    number(sample.sampleRate, 4);
    number(sample.sampleRate * uint32_t(channels) * 2, 4);
    number(uint32_t(channels) * 2, 2);
    number(16, 2);
    text += "data";
    number(bytes, 4);
    const int16_t* p = sample.Data();
    for (uint32_t i = 0; i < frames && out; ++i, p += sample.channels) {
        if (channels == int(sample.channels)) {
            for (int c = 0; c < channels; ++c) number(uint16_t(p[c]), 2);
        } else {
            number(uint16_t(int16_t((int(p[0]) + int(p[1])) / 2)), 2);
        }
        if (text.size() >= 32768) {
            out.write(text.data(), std::streamsize(text.size()));
            text.clear();
        }
    }
    out.write(text.data(), std::streamsize(text.size()));
    return bool(out);
}

}  // namespace monad
