// The WAV reader, the sample pool, the sampler and SoundFont engines and the loader thread.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "MakeSoundFont.h"
#include "app/Sounds.h"
#include "app/SampleLoader.h"
#include "app/SimilarNames.h"
#include "check.h"
#include "engine/AudioCore.h"
#include "engine/Params.h"
#include "engine/SampleVoice.h"
#include "engine/WavReader.h"
#include "ui/NameEdit.h"

using namespace monad;

// ---- Builds WAV files in memory.

static void Put(std::string& s, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) s.push_back(char(v >> (8 * i) & 255));
}

struct WavSpec {
    int tag = 1, channels = 1, rate = 48000, bits = 16;
    bool extensible = false, oddChunk = false;
};

static std::string MakeWav(const WavSpec& spec, const std::vector<float>& values) {
    std::string data;
    for (float v : values) {
        if (spec.tag == 3) {
            uint32_t raw;
            std::memcpy(&raw, &v, 4);
            Put(data, raw, 4);
        } else {
            const double full = spec.bits == 16 ? 32768.0 : 8388608.0;
            Put(data, uint32_t(int32_t(std::lrint(double(v) * full))), spec.bits / 8);
        }
    }
    std::string body = "WAVE";
    if (spec.oddChunk) {
        body += "LIST";
        Put(body, 3, 4);
        body += std::string("abc\0", 4);  // 3 bytes and the padding byte
    }
    body += "fmt ";
    Put(body, spec.extensible ? 40 : 16, 4);
    Put(body, spec.extensible ? 0xFFFE : uint32_t(spec.tag), 2);
    Put(body, uint32_t(spec.channels), 2);
    Put(body, uint32_t(spec.rate), 4);
    Put(body, uint32_t(spec.rate * spec.channels * spec.bits / 8), 4);
    Put(body, uint32_t(spec.channels * spec.bits / 8), 2);
    Put(body, uint32_t(spec.bits), 2);
    if (spec.extensible) {
        Put(body, 22, 2);
        Put(body, uint32_t(spec.bits), 2);
        Put(body, 3, 4);
        Put(body, uint32_t(spec.tag), 2);
        body += std::string("\0\0\0\0\x10\0\x80\0\0\xAA\0\x38\x9B\x71", 14);
    }
    body += "data";
    Put(body, uint32_t(data.size()), 4);
    body += data;
    std::string file = "RIFF";
    Put(file, uint32_t(body.size()), 4);
    return file + body;
}

static SamplePtr Read(const std::string& file, SamplePool& pool, LoadError& error, bool downmix = false) {
    std::istringstream in(file, std::ios::binary);
    LoadOptions options;
    options.downmix = downmix;
    return ReadWav(in, pool, options, error);
}

static void TestWavFormats() {
    std::vector<float> values;
    for (int i = 0; i < 3000; ++i) values.push_back(float(i * 37 % 60000 - 30000) / 32768.0f);
    for (int tag : {1, 3})
        for (int bits : {16, 24, 32})
            for (int channels : {1, 2})
                for (int variant = 0; variant < 4; ++variant) {
                    if ((tag == 3) != (bits == 32)) continue;
                    WavSpec spec;
                    spec.tag = tag, spec.bits = bits, spec.channels = channels, spec.rate = 44100;
                    spec.extensible = (variant & 1) != 0, spec.oddChunk = (variant & 2) != 0;
                    SamplePool pool;
                    LoadError error = LoadError::ReadFailed;
                    const SamplePtr s = Read(MakeWav(spec, values), pool, error);
                    CHECK(s && error == LoadError::None, "%d bit, %d channels: %s", bits, channels, LoadErrorText(error));
                    CHECK(s->frames == values.size() / size_t(channels) && s->channels == channels && s->sampleRate == 44100);
                    for (size_t i = 0; i < values.size(); ++i)
                        CHECK(s->Data()[i] == int(std::lrint(values[i] * 32768.0f)), "value %d", int(i));
                }

    // Loud, broken and out-of-range float values must not wrap around.
    WavSpec f;
    f.tag = 3, f.bits = 32;
    SamplePool pool;
    LoadError error;
    const SamplePtr s = Read(MakeWav(f, {2.0f, -2.0f, std::nanf(""), INFINITY, 1.0f}), pool, error);
    CHECK(s && s->Data()[0] == 32767 && s->Data()[1] == -32768 && s->Data()[2] == 0 && s->Data()[3] == 0 && s->Data()[4] == 32767);

    // Downmix: the average, in half the memory.
    WavSpec st;
    st.channels = 2;
    const std::string stereo = MakeWav(st, {0.5f, 0.25f, -0.5f, 0.5f, 0.999f, 0.999f});
    const SamplePtr both = Read(stereo, pool, error), mono = Read(stereo, pool, error, true);
    CHECK(both->channels == 2 && mono->channels == 1 && mono->frames == 3 && mono->bytes * 2 == both->bytes);
    CHECK(mono->Data()[0] == 12288 && mono->Data()[1] == 0);
}

static void TestWavMalformed() {
    WavSpec spec;
    spec.channels = 2, spec.oddChunk = true;
    const std::string good = MakeWav(spec, std::vector<float>(64, 0.25f));
    const size_t dataAt = good.find("data") + 8;
    SamplePool pool;
    LoadError error;
    // Cut off anywhere: a clear error, or the frames that are really there.
    for (size_t n = 0; n < good.size(); ++n) {
        const SamplePtr s = Read(good.substr(0, n), pool, error);
        if (n < dataAt + 4)
            CHECK(!s && error != LoadError::None, "%d bytes", int(n));
        else
            CHECK(s && s->frames == (n - dataAt) / 4, "%d bytes", int(n));
    }
    // Any byte wrong: must not crash or leak pool memory.
    for (size_t n = 0; n < dataAt; ++n)
        for (int v : {0, 1, 127, 128, 255}) {
            std::string bad = good;
            bad[n] = char(v);
            Read(bad, pool, error);
        }
    CHECK(pool.Used() == 0);

    std::string huge = good;
    for (size_t i = dataAt - 4; i < dataAt; ++i) huge[i] = char(0xFF);
    const SamplePtr s = Read(huge, pool, error);
    CHECK(s && s->frames == 32, "a header that promises 4 GB must not reserve it");

    WavSpec eight;
    eight.bits = 24, eight.rate = 1000;
    CHECK(!Read(MakeWav(eight, {0.0f}), pool, error) && error == LoadError::Unsupported);
    CHECK(!Read(MakeWav(WavSpec{}, {}), pool, error) && error == LoadError::Empty);
    CHECK(!ReadWavFile("no/such/file.wav", pool, {}, error) && error == LoadError::CannotOpen);
}

static void TestPool() {
    SamplePool pool(10000);
    auto a = pool.Allocate(2000, 1);
    CHECK(a && pool.Used() == a->bytes && a->bytes >= 4000);
    CHECK(!pool.Allocate(2000, 2), "8000 more bytes must not fit");
    CHECK(pool.Used() == a->bytes, "a refused sample must not count");
    CHECK(!pool.Allocate(0xFFFFFFFFu, 2) && !pool.Allocate(0, 1) && !pool.Allocate(10, 3));
    LoadError error;
    CHECK(!Read(MakeWav(WavSpec{}, std::vector<float>(4000, 0.0f)), pool, error) && error == LoadError::PoolFull);
    a.reset();
    CHECK(pool.Used() == 0 && pool.Allocate(2000, 2));
}

static void TestRegions() {
    unsigned seed = 1;
    const auto random = [&] { return (seed = seed * 1103515245u + 12345u) >> 8 & 0xFFFFu; };
    for (int i = 0; i < 20000; ++i) {
        const uint32_t frames = i % 2 ? 1 + random() % 600 : 1 + random() * 200;
        const float start = float(random()) / 65535.0f, end = float(random()) / 65535.0f;
        const int slices = 1 + int(random() % 16);
        uint32_t at = SliceRegion(frames, start, end, slices, 0).start;
        for (int s = 0; s < slices; ++s) {
            const SampleRegion r = SliceRegion(frames, start, end, slices, s);
            CHECK(r.start == at && r.start <= r.end && r.end <= frames, "slices must join up inside the sample");
            at = r.end;
        }
        CHECK(at - SliceRegion(frames, start, end, slices, 0).start >= std::min(frames, kMinSampleRegion));
    }
}

// ---- The engine by itself, without the filter.

static std::shared_ptr<Sample> SineSample(SamplePool& pool, double hz, uint32_t rate, uint32_t frames, int channels = 1) {
    auto s = pool.Allocate(frames, channels);
    CHECK(s);
    s->sampleRate = rate;
    for (uint32_t i = 0; i < frames; ++i)
        for (int c = 0; c < channels; ++c)
            s->Data()[i * uint32_t(channels) + uint32_t(c)] =
                c == 0 ? int16_t(std::lrint(16000.0 * std::sin(6.283185307179586 * hz * i / rate))) : int16_t(0);
    return s;
}

static void Setup(VoiceEngine& v) {
    v.Init(float(kSampleRate));
    for (int p = 0; p < kNumParams; ++p) v.SetParam(p, DefaultParam(EngineId::Sampler, 0, p));
}
static std::vector<float> Render(VoiceEngine& v, size_t blocks) {
    std::vector<float> out(blocks * kControlFrames);
    for (size_t b = 0; b < blocks; ++b) v.Process(&out[b * kControlFrames], kControlFrames);
    return out;
}
static float MaxStep(const std::vector<float>& x) {
    float s = std::fabs(x[0]);
    for (size_t i = 1; i < x.size(); ++i) s = std::max(s, std::fabs(x[i] - x[i - 1]));
    return s;
}
// Counts rising zero crossings between the first and the last, interpolated.
static double MeasureHz(const std::vector<float>& x) {
    double first = -1, last = -1;
    int count = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0 && x[i] >= 0) {
            last = double(i - 1) + double(x[i - 1] / (x[i - 1] - x[i]));
            if (first < 0) first = last;
            else ++count;
        }
    return count * double(kSampleRate) / (last - first);
}

static void TestPitch() {
    SamplePool pool;
    for (uint32_t rate : {22050u, 44100u, 48000u, 96000u}) {
        const auto sample = SineSample(pool, 440.0, rate, rate * 3);
        for (int note : {24, 43, 48, 55, 60})
            for (float knob : {0.0f, 0.5f, 1.0f}) {
                SampleVoice v(sample);
                Setup(v);
                v.SetParam(3, knob);
                v.NoteOn(uint8_t(note), 1.0f);
                const double expected = 440.0 * std::pow(2.0, (note - kSampleRootNote + (knob - 0.5f) * 24.0) / 12.0);
                const double cents = 1200.0 * std::log2(MeasureHz(Render(v, 600)) / expected);
                CHECK(std::fabs(cents) < 1.0, "%d Hz file, note %d: %.2f cents off", int(rate), note, cents);
            }
    }
}

static void TestSlices() {
    SamplePool pool;
    const auto sample = pool.Allocate(16 * 4800, 1);
    for (uint32_t i = 0; i < sample->frames; ++i) sample->Data()[i] = int16_t((1 + i / 4800) * 1000);
    for (int slice = 0; slice < 16; ++slice) {
        SampleVoice v(sample);
        Setup(v);
        v.SetParam(2, 1.0f);  // 16 slices
        v.NoteOn(uint8_t(kFirstSliceNote + slice), 1.0f);
        v.NoteOff(uint8_t(kFirstSliceNote + slice));  // slices ignore it
        const auto x = Render(v, 299);
        for (size_t i = 100; i < 4600; ++i)
            CHECK(std::fabs(x[i] - float((slice + 1) * 1000) / 32768.0f) < 1e-4f, "slice %d at %d", slice, int(i));
        CHECK(v.IsActive());
        Render(v, 3);
        CHECK(!v.IsActive(), "slice %d must stop at its end", slice);
    }
    // Notes below and above the pads wrap around.
    SampleVoice v(sample);
    Setup(v);
    v.SetParam(2, 1.0f);
    v.NoteOn(kFirstSliceNote - 1, 1.0f);
    CHECK(std::fabs(Render(v, 20).back() - 16000.0f / 32768.0f) < 1e-4f);
}

