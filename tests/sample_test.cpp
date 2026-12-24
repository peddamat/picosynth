// The WAV reader, the sample pool, the sampler engine and the loader thread.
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

#include "app/SampleLoader.h"
#include "check.h"
#include "engine/AudioCore.h"
#include "engine/Params.h"
#include "engine/SampleVoice.h"
#include "engine/WavReader.h"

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

static SamplePtr Read(const std::string& file, SamplePool& pool, WavError& error, bool downmix = false) {
    std::istringstream in(file, std::ios::binary);
    WavOptions options;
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
                    WavError error = WavError::ReadFailed;
                    const SamplePtr s = Read(MakeWav(spec, values), pool, error);
                    CHECK(s && error == WavError::None, "%d bit, %d channels: %s", bits, channels, WavErrorText(error));
                    CHECK(s->frames == values.size() / size_t(channels) && s->channels == channels && s->sampleRate == 44100);
                    for (size_t i = 0; i < values.size(); ++i)
                        CHECK(s->Data()[i] == int(std::lrint(values[i] * 32768.0f)), "value %d", int(i));
                }

    // Loud, broken and out-of-range float values must not wrap around.
    WavSpec f;
    f.tag = 3, f.bits = 32;
    SamplePool pool;
    WavError error;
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
    WavError error;
    // Cut off anywhere: a clear error, or the frames that are really there.
    for (size_t n = 0; n < good.size(); ++n) {
        const SamplePtr s = Read(good.substr(0, n), pool, error);
        if (n < dataAt + 4)
            CHECK(!s && error != WavError::None, "%d bytes", int(n));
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
    CHECK(!Read(MakeWav(eight, {0.0f}), pool, error) && error == WavError::Unsupported);
    CHECK(!Read(MakeWav(WavSpec{}, {}), pool, error) && error == WavError::Empty);
    CHECK(!ReadWavFile("no/such/file.wav", pool, {}, error) && error == WavError::CannotOpen);
}

static void TestPool() {
    SamplePool pool(10000);
    auto a = pool.Allocate(2000, 1);
    CHECK(a && pool.Used() == a->bytes && a->bytes >= 4000);
    CHECK(!pool.Allocate(2000, 2), "8000 more bytes must not fit");
    CHECK(pool.Used() == a->bytes, "a refused sample must not count");
    CHECK(!pool.Allocate(0xFFFFFFFFu, 2) && !pool.Allocate(0, 1) && !pool.Allocate(10, 3));
    WavError error;
    CHECK(!Read(MakeWav(WavSpec{}, std::vector<float>(4000, 0.0f)), pool, error) && error == WavError::PoolFull);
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

    SamplePool pool(20000);
    {
        SampleLoader loader(pool);
        loader.SetFolder(folder.u8string());
        CHECK(loader.Files().revision == 0);
        loader.Start();
        CHECK(loader.RequestList());
        WaitFor([&] { return loader.Files().revision == 1; }, "file list");
        const FileList& list = loader.Files();
        CHECK(list.folderFound && list.count == 4, "%d files", list.count);
        CHECK(std::string(list.files[0].name) == "A.wav" && std::string(list.files[1].name) == "b.WAV" &&
              std::string(list.files[2].name) == "broken.wav" && std::string(list.files[3].name) == "c\xC3\xBC.wav");
        CHECK(list.files[0].bytes == wav.size());

        CHECK(loader.RequestLoad(3, 7, "A.wav", false));
        const LoadResult first = NextResult(loader);
        CHECK(first.track == 3 && first.serial == 7 && first.error == WavError::None && first.sample);
        CHECK((*first.sample)->name == "A.wav" && (*first.sample)->channels == 2 && loader.Percent() == 100);
        CHECK(first.bytesNeeded == (*first.sample)->bytes);

        // The same file again must not take RAM twice, but its mono version is another sample.
        const size_t used = pool.Used();
        loader.RequestLoad(4, 1, "A.wav", false);
        const LoadResult again = NextResult(loader);
        CHECK(again.sample && *again.sample == *first.sample && pool.Used() == used);
        loader.RequestLoad(4, 2, "A.wav", true);
        const LoadResult mono = NextResult(loader);
        CHECK(mono.sample && (*mono.sample)->channels == 1 && pool.Used() > used);

        // A changed file is read again.
        WriteFile(folder / "A.wav", MakeWav(stereo, std::vector<float>(400, 0.5f)));
        loader.RequestLoad(4, 3, "A.wav", false);
        const LoadResult changed = NextResult(loader);
        CHECK(changed.sample && (*changed.sample)->frames == 200);

        loader.RequestLoad(0, 1, "c\xC3\xBC.wav", false);
        const LoadResult full = NextResult(loader);
        CHECK(!full.sample && full.error == WavError::PoolFull && full.bytesNeeded == first.bytesNeeded);
        loader.RequestLoad(0, 1, "broken.wav", false);
        CHECK(NextResult(loader).error == WavError::NotWav);
        loader.RequestLoad(0, 1, "gone.wav", false);
        CHECK(NextResult(loader).error == WavError::CannotOpen);

        delete first.sample;
        delete again.sample;
        delete mono.sample;
        delete changed.sample;
        CHECK(pool.Used() == 0, "the loader must not keep samples alive");
        loader.RequestLoad(0, 1, "b.WAV", false);  // nobody takes this one: Stop has to
        WaitFor([&] { return pool.Used() > 0; }, "load");
    }
    CHECK(pool.Used() == 0, "Stop must free results nobody took");

    SampleLoader missing(pool);
    missing.SetFolder((folder / "no such folder").u8string());
    missing.Start();
    missing.RequestList();
    WaitFor([&] { return missing.Files().revision == 1; }, "missing folder");
    CHECK(!missing.Files().folderFound && missing.Files().count == 0);
    missing.Stop();
    fs::remove_all(folder);
}

int main() {
    EnableFlushToZero();
    TestWavFormats();
    TestWavMalformed();
    TestPool();
    TestRegions();
    TestPitch();
    TestSlices();
    TestNotesAndClicks();
    TestExtremes();
    TestStereoPath();
    TestOverview();
    TestLoader();
    std::puts("sample_test ok");
}
