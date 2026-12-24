#include "engine/SoundFont.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "core/Config.h"
#include "engine/ReadBytes.h"

// Zeroed memory: TinySoundFont counts some regions that it then never fills in.
static void* ZeroedAlloc(size_t size) { return std::calloc(1, size > 0 ? size : 1); }

#define TSF_STATIC
#define TSF_NO_STDIO
#define TSF_MALLOC ZeroedAlloc
#define TSF_REALLOC std::realloc
#define TSF_FREE std::free
#define TSF_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#pragma warning(disable : 4505)  // unused static functions
#endif
#include <tsf.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace monad {

namespace {

using Bytes = std::vector<uint8_t>;

// The tables that TinySoundFont reads. The two modulator tables are left out: it ignores what is in
// them, and they are often the biggest.
enum Table { kPhdr, kPbag, kPgen, kInst, kIbag, kIgen, kShdr, kNumTables };
constexpr const char* kTableNames[kNumTables] = {"phdr", "pbag", "pgen", "inst", "ibag", "igen", "shdr"};
constexpr uint32_t kRecordSize[kNumTables] = {38, 4, 4, 22, 4, 4, 46};
constexpr uint32_t kModulatorSize = 10;
constexpr size_t kMaxTableBytes = 2u << 20;  // in RAM only while loading, on top of the sample pool
constexpr uint32_t kMaxPresets = 4096;       // TinySoundFont compares every preset with every other one

constexpr uint32_t kGenInstrument = 41, kGenSampleId = 53;
constexpr uint32_t kCompressedSample = 0x10;  // .sf3

struct Tables {
    Bytes data[kNumTables];
    uint32_t Count(int t) const { return uint32_t(data[t].size() / kRecordSize[t]); }
    uint32_t Field(int t, uint32_t record, uint32_t offset) const {
        return U16(&data[t][size_t(record) * kRecordSize[t] + offset]);
    }
};

// Every table ends with a closing record, and records point at ranges in the next table: from their
// own index up to the index of the record after them.
bool IndexesRise(const Tables& t, int table, uint32_t offset, uint32_t limit) {
    uint32_t last = 0;
    for (uint32_t i = 0; i < t.Count(table); ++i) {
        const uint32_t index = t.Field(table, i, offset);
        if (index < last || index > limit) return false;
        last = index;
    }
    return true;
}

LoadError CheckTables(const Tables& t, uint64_t& regions) {
    if (t.Count(kPhdr) < 2 || t.Count(kPbag) < 1 || t.Count(kInst) < 1 || t.Count(kIbag) < 1 || t.Count(kShdr) < 1)
        return LoadError::NotSoundFont;
    if (t.Count(kPhdr) > kMaxPresets) return LoadError::Unsupported;
    if (!IndexesRise(t, kPhdr, 24, t.Count(kPbag) - 1) || !IndexesRise(t, kPbag, 0, t.Count(kPgen)) ||
        !IndexesRise(t, kInst, 20, t.Count(kIbag) - 1) || !IndexesRise(t, kIbag, 0, t.Count(kIgen)))
        return LoadError::NotSoundFont;
    for (uint32_t i = 0; i < t.Count(kIgen); ++i)
        if (t.Field(kIgen, i, 0) == kGenSampleId && t.Field(kIgen, i, 2) >= t.Count(kShdr))
            return LoadError::NotSoundFont;
    for (uint32_t i = 0; i < t.Count(kShdr); ++i)
        if (t.Field(kShdr, i, 44) & kCompressedSample) return LoadError::Unsupported;

    // The most regions that TinySoundFont can make out of this.
    std::vector<uint32_t> perInstrument(t.Count(kInst) - 1);
    for (uint32_t i = 0; i < perInstrument.size(); ++i) {
        const uint32_t from = t.Field(kIbag, t.Field(kInst, i, 20), 0);
        const uint32_t to = t.Field(kIbag, t.Field(kInst, i + 1, 20), 0);
        for (uint32_t g = from; g < to; ++g) perInstrument[i] += t.Field(kIgen, g, 0) == kGenSampleId;
    }
    regions = 0;
    const uint32_t from = t.Field(kPbag, t.Field(kPhdr, 0, 24), 0);
    const uint32_t to = t.Field(kPbag, t.Field(kPhdr, t.Count(kPhdr) - 1, 24), 0);
    for (uint32_t g = from; g < to; ++g) {
        if (t.Field(kPgen, g, 0) != kGenInstrument) continue;
        const uint32_t instrument = t.Field(kPgen, g, 2);
        if (instrument >= perInstrument.size()) return LoadError::NotSoundFont;
        regions += perInstrument[instrument];
    }
    return LoadError::None;
}

struct Chunk {
    uint8_t id[4];
    int64_t at;  // of the contents
    uint32_t size;
    bool Is(const char* name) const { return std::memcmp(id, name, 4) == 0; }
};

// Reads the chunk header at `at` and moves `at` behind the chunk. False at the end, or if it is cut off.
bool NextChunk(std::istream& in, int64_t& at, int64_t end, Chunk& chunk) {
    uint8_t head[8];
    if (end - at < 8) return false;
    in.seekg(std::streamoff(at), std::ios::beg);
    if (!in || !ReadExactly(in, head, 8)) return false;
    std::memcpy(chunk.id, head, 4);
    chunk.size = U32(head + 4);
    chunk.at = at + 8;
    if (int64_t(chunk.size) > end - chunk.at) return false;
    at = chunk.at + int64_t(chunk.size) + (chunk.size & 1);
    return true;
}

LoadError FindParts(std::istream& in, Tables& tables, Chunk& samples) {
    in.seekg(0, std::ios::end);
    const int64_t fileSize = int64_t(in.tellg());
    in.seekg(0, std::ios::beg);
    if (!in || fileSize < 0) return LoadError::ReadFailed;
    uint8_t head[12];
    if (!ReadExactly(in, head, 12) || std::memcmp(head, "RIFF", 4) != 0 || std::memcmp(head + 8, "sfbk", 4) != 0)
        return LoadError::NotSoundFont;

    samples = {{}, 0, 0};
    size_t tableBytes = 0;
    Chunk list, part;
    for (int64_t at = 12; NextChunk(in, at, fileSize, list);) {
        uint8_t type[4];
        if (!list.Is("LIST") || list.size < 4 || !ReadExactly(in, type, 4)) continue;
        const bool isTables = std::memcmp(type, "pdta", 4) == 0, isSamples = std::memcmp(type, "sdta", 4) == 0;
        const int64_t end = list.at + int64_t(list.size);
        for (int64_t inner = list.at + 4; (isTables || isSamples) && NextChunk(in, inner, end, part);) {
            if (isSamples && part.Is("smpl") && samples.size == 0) samples = part;
            for (int t = 0; isTables && t < kNumTables; ++t) {
                if (!part.Is(kTableNames[t]) || !tables.data[t].empty()) continue;
                if (part.size % kRecordSize[t] != 0) return LoadError::NotSoundFont;
                tableBytes += part.size;
                if (tableBytes > kMaxTableBytes) return LoadError::Unsupported;
                tables.data[t].resize(part.size);
                if (part.size > 0 && !ReadExactly(in, tables.data[t].data(), part.size)) return LoadError::ReadFailed;
            }
        }
    }
    if (samples.size < 2) return LoadError::Empty;
    return LoadError::None;
}

// What TinySoundFont gets to see: a small, tidy SoundFont made from the checked parts.
struct TidyFile {
    std::istream& in;
    const LoadOptions& options;
    Bytes before, after;  // around the samples
    uint32_t sampleBytes;
    uint64_t at = 0;
    LoadError error = LoadError::None;