static void TestNotesAndClicks() {
    SamplePool pool;
    const auto sample = SineSample(pool, 100.0, 48000, 48000);
    const float natural = 16000.0f / 32768.0f * 6.2832f * 100.0f / 48000.0f;  // per note, at the root
    SampleVoice v(sample);
    Setup(v);
    v.SetParam(0, 0.2025f);  // START on the peak of the wave
    std::vector<float> x;
    const auto add = [&](size_t blocks) {
        const auto y = Render(v, blocks);
        x.insert(x.end(), y.begin(), y.end());
    };
    // Steals, retriggers, a release and a panic. Nine notes in a row, but only 4 may play.
    for (int i = 0; i < 9; ++i) {
        v.NoteOn(uint8_t(kSampleRootNote - 4 + i), 1.0f);
        add(20);
    }
    v.NoteOn(kSampleRootNote, 1.0f);
    v.NoteOn(kSampleRootNote, 1.0f);
    add(20);
    v.NoteOff(kSampleRootNote);
    add(20);
    v.Panic();
    add(20);
    CHECK(!v.IsActive(), "panic must silence everything");
    float peak = 0;
    for (float s : x) peak = std::max(peak, std::fabs(s));
    CHECK(peak < 4.6f * 16000.0f / 32768.0f, "too many notes at once: %f", double(peak));
    // The fade-in goes from 0 to full in 16 samples, which bounds every step.
    CHECK(MaxStep(x) < 2 * 0.49f / 16.0f + 8 * natural, "click of %f", double(MaxStep(x)));

    // The end of a sample that does not end at zero.
    SampleVoice e(sample);
    Setup(e);
    e.SetParam(0, 0.5025f);
    e.SetParam(1, 0.6025f);
    e.NoteOn(kSampleRootNote, 1.0f);
    Render(e, 10);
    const auto tail = Render(e, 400);
    float worst = 0;
    for (size_t i = 1; i < tail.size(); ++i) worst = std::max(worst, std::fabs(tail[i] - tail[i - 1]));
    CHECK(worst < natural + 0.49f / 90.0f && !e.IsActive(), "click of %f at the end", double(worst));

    // One slice: release ends the note, and DECAY shortens it.
    SampleVoice r(sample);
    Setup(r);
    r.NoteOn(36, 1.0f);
    Render(r, 300);
    CHECK(r.IsActive());
    r.NoteOff(36);
    Render(r, 400);
    CHECK(!r.IsActive(), "must stop after the release");
    r.SetParam(kDecay, 0.0f);
    r.NoteOn(36, 1.0f);
    Render(r, 300);
    CHECK(!r.IsActive(), "DECAY must end the note");
}

// Anything goes in, nothing bad comes out.
static void TestExtremes() {
    SamplePool pool;
    unsigned seed = 5;
    const auto random = [&] { return float((seed = seed * 1103515245u + 12345u) >> 16 & 0x7FFF) / 32767.0f; };
    for (uint32_t frames : {1u, 2u, 100u, 257u, 30000u})
        for (int channels : {1, 2}) {
            const auto sample = pool.Allocate(frames, channels);
            sample->sampleRate = channels == 1 ? 192000 : 8000;
            for (uint32_t i = 0; i < frames * uint32_t(channels); ++i) sample->Data()[i] = random() > 0.5f ? 32767 : -32768;
            SampleVoice v(sample);
            Setup(v);
            float left[kControlFrames], right[kControlFrames];
            for (int i = 0; i < 4000; ++i) {
                v.SetParam(i % kNumParams, random());
                if (i % 3 == 0) v.NoteOn(uint8_t(random() * 127.0f), random());
                if (i % 5 == 0) v.NoteOff(uint8_t(random() * 127.0f));
                if (i % 7 == 0) v.SetPitchBend(random() * 4.0f - 2.0f);
                v.ProcessStereo(left, right, kControlFrames);
                for (size_t n = 0; n < kControlFrames; ++n)
                    CHECK(std::isfinite(left[n]) && std::isfinite(right[n]) && std::fabs(left[n]) < 16.0f);
            }
        }
    SampleVoice none;
    Setup(none);
    none.NoteOn(kSampleRootNote, 1.0f);
    CHECK(!none.IsActive() && Render(none, 1)[0] == 0.0f);
}

// ---- Through the whole audio core.

static std::vector<float> RenderCore(AudioCore& c, size_t frames, size_t period = kAudioFrames) {
    std::vector<float> stereo(frames * 2);
    for (size_t at = 0; at < frames; at += period) c.Process(&stereo[at * 2], std::min(period, frames - at));
    return stereo;
}

static std::unique_ptr<AudioCore> SamplerCore(const SamplePtr& sample) {
    auto c = std::make_unique<AudioCore>();
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::Sampler, 0, p);
    CHECK(c->BeginSwap<SampleVoice>(0, params, sample));
    for (int p = 0; p < kNumParams; ++p) c->Send({AudioEvent::Type::Param, 0, uint8_t(p), params[p]});
    RenderCore(*c, kAudioFrames);
    CHECK(c->DrainRetired() == 1);
    return c;
}

static void TestStereoPath() {
    SamplePool pool;
    const auto sample = SineSample(pool, 300.0, 48000, 48000, 2);  // sound on the left only
    {
        auto c = SamplerCore(sample);
        c->Send({AudioEvent::Type::NoteOn, 0, kSampleRootNote, 1.0f});
        const auto x = RenderCore(*c, 9600);
        float left = 0, right = 0;
        for (size_t i = 0; i < x.size(); i += 2) {
            left = std::max(left, std::fabs(x[i]));
            right = std::max(right, std::fabs(x[i + 1]));
        }
        CHECK(left > 0.2f && right == 0.0f, "left %f, right %f", double(left), double(right));

        // The card's buffer size must not matter in stereo either.
        auto a = SamplerCore(sample), b = SamplerCore(sample);
        a->Send({AudioEvent::Type::NoteOn, 0, 64, 1.0f});
        b->Send({AudioEvent::Type::NoteOn, 0, 64, 1.0f});
        CHECK(RenderCore(*a, 4800, 128) == RenderCore(*b, 4800, 16 * 7));

        // A mono engine on another track still lands in the middle.
        auto m = SamplerCore(sample);
        m->Send({AudioEvent::Type::NoteOn, 1, 45, 1.0f});
        const auto y = RenderCore(*m, 4800);
        for (size_t i = 0; i < y.size(); i += 2) CHECK(y[i] == y[i + 1]);

        // Panic stops slices, which ignore NoteOff.
        m->Send({AudioEvent::Type::Param, 0, 2, 0.1f});
        m->Send({AudioEvent::Type::NoteOn, 0, 36, 1.0f});
        RenderCore(*m, 480);
        m->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
        RenderCore(*m, 480);
        for (float v : RenderCore(*m, 480)) CHECK(v == 0.0f, "panic");

        // The sample stays alive while an engine uses it, and no longer.
        CHECK(sample.use_count() == 5);
    }
    CHECK(sample.use_count() == 1, "engines must let go of the sample");
}

// ---- The loader thread, on real files.

namespace fs = std::filesystem;

static void WriteFile(const fs::path& path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), std::streamsize(bytes.size()));
    CHECK(out.good());
}

template <typename Condition>
static void WaitFor(Condition done, const char* what) {
    for (int i = 0; i < 4000; ++i) {
        if (done()) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(false, "timed out: %s", what);
}

static LoadResult NextResult(SampleLoader& loader) {
    LoadResult r{};
    WaitFor([&] { return loader.PopResult(r); }, "load result");
    return r;
}

// ---- SoundFonts.

static SoundFontPtr ReadFont(const std::string& file, SamplePool& pool, LoadError& error, size_t* needed = nullptr) {
    std::istringstream in(file, std::ios::binary);
    LoadOptions options;
    options.name = "font.sf2";
    options.bytesNeeded = needed;
    return ReadSoundFont(in, pool, options, error);
}

// BANK and PRESET values that select one preset of MakeSoundFont.h.
static void SelectPreset(SoundFontVoice& v, int index) {
    v.SetParam(0, index < 2 ? 0.0f : index == 2 ? 0.5f : 1.0f);
    v.SetParam(1, index == 1 ? 1.0f : 0.0f);
}
static void SetupFont(SoundFontVoice& v, int preset) {
    v.Init(float(kSampleRate));
    for (int p = 0; p < kNumParams; ++p) v.SetParam(p, DefaultParam(EngineId::SoundFont, 0, p));
    SelectPreset(v, preset);
}
static void RenderSides(SoundFontVoice& v, size_t blocks, std::vector<float>& left, std::vector<float>& right) {
    left.resize(blocks * kControlFrames), right.resize(blocks * kControlFrames);
    for (size_t b = 0; b < blocks; ++b) v.ProcessStereo(&left[b * kControlFrames], &right[b * kControlFrames], kControlFrames);
}
static float PeakLevel(const std::vector<float>& x) {
    float p = 0;
    for (float s : x) p = std::max(p, std::fabs(s));
    return p;
}

static void TestFontReading() {
    const std::string file = SoundFontMaker::Make();
    SamplePool pool;
    LoadError error;
    size_t needed = 0;
    {
        const SoundFontPtr font = ReadFont(file, pool, error, &needed);
        CHECK(font && error == LoadError::None, "%s", LoadErrorText(error));
        CHECK(font->name == "font.sf2" && font->bytes == needed && pool.Used() == needed);
        const size_t samples = size_t(SoundFontMaker::kLength + 46) * 2 * 2;
        CHECK(needed >= samples && needed < samples + 4000, "samples must stay 16-bit: %d bytes", int(needed));

        const FontPresets& p = font->presets;
        const int banks[4] = {0, 0, 8, 128}, numbers[4] = {0, 5, 5, 0};
        const char* const names[4] = {"Sine", "Stereo", "Filter", "Kit"};
        CHECK(p.count == 4);
        for (int i = 0; i < 4; ++i)
            CHECK(p.entries[i].bank == banks[i] && p.entries[i].number == numbers[i] &&
                  std::string(p.entries[i].name) == names[i], "preset %d", i);
        // Every knob position is a preset that exists, and every preset can be reached.
        int reached = 0;
        for (int b = 0; b <= 20; ++b)
            for (int n = 0; n <= 20; ++n) reached |= 1 << FontPresetIndex(p, float(b) / 20.0f, float(n) / 20.0f);
        CHECK(reached == 15);
        char text[16];
        const float params[kNumParams] = {1.0f, 0.3f, 0.5f, 1.0f};
        FormatFontParam(p, 0, params, text, sizeof text);
        CHECK(std::string(text) == "BK 128");
        FormatFontParam(p, 1, params, text, sizeof text);
        CHECK(std::string(text) == "000");
    }
    CHECK(pool.Used() == 0);
    SamplePool small(needed - 1);
    CHECK(!ReadFont(file, small, error, &needed) && error == LoadError::PoolFull && needed > small.Limit());
    CHECK(small.Used() == 0);

    std::string packed = file;  // mark the first sample as compressed, like an .sf3
    packed[packed.rfind("shdr") + 8 + 44] = 0x11;
    CHECK(!ReadFont(packed, pool, error) && error == LoadError::Unsupported);
}

// Damaged files: an error, or a font that plays without reading outside its memory (run this with ASan).
static void TestFontMalformed() {
    const std::string good = SoundFontMaker::Make();
    const size_t samplesAt = good.find("smpl") + 8, tablesAt = good.find("pdta");
    SamplePool pool;
    LoadError error;
    int loaded = 0, refused = 0;
    const auto attempt = [&](const std::string& file) {
        const SoundFontPtr font = ReadFont(file, pool, error);
        if (!font) {
            CHECK(error != LoadError::None);
            ++refused;
            return;
        }
        ++loaded;
        SoundFontVoice v(font);
        SetupFont(v, 0);
        std::vector<float> left, right;
        for (int i = 0; i < 4; ++i) {
            SelectPreset(v, i);
            for (int note : {0, 36, 60, 127}) v.NoteOn(uint8_t(note), 1.0f);
            RenderSides(v, 20, left, right);
            for (size_t n = 0; n < left.size(); ++n) CHECK(std::isfinite(left[n]) && std::isfinite(right[n]));
        }
    };
    for (size_t n = 0; n < good.size(); n += n > samplesAt + 8 && n + 100 < tablesAt ? 97 : 1) attempt(good.substr(0, n));
    CHECK(loaded == 0, "a cut-off file has no complete tables");
    refused = 0;
    for (size_t n = 0; n < good.size(); n = n == samplesAt ? tablesAt : n + 1)
        for (int v : {0, 1, 127, 255}) {
            std::string bad = good;
            bad[n] = char(v);
            attempt(bad);
        }
    CHECK(loaded > 100 && refused > 100, "%d loaded, %d refused", loaded, refused);
    CHECK(pool.Used() == 0);
}

static void TestFontPlaying() {
    SamplePool pool;
    LoadError error;
    const SoundFontPtr font = ReadFont(SoundFontMaker::Make(), pool, error);
    std::vector<float> left, right;

    for (int note : {36, 60, 67, 84})
        for (float detune : {0.0f, 0.5f, 1.0f}) {
            SoundFontVoice v(font);
            SetupFont(v, 0);
            v.SetParam(2, detune);
            v.NoteOn(uint8_t(note), 1.0f);
            const double expected = 480.0 * std::pow(2.0, (note - 60 + detune - 0.5) / 12.0);
            const double cents = 1200.0 * std::log2(MeasureHz(Render(v, 600)) / expected);
            CHECK(std::fabs(cents) < 1.0, "note %d: %.2f cents off", note, cents);
        }
    {
        SoundFontVoice v(font);
        SetupFont(v, 0);
        v.NoteOn(60, 1.0f);
        v.SetPitchBend(2.0f);
        Render(v, 100);
        const double cents = 1200.0 * std::log2(MeasureHz(Render(v, 600)) / (480.0 * std::pow(2.0, 2.0 / 12.0)));
        CHECK(std::fabs(cents) < 1.0, "bend %.2f cents off", cents);
    }

    // Hard left and hard right, then both in the middle.
    SoundFontVoice s(font);
    SetupFont(s, 1);
    s.NoteOn(60, 1.0f);
    RenderSides(s, 300, left, right);
    CHECK(std::fabs(MeasureHz(left) - 480.0) < 1.0 && std::fabs(MeasureHz(right) - 960.0) < 1.0);
    CHECK(std::fabs(PeakLevel(left) - SoundFontMaker::kLevel) < 0.01f, "level %f", double(PeakLevel(left)));
    s.SetParam(3, 0.0f);
    RenderSides(s, 10, left, right);
    CHECK(left == right && PeakLevel(left) > 0.1f, "STEREO at 0 is mono");

    // BANK and PRESET leave a sounding note alone, and its key still ends it.
    SelectPreset(s, 3);
    CHECK(s.IsActive());
    s.NoteOff(60);
    RenderSides(s, 60, left, right);
    CHECK(!s.IsActive(), "note-off after PRESET");

    // Four notes at most, and no clicks from steals, repeats, releases or a panic.
    SoundFontVoice v(font);
    SetupFont(v, 0);
    std::vector<float> x;
    const auto add = [&](size_t blocks) {
        const auto y = Render(v, blocks);
        x.insert(x.end(), y.begin(), y.end());
    };
    for (int i = 0; i < 9; ++i) v.NoteOn(uint8_t(56 + i), 1.0f), add(60);
    CHECK(PeakLevel(Render(v, 300)) < 4.05f * 0.7072f * SoundFontMaker::kLevel, "too many notes at once");
    x.clear();
    for (int i = 0; i < 9; ++i) v.NoteOn(uint8_t(56 + i), 1.0f), add(60);
    v.NoteOn(60, 1.0f);
    v.NoteOn(60, 1.0f);
    add(20);
    v.NoteOff(60);
    add(20);
    v.Panic();
    add(60);
    CHECK(!v.IsActive(), "panic must silence everything");
    const float natural = 0.7072f * SoundFontMaker::kLevel * 6.2832f * 480.0f / 48000.0f * 1.26f;
    CHECK(MaxStep(x) < 8 * natural + 0.1f, "click of %f", double(MaxStep(x)));

    v.SetParam(kDecay, 0.0f);
    v.NoteOn(60, 1.0f);
    Render(v, 120);
    CHECK(!v.IsActive(), "DECAY must end the note");

    SoundFontVoice none;
    SetupFont(none, 0);
    none.NoteOn(60, 1.0f);
    CHECK(!none.IsActive() && Render(none, 1)[0] == 0.0f);
}

static void TestOverview() {
    SamplePool pool;
    for (uint32_t frames : {1u, 5u, 448u, 1000u, 100000u}) {
        const auto s = pool.Allocate(frames, 2);
        for (uint32_t i = 0; i < frames; ++i) {
            s->Data()[2 * i] = i < frames / 2 ? 32767 : 0;
            s->Data()[2 * i + 1] = -32768;
        }
        BuildOverview(*s);
        CHECK(s->overview.low[0] == -127 && s->overview.low[kOverviewColumns - 1] == -127);
        if (frames > 1) CHECK(s->overview.high[0] == 126 && s->overview.high[kOverviewColumns - 1] == 0);
    }
}

// The browser's extra voice: heard without a track, faded out cleanly, and freed on this thread.
static void TestPreviewVoice() {
    SamplePool pool;
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::Sampler, 0, p);
    auto c = std::make_unique<AudioCore>();
    const auto peak = [&](size_t frames) {
        float highest = 0.0f;
        for (float v : RenderCore(*c, frames)) highest = std::max(highest, std::fabs(v));
        return highest;
    };
    const auto start = [&](float seconds) {
        return c->StartPreview<SampleVoice>(params, kSampleRootNote, seconds, SineSample(pool, 300.0, 48000, 48000, 1));
    };
    CHECK(!c->PreviewBusy() && start(0.5f) && c->PreviewBusy());
    CHECK(!start(0.5f), "only one at a time");
    CHECK(peak(9600) > 0.08f);

    c->Send({AudioEvent::Type::PreviewLevel, 0, 0, 0.0f});
    peak(4800);
    CHECK(peak(480) < 0.001f, "LEVEL must work while it plays");
    c->Send({AudioEvent::Type::PreviewLevel, 0, 0, 1.0f});
    CHECK(peak(4800) > 0.08f);

    c->StopPreview();
    const std::vector<float> end = RenderCore(*c, 480);
    for (size_t i = 2; i < end.size(); ++i)
        CHECK(std::fabs(end[i] - end[i - 2]) < 0.02f, "click at %d", int(i));
    CHECK(end.back() == 0.0f && c->PreviewBusy() && pool.Used() > 0);
    CHECK(c->DrainRetired() == 1 && !c->PreviewBusy() && pool.Used() == 0, "the file must leave RAM");

    CHECK(start(0.1f));
    CHECK(peak(4800) > 0.08f);
    peak(9600);
    CHECK(peak(4800) == 0.0f, "it ends by itself");
    c->StopPreview();
    peak(16);
    peak(16);
    CHECK(c->DrainRetired() == 1);

    CHECK(start(0.5f));
    peak(4800);
    c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
    peak(4800);
    CHECK(peak(480) == 0.0f, "a double STOP silences it too");
    c.reset();
    CHECK(pool.Used() == 0);
}

// A 32-voice dump with random contents. valid = false also breaks every limit of the DX7.
static std::string MakeBank(std::minstd_rand& random, bool valid) {
    std::string file("\xF0\x43\x00\x09\x20\x00", 6);
    for (int v = 0; v < kDx7BankVoices; ++v) {
        Dx7Patch patch;
        for (uint8_t& b : patch.bytes) b = uint8_t(random() >> 8);
        if (valid) LimitDx7Patch(patch);
        std::string voice(reinterpret_cast<const char*>(patch.bytes), sizeof patch.bytes);
        char name[11];
        std::snprintf(name, sizeof name, "VOICE %-4d", v + 1);
        file += voice.replace(118, 10, name);
    }
    return file + "\x55\xF7";
}

static bool ReadBankText(const std::string& file, Dx7Bank& bank) {
    std::istringstream in(file, std::ios::binary);
    return ReadDx7Bank(in, bank);
}

static void TestDx7Banks() {
    std::minstd_rand random(5);
    Dx7Bank bank;
    const std::string file = MakeBank(random, true);
    CHECK(file.size() == 4104 && ReadBankText(file, bank));
    for (int v = 0; v < kDx7BankVoices; ++v)
        CHECK(std::memcmp(bank.voices[v].bytes, file.data() + 6 + v * kDx7PatchBytes, kDx7PatchBytes) == 0,
              "a valid voice must stay as it is");
    char name[11];
    Dx7PatchName(bank.voices[31], name);
    CHECK(std::string(name) == "VOICE 32");
    CHECK(ReadBankText(file.substr(6, 4096), bank), "a bank without header");
    CHECK(ReadBankText("other data" + file, bank), "a dump with something before it");
    for (size_t size : {size_t(0), size_t(5), size_t(6), size_t(4095), size_t(4101)})
        CHECK(!ReadBankText(file.substr(0, size), bank), "%d bytes", int(size));
    CHECK(!ReadBankText(std::string(5000, 'x'), bank));

    // ALGO and FEEDBACK at the voice's own positions must give the voice's own values.
    for (int i = 0; i < 32; ++i) {
        Dx7Patch patch;
        patch.bytes[110] = uint8_t(i), patch.bytes[111] = uint8_t(i & 7);
        CHECK(Dx7AlgoIndex(Dx7PatchParam(patch, 0)) == i && Dx7FeedbackIndex(Dx7PatchParam(patch, 3)) == (i & 7));
    }

    // Whatever a file contains, the engine must survive it.
    for (int round = 0; round < 12; ++round) {
        CHECK(ReadBankText(MakeBank(random, false), bank));
        for (const Dx7Patch& patch : bank.voices) {
            auto voice = std::make_unique<Dx7Voice>(patch);
            voice->Init(48000.0f);
            for (int p = 0; p < 4; ++p) voice->SetParam(p, float(random() % 101) * 0.01f);
            float block[kControlFrames];
            for (int note : {0, 60, 127}) voice->NoteOn(uint8_t(note), 1.0f);
            for (int i = 0; i < 40; ++i) {
                voice->Process(block, kControlFrames);
                for (float v : block) CHECK(std::isfinite(v));
            }
        }
    }
}

static ProjectData RandomProject(std::minstd_rand& random) {
    const auto pick = [&](int n) { return int((random() >> 8) % unsigned(n)); };
    const auto part = [&] { return float(pick(100001)) / 100000.0f; };
    ProjectData p;
    p.bpm = kSeqMinBpm + part() * (kSeqMaxBpm - kSeqMinBpm);
    p.swing = part() * kSeqMaxSwing;
    p.repeatRate = RepeatRate(pick(int(RepeatRate::Count)));
    p.repeatGate = part(), p.repeatVelocity = part();
    if (pick(2)) std::snprintf(p.title, sizeof p.title, "A \"title\" \\ = %d \xC3\xBC", pick(100));
    if (pick(2)) std::snprintf(p.author, sizeof p.author, "Someone %d", pick(100));
    p.brain = {uint8_t(pick(12)), ScaleId(pick(int(ScaleId::Count))), ChordType(pick(int(ChordType::Count))), uint8_t(pick(256))};
    p.brain.on = pick(2) == 1;
    p.arp.order = ArpOrder(pick(int(ArpOrder::Count)));
    p.arp.octaves = uint8_t(1 + pick(kMaxArpOctaves));
    p.arp.hold = pick(2) == 1, p.arp.strumDown = pick(2) == 1;
    p.arp.strumMs = uint8_t(pick(kMaxStrumMs + 1));
    if (pick(2)) {
        p.lane.length = uint8_t(1 + pick(kLaneSteps));
        p.lane.Record(uint32_t(pick(kLaneSteps)), kSoloThrow, uint8_t(pick(256)), part());
        for (int i = 0; i < 20; ++i)
            p.lane.Record(uint32_t(pick(kLaneSteps)), pick(kNumThrows), uint8_t(pick(256)), part());
    }
    p.muted = uint8_t(pick(256));
    p.activeScene = uint8_t(pick(kNumScenes));
    p.quantize = QuantizeMode(pick(int(QuantizeMode::Count)));
    p.songChain = pick(2) != 0;
    for (SceneSlot& s : p.scenes) {
        s.mutedMask = uint8_t(pick(256)), s.bars = uint8_t(1 + pick(255)), s.inChain = pick(2) != 0;
        for (uint8_t& slot : s.patternIdx) slot = uint8_t(pick(kPatternSlots));
    }
    for (float& v : p.fx) v = part();
    for (ProjectTrack& t : p.tracks) {
        t.engine = EngineId(pick(kNumEngines));
        for (float& v : t.params) v = part();
        t.level = part(), t.pan = part(), t.sendB = part(), t.pump = part();
        if (pick(2)) std::snprintf(t.file, sizeof t.file, "a \"file\" = %d \xC3\xBC.wav", pick(100));
        if (t.file[0]) t.downmix = pick(2) != 0;
        if (t.file[0] && pick(2)) t.check = {uint64_t(random()) * 3u, uint32_t(random()) << pick(9), true};
        t.hasPatch = pick(2) != 0;
        if (t.hasPatch) {
            for (uint8_t& b : t.patch.bytes) b = uint8_t(pick(256));
            if (const int other = pick(3)) t.patch.engine = other == 1 ? EngineId::Kit : EngineId::Poly;
        }
        LimitPatch(t.patch);
        t.activePattern = uint8_t(pick(kPatternSlots));
        for (SeqTrackPattern& pattern : t.patterns) {
            pattern.length = uint8_t(1 + pick(kSeqSteps)), pattern.euclidK = uint8_t(pick(kSeqSteps + 1));
            pattern.euclidRotate = uint8_t(pick(kSeqSteps));
            pattern.overlap = pick(2) != 0;
            pattern.tight = uint8_t(pick(2) * pick(101));
            for (SeqStep& s : pattern.steps) {
                if (pick(2)) continue;
                s = {};
                for (int n = pick(kStepNotes * 2); n >= 0; --n)
                    AddNote(s, {uint8_t(pick(128)), uint8_t(pick(128)), uint16_t(1 + pick(kMaxGate)),
                                int16_t(pick(2 * kMaxOffset + 1) - kMaxOffset)});
                s.prob = uint8_t(pick(101));
                s.condA = uint8_t(1 + pick(4)), s.condB = uint8_t(1 + pick(4)), s.ratchet = uint8_t(1 + pick(4));
                s.active = pick(2) != 0;
                s.trick = StepTrick(pick(int(StepTrick::Count)));
                for (int l = pick(6); l > 0; --l) SetLock(s, pick(kNumLockSlots), part());
            }
        }
    }
    for (Macro& macro : p.macros) {
        macro.value = part() * float(pick(2));
        for (int i = pick(6); i > 0; --i)
            AddTarget(macro, {uint8_t(pick(kNumTracks)), uint8_t(pick(kNumLockSlots)), part() * 2.0f - 1.0f, part() * 3.0f - 1.0f});
    }
    return p;
}