    static void Tag(Bytes& to, const char* id) { to.insert(to.end(), id, id + 4); }
    static void Header(Bytes& to, const char* id, size_t size) {
        Tag(to, id);
        for (int i = 0; i < 4; ++i) to.push_back(uint8_t(size >> (8 * i)));
    }

    TidyFile(std::istream& stream, const LoadOptions& loadOptions, const Tables& tables, uint32_t bytes)
        : in(stream), options(loadOptions), sampleBytes(bytes) {
        Bytes list;
        Tag(list, "pdta");
        for (int t = 0; t < kNumTables; ++t) {
            Header(list, kTableNames[t], tables.data[t].size());
            list.insert(list.end(), tables.data[t].begin(), tables.data[t].end());
        }
        for (const char* id : {"pmod", "imod"}) {
            Header(list, id, kModulatorSize);
            list.insert(list.end(), kModulatorSize, 0);
        }
        Header(after, "LIST", list.size());
        after.insert(after.end(), list.begin(), list.end());

        Header(before, "RIFF", 4 + 8 + 4 + 8 + size_t(sampleBytes) + after.size());
        Tag(before, "sfbk");
        Header(before, "LIST", 4 + 8 + size_t(sampleBytes));
        Tag(before, "sdta");
        Header(before, "smpl", sampleBytes);
    }