// Every value of a project as the screen shows it. Saved with the projects in tests/projects, so a changed
// range, default or name shows up as a failing test instead of as songs that sound different.
static std::string DescribeProject(const ProjectData& p) {
    std::string out;
    char text[64];
    const auto add = [&](const char* format, auto... args) {
        char line[256];
        std::snprintf(line, sizeof line, format, args...);
        out += line;
    };
    add("bpm %.2f swing %.3f repeat %s %.3f %.3f\n", double(p.bpm), double(p.swing), RepeatRateName(p.repeatRate),
        double(p.repeatGate), double(p.repeatVelocity));
    add("key %s %s %s follow %02x\n", RootName(p.brain.root), ScaleName(p.brain.scale), ChordTypeName(p.brain.chord),
        unsigned(p.brain.followMask));
    if (p.brain.on) add("brain on\n");
    if (p.arp != ArpSettings{})
        add("arp %s %d %d strum %d %d\n", ArpOrderName(p.arp.order), p.arp.octaves, int(p.arp.hold), p.arp.strumMs,
            int(p.arp.strumDown));
    if (p.lane.length > 0) {
        add("lane %d drums %02x\n", int(p.lane.length), unsigned(p.lane.drums));
        for (int i = 0; i < kThrowPads; ++i)
            if (p.lane.tracks[i]) add("  %s %02x\n", ThrowName(i), unsigned(p.lane.tracks[i]));
        for (int i = 0; i < p.lane.length; ++i)
            if (p.lane.held[i]) add("  %d %08x %d\n", i + 1, unsigned(p.lane.held[i]), int(p.lane.amount[i]));
    }
    add("scene %d quantize %s chain %d muted %02x\n", p.activeScene + 1, QuantizeModeName(p.quantize), int(p.songChain),
        unsigned(p.muted));
    for (const SceneSlot& s : p.scenes) {
        add("  muted %02x bars %d chain %d patterns", unsigned(s.mutedMask), int(s.bars), int(s.inChain));
        for (uint8_t slot : s.patternIdx) add(" %d", slot + 1);
        out += "\n";
    }
    for (int i = 0; i < kNumFxParams; ++i) {
        FormatFxParam(i, p.fx[i], text, sizeof text);
        add("fx %s %s\n", FxParamName(i), text);
    }
    for (int t = 0; t < kNumTracks; ++t) {
        const ProjectTrack& track = p.tracks[t];
        add("track %d %s pattern %d", t + 1, EngineName(track.engine), track.activePattern + 1);
        for (int i = 0; i < kNumParams; ++i) {
            // As the file has it, so that projects from before these knobs read as they did.
            if (i >= kEnvAmt && track.params[i] == DefaultParam(track.engine, t, i)) continue;
            FormatParam(track.engine, i, track.params[i], text, sizeof text);
            add(", %s %s", ParamName(track.engine, i), text);
        }
        FormatLevel(track.level, text, sizeof text);
        add("\n  level %s", text);
        FormatPan(track.pan, text, sizeof text);
        if (track.trim != 0.0f) add(" trim %.1f", double(track.trim));
        add(" pan %s send b %.3f pump %.3f file '%s' mono %d", text, double(track.sendB), double(track.pump), track.file,
            int(track.downmix));
        if (track.check.known) add(" bytes %llu crc %08x", (unsigned long long)(track.check.bytes), unsigned(track.check.crc));
        unsigned sum = 0;
        for (uint8_t b : track.patch.bytes) sum = sum * 31u + b;
        add(" patch %d %08x\n", int(track.hasPatch), track.hasPatch ? sum : 0u);
        for (int slot = 0; slot < kPatternSlots; ++slot) {
            const SeqTrackPattern& pattern = track.patterns[slot];
            add("  pattern %d length %d euclid %d %d", slot + 1, int(pattern.length), int(pattern.euclidK),
                int(pattern.euclidRotate));
            if (pattern.tight != 0) add(" tight %d", int(pattern.tight));
            // Only where it is not as in a file from before it.
            const bool notes = std::any_of(pattern.steps, pattern.steps + kSeqSteps, [](const SeqStep& s) { return s.active; });
            if (pattern.overlap == notes) add(" overlap %d", int(pattern.overlap));
            out += "\n";
            for (int i = 0; i < kSeqSteps; ++i) {
                const SeqStep& s = pattern.steps[i];
                if (!s.active && LockCount(s) == 0) continue;
                add("    %d: %s %d %d%% gate %d cond %d:%d x%d", i + 1, s.active ? "note" : "none", int(s.note),
                    int(s.prob), int(s.gate), int(s.condA), int(s.condB), int(s.ratchet));
                add(" vel %d", int(s.velocity));
                if (s.offset != 0) add(" time %d", int(s.offset));
                for (int n = 1; n < NoteCount(s); ++n) {
                    const StepNote& more = NoteAt(s, n);
                    add(" + %d vel %d gate %d time %d", int(more.note), int(more.velocity), int(more.gate), int(more.offset));
                }
                if (s.trick != StepTrick::None) add(" trick %s", StepTrickName(s.trick));
                for (int l = 0; l < kNumLockSlots; ++l) {
                    const StepLock* lock = FindLock(s, l);
                    if (!lock) continue;
                    if (l < kNumParams)
                        FormatParam(track.engine, l, lock->Value01(), text, sizeof text);
                    else
                        std::snprintf(text, sizeof text, "%d", int(lock->value));
                    add(" %s=%s", LockName(track.engine, l), text);
                }
                out += "\n";
            }
        }
    }
    for (int i = 0; i < kNumMacros; ++i) {
        const Macro& macro = p.macros[i];
        if (macro.count == 0 && macro.value == 0.0f) continue;
        add("macro %d at %.3f\n", i + 1, double(macro.value));
        for (int k = 0; k < macro.count; ++k) {
            const MacroTarget& t = macro.targets[k];
            add("  track %d %s depth %.3f from %.3f\n", t.track + 1, LockName(p.tracks[t.track].engine, t.slot),
                double(t.depth), double(t.rest));
        }
    }
    return out;
}