    int Read(uint8_t* to, uint32_t size) {
        // TinySoundFont never reads across the edges of these three parts.
        if (at < before.size()) return Copy(before, size_t(at), to, size);
        const uint64_t afterAt = before.size() + uint64_t(sampleBytes);
        if (at >= afterAt) return Copy(after, size_t(at - afterAt), to, size);

        constexpr uint32_t kStep = 16384;
        for (uint32_t done = 0; done < size;) {
            if (options.keepGoing && !*options.keepGoing) return Fail(LoadError::Cancelled);
            const uint32_t count = std::min(kStep, size - done);
            if (!ReadExactly(in, to + done, count)) return Fail(LoadError::ReadFailed);
            done += count;
            if (options.percent) options.percent->store(int(uint64_t(done) * 100 / size), std::memory_order_relaxed);
        }
        at += size;
        return int(size);
    }

private:
    int Copy(const Bytes& from, size_t offset, uint8_t* to, uint32_t size) {
        if (offset + size > from.size()) return 0;  // the normal end of the file
        std::memcpy(to, from.data() + offset, size);
        at += size;
        return int(size);
    }
    int Fail(LoadError e) {
        error = e;
        return 0;
    }
};

int ReadTidy(void* file, void* to, unsigned int size) {
    return static_cast<TidyFile*>(file)->Read(static_cast<uint8_t*>(to), size);
}
int SkipNothing(void*, unsigned int) { return 0; }  // there is nothing to skip in a TidyFile

bool Playing(const tsf_voice& v) { return v.playingPreset != -1; }
// Ended by QuickEnd, so it is gone within 10 ms.
bool Fading(const tsf_voice& v) {
    return v.ampenv.segment >= TSF_SEGMENT_RELEASE && v.ampenv.parameters.release <= 0.0f;
}
void QuickEnd(tsf* synth, tsf_voice& v) {
    if (Playing(v) && !Fading(v)) tsf_voice_endquick(synth, &v);
}

}  // namespace

SoundFont::~SoundFont() { tsf_close(synth); }