static void TestProjectFormat() {
    std::minstd_rand random(9);
    auto p = std::make_unique<ProjectData>(), back = std::make_unique<ProjectData>();
    std::string text;
    for (int i = 0; i < 100; ++i) {
        *p = RandomProject(random);
        text = WriteProject(*p);
        *back = {};
        CHECK(ReadProject(text, *back) == LoadError::None);
        CHECK(WriteProject(*back) == text);
        // The text itself must not leave anything out. Knobs with steps move to the middle of their step.
        CHECK(!back->fromNewer && DescribeProject(*back) == DescribeProject(*p));
        CHECK(std::strcmp(back->title, p->title) == 0 && std::strcmp(back->author, p->author) == 0);
        CHECK(back->bpm == p->bpm && back->tracks[7].params[7] == p->tracks[7].params[7]);
        CHECK(back->tracks[6].level == p->tracks[6].level && back->tracks[6].pan == p->tracks[6].pan &&
              back->tracks[6].sendB == p->tracks[6].sendB && back->fx[kFxReverb] == p->fx[kFxReverb]);
        CHECK(back->tracks[6].pump == p->tracks[6].pump && back->fx[kPumpRelease] == p->fx[kPumpRelease]);
        CHECK(std::strcmp(back->tracks[5].file, p->tracks[5].file) == 0);
        CHECK(back->tracks[2].hasPatch == p->tracks[2].hasPatch &&
              back->tracks[2].patch == p->tracks[2].patch);
        CHECK(std::memcmp(back->scenes, p->scenes, sizeof p->scenes) == 0);
    }

    // Cut off anywhere, it is refused, and the project in memory stays as it was.
    const std::string before = WriteProject(*back);
    for (size_t size = 0; size < text.size(); size += size < 200 || size + 200 > text.size() ? 1 : 37) {
        CHECK(ReadProject(text.substr(0, size), *back) == LoadError::BadProject, "%d bytes", int(size));
        CHECK(size % 5 != 0 || WriteProject(*back) == before);
    }
    // Damaged anywhere, it is refused or still holds only allowed values.
    for (int i = 0; i < 3000; ++i) {
        std::string damaged = text;
        for (int k = 0; k < 1 + i % 4; ++k) damaged[random() % damaged.size()] = char(random() >> 8);
        auto read = std::make_unique<ProjectData>();
        if (ReadProject(damaged, *read) != LoadError::None) continue;
        const std::string again = WriteProject(*read);
        CHECK(ReadProject(again, *read) == LoadError::None && WriteProject(*read) == again);
    }

    // The name of the sound of a track.
    std::snprintf(back->tracks[4].sound, sizeof back->tracks[4].sound, "Rubber \"Bass\"");
    auto named = std::make_unique<ProjectData>();
    CHECK(ReadProject(WriteProject(*back), *named) == LoadError::None && !named->fromNewer);
    CHECK(std::string(named->tracks[4].sound) == "Rubber \"Bass\"");

    const std::string head = "monad-project 1\n";
    const auto read = [&](const std::string& lines) { return ReadProject(lines, *back); };
    CHECK(read(head + "end\n") == LoadError::None);
    CHECK(back->tracks[0].level == kDefaultLevel && back->tracks[0].pan == kDefaultPan, "projects from before the mixer");
    CHECK(back->fx[kFxDensity] == DefaultFxParam(kFxDensity) && back->tracks[0].sendB == 0.0f);
    const std::string track = "track 1 plaits 1 0 0 0 0 0.5 0 0 0.25\n";
    CHECK(read(head + track + "end\n") == LoadError::None && back->tracks[0].params[kFxSend] == 0.0f &&
          back->tracks[0].params[kCutoff] == 0.5f, "FX SEND from before the effects");
    CHECK(read(head + "step 1 1 1 1 48 100 100 8 1 1 1 4 99\nstep 1 1 2 0 48 100 100 8 1 1 1 4 99\nend\n") == LoadError::None);
    CHECK(back->tracks[0].patterns[0].steps[0].locks[0].slot == kCutoff && back->tracks[0].patterns[0].steps[0].locks[0].value == 99);
    CHECK(LockCount(back->tracks[0].patterns[0].steps[1]) == 0, "a lock without a note did nothing in older versions");
    CHECK(read(head + "locks 2 1 3 2 4 10 9 20\nend\n") == LoadError::None && LockCount(back->tracks[1].patterns[0].steps[2]) == 2);
    const std::string effects = "fx 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1\n";
    CHECK(read(head + effects + track + "end\n") == LoadError::None && back->tracks[0].params[kFxSend] == 0.25f);
    CHECK(read("monad-project 1\r\nbpm 90\r\nend\r\n") == LoadError::None && back->bpm == 90.0f, "edited on Windows");
    CHECK(!back->fromNewer);
    CHECK(read(head + "colour 1 2 3\nend\n") == LoadError::None && back->fromNewer);
    CHECK(read(head + "\nend\n") == LoadError::None && !back->fromNewer, "an empty line is nothing new");
    CHECK(read("monad-project 3\nend\n") == LoadError::Unsupported);
    for (const char* bad : {"bpm nan", "bpm 1e9", "bpm", "track 9 dx7 1 0 0 0 0 0 0 0 0", "track 1 organ 1 0 0 0 0 0 0 0 0",
                            "track 1 dx7 1 0 0 0", "step 1 1 17 1 48 1 1 1 1 1 1 0 0", "file 1 0 ../secret.wav", "file 1 0 ",
                            "file 1 0 C:x.wav", "file 1 0 a\\b.wav", "file 1 0 ..", "patch 1 00ff", "mix 1 2 0", "mix 1 0.5", "sendb 1 2", "locks 1 1 1 5 0 0 1 0 2 0 3 0 4 0", "locks 1 1 1 1 11 0", "locks 1 1 1 1 4 256", "locks 1 1 1 2 4 0 4 0",
                            "locks 1 1 1 2 4 0", "locks 1 1 1 0", "step 1 1 1 1 48 1 1 1 1 1 1 8 0",
                            "fx 0 0 0", "pump 0 0 0"})
        CHECK(read(head + bad + "\nend\n") == LoadError::BadProject, "%s", bad);

    // Version 2. What is absent has its default, also the knobs, which depend on the engine.
    const std::string head2 = "monad-project 2\n";
    CHECK(read(head2 + "lane length=8 drums=1,2\nthrow 3 amount=0.5 on=drums.cut,solo\nthrow 9 on=repeat4\nend\n") ==
              LoadError::None && !back->fromNewer);
    CHECK(back->lane.length == 8 && back->lane.drums == 3 && back->lane.amount[2] == 128 &&
          back->lane.Any() == (1u << (kDrumThrows + kCut) | 1u << kSoloThrow), "what is beyond the end is left out");
    CHECK(read(head2 + "throw 3 on=wobble\nend\n") == LoadError::None && back->fromNewer && back->lane.length == 0);
    CHECK(read(head2 + "param 3 cutoff=0.5\ntrack 3 engine=sampler\n\nend\n") == LoadError::None && !back->fromNewer);
    CHECK(back->tracks[2].params[kCutoff] == 0.5f && back->tracks[2].params[1] == 1.0f && back->tracks[2].level == kDefaultLevel);
    CHECK(back->tracks[0].params[kCutoff] == DefaultParam(EngineId::DaisyVa, 0, kCutoff));
    CHECK(read(head2 + "meta title=\"A \\\"b\\\" \\\\ c=d\"\nend\r\n") == LoadError::None && std::string(back->title) == "A \"b\" \\ c=d");
    CHECK(read(head2 + "step 1 1 4 note=40 gate=1 cond=2:3 lock.pan=0\nend\n") == LoadError::None && !back->fromNewer);
    const SeqStep& step = back->tracks[0].patterns[0].steps[3];
    CHECK(step.active && step.note == 40 && step.gate == 16 && step.condA == 2 && step.condB == 3 && FindLock(step, kLockPan));

    CHECK(read(head2 + "file 1 path=\"breaks/../amen.wav\"\nend\n") == LoadError::BadProject);
    CHECK(read(head2 + "file 1 path=\"breaks/a..b/amen.wav\" bytes=5000000000 crc32=0000000a\nend\n") == LoadError::None &&
          !back->fromNewer);
    CHECK(std::string(back->tracks[0].file) == "breaks/a..b/amen.wav" && back->tracks[0].check == (FileCheck{5000000000u, 10, true}));
    CHECK(read(head2 + "file 1 path=\"a.wav\" crc32=8c1f02aa\nend\n") == LoadError::None && !back->tracks[0].check.known,
          "half a check is none");

    // What a later version may write is left out, and reported.
    const std::string tooLong = "file 1 path=\"" + std::string(100, 'a') + "/" + std::string(100, 'b') + "\"";
    for (const char* newer : {"colour 1 2 3", "colour a=\"", "tempo groove=3", "track 9 engine=dx7", "track 1 engine=organ",
                              "param 1 warmth=0.5", "track 1 engine=plaits\nparam 1 model=vowel", "step 1 1 65 note=48",
                              "step 1 5 1 note=48", "step 1 1 1 note=48,51,55,58,60", "step 1 1 1 gate=65", "step 1 1 1 nudge=-0.08",
                              "step 1 1 1 time=0.9", "pattern 1 1 overlap=some",
                              "step 1 1 1 ratchet=8", "step 1 1 1 cond=first", "step 1 1 1 lock.warmth=1", "pattern 1 1 length=65",
                              "step 1 1 1 lock.pan=0 lock.level=0 lock.sendb=0 lock.reso=0 lock.cutoff=0", "scene 9 bars=1",
                              "scene 1 patterns=1,1,1,1,1,1,1,1,1", "scene 1 patterns=5", "song muted=1,9", "fx clouds.mode=spectral",
                              "fx pump.source=9", "file 1 path=\"a.wav\" sha256=00", tooLong.c_str(),
                              "key scale=phrygian", "patch 1 dx9=00", "macro 5 value=1", "macro 1 curve=2",
                              "macro 1 cutoff=9:0.5", "macro 1 cutoff=1", "macro 1 cutoff=1:0.5:0.2:log", "macro 1 timbre=1:0.5",
                              "macro 1 cutoff=1:0.5 reso=1:0.5 decay=1:0.5 level=1:0.5 pan=1:0.5"})
        CHECK(read(head2 + newer + "\nend\n") == LoadError::None && back->fromNewer, "%s", newer);
    CHECK(read(head2 + "step 1 1 1 note=50,53 gate=65\nend\n") == LoadError::None &&
          back->tracks[0].patterns[0].steps[0].note == 50 && back->tracks[0].patterns[0].steps[0].gate == kMaxGate);
    // Several notes in a step. What a list does not say of a note is as in a new step.
    CHECK(read(head2 + "step 1 1 5 note=48,51,55 vel=108,90 gate=2,1.5,1.5 time=0,-0.125,0.6875\nend\n") == LoadError::None &&
          !back->fromNewer);
    const SeqStep& chord = back->tracks[0].patterns[0].steps[4];
    CHECK(NoteCount(chord) == 3 && chord.note == 48 && NoteAt(chord, 1).note == 51 && NoteAt(chord, 2).note == 55);
    CHECK(NoteAt(chord, 1).velocity == 90 && NoteAt(chord, 2).velocity == StepNote{}.velocity && NoteAt(chord, 2).gate == 24);
    CHECK(chord.offset == 0 && NoteAt(chord, 1).offset == -32 && NoteAt(chord, 2).offset == kMaxOffset);
    // Patterns from before OVERLAP have it off, or they would sound different. Empty ones have it.
    CHECK(!back->tracks[0].patterns[0].overlap && back->tracks[0].patterns[1].overlap && back->tracks[1].patterns[0].overlap);
    CHECK(WriteProject(*back).find("overlap") == std::string::npos, "older programs can read a file that does not use it");
    CHECK(read(head2 + "pattern 1 1 length=16 euclid=0 rotate=0 overlap=on\nstep 1 1 5 note=48\npattern 2 1 overlap=off\nend\n") ==
              LoadError::None && !back->fromNewer);
    CHECK(back->tracks[0].patterns[0].overlap && !back->tracks[1].patterns[0].overlap);
    CHECK(read(head + "step 1 1 1 1 48 100 100 8 1 1 1 4 99\nend\n") == LoadError::None &&
          !back->tracks[0].patterns[0].overlap && back->tracks[0].patterns[1].overlap, "version 1");
    CHECK(read(head2 + "pattern 1 1 length=64 euclid=64 rotate=63\nstep 1 1 64 note=50\nend\n") == LoadError::None &&
          !back->fromNewer && back->tracks[0].patterns[0].length == 64 && back->tracks[0].patterns[0].steps[63].active);
    CHECK(read(head + "pattern 1 1 17 0 0\nend\n") == LoadError::BadProject, "version 1 had 16 steps");
    // The largest project must stay below what SampleLoader reads.
    auto full = std::make_unique<ProjectData>();
    for (ProjectTrack& t : full->tracks)
        for (SeqTrackPattern& pattern : t.patterns) {
            pattern.length = kSeqSteps;
            for (SeqStep& s : pattern.steps) {
                s = {};
                for (int n = 0; n < kStepNotes; ++n)
                    NoteAt(s, n) = {uint8_t(100 + n), uint8_t(100 + n), uint16_t(kMaxGate - 1 - n), int16_t(n - kMaxOffset)};
                s.extra = kStepNotes - 1;
                s.prob = 77, s.condA = 3, s.condB = 4, s.ratchet = 3, s.active = true;
                for (int l = 0; l < kStepLocks; ++l) SetLock(s, kNumLockSlots - 1 - l, 0.123f);
            }
        }
    const std::string largest = WriteProject(*full);
    CHECK(read(largest) == LoadError::None && WriteProject(*back) == largest && largest.size() < (1u << 20), "%d bytes",
          int(largest.size()));
    for (int gate : {1, 15, 16, 17, 56, 1000, kMaxGate}) {
        const std::string length = std::to_string(float(gate) / 16.0f);
        CHECK(read(head2 + "step 1 1 1 note=50 gate=" + length + "\nend\n") == LoadError::None && !back->fromNewer &&
              back->tracks[0].patterns[0].steps[0].gate == gate, "gate %s", length.c_str());
    }
    for (const char* bad : {"tempo bpm=nan", "tempo bpm=1e9", "tempo bpm=", "tempo bpm", "tempo bpm=90x", "tempo =90", "tempo 1 bpm=90",
                            "track engine=dx7", "track 0 engine=dx7", "track 1 2 engine=dx7", "track 1 level=2", "track -1 level=1",
                            "param 1 cutoff=-0.1", "step 1 1 note=48", "step 1 1 1 note=128", "step 1 1 1 note=",
                            "step 1 1 1 vel=-1", "step 1 1 1 gate=nan", "step 1 1 1 note=48,,50", "step 1 1 1 note=48,128", "step 1 1 1 time=x", "step 1 1 1 cond=0:2", "step 1 1 1 lock.pan=2",
                            "pattern 1 1 length=0", "pattern 1 1 tight=101", "scene 1 patterns=1,,1", "scene 1 bars=0", "song muted=0", "meta title=\"open",
                            "meta title=\"a\"b", "meta title=\"a\\", "file 1 path=\"../secret.wav\"", "file 1 path=\"/etc/passwd\"",
                            "file 1 path=\"a/../../b.wav\"", "file 1 path=\"C:x.wav\"", "file 1 path=\"a\\\\b.wav\"", "file 1 path=\"\"",
                            "file 1 path=\"a//b.wav\"", "file 1 path=\"a/\"", "file 1 path=\"./a.wav\"", "file 1 path=\"..\"",
                            "file 1 bytes=-1", "file 1 bytes=1e9", "file 1 bytes=9999999999999999999", "file 1 crc32=8C1F02AA",
                            "file 1 crc32=1", "file 1 crc32=0x1f02aa", "track 1 trim=12.5", "track 1 trim=x",
                            "patch 1 dx7=00ff", "macro value=1", "macro 0 value=1", "macro 1 value=2", "macro 1 cutoff=0:0.5",
                            "macro 1 cutoff=1:1.5", "macro 1 cutoff=1:", "macro 1 cutoff=1:0.5:", "macro 1 cutoff=1:0.5:9",
                            "macro 1 cutoff=1:nan"})
        CHECK(read(head2 + bad + "\nend\n") == LoadError::BadProject, "%s", bad);

    // Names of targets depend on the engine of their track, wherever that line is. Without a rest position it
    // follows from where the knob is.
    CHECK(read(head2 + "macro 1 value=0.5 timbre=2:-0.4 level=3:1:0.2\nmacro 2 value=1 timbre=2:0.1\n"
                       "track 2 engine=plaits\nparam 2 timbre=0.5\nend\n") == LoadError::None && !back->fromNewer);
    CHECK(back->macros[0].count == 2 && back->macros[0].targets[0].track == 1 && back->macros[0].targets[0].slot == 2);
    CHECK(std::fabs(back->macros[0].targets[0].rest - 0.6f) < 1e-6f && std::fabs(back->macros[1].targets[0].rest - 0.6f) < 1e-6f);
    CHECK(back->macros[0].targets[1].slot == kLockLevel && back->macros[0].targets[1].rest == 0.2f);
    CHECK(WriteProject(ProjectData()).find("macro") == std::string::npos, "older programs can save a project without macros");

    // The second knobs of DAISY VA are left out while off, and locks on them come back.
    auto second = std::make_unique<ProjectData>();
    CHECK(WriteProject(*second).find("envamt") == std::string::npos);
    second->tracks[0].params[kEnvAmt] = 0.5f;
    second->tracks[0].params[kGlide] = 0.25f;
    SetLock(second->tracks[0].patterns[0].steps[0], kVel, 0.2f);
    auto again = std::make_unique<ProjectData>();
    CHECK(ReadProject(WriteProject(*second), *again) == LoadError::None && !again->fromNewer);
    CHECK(again->tracks[0].params[kEnvAmt] == 0.5f && again->tracks[0].params[kGlide] == 0.25f);
    CHECK(FindLock(again->tracks[0].patterns[0].steps[0], kVel));

    // Every step of every knob that has steps comes back as the same one.
    for (int engine = 0; engine < kNumEngines; ++engine)
        for (int i = 0; i <= 250; ++i) {  // finer than any knob has steps
            *p = {};
            p->tracks[0].engine = EngineId(engine);
            for (float& v : p->tracks[0].params) v = float(i) / 250.0f;
            for (float& v : p->fx) v = float(i) / 250.0f;
            SeqStep& s = p->tracks[0].patterns[0].steps[0];
            for (int slot = 0; slot < kStepLocks; ++slot) SetLock(s, slot, float(i) / 250.0f);
            CHECK(ReadProject(WriteProject(*p), *back) == LoadError::None && DescribeProject(*back) == DescribeProject(*p),
                  "engine %d, %d", engine, i);
        }
}

static void TestStartPatterns() {
    const std::string head = "monad-project 2\nsong scene=2\nscene 2 patterns=3,4,1,1,1,1,1,1\n";
    auto project = std::make_unique<ProjectData>();  // too large for the stack on Windows
    CHECK(ReadProject(head + "track 2 pattern=2\nend\n", *project) == LoadError::None);
    CHECK(project->tracks[0].activePattern == 2, "a track without a record takes the pattern of the scene");
    CHECK(project->tracks[1].activePattern == 1, "pattern= counts, whatever the scene has");
    CHECK(ReadProject(head + "track 1 level=0.5\nend\n", *project) == LoadError::None);
    CHECK(project->tracks[0].activePattern == 2 && project->tracks[1].activePattern == 3);
}

static void TestSounds() {
    SoundList list;
    const auto read = [&](const std::string& lines) { return ReadSounds("monad-sounds 1\n" + lines + "end\n", list); };
    CHECK(read("sound engine=plaits category=bass name=\"Rubber\" model=modal timbre=0.25 trim=-3 about=\"A \\\"b\\\"\"\n") ==
          LoadError::None && !list.fromNewer && list.sounds.size() == 1);
    const Sound& s = list.sounds[0];
    CHECK(s.engine == EngineId::Plaits && s.name == "Rubber" && s.category == "bass" && s.about == "A \"b\"");
    CHECK(PlaitsModelIndex(s.params[0]) == 20 && s.params[2] == 0.25f && s.trim == -3.0f && !s.hasPatch);
    CHECK(s.params[1] == DefaultParam(EngineId::Plaits, 0, 1) && s.params[kFxSend] == 0.0f, "absent knobs");

    // A DX7 voice decides its own ALGO and FEEDBACK. The order of the fields does not matter.
    std::string hex(size_t(kDx7PatchBytes) * 2, '0');
    hex[220] = '0', hex[221] = '7';  // byte 110: algorithm 8
    CHECK(read("sound name=Voice dx7=" + hex + " engine=dx7\n") == LoadError::None && list.sounds[0].hasPatch &&
          Dx7AlgoIndex(list.sounds[0].params[0]) == 7 && list.sounds[0].trim == 0.0f);

    // What a later version may write is left out, and reported.
    CHECK(read("sound engine=organ name=A\nsound engine=drum name=B colour=red\n") == LoadError::None && list.fromNewer &&
          list.sounds.size() == 1 && list.sounds[0].name == "B");
    CHECK(read("sound engine=plaits name=A model=vowel\n") == LoadError::None && list.fromNewer);
    CHECK(read("sound engine=daisy name=A fxsend=1\n") == LoadError::None && list.fromNewer, "not part of a sound");
    CHECK(read("kit name=A\n") == LoadError::None && list.fromNewer);
    for (const char* bad : {"sound name=A", "sound engine=daisy", "sound engine=daisy name=\"\"", "sound 1 engine=daisy name=A",
                            "sound engine=daisy name=A trim=13", "sound engine=daisy name=A cutoff=2",
                            "sound engine=dx7 name=A dx7=00ff", "sound engine=daisy name=AAAAAAAAAAAAAAAAAAAAAAAA"})
        CHECK(read(std::string(bad) + "\n") == LoadError::BadProject, "%s", bad);
    CHECK(ReadSounds("monad-sounds 2\nend\n", list) == LoadError::Unsupported);
    CHECK(ReadSounds("monad-sounds 1\n", list) == LoadError::BadProject, "cut off");
    CHECK(ReadSounds("monad-sounds 1\r\nsound engine=daisy name=A\r\nend\r\n", list) == LoadError::None, "Windows");
}

static std::string FileText(const std::filesystem::path& path);

// Projects that were saved once must always load the same. If one of these fails after a change to a range, a
// default or a name, old songs would sound different too: read the old files so that they do not.
// "sample_test describe FILE" and "sample_test convert FILE" print what is in a project.
static void TestSavedProjects() {
    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(MONAD_TEST_PROJECTS)) {
        if (entry.path().extension() != ".monad") continue;
        ++count;
        const std::string name = entry.path().filename().u8string();
        const std::string expected = FileText(std::filesystem::path(entry.path()).replace_extension(".txt"));
        auto p = std::make_unique<ProjectData>(), again = std::make_unique<ProjectData>();
        CHECK(ReadProject(FileText(entry.path()), *p) == LoadError::None, "%s", name.c_str());
        const std::string text = DescribeProject(*p);
        size_t at = 0;
        while (at < text.size() && at < expected.size() && text[at] == expected[at]) ++at;
        const size_t line = text.rfind('\n', at ? at - 1 : 0) + 1;
        CHECK(text == expected, "%s changed: '%s'", name.c_str(), text.substr(line, text.find('\n', at) - line).c_str());
        CHECK(p->fromNewer == (name.find("newer") != std::string::npos), "%s", name.c_str());
        CHECK(ReadProject(WriteProject(*p), *again) == LoadError::None && DescribeProject(*again) == expected, "%s", name.c_str());
    }
    CHECK(count >= 12);
}

static ProjectResult NextProject(SampleLoader& loader) {
    ProjectResult result{};
    WaitFor([&] { return loader.PopProject(result); }, "project");
    return result;
}

static std::string FileText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