SoundFontPtr ReadSoundFont(std::istream& in, SamplePool& pool, const LoadOptions& options, LoadError& error) {
    Tables tables;
    Chunk samples;
    uint64_t regions = 0;
    error = FindParts(in, tables, samples);
    if (error == LoadError::None) error = CheckTables(tables, regions);
    if (error != LoadError::None) return nullptr;

    const uint32_t sampleBytes = samples.size & ~1u;
    const uint64_t bytes = uint64_t(sampleBytes) + sizeof(int16_t) + regions * sizeof(tsf_region) +
                           uint64_t(tables.Count(kPhdr)) * sizeof(tsf_preset);
    if (options.bytesNeeded) *options.bytesNeeded = size_t(std::min<uint64_t>(bytes, SIZE_MAX));
    auto font = std::make_shared<SoundFont>();
    font->reservation = pool.Reserve(bytes);
    if (!font->reservation) {
        error = LoadError::PoolFull;
        return nullptr;
    }
    font->bytes = size_t(bytes);
    font->name = options.name;

    in.clear();
    in.seekg(std::streamoff(samples.at), std::ios::beg);
    TidyFile file(in, options, tables, sampleBytes);
    tables = {};
    tsf_stream stream = {&file, ReadTidy, SkipNothing};
    font->synth = tsf_load(&stream);
    if (!font->synth) {
        error = file.error != LoadError::None ? file.error : LoadError::PoolFull;  // or out of memory
        return nullptr;
    }

    FontPresets& presets = font->presets;
    presets.count = std::min(kMaxFontPresets, font->synth->presetNum);
    for (int i = 0; i < presets.count; ++i) {
        const tsf_preset& from = font->synth->presets[i];
        FontPresets::Entry& to = presets.entries[i];
        to.bank = from.bank;
        to.number = from.preset;
        for (int c = 0; c < 20 && from.presetName[c]; ++c)
            to.name[c] = from.presetName[c] >= ' ' && from.presetName[c] < 127 ? from.presetName[c] : '?';
    }
    return font;
}

// ---- The engine.

SoundFontVoice::~SoundFontVoice() {
    if (!synth_) return;
    // Not tsf_close: the presets and samples belong to the font.
    std::free(synth_->voices);
    std::free(synth_);
}

void SoundFontVoice::Init(float sampleRate) {
    if (!font_ || synth_) return;
    auto* synth = static_cast<tsf*>(ZeroedAlloc(sizeof(tsf)));
    auto* voices = static_cast<tsf_voice*>(ZeroedAlloc(kFontVoices * sizeof(tsf_voice)));
    if (!synth || !voices) {
        std::free(synth);
        std::free(voices);
        return;
    }
    for (int i = 0; i < kFontVoices; ++i) voices[i].playingPreset = -1;
    synth->presets = font_->synth->presets;
    synth->presetNum = font_->synth->presetNum;
    synth->fontSamples = font_->synth->fontSamples;
    synth->voices = voices;
    synth->voiceNum = synth->maxVoiceNum = kFontVoices;  // with a maximum it never allocates more
    tsf_set_output(synth, TSF_STEREO_UNWEAVED, int(sampleRate), 0.0f);
    synth_ = synth;
}

bool SoundFontVoice::IsActive() const {
    return synth_ && std::any_of(synth_->voices, synth_->voices + kFontVoices, Playing);
}

void SoundFontVoice::Panic() {
    if (synth_)
        for (int i = 0; i < kFontVoices; ++i) QuickEnd(synth_, synth_->voices[i]);
}

// Ends notes until there is room for one more. Released notes go first, then the oldest.
void SoundFontVoice::MakeRoom() {
    for (;;) {
        int notes = 0;
        const tsf_voice* first = nullptr;
        const auto released = [](const tsf_voice& v) { return v.ampenv.segment >= TSF_SEGMENT_RELEASE; };
        for (int i = 0; i < kFontVoices; ++i) {
            const tsf_voice& v = synth_->voices[i];
            if (!Playing(v) || Fading(v)) continue;
            bool counted = false;  // all layers of a note have the same playIndex
            for (int k = 0; k < i; ++k) {
                const tsf_voice& other = synth_->voices[k];
                counted = counted || (Playing(other) && !Fading(other) && other.playIndex == v.playIndex);
            }
            notes += !counted;
            if (!first || (released(v) && !released(*first)) ||
                (released(v) == released(*first) && int32_t(v.playIndex - first->playIndex) < 0))
                first = &v;
        }
        if (notes < kFontNotes) return;
        const unsigned int ending = first->playIndex;
        for (int i = 0; i < kFontVoices; ++i)
            if (synth_->voices[i].playIndex == ending) QuickEnd(synth_, synth_->voices[i]);
    }
}