static void TestProjectFiles() {
    const fs::path folder =
        fs::temp_directory_path() / ("monad_project_test_" + std::to_string(std::random_device()()));
    const fs::path projects = folder / "sub" / "projects";
    std::minstd_rand random(3);
    const std::string one = WriteProject(RandomProject(random)), two = WriteProject(RandomProject(random));
    SamplePool pool;
    {
        const auto loaderMemory = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
        SampleLoader& loader = *loaderMemory;
        loader.SetFolder(folder.u8string());
        loader.SetProjectFolder(projects.u8string());
        loader.Start();
        loader.RequestProjectList();
        WaitFor([&] { return loader.Projects().revision == 1; }, "project list");
        CHECK(!loader.Projects().folderFound && loader.Projects().count == 0);

        CHECK(loader.RequestSaveProject("", one));  // also makes the folder
        ProjectResult saved = NextProject(loader);
        CHECK(saved.saved && saved.error == LoadError::None && std::string(saved.name) == "PROJECT_001.monad");
        CHECK(loader.Projects().count == 1 && FileText(projects / saved.name) == one);
        WriteFile(projects / "project_041.MONAD", two);
        loader.RequestSaveProject("", two);
        CHECK(std::string(NextProject(loader).name) == "PROJECT_042.monad", "never the name of an old one");
        loader.RequestSaveProject("PROJECT_001.monad", two);
        CHECK(NextProject(loader).error == LoadError::None && FileText(projects / "PROJECT_001.monad") == two);

        loader.RequestLoadProject("PROJECT_001.monad");
        const ProjectResult loaded = NextProject(loader);
        CHECK(!loaded.saved && loaded.project && WriteProject(*loaded.project) == two);
        delete loaded.project;
        WriteFile(projects / "bad.monad", two.substr(0, 500));
        loader.RequestLoadProject("bad.monad");
        const ProjectResult bad = NextProject(loader);
        CHECK(!bad.project && bad.error == LoadError::BadProject);
        loader.RequestLoadProject("gone.monad");
        CHECK(NextProject(loader).error == LoadError::CannotOpen);
        for (const auto& entry : fs::directory_iterator(projects)) CHECK(entry.path().extension() != ".tmp");

        // Saving over a project keeps the five before it. Saving the same again keeps the old ones too.
        const fs::path history = projects / ".history";
        CHECK(FileText(history / "PROJECT_001.1.monad") == one && !fs::exists(history / "PROJECT_001.2.monad"));
        std::vector<std::string> texts;
        for (int i = 0; i < 7; ++i) {
            texts.push_back(WriteProject(RandomProject(random)));
            for (int twice = 0; twice < 2; ++twice) {
                loader.RequestSaveProject("PROJECT_001.monad", texts.back());
                CHECK(NextProject(loader).error == LoadError::None);
            }
        }
        CHECK(FileText(projects / "PROJECT_001.monad") == texts[6]);
        for (int n = 1; n <= kProjectVersions; ++n)
            CHECK(FileText(history / ("PROJECT_001." + std::to_string(n) + ".monad")) == texts[size_t(6 - n)], "version %d", n);
        CHECK(std::distance(fs::directory_iterator(history), fs::directory_iterator()) == kProjectVersions);
        const FileList& list = loader.Projects();
        for (int i = 0; i < list.count; ++i) CHECK(std::strchr(list.files[i].name, '/') == nullptr);
        // The power failed while they were moved up: only the ones before the gap move.
        fs::remove(history / "PROJECT_001.2.monad");
        loader.RequestSaveProject("PROJECT_001.monad", two);
        CHECK(NextProject(loader).error == LoadError::None);
        CHECK(FileText(history / "PROJECT_001.1.monad") == texts[6] && FileText(history / "PROJECT_001.2.monad") == texts[5] &&
              FileText(history / "PROJECT_001.3.monad") == texts[3]);
        // All of them for the VERSIONS page. A damaged one does not hide the others, and a missing one is told apart.
        const auto versionsOf = [&](const char* name) {
            loader.RequestVersions(name);
            std::unique_ptr<ProjectVersions> read;
            for (int i = 0; i < 5000 && !(read = loader.PopVersions()); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            CHECK(read && std::string(read->name) == name);
            return read;
        };
        WriteFile(history / "PROJECT_001.2.monad", texts[5].substr(0, 500));
        fs::remove(history / "PROJECT_001.4.monad");
        const auto versions = versionsOf("PROJECT_001.monad");
        const std::string* const expected[] = {&two, &texts[6], nullptr, &texts[3], nullptr, &texts[1]};
        for (int n = 0; n <= kProjectVersions; ++n) {
            const ProjectVersions::Save& save = versions->saves[n];
            CHECK((save.project != nullptr) == (expected[n] != nullptr), "version %d", n);
            if (expected[n]) CHECK(save.error == LoadError::None && WriteProject(*save.project) == *expected[n], "version %d", n);
        }
        CHECK(versions->saves[2].error == LoadError::BadProject && versions->saves[4].error == LoadError::CannotOpen);
        const auto gone = versionsOf("gone.monad");
        for (const ProjectVersions::Save& save : gone->saves) CHECK(save.error == LoadError::CannotOpen);

        // The last one is remembered after loading and saving, but not if that failed.
        const auto last = [&] {
            loader.RequestLastProject();
            const ProjectResult result = NextProject(loader);
            CHECK(result.atStart);
            delete result.project;
            return std::string(result.name) + (result.project ? "" : " failed");
        };
        CHECK(last() == "PROJECT_001.monad");
        loader.RequestLoadProject("PROJECT_042.monad");
        delete NextProject(loader).project;
        CHECK(last() == "PROJECT_042.monad");
        loader.RequestLoadProject("bad.monad");
        CHECK(NextProject(loader).error == LoadError::BadProject && last() == "PROJECT_042.monad");
        WriteFile(projects / ".last", "bad.monad\r\n");
        CHECK(last() == "bad.monad failed");
        for (const char* wrong : {"../PROJECT_042.monad", "", "/", "../", "notes.txt"}) {
            WriteFile(projects / ".last", wrong);
            CHECK(last() == " failed", "%s", wrong);
        }
        // Without room for the old version, the new one is still saved.
        fs::remove_all(history);
        WriteFile(history, "in the way");
        loader.RequestSaveProject("PROJECT_001.monad", one);
        CHECK(NextProject(loader).error == LoadError::None && FileText(projects / "PROJECT_001.monad") == one);
        loader.RequestSaveProject("PROJECT_001.monad", two);
        CHECK(NextProject(loader).error == LoadError::None);

        // A save that still waits when the program ends is done, and does not take an old name.
        for (int i = 0; i < 3; ++i) loader.RequestSaveProject("", one);
        loader.Stop();
        CHECK(FileText(projects / "PROJECT_001.monad") == two && FileText(projects / "PROJECT_045.monad") == one);
    }
    WriteFile(folder / "in the way", "x");
    const auto blockedMemory = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
    SampleLoader& blocked = *blockedMemory;
    blocked.SetProjectFolder((folder / "in the way").u8string());
    blocked.Start();
    blocked.RequestSaveProject("", one);
    CHECK(NextProject(blocked).error == LoadError::WriteFailed);
    blocked.Stop();
    fs::remove_all(folder);
}

// RENAME and DELETE: the project with its older saves, or the folder of a bundle, and nothing else.
static void TestRenameDelete() {
    const fs::path folder =
        fs::temp_directory_path() / ("monad_rename_test_" + std::to_string(std::random_device()()));
    const fs::path projects = folder / "projects", history = projects / ".history", bundles = folder / "bundles",
                   samples = folder / "samples";
    std::minstd_rand random(5);
    const std::string one = WriteProject(RandomProject(random)), two = WriteProject(RandomProject(random));
    const auto write = [](const fs::path& path, const std::string& bytes) {
        fs::create_directories(path.parent_path());
        WriteFile(path, bytes);
    };
    write(projects / "Night Bus.monad", two);
    write(history / "Night Bus.1.monad", one);
    write(history / "Night Bus.3.monad", "older");  // with a gap
    write(projects / "Other.monad", one);
    write(bundles / "Night Bus" / "Night Bus.monad", one);
    write(bundles / "Night Bus" / "samples" / "amen.wav", "not really");
    write(bundles / "Tape" / "Tape.monad", two);
    write(samples / "amen.wav", "stays");
    write(projects / ".last", "Night Bus.monad");

    for (const char* good : {"a", "Night Bus 2", "(x) & y_-", "Console", "COM10", "com0", "nul1"})
        CHECK(NameProblem(good) == nullptr, "%s", good);
    CHECK(NameProblem(std::string(kNameChars, 'w')) == nullptr);

    SamplePool pool;
    const auto loaderMemory = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
    SampleLoader& loader = *loaderMemory;
    loader.SetFolder(samples.u8string());
    loader.SetProjectFolder(projects.u8string());
    loader.SetBundleFolder(bundles.u8string());
    loader.Start();
    const auto rename = [&](const char* from, const std::string& to) {
        CHECK(loader.RequestRename(from, to));
        const ProjectResult r = NextProject(loader);
        CHECK(r.change == ProjectResult::Change::Renamed && std::string(r.from) == from && r.done == !r.why);
        return std::string(r.why ? r.why : "");
    };
    const auto remove = [&](const char* name) {
        CHECK(loader.RequestDelete(name));
        const ProjectResult r = NextProject(loader);
        CHECK(r.change == ProjectResult::Change::Deleted && r.done == !r.why);
        return std::string(r.why ? r.why : "");
    };
    const auto everything = [&] {
        std::vector<std::string> all;
        for (const auto& entry : fs::recursive_directory_iterator(folder))
            all.push_back(entry.path().generic_u8string() +
                          (entry.is_regular_file() ? "=" + FileText(entry.path()) : std::string()));
        std::sort(all.begin(), all.end());
        return all;
    };
    const auto before = everything();

    // Names that exist, also in another case, and names that Windows does not allow. Nothing changes.
    for (const char* taken : {"Other", "other", "OTHER", "Tape", "tape"})
        CHECK(rename("Night Bus.monad", taken) == "THAT NAME IS TAKEN", "%s", taken);
    CHECK(rename("Tape/", "other") == "THAT NAME IS TAKEN" && rename("Tape/", "night bus") == "THAT NAME IS TAKEN");
    for (const std::string& bad :
         {std::string(), std::string("."), std::string(".."), std::string(".hidden"), std::string("a."), std::string("a "),
          std::string("a/b"), std::string("..\\b"), std::string("a:b"), std::string("a*"), std::string("a?"),
          std::string("a\"b"), std::string("<a>"), std::string("a|b"), std::string("a\tb"), std::string("CON"),
          std::string("nul"), std::string("Com1"), std::string("LPT9"), std::string("aux.backup"), std::string("con .x"),
          std::string(kNameChars + 1, 'w')}) {
        CHECK(NameProblem(bad) != nullptr, "%s", bad.c_str());
        CHECK(!rename("Night Bus.monad", bad).empty(), "%s", bad.c_str());
    }
    // Nothing outside of the two folders.
    for (const char* outside : {"../samples/amen.wav", "../projects/Other.monad", "./", "../", "/", ".history/x.monad",
                                "gone.monad", "gone/"}) {
        CHECK(remove(outside) == "IT IS NOT THERE ANY MORE", "%s", outside);
        CHECK(rename(outside, "new") == "IT IS NOT THERE ANY MORE", "%s", outside);
    }
    // Saves that another project left behind are not written over.
    write(history / "Left.2.monad", "of another");
    CHECK(rename("Night Bus.monad", "Left") == "THAT NAME HAS OLDER SAVES");
    fs::remove(history / "Left.2.monad");
    CHECK(everything() == before);

    // The older saves and .last move with the name. The bundle of the same name is another entry and stays.
    CHECK(rename("Night Bus.monad", "Day Bus").empty());
    CHECK(FileText(projects / "Day Bus.monad") == two && !fs::exists(projects / "Night Bus.monad"));
    CHECK(FileText(history / "Day Bus.1.monad") == one && FileText(history / "Day Bus.3.monad") == "older");
    CHECK(!fs::exists(history / "Night Bus.1.monad") && !fs::exists(history / "Night Bus.3.monad"));
    CHECK(FileText(projects / ".last") == "Day Bus.monad" && fs::exists(bundles / "Night Bus" / "Night Bus.monad"));
    // Only the case of the letters.
    CHECK(rename("Day Bus.monad", "DAY BUS").empty());
    bool found = false;
    for (const auto& entry : fs::directory_iterator(projects)) found |= entry.path().filename() == "DAY BUS.monad";
    CHECK(found && FileText(history / "DAY BUS.1.monad") == one && FileText(projects / ".last") == "DAY BUS.monad");

    // A bundle: the folder and the project in it. Its samples go along.
    CHECK(rename("Night Bus/", "Last Bus").empty());
    CHECK(!fs::exists(bundles / "Night Bus") && FileText(bundles / "Last Bus" / "Last Bus.monad") == one);
    CHECK(FileText(bundles / "Last Bus" / "samples" / "amen.wav") == "not really");
    CHECK(!fs::exists(bundles / "Last Bus" / "Night Bus.monad") && FileText(projects / ".last") == "DAY BUS.monad");
    CHECK(rename("Last Bus/", "last bus").empty() && FileText(bundles / "last bus" / "last bus.monad") == one);
    loader.RequestLoadProject("last bus/");
    const ProjectResult loaded = NextProject(loader);
    CHECK(loaded.project && loaded.error == LoadError::None);
    delete loaded.project;

    // DELETE takes the chosen one and nothing else. .last only goes if it named that one.
    CHECK(remove("Other.monad").empty() && !fs::exists(projects / "Other.monad"));
    CHECK(FileText(projects / ".last") == "last bus/" && fs::exists(projects / "DAY BUS.monad"));
    CHECK(remove("DAY BUS.monad").empty() && !fs::exists(projects / "DAY BUS.monad") && fs::is_empty(history));
    CHECK(fs::exists(bundles / "last bus") && fs::exists(projects / ".last"));
    write(bundles / ".last bus.old" / "last bus.monad", "from a power cut");
    std::error_code error;
    fs::create_directory_symlink(samples, bundles / "last bus" / "out", error);  // Windows may not allow it
    CHECK(remove("last bus/").empty() && !fs::exists(projects / ".last"));
    CHECK(FileText(samples / "amen.wav") == "stays" && fs::exists(bundles / "Tape" / "Tape.monad"));
    CHECK(std::distance(fs::directory_iterator(bundles), fs::directory_iterator()) == 1, "nothing is left over");
    CHECK(loader.Projects().count == 1 && std::string(loader.Projects().files[0].name) == "Tape/");
    loader.Stop();
    fs::remove_all(folder);
}

static void TestPreviewLoading() {
    const fs::path folder =
        fs::temp_directory_path() / ("monad_preview_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder);
    WavSpec spec;
    WriteFile(folder / "long.wav", MakeWav(spec, std::vector<float>(size_t(spec.rate) * 6, 0.25f)));
    WriteFile(folder / "font.sf2", SoundFontMaker::Make());
    SamplePool pool;
    const auto loaderMemory = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
    SampleLoader& loader = *loaderMemory;
    loader.SetFolder(folder.u8string());
    loader.Start();

    loader.RequestPreview("long.wav", false);
    const LoadResult start = NextResult(loader);
    CHECK(start.track == kPreviewTrack && start.file && start.file->sample->frames == uint32_t(spec.rate) * 4);
    loader.RequestLoad(0, 1, "long.wav", false);
    const LoadResult whole = NextResult(loader);
    CHECK(whole.file && whole.file->sample->frames == uint32_t(spec.rate) * 6, "a preview is no substitute for the file");
    loader.RequestPreview("long.wav", false);
    const LoadResult known = NextResult(loader);
    CHECK(known.file && *known.file == *whole.file, "but the file is one for a preview");

    loader.RequestPreview("font.sf2", false);
    const LoadResult font = NextResult(loader);
    loader.RequestLoad(1, 1, "font.sf2", false);
    const LoadResult loaded = NextResult(loader);
    CHECK(font.file && loaded.file && *font.file == *loaded.file);
    delete start.file;
    delete known.file;
    delete font.file;
    delete loaded.file;
    delete whole.file;

    for (int i = 0; i < 50; ++i) {  // wherever the loader is, a result comes and nothing stays behind
        loader.RequestPreview("long.wav", false);
        std::this_thread::sleep_for(std::chrono::microseconds(i * 100));
        loader.CancelPreview();
        const LoadResult result = NextResult(loader);
        CHECK((result.file != nullptr) != (result.error == LoadError::Cancelled));
        delete result.file;
    }
    CHECK(pool.Used() == 0);
    loader.Stop();
    fs::remove_all(folder);
}

static FileCheck CheckOf(const std::string& bytes) { return {bytes.size(), Crc32(0, bytes.data(), bytes.size()), true}; }

// The checksum of a file that is read once, in the order its reader likes, is that of the whole file.
static void TestChecksum() {
    CHECK(Crc32(0, "123456789", 9) == 0xCBF43926u && Crc32(Crc32(0, "1234", 4), "56789", 5) == 0xCBF43926u);
    WavSpec spec;
    const std::string wav = MakeWav(spec, std::vector<float>(30000, 0.1f)), font = SoundFontMaker::Make();
    const auto insert = [&](size_t size) {  // a chunk before the first one, and something after the last
        std::string chunk = "junk";
        for (int i = 0; i < 4; ++i) chunk += char(uint8_t(size >> (8 * i)));
        for (size_t i = 0; i < size; ++i) chunk += char(uint8_t(i * 7));
        return wav.substr(0, 12) + chunk + wav.substr(12) + "tail";
    };
    for (const auto& file : {wav, insert(100), insert(65536), insert(300000), font}) {
        std::istringstream in(file);
        SamplePool pool;
        LoadOptions options;
        options.name = file == font ? "a.sf2" : "a.wav";
        LoadError error = LoadError::None;
        FileCheck check;
        const LoadedFile loaded = ReadSampleFile(in, pool, options, error, check);
        CHECK(loaded && check == CheckOf(file), "%d bytes, %d checked", int(file.size()), int(check.bytes));
        std::istringstream plain(file);
        const LoadedFile same = ReadSampleFile(plain, pool, options, error);
        CHECK(same.Bytes() == loaded.Bytes());
        if (same.sample) CHECK(std::memcmp(same.sample->Data(), loaded.sample->Data(), same.sample->frames * 2) == 0);
    }
}

// Files in subfolders, and what happens to those of a project that were moved or replaced.
static void TestMovedFiles() {
    const fs::path folder =
        fs::temp_directory_path() / ("monad_moved_test_" + std::to_string(std::random_device()()));
    fs::create_directories(folder / "breaks" / "old");
    fs::create_directories(folder / ".hidden");
    WavSpec spec;
    const std::string a = MakeWav(spec, std::vector<float>(1000, 0.1f)), b = MakeWav(spec, std::vector<float>(1000, 0.2f)),
                      longer = MakeWav(spec, std::vector<float>(1500, 0.1f));
    WriteFile(folder / "breaks" / "amen.wav", a);
    WriteFile(folder / ".hidden" / "no.wav", a);
    SamplePool pool;
    const auto loaderMemory = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
    SampleLoader& loader = *loaderMemory;
    loader.SetFolder(folder.u8string() + "/");
    loader.Start();
    loader.RequestList();
    WaitFor([&] { return loader.Files().revision == 1; }, "file list");
    CHECK(loader.Files().count == 1 && std::string(loader.Files().files[0].name) == "breaks/amen.wav");

    // Says which file came, and whether it is the right one.
    const auto load = [&](const char* name, const FileCheck& check, const char* found, bool changed) {
        loader.RequestLoad(0, 1, name, false, check);
        const LoadResult result = NextResult(loader);
        const std::unique_ptr<LoadedFile> file(result.file);
        CHECK(file && result.error == LoadError::None && std::string(result.name) == found, "%s", result.name);
        CHECK(result.changed == changed && file->sample->name == FileNameOf(found));
        CHECK(result.check == CheckOf(FileText(folder / fs::u8path(found))));
    };
    load("breaks/amen.wav", {}, "breaks/amen.wav", false);
    load("breaks/amen.wav", CheckOf(a), "breaks/amen.wav", false);
    load("breaks/amen.wav", CheckOf(b), "breaks/amen.wav", true);
    load("breaks/amen.wav", CheckOf(longer), "breaks/amen.wav", true);
    // Moved, with other files of its name around.
    fs::rename(folder / "breaks" / "amen.wav", folder / "breaks" / "old" / "Amen.WAV");
    fs::create_directories(folder / "a");
    WriteFile(folder / "a" / "amen.wav", b);
    load("breaks/amen.wav", CheckOf(a), "breaks/old/Amen.WAV", false);
    // Another one of the same size, a larger one, or a broken one in its old place.
    WriteFile(folder / "breaks" / "amen.wav", b);
    load("breaks/amen.wav", CheckOf(a), "breaks/old/Amen.WAV", false);
    WriteFile(folder / "breaks" / "amen.wav", longer);
    load("breaks/amen.wav", CheckOf(a), "breaks/old/Amen.WAV", false);
    WriteFile(folder / "breaks" / "amen.wav", std::string(a.size(), 'x'));
    load("breaks/amen.wav", CheckOf(a), "breaks/old/Amen.WAV", false);

    // Without a checksum, or with a wrong one, no other file is taken.
    fs::remove(folder / "breaks" / "amen.wav");
    for (const FileCheck& check : {FileCheck(), CheckOf(longer)}) {
        loader.RequestLoad(0, 1, "breaks/amen.wav", false, check);
        const LoadResult result = NextResult(loader);
        CHECK(!result.file && result.error == LoadError::CannotOpen && !result.changed);
    }
    CHECK(pool.Used() == 0);
    loader.Stop();
    fs::remove_all(folder);
}

// Makes bundles, and plays them on a card that has nothing else.
static void TestBundles() {
    const fs::path folder =
        fs::temp_directory_path() / ("monad_bundle_test_" + std::to_string(std::random_device()()));
    const fs::path samples = folder / "SAMPLES", bundles = folder / "BUNDLES", bundle = bundles / "Night Bus";
    fs::create_directories(samples / "breaks");
    WavSpec spec;
    const std::string a = MakeWav(spec, std::vector<float>(100000, 0.1f)), b = MakeWav(spec, std::vector<float>(100000, 0.2f)),
                      font = SoundFontMaker::Make();
    WriteFile(samples / "breaks" / "amen.wav", a);
    WriteFile(samples / "font.sf2", font);
    const auto project = std::make_unique<ProjectData>();
    const auto assign = [&](int track, const char* name, const FileCheck& check) {
        std::snprintf(project->tracks[track].file, sizeof project->tracks[track].file, "%s", name);
        project->tracks[track].check = check;
    };
    assign(0, "breaks/amen.wav", CheckOf(a));
    assign(3, "font.sf2", CheckOf(font));
    assign(5, "breaks/amen.wav", CheckOf(a));  // the same on two tracks

    SamplePool pool;
    const auto with = [&](const fs::path& sampleFolder, const fs::path& bundleFolder, auto use) {
        const auto loader = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
        loader->SetFolder(sampleFolder.u8string());
        loader->SetProjectFolder((folder / "PROJECTS").u8string());
        loader->SetBundleFolder(bundleFolder.u8string());
        loader->Start();
        use(*loader);
        loader->Stop();
    };
    const auto make = [&](SampleLoader& loader, LoadError expected) {
        CHECK(loader.RequestBundle("Night Bus.monad", WriteProject(*project)));
        const ProjectResult made = NextProject(loader);
        CHECK(made.bundled && !made.saved && !made.project && std::string(made.name) == "Night Bus/");
        CHECK(made.error == expected, "%s", LoadErrorText(made.error));
        int entries = 0;  // nothing unfinished stays
        if (fs::exists(bundles))
            for (const auto& entry : fs::directory_iterator(bundles)) entries += entry.path().filename() != "Night Bus" ? 100 : 1;
        CHECK(entries <= 1, "%d", entries);
    };
    const auto isWhole = [&](const std::string& text) {
        return FileText(bundle / "Night Bus.monad") == text && FileText(bundle / "samples" / "breaks" / "amen.wav") == a &&
               FileText(bundle / "samples" / "font.sf2") == font;
    };
    with(samples, bundles, [&](SampleLoader& loader) {
        make(loader, LoadError::None);
        const std::string first = WriteProject(*project);
        CHECK(isWhole(first));
        // Listed after the projects, with the size of everything in it. Unfinished ones and other folders are not.
        fs::create_directories(bundles / ".Half.new");
        WriteFile(bundles / ".Half.new" / ".Half.new.monad", first);
        fs::create_directories(bundles / "Other");
        loader.RequestSaveProject("Zebra.monad", first);
        CHECK(NextProject(loader).saved);
        const FileList& list = loader.Projects();
        CHECK(list.count == 2 && std::string(list.files[0].name) == "Zebra.monad" && std::string(list.files[1].name) == "Night Bus/");
        CHECK(list.files[1].bytes == first.size() + a.size() + font.size());
        fs::remove_all(bundles / ".Half.new");
        fs::remove_all(bundles / "Other");

        // If a file is missing, was replaced or was never read, the bundle from before stays.
        project->bpm = 99.0f;
        assign(6, "gone.wav", CheckOf(b));
        make(loader, LoadError::FileMissing);
        assign(6, "font.sf2", {});
        make(loader, LoadError::FileMissing);
        assign(6, "breaks/amen.wav", CheckOf(b));
        make(loader, LoadError::FileMissing);
        assign(6, "", {});
        CHECK(isWhole(first));
        // One that has moved is found, and goes where the project looks for it.
        fs::create_directories(samples / "new");
        fs::rename(samples / "breaks" / "amen.wav", samples / "new" / "amen.wav");
        WriteFile(samples / "breaks" / "amen.wav", b);
        make(loader, LoadError::None);
        CHECK(isWhole(WriteProject(*project)));
        // The power failed after the old one was put aside.
        fs::rename(bundle, bundles / ".Night Bus.old");
        fs::remove_all(samples / "new");
        make(loader, LoadError::None);
        CHECK(isWhole(WriteProject(*project)));
    });

    // On another card. Its own file of that name is not taken, and the project keeps its names.
    const fs::path other = folder / "other card";
    fs::create_directories(other / "SAMPLES" / "breaks");
    fs::create_directories(other / "BUNDLES");
    WriteFile(other / "SAMPLES" / "breaks" / "amen.wav", b);
    fs::rename(bundle, other / "BUNDLES" / "Night Bus");
    with(other / "SAMPLES", other / "BUNDLES", [&](SampleLoader& loader) {
        loader.RequestLoadProject("Night Bus/");
        const ProjectResult opened = NextProject(loader);
        const std::unique_ptr<ProjectData> loaded(opened.project);
        CHECK(loaded && !opened.bundled && WriteProject(*loaded) == WriteProject(*project));
        for (const int t : {0, 3}) {
            const ProjectTrack& track = project->tracks[t];
            loader.RequestLoad(t, 1, track.file, false, track.check);
            const LoadResult result = NextResult(loader);
            const std::unique_ptr<LoadedFile> file(result.file);
            CHECK(file && !result.changed && result.check == track.check && std::string(result.name) == track.file);
        }
        loader.RequestLoad(0, 1, "breaks/amen.wav", false);
        const LoadResult own = NextResult(loader);
        const std::unique_ptr<LoadedFile> file(own.file);
        CHECK(file && own.check == CheckOf(b), "without a checksum it is the one in the sample folder");
        loader.RequestLoadProject("gone/");
        CHECK(NextProject(loader).error == LoadError::CannotOpen);
    });
    WriteFile(folder / "in the way", "x");
    WriteFile(samples / "breaks" / "amen.wav", a);
    with(samples, folder / "in the way", [&](SampleLoader& loader) {
        loader.RequestBundle("Night Bus.monad", WriteProject(*project));
        CHECK(NextProject(loader).error == LoadError::WriteFailed);
        // Still waiting, or being copied, when the program ends.
        for (int i = 0; i < 3; ++i) loader.RequestBundle("Night Bus.monad", WriteProject(*project));
    });
    CHECK(pool.Used() == 0);
    fs::remove_all(folder);
}

static void TestLoader() {
    // Several builds may run their tests at the same time, so each run needs its own folder.
    const std::string unique = std::to_string(std::random_device()());
    const fs::path folder = fs::temp_directory_path() / fs::u8path("monad_sample_test_\xC3\xBC" + unique);
    fs::remove_all(folder);
    fs::create_directories(folder / "sub.wav");  // a folder with a tempting name
    const std::vector<float> values(4000, 0.25f);
    WavSpec stereo;
    stereo.channels = 2;
    const std::string wav = MakeWav(stereo, values);
    WriteFile(folder / "b.WAV", wav);
    WriteFile(folder / "A.wav", wav);
    WriteFile(folder / fs::u8path("c\xC3\xBC.wav"), wav);
    WriteFile(folder / "._A.wav", "junk");
    WriteFile(folder / "notes.txt", "junk");
    WriteFile(folder / "broken.wav", "junk");
    WriteFile(folder / "d.SF2", SoundFontMaker::Make());

    SamplePool pool(20000);
    {
        const auto loaderMemory = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
        SampleLoader& loader = *loaderMemory;
        loader.SetFolder(folder.u8string());
        CHECK(loader.Files().revision == 0);
        loader.Start();
        CHECK(loader.RequestList());
        WaitFor([&] { return loader.Files().revision == 1; }, "file list");
        const FileList& list = loader.Files();
        CHECK(list.folderFound && list.count == 5, "%d files", list.count);
        CHECK(std::string(list.files[0].name) == "A.wav" && std::string(list.files[1].name) == "b.WAV" &&
              std::string(list.files[2].name) == "broken.wav" && std::string(list.files[3].name) == "c\xC3\xBC.wav" && std::string(list.files[4].name) == "d.SF2");
        CHECK(list.files[0].bytes == wav.size());

        CHECK(loader.RequestLoad(3, 7, "A.wav", false));
        const LoadResult first = NextResult(loader);
        CHECK(first.track == 3 && first.serial == 7 && first.error == LoadError::None && first.file);
        CHECK(first.file->sample->name == "A.wav" && first.file->sample->channels == 2 && loader.Percent() == 100);
        CHECK(first.bytesNeeded == first.file->sample->bytes);

        // The same file again must not take RAM twice, but its mono version is another sample.
        const size_t used = pool.Used();
        loader.RequestLoad(4, 1, "A.wav", false);
        const LoadResult again = NextResult(loader);
        CHECK(again.file && *again.file == *first.file && pool.Used() == used);
        loader.RequestLoad(4, 2, "A.wav", true);
        const LoadResult mono = NextResult(loader);
        CHECK(mono.file && mono.file->sample->channels == 1 && pool.Used() > used);

        // A changed file is read again.
        WriteFile(folder / "A.wav", MakeWav(stereo, std::vector<float>(400, 0.5f)));
        loader.RequestLoad(4, 3, "A.wav", false);
        const LoadResult changed = NextResult(loader);
        CHECK(changed.file && changed.file->sample->frames == 200);

        loader.RequestLoad(0, 1, "c\xC3\xBC.wav", false);
        const LoadResult full = NextResult(loader);
        CHECK(!full.file && full.error == LoadError::PoolFull && full.bytesNeeded == first.bytesNeeded);
        loader.RequestLoad(0, 1, "broken.wav", false);
        CHECK(NextResult(loader).error == LoadError::NotWav);
        loader.RequestLoad(0, 1, "gone.wav", false);
        CHECK(NextResult(loader).error == LoadError::CannotOpen);

        delete first.file;
        delete again.file;
        delete mono.file;
        delete changed.file;
        CHECK(pool.Used() == 0, "the loader must not keep samples alive");

        // A SoundFont is kept once too. There is no mono version of it.
        SamplePool roomy;
        const auto fontsMemory = std::make_unique<SampleLoader>(roomy);  // too large for the stack on Windows
        SampleLoader& fonts = *fontsMemory;
        fonts.SetFolder(folder.u8string());
        fonts.Start();
        fonts.RequestLoad(1, 1, "d.SF2", false);
        fonts.RequestLoad(2, 1, "d.SF2", true);
        const LoadResult font = NextResult(fonts), same = NextResult(fonts);
        CHECK(font.file && font.file->font && !font.file->sample && *font.file == *same.file && fonts.Percent() == 100);
        CHECK(font.file->font->name == "d.SF2" && font.file->Bytes() == roomy.Used());
        delete font.file;
        delete same.file;
        CHECK(roomy.Used() == 0);
        fonts.Stop();

        loader.RequestLoad(0, 1, "b.WAV", false);  // nobody takes this one: Stop has to
        WaitFor([&] { return pool.Used() > 0; }, "load");
    }
    CHECK(pool.Used() == 0, "Stop must free results nobody took");

    const auto missingMemory = std::make_unique<SampleLoader>(pool);  // too large for the stack on Windows
    SampleLoader& missing = *missingMemory;
    missing.SetFolder((folder / "no such folder").u8string());
    missing.Start();
    missing.RequestList();
    WaitFor([&] { return missing.Files().revision == 1; }, "missing folder");
    CHECK(!missing.Files().folderFound && missing.Files().count == 0);
    missing.Stop();
    fs::remove_all(folder);
}

// Which files are offered for a missing one, and in which order.
static void TestSimilarNames() {
    const auto score = NameSimilarity;
    // Folders, extension, case and separators do not count, and neither does the order of the words.
    const int same = score("breaks/amen_break.wav", "breaks/amen_break.wav");
    for (const char* name : {"old/Amen Break.wav", "AMEN-BREAK.WAV", "amenbreak.wav", "x/y/AmenBreak.wav", "amen.break.sf2"})
        CHECK(score("breaks/amen_break.wav", name) == same, "%s", name);
    CHECK(score("amen_break.wav", "break_amen.wav") > 0 && score("amen_break.wav", "break_amen.wav") < same);
    // Extra words and numbers.
    for (const char* name : {"old/amen_break.wav", "amen_165.wav", "Amen2.wav", "amenbreak_old.wav", "the amen.wav"})
        CHECK(score("breaks/amen.wav", name) > 0, "%s", name);
    CHECK(score("amen.wav", "old/amen_break.wav") > score("amen.wav", "the_old_amen_break_copy.wav"));
    CHECK(score("amen_165.wav", "amen_165_v2.wav") > score("amen_165.wav", "amen_170.wav"));
    CHECK(score("amen_break.wav", "amen_break_2.wav") > score("amen_break.wav", "amen.wav"));
    CHECK(score("amen_165.wav", "amen.wav") > 0);
    CHECK(score("piano.sf2", "pianos.sf2") > 0 && score("Grand Piano.sf2", "GrandPiano 2.sf2") > 0);
    // Nothing that has nothing to do with it.
    for (const char* name : {"snare.wav", "amp.wav", "breaks/165.wav", "men.wav", "", "kick_amen_hard_tom.wav.bak/x.wav"})
        CHECK(score("breaks/amen_165.wav", name) == 0, "%s", name);
    CHECK(score("drum_loop.wav", "bass_loop.wav") == 0 && score("kick_01.wav", "snare_01.wav") == 0);
    CHECK(score("breaks/amen.wav", "breaks/snare.wav") == 0);  // the folder says nothing
    // A name that is only a number.
    CHECK(score("808.wav", "kit/808_kick.wav") > 0 && score("808.wav", "909.wav") == 0 && score("01.wav", "kick.wav") == 0);
    CHECK(score("___.wav", "___.wav") == 0);
    // UTF-8 stays whole.
    CHECK(score("Fl\xC3\xB6te.wav", "old/Fl\xC3\xB6te 2.wav") > 0);
}

int main(int argc, char** argv) {
    EnableFlushToZero();
    if (argc == 3) {
        auto p = std::make_unique<ProjectData>();
        if (ReadProject(FileText(argv[2]), *p) != LoadError::None) return 1;
        std::fputs((std::string(argv[1]) == "convert" ? WriteProject(*p) : DescribeProject(*p)).c_str(), stdout);
        return 0;
    }
    TestWavFormats();
    TestWavMalformed();
    TestPool();
    TestRegions();
    TestPitch();
    TestSlices();
    TestNotesAndClicks();
    TestExtremes();
    TestStereoPath();
    TestFontReading();
    TestFontMalformed();
    TestFontPlaying();
    TestOverview();
    TestDx7Banks();
    TestProjectFormat();
    TestStartPatterns();
    TestSounds();
    TestSavedProjects();
    TestProjectFiles();
    TestRenameDelete();
    TestPreviewVoice();
    TestPreviewLoading();
    TestChecksum();
    TestMovedFiles();
    TestBundles();
    TestLoader();
    TestSimilarNames();
    std::puts("sample_test ok");
}