void SoundFontVoice::NoteOn(uint8_t note, float velocity) {
    if (!synth_) return;
    for (int i = 0; i < kFontVoices; ++i)
        if (synth_->voices[i].playingKey == int(note)) QuickEnd(synth_, synth_->voices[i]);
    MakeRoom();
    if (!IsActive()) pitch_ = detune_ + bend_;  // nothing to glide from

    const unsigned int playIndex = synth_->voicePlayIndex;
    const float loud = std::min(1.0f, std::max(1.01f / 127.0f, velocity));  // 0 would be a note-off
    tsf_note_on(synth_, FontPresetIndex(font_->presets, bank_, preset_), note, loud);
    for (int i = 0; i < kFontVoices; ++i) {
        tsf_voice& v = synth_->voices[i];
        if (Playing(v) && v.playIndex == playIndex) tsf_voice_calcpitchratio(&v, pitch_, synth_->outSampleRate);
    }
}

void SoundFontVoice::NoteOff(uint8_t note) {
    if (!synth_) return;
    for (int i = 0; i < kFontVoices; ++i) {
        tsf_voice& v = synth_->voices[i];
        // Not tsf_note_off, which would miss notes that started before PRESET was turned.
        if (Playing(v) && v.playingKey == int(note) && v.ampenv.segment < TSF_SEGMENT_RELEASE)
            tsf_voice_end(synth_, &v);
    }
}

void SoundFontVoice::SetParam(int slot, float v) {
    // BANK and PRESET apply from the next note.
    switch (slot) {
        case 0: bank_ = v; break;
        case 1: preset_ = v; break;
        case 2: detune_ = FontDetuneCents(v) / 100.0f; break;
        case 3: width_ = v; break;
        case kDecay: decayDb_ = DecayHolds(v) ? 0.0f : 60.0f / (DecaySeconds(v) * float(kSampleRate)); break;
        default: break;
    }
}

void SoundFontVoice::ProcessStereo(float* left, float* right, size_t frames) {
    std::fill(left, left + frames, 0.0f);
    std::fill(right, right + frames, 0.0f);
    if (!synth_) return;
    while (frames > 0) {
        const size_t count = std::min(frames, kControlFrames);
        const float target = detune_ + bend_;
        const bool moved = target != pitch_;
        if (moved) pitch_ = std::fabs(target - pitch_) < 0.001f ? target : pitch_ + (target - pitch_) * 0.12f;
        for (int i = 0; i < kFontVoices; ++i) {
            tsf_voice& v = synth_->voices[i];
            if (!Playing(v)) continue;
            if (moved) tsf_voice_calcpitchratio(&v, pitch_, synth_->outSampleRate);
            v.noteGainDB -= decayDb_ * float(count);
            if (v.noteGainDB < -100.0f) tsf_voice_kill(&v);
        }
        float block[2 * kControlFrames];
        tsf_render_float(synth_, block, int(count), 0);  // left half, then right half
        for (size_t i = 0; i < count; ++i) {
            const float middle = 0.5f * (block[i] + block[count + i]);
            const float side = 0.5f * (block[i] - block[count + i]) * width_;
            left[i] = middle + side;
            right[i] = middle - side;
        }
        left += count;
        right += count;
        frames -= count;
    }
}

void SoundFontVoice::Process(float* out, size_t frames) {
    while (frames > 0) {
        float right[kControlFrames];
        const size_t count = std::min(frames, kControlFrames);
        ProcessStereo(out, right, count);
        for (size_t i = 0; i < count; ++i) out[i] = 0.5f * (out[i] + right[i]);
        out += count;
        frames -= count;
    }
}

}  // namespace monad
