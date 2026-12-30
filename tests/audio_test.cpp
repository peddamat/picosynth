// Offline checks of the sound engine: pitch, knobs, levels, clicks and memory use.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <new>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "MakeSoundFont.h"
#include "check.h"
#include "app/SampleLoader.h"
#include "app/Sounds.h"
#include "engine/Dx7Voice.h"
#include "engine/CloudsFx.h"
#include "engine/Limiter.h"
#include "engine/Resampler.h"
#include "engine/StereoDelay.h"
#include "engine/Throws.h"
#include "stmlib/utils/random.h"
#include "engine/AudioCore.h"
#include "engine/Harmony.h"
#include "engine/Kit.h"
#include "engine/Params.h"
#include "engine/Poly.h"
#include "engine/SampleVoice.h"
#include "engine/SoundFont.h"
#include "engine/Tone.h"
#include "engine/gpl/KitCircuits.h"
#include "stmlib/utils/random.h"

using namespace monad;

// ---- Counts heap use while guard is on. On a native Linux build it also catches malloc from C code.
static thread_local bool guard = false;
static thread_local int heapCalls = 0;
#ifdef MONAD_HOOK_MALLOC  // set by CMake
extern "C" void* __libc_malloc(size_t);
extern "C" void* __libc_calloc(size_t, size_t);
extern "C" void* __libc_realloc(void*, size_t);
extern "C" void __libc_free(void*);
extern "C" void* malloc(size_t n) {
    if (guard) ++heapCalls;
    return __libc_malloc(n);
}
extern "C" void* calloc(size_t n, size_t size) {
    if (guard) ++heapCalls;
    return __libc_calloc(n, size);
}
extern "C" void* realloc(void* p, size_t n) {
    if (guard) ++heapCalls;
    return __libc_realloc(p, n);
}
extern "C" void free(void* p) {
    if (guard) ++heapCalls;
    __libc_free(p);
}
#else
void* operator new(size_t n) {
    if (guard) ++heapCalls;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {
    if (guard) ++heapCalls;
    std::free(p);
}
void operator delete(void* p, size_t) noexcept { operator delete(p); }
#endif

using Core = std::unique_ptr<AudioCore>;

// The window that factory sounds are in: the loudest 400 ms, RMS, not weighted by how the ear hears.
constexpr double kQuietest = -24.5, kLoudest = -18.5;
constexpr double kLeastApart = 1.0;  // dB between two factory sounds of an engine, see TestSoundsDiffer

static void Param(AudioCore& c, int track, int slot, float v) {
    CHECK(c.Send({AudioEvent::Type::Param, uint8_t(track), uint8_t(slot), v}));
}
static void Note(AudioCore& c, int track, int note, bool on, float velocity = 0.8f) {
    CHECK(c.Send({on ? AudioEvent::Type::NoteOn : AudioEvent::Type::NoteOff, uint8_t(track), uint8_t(note), velocity}));
}
static std::vector<float> Render(AudioCore& c, size_t frames, size_t period = kAudioFrames) {
    std::vector<float> stereo(frames * 2), mono(frames);
    for (size_t at = 0; at < frames; at += period) c.Process(&stereo[at * 2], std::min(period, frames - at));
    for (size_t i = 0; i < frames; ++i) mono[i] = stereo[2 * i];
    return mono;
}
static float Peak(const std::vector<float>& x) {
    float p = 0;
    for (float v : x) {
        CHECK(std::isfinite(v));
        p = std::max(p, std::fabs(v));
    }
    return p;
}
static double Rms(const std::vector<float>& x) {
    double s = 0;
    for (float v : x) s += double(v) * v;
    return std::sqrt(s / double(x.size()));
}

// Period from autocorrelation near the expected one, refined with a parabola.
static double MeasureHz(const std::vector<float>& x, double expected) {
    const int centre = int(kSampleRate / expected), from = int(centre * 0.8), to = int(centre * 1.25) + 2;
    const size_t start = 4800, n = 14400;
    std::vector<double> r(size_t(to + 2));
    int best = from;
    for (int lag = from - 1; lag <= to; ++lag) {
        double s = 0;
        for (size_t i = start; i < start + n; ++i) s += double(x[i]) * x[i + size_t(lag)];
        r[size_t(lag)] = s;
    }
    for (int lag = from; lag < to; ++lag)
        if (r[size_t(lag)] > r[size_t(best)]) best = lag;
    const double a = r[size_t(best - 1)], b = r[size_t(best)], c = r[size_t(best + 1)];
    return kSampleRate / (best + 0.5 * (a - c) / (a - 2 * b + c));
}

static void TestPitch() {
    for (int note = 33; note <= 81; note += 6) {
        Core c = std::make_unique<AudioCore>();
        const float settings[kNumParams] = {0.33f, 0.0f, 0.0f, 0.0f, 0.8f, 0.0f, 1.0f, 0.0f};
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, settings[p]);
        Note(*c, 0, note, true);
        const double expected = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const double cents = 1200.0 * std::log2(MeasureHz(Render(*c, 24000), expected) / expected);
        CHECK(std::fabs(cents) < 3.0, "note %d is %.2f cents off", note, cents);
    }
}

static void TestKnobs() {
    const auto render = [](int slot, float v) {
        Core c = std::make_unique<AudioCore>();
        if (slot == kReso) Param(*c, 0, kCutoff, 0.5f);
        if (slot >= 0) Param(*c, 0, slot, v);
        Note(*c, 0, 45, true);
        return Render(*c, 24000);
    };
    for (int slot = 0; slot <= kFxSend; ++slot) {
        const auto low = render(slot, 0.1f), high = render(slot, 0.9f);
        std::vector<float> difference(low.size());
        for (size_t i = 0; i < low.size(); ++i) difference[i] = low[i] - high[i];
        const double change = Rms(difference) / std::max(Rms(low), Rms(high));
        std::printf("  %-8s changes the sound by %3.0f%%\n", ParamName(slot), change * 100);
        if (slot == kFxSend)
            CHECK(change > 0.03, "FX SEND must reach Clouds");
        else
            CHECK(change > 0.1);
    }
}

static void TestLevels() {
    Core c = std::make_unique<AudioCore>();
    CHECK(Peak(Render(*c, 4800)) == 0.0f, "must be silent before the first note");

    unsigned seed = 1;
    const auto random = [&] { return float((seed = seed * 1103515245u + 12345u) >> 16 & 0x7FFF) / 32767.0f; };
    float loudest = 0;
    for (int round = 0; round < 400; ++round) {
        for (int t = 0; t < kNumTracks; ++t) {
            for (int p = 0; p < kNumParams; ++p) {
                const float v = random();
                Param(*c, t, p, v < 0.15f ? 0.0f : v > 0.85f ? 1.0f : v);  // corners are common
            }
            Note(*c, t, int(random() * 127.0f), true, random());
        }
        loudest = std::max(loudest, Peak(Render(*c, 2400)));
    }
    CHECK(loudest <= 1.0f && loudest > 0.3f, "peak %f", double(loudest));

    // All notes off: the sound must die away completely.
    c->Send({AudioEvent::Type::Fx, 0, kCloudsReturn, 0.0f});  // its tail is no hanging note
    for (int t = 0; t < kNumTracks; ++t)
        for (int n = 0; n < 127; ++n) {
            while (!c->Send({AudioEvent::Type::NoteOff, uint8_t(t), uint8_t(n), 0})) Render(*c, 16);
        }
    Render(*c, 48000);
    CHECK(Peak(Render(*c, 4800)) == 0.0f, "hanging note");

    // DECAY fully up sustains until the key is released.
    Core h = std::make_unique<AudioCore>();
    Param(*h, 0, kDecay, 1.0f);
    Note(*h, 0, 45, true);
    Render(*h, 48000 * 4);
    CHECK(Peak(Render(*h, 4800)) > 0.1f, "HOLD must sustain");
    Note(*h, 0, 45, false);
    Render(*h, 9600);
    CHECK(Peak(Render(*h, 4800)) == 0.0f, "and stop on release");

    Core m = std::make_unique<AudioCore>();
    m->Send({AudioEvent::Type::Mute, 0, 0, 1.0f});
    Note(*m, 0, 45, true);
    CHECK(Peak(Render(*m, 9600)) == 0.0f, "a muted track must not leak");
}

// A knob jump must not add a step that is much bigger than what the waveform does by itself.
static void TestClicks() {
    for (int slot : {int(kFold), int(kSub), int(kCutoff)}) {
        Core c = std::make_unique<AudioCore>();
        const float smooth[kNumParams] = {0.0f, 0.0f, 0.0f, 0.0f, 0.45f, 0.0f, 1.0f, 0.0f};
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, smooth[p]);
        Note(*c, 0, 33, true);
        Render(*c, 9600);
        const auto step = [](const std::vector<float>& x) {
            float s = 0;
            for (size_t i = 1; i < x.size(); ++i) s = std::max(s, std::fabs(x[i] - x[i - 1]));
            return s;
        };
        Param(*c, 0, slot, 0.9f);
        const float during = step(Render(*c, 1200));
        const float after = step(Render(*c, 4800));
        CHECK(during < after * 1.5f + 0.005f, "%s jumps: %f against %f", ParamName(slot), double(during), double(after));
    }
}

static void TestPeriodSizes() {
    Core a = std::make_unique<AudioCore>(), b = std::make_unique<AudioCore>();
    Note(*a, 0, 45, true);
    Note(*b, 0, 45, true);
    const auto x = Render(*a, 4800, 128), y = Render(*b, 4800, 37);
    CHECK(x == y, "the sound must not depend on the sound card's buffer size");
}

// Lightweight test engine for verifying lock-free engine swaps without waiting for Plaits.
class TestToneVoice final : public VoiceEngine {
public:
    explicit TestToneVoice(int* destroyed = nullptr, float hz = 880.0f)
        : destroyed_(destroyed), hz_(hz) {}
    ~TestToneVoice() override {
        if (destroyed_) ++(*destroyed_);
    }
    void Init(float sampleRate) override {
        sampleRate_ = sampleRate;
        phase_ = 0.0f;
    }
    void NoteOn(uint8_t, float) override {}
    void NoteOff(uint8_t) override {}
    void SetParam(int slot, float value01) override {
        if (slot == 0) level_ = value01;
    }
    void Process(float* out, size_t frames) override {
        const float step = 6.2831853f * hz_ / sampleRate_;
        for (size_t i = 0; i < frames; ++i) {
            out[i] = std::sin(phase_) * (0.25f + 0.5f * level_);
            phase_ += step;
            if (phase_ >= 6.2831853f) phase_ -= 6.2831853f;
        }
    }

private:
    int* destroyed_ = nullptr;
    float hz_ = 880.0f;
    float sampleRate_ = 48000.0f;
    float phase_ = 0.0f;
    float level_ = 0.5f;
};

static void TestEngineSwap() {
    Core c = std::make_unique<AudioCore>();
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::DaisyVa, 0, p);
    params[kCutoff] = 0.95f;
    params[kDecay] = 1.0f;

    int destroyed = 0;
    // Swap while silent: completes immediately on the next control block.
    CHECK(c->BeginSwap<TestToneVoice>(0, params, &destroyed, 880.0f));
    CHECK(c->SwapInFlight(0));
    CHECK(!c->BeginSwap<DaisyVoice>(0, params), "must refuse second swap while first is in flight");
    Render(*c, kAudioFrames);
    CHECK(c->DrainRetired() == 1);
    CHECK(!c->SwapInFlight(0));
    CHECK(destroyed == 0, "DaisyVoice was retired, not TestToneVoice");

    // Verify the new engine produces its 880 Hz tone.
    Param(*c, 0, kCutoff, 0.95f);
    Param(*c, 0, kDecay, 1.0f);
    Note(*c, 0, 45, true);
    const auto tone = Render(*c, 24000);
    const double cents = 1200.0 * std::log2(MeasureHz(tone, 880.0) / 880.0);
    CHECK(std::fabs(cents) < 3.0, "swapped tone is %.2f cents off", cents);

    // Swap back to DaisyVoice while sounding: destructor must wait for DrainRetired.
    CHECK(c->BeginSwap<DaisyVoice>(0, params));
    // Deferred note arriving mid-fade must trigger on the new DaisyVoice after the fade ends.
    Note(*c, 0, 57, true);
    Render(*c, kSwapFadeFrames + kAudioFrames * 2);
    CHECK(destroyed == 0, "old engine must not be destroyed on the audio thread");
    CHECK(c->DrainRetired() == 1);
    CHECK(destroyed == 1, "old engine must be destroyed once DrainRetired runs");
    CHECK(Peak(Render(*c, 4800)) > 0.05f, "deferred note after swap must sound");
}

static void TestEngineSwapClicks() {
    Core c = std::make_unique<AudioCore>();
    const float smooth[kNumParams] = {0.0f, 0.0f, 0.0f, 0.0f, 0.45f, 0.0f, 1.0f, 0.0f};
    for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, smooth[p]);
    Note(*c, 0, 33, true);
    const auto steady = Render(*c, 9600);
    const auto maxStep = [](const std::vector<float>& x) {
        float s = 0;
        for (size_t i = 1; i < x.size(); ++i) s = std::max(s, std::fabs(x[i] - x[i - 1]));
        return s;
    };
    const float baseline = maxStep(std::vector<float>(steady.end() - 4800, steady.end()));
    CHECK(c->BeginSwap<TestToneVoice>(0, smooth, nullptr, 440.0f));
    const auto duringSwap = Render(*c, 1200);
    const float swapStep = maxStep(duringSwap);
    CHECK(swapStep < baseline * 1.5f + 0.01f, "engine swap clicks: %f against %f",
          double(swapStep), double(baseline));
    CHECK(c->DrainRetired() == 1);
    CHECK(Peak(Render(*c, 1200)) == 0.0f, "track must be silent after swap fade-out");
}

// The trim of a sound works on top of the mixer's level.
// The second knob page of DAISY VA. Off, it must not change a single sample.
static void TestAnalogKnobs() {
    const auto render = [](float envAmt, float envDecay, float glide, float vel, float velocity, int second = 0) {
        Core c = std::make_unique<AudioCore>();
        Param(*c, 0, kCutoff, 0.35f);
        Param(*c, 0, kDecay, 1.0f);
        Param(*c, 0, kEnvAmt, envAmt);
        Param(*c, 0, kEnvDecay, envDecay);
        Param(*c, 0, kGlide, glide);
        Param(*c, 0, kVel, vel);
        Note(*c, 0, 45, true, velocity);
        std::vector<float> out = Render(*c, 24000);
        if (second) {
            Note(*c, 0, second, true, velocity);
            out = Render(*c, 4800);
        }
        return out;
    };
    const auto plain = render(0.0f, kDefaultEnvDecay, 0.0f, 0.0f, 0.8f);
    CHECK(render(0.0f, 0.9f, 0.0f, 0.0f, 0.8f) == plain, "ENV DECAY alone changes nothing");
    const auto part = [](const std::vector<float>& x, size_t from) {
        return std::vector<float>(x.begin() + from, x.begin() + from + 2400);
    };
    const auto opened = render(0.6f, 0.2f, 0.0f, 0.0f, 0.8f);
    // How much of it is high up: the step from sample to sample, compared with the level.
    const auto bright = [](const std::vector<float>& x) {
        std::vector<float> d(x.size() - 2);
        for (size_t i = 0; i < d.size(); ++i) d[i] = x[i + 2] - x[i];  // interleaved stereo
        return Rms(d) / Rms(x);
    };
    CHECK(bright(part(opened, 480)) > 1.3 * bright(part(plain, 480)), "ENV AMT opens the filter");
    CHECK(std::fabs(Rms(part(opened, 21000)) / Rms(part(plain, 21000)) - 1.0) < 0.05, "and it closes again");
    CHECK(bright(part(render(0.0f, 0.2f, 0.0f, 0.8f, 1.0f), 480)) >
          1.2 * bright(part(render(0.0f, 0.2f, 0.0f, 0.8f, 0.2f), 480)), "VEL opens it with velocity");
    // An octave up: with GLIDE the pitch is still on its way shortly after.
    const auto pitch = [&](float glide) {
        Core c = std::make_unique<AudioCore>();
        const float settings[kNumParams] = {0.33f, 0.0f, 0.0f, 0.0f, 0.8f, 0.0f, 1.0f, 0.0f};
        for (int p = 0; p <= kFxSend; ++p) Param(*c, 0, p, settings[p]);
        Param(*c, 0, kGlide, glide);
        Note(*c, 0, 45, true);
        const double first = MeasureHz(Render(*c, 24000), 110.0);
        CHECK(std::fabs(first - 110.0) < 1.0, "the first note does not slide");
        Note(*c, 0, 45, false);
        Note(*c, 0, 57, true);
        Render(*c, 48000);
        return MeasureHz(Render(*c, 24000), 220.0);
    };
    CHECK(std::fabs(pitch(1.0f) - 220.0) < 2.0, "it arrives");
    const auto slid = render(0.0f, 0.2f, 1.0f, 0.0f, 0.8f, 57), jumped = render(0.0f, 0.2f, 0.0f, 0.0f, 0.8f, 57);
    CHECK(slid != jumped, "GLIDE slides");
}

static void TestTrim() {
    const auto level = [](float trimDb) {
        Core c = std::make_unique<AudioCore>();
        CHECK(c->Send({AudioEvent::Type::TrackTrim, 0, 0, trimDb}));
        Note(*c, 0, 45, true, 0.3f);  // quiet enough to stay below the limiter
        return Rms(Render(*c, 24000));
    };
    const double plain = level(0.0f);
    CHECK(std::fabs(20.0 * std::log10(level(-6.0f) / plain) + 6.0) < 0.2);
    CHECK(std::fabs(20.0 * std::log10(level(6.0f) / plain) - 6.0) < 0.2);
    CHECK(std::fabs(level(40.0f) - level(kMaxTrimDb)) < 1e-6, "limited to the range");
}

// A factory sound on track 1, with its file if it has one. Returns how long a slice is, in frames, or 0 if there are none.
static size_t PutSound(AudioCore& c, const Sound& s) {
    if (!NeedsFile(s.engine)) {
        CHECK(c.SwapEngine(0, s.engine, s.params, s.hasPatch ? &s.patch : nullptr));
        return 0;
    }
    static SamplePool pool(size_t(256) << 20);
    const std::string name = s.file.substr(std::min(s.file.size(), std::strlen(kFactoryPrefix)));
    std::ifstream in(std::filesystem::u8path(MONAD_FACTORY_SAMPLES) / std::filesystem::u8path(name), std::ios::binary);
    LoadOptions options;
    options.name = s.file;
    LoadError error = LoadError::None;
    const LoadedFile file = ReadSampleFile(in, pool, options, error);
    CHECK(file && error == LoadError::None, "%s does not load", s.file.c_str());
    if (file.font) CHECK(c.BeginSwap<SoundFontVoice>(0, s.params, file.font));
    if (file.sample) CHECK(c.BeginSwap<SampleVoice>(0, s.params, file.sample));
    const int slices = file.sample ? SampleSlices(s.params[2]) : 1;
    return slices > 1 ? size_t(double(file.sample->frames) * kSampleRate / file.sample->sampleRate / slices) : 0;
}

// The loudest 400 ms of a sound in dB, and its highest sample.
static void Measure(const Sound& sound, double& loudness, float& peak, std::vector<float>* heard = nullptr,
                    double* tail = nullptr) {
    stmlib::Random::Seed(0x21);  // plucks of PLAITS start with noise. The same for a sound whatever came before it
    Core c = std::make_unique<AudioCore>();
    const size_t slice = PutSound(*c, sound);
    for (int i = 0; i < kNumParams; ++i) Param(*c, 0, i, sound.params[i]);
    CHECK(c->Send({AudioEvent::Type::TrackTrim, 0, 0, sound.trim}));
    Render(*c, 4800);  // the swap
    c->DrainRetired();

    // A kit plays its kick, snare and hi-hat one after another. Everything else holds C3, and repeats it.
    const bool kit = IsKit(sound.engine);
    std::vector<float> out;
    for (int i = 0; slice && i < 16; ++i) {  // a loop as it is
        Note(*c, 0, 36 + i, true);
        const std::vector<float> part = Render(*c, slice);
        out.insert(out.end(), part.begin(), part.end());
        Note(*c, 0, 36 + i, false);
    }
    const bool hit = sound.engine == EngineId::Sampler && !slice;
    if (hit) {  // some take their time, or run backwards
        Note(*c, 0, 48, true);
        out = Render(*c, 3 * kSampleRate);
        Note(*c, 0, 48, false);
    }
    if (!kit && !slice && !hit) {  // a slow one is only as loud as it gets when it is held
        Note(*c, 0, 48, true);
        out = Render(*c, 96000);
        Note(*c, 0, 48, false);
        const std::vector<float> off = Render(*c, 4800);
        out.insert(out.end(), off.begin(), off.end());
    }
    for (int note : {kit ? 36 : 48, kit ? 38 : 48, kit ? 42 : 48}) {
        if (slice || hit) break;
        Note(*c, 0, note, true);
        const std::vector<float> on = Render(*c, 19200);
        out.insert(out.end(), on.begin(), on.end());
        Note(*c, 0, note, false);
        const std::vector<float> off = Render(*c, 4800);
        out.insert(out.end(), off.begin(), off.end());
    }
    peak = Peak(out);
    if (tail) {  // seconds until the last note has fallen below -60 dB, 6 if it has not by then
        const std::vector<float> rest = Render(*c, 6 * kSampleRate);
        size_t last = 0;
        for (size_t i = 0; i < rest.size(); ++i)
            if (std::fabs(rest[i]) > 0.001f) last = i;
        *tail = double(last) / kSampleRate;
        out.insert(out.end(), rest.begin(), rest.begin() + std::min(rest.size(), last + 4800));
    }
    if (heard) *heard = out;
    double most = 0.0;
    for (size_t at = 0; at + 19200 <= out.size(); at += 2400)
        most = std::max(most, Rms(std::vector<float>(out.begin() + at, out.begin() + at + 19200)));
    loudness = 20.0 * std::log10(most + 1e-12);
}

static std::vector<float> RenderStereo(AudioCore& c, size_t frames, size_t period = kAudioFrames);

static void WriteWav(const std::filesystem::path& path, const std::vector<float>& heard, int channels) {
    std::string wav = "RIFF";
    const auto put = [&](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) wav += char(value >> (8 * i) & 255);
    };
    put(uint32_t(36 + heard.size() * 2), 4);
    wav += "WAVEfmt ";
    put(16, 4), put(1, 2), put(uint32_t(channels), 2), put(kSampleRate, 4);
    put(uint32_t(kSampleRate * 2 * channels), 4), put(uint32_t(2 * channels), 2), put(16, 2);
    wav += "data";
    put(uint32_t(heard.size() * 2), 4);
    for (float v : heard) put(uint32_t(int(std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f))), 2);
    std::ofstream(path, std::ios::binary) << wav;
}

struct PadLevel {
    double loudness = 0.0, peak = 0.0;  // dB
};

// How loud the ear finds each pad of a kit: K-weighted as in ITU-R BS.1770, the loudest 100 ms.
static std::array<PadLevel, kKitPads> MeasurePads(const Sound& kit) {
    struct Biquad {
        double b0, b1, b2, a1, a2, x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        double Run(double x) {
            const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1, x1 = x, y2 = y1, y1 = y;
            return y;
        }
    };
    Core c = std::make_unique<AudioCore>();
    CHECK(c->SwapEngine(0, kit.engine, kit.params, kit.hasPatch ? &kit.patch : nullptr));
    for (int i = 0; i < kNumParams; ++i) Param(*c, 0, i, kit.params[i]);
    RenderStereo(*c, 4800);
    std::array<PadLevel, kKitPads> levels;
    for (int pad = 0; pad < kKitPads; ++pad) {
        CHECK(c->Send({AudioEvent::Type::NoteOn, 0, uint8_t(kKitFirstNote + pad), 0.8f}));
        const std::vector<float> heard = RenderStereo(*c, 19200);
        Biquad shelf{1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585};
        Biquad low{1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621};
        std::vector<double> power;
        double sum = 0.0, most = 1e-12, peak = 1e-6;
        constexpr size_t kWindow = 4800;
        for (size_t i = 0; i < heard.size() / 2; ++i) {
            const double x = 0.7071 * (double(heard[2 * i]) + double(heard[2 * i + 1])), y = low.Run(shelf.Run(x));
            peak = std::max(peak, std::fabs(x));
            power.push_back(y * y);
            sum += power[i] - (i >= kWindow ? power[i - kWindow] : 0.0);
            most = std::max(most, sum / double(kWindow));
        }
        levels[size_t(pad)] = {10.0 * std::log10(most), 20.0 * std::log10(peak)};
        CHECK(c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f}));
        RenderStereo(*c, 4800);
    }
    return levels;
}

// audio_test sounds FOLDER [ENGINE]: every factory sound as a WAV file, to listen to, and a line with its level. The
// levels are what tools/make_sounds.py sets the trims from, and those of the pads what it balances the kits with.
// FOLDER/held has one long note of each sound that is not a kit, for comparing them.
static int RenderSounds(const std::string& folder, const std::string& only) {
    SoundList list;
    CHECK(ReadSounds(FactorySoundsText(), list) == LoadError::None);
    std::filesystem::create_directories(std::filesystem::u8path(folder) / "held");
    for (const Sound& s : list.sounds) {
        const char* const engine = s.engine == EngineId::DaisyVa     ? "daisy"
                                   : s.engine == EngineId::Plaits    ? "plaits"
                                   : s.engine == EngineId::Kit       ? "kit"
                                   : s.engine == EngineId::Poly      ? "poly"
                                   : s.engine == EngineId::SoundFont ? "soundfont"
                                   : s.engine == EngineId::Sampler   ? "sampler"
                                                                     : "dx7";
        if (!only.empty() && only != engine) continue;
        double loudness = 0.0, tail = 0.0;
        float peak = 0.0f;
        std::vector<float> heard;
        Measure(s, loudness, peak, &heard, &tail);
        std::printf("level\t%s\t%s\t%.2f\t%.4f\t%g\ttail %.2f s\n", engine, s.name.c_str(), loudness, double(peak),
                    double(s.trim), tail);
        const auto file = std::filesystem::u8path(std::string(engine) + " " + s.name + ".wav");
        WriteWav(std::filesystem::u8path(folder) / file, heard, 1);
        if (IsKit(s.engine)) {
            const std::array<PadLevel, kKitPads> pads = MeasurePads(s);
            for (size_t i = 0; i < pads.size(); ++i)
                std::printf("pad\t%s\t%d\t%.2f\t%.2f\n", s.name.c_str(), int(i), pads[i].loudness - pads[0].loudness,
                            pads[i].peak - pads[0].peak);
            continue;
        }
        Core c = std::make_unique<AudioCore>();
        PutSound(*c, s);
        for (int i = 0; i < kNumParams; ++i) Param(*c, 0, i, s.params[i]);
        CHECK(c->Send({AudioEvent::Type::TrackTrim, 0, 0, s.trim}));
        Render(*c, 4800);
        Note(*c, 0, 48, true);
        std::vector<float> held = RenderStereo(*c, 3 * kSampleRate / 2);
        Note(*c, 0, 48, false);
        const std::vector<float> after = RenderStereo(*c, kSampleRate / 2);
        held.insert(held.end(), after.begin(), after.end());
        WriteWav(std::filesystem::u8path(folder) / "held" / file, held, 2);
    }
    return 0;
}

struct PhraseNote {
    float at, length;  // sixteenths
    int note;
    float velocity = 0.8f;
};

// What shows a sound of this kind: a beat, a line, chords or an arpeggio. In C minor.
static std::vector<PhraseNote> PhraseOf(const Sound& s, size_t slice) {
    const std::string& kind = s.category;
    std::vector<PhraseNote> notes;
    if (slice) {  // a loop twice, the second time with two of its slices swapped and one repeated
        const float length = float(slice) / 7200.0f;
        for (int i = 0; i < 32; ++i) notes.push_back({float(i) * length, length, 36 + (i == 24 ? 26 : i == 26 ? 24 : i == 31 ? 28 : i) % 16});
        return notes;
    }
    if (s.engine == EngineId::Sampler) return {{0, 12, 48}, {16, 10, 55}, {28, 14, 43}};
    if (IsKit(s.engine)) {
        for (int step = 0; step < 32; step += 2) notes.push_back({float(step), 1.0f, step == 14 ? 46 : 42, step % 4 ? 0.55f : 0.8f});
        for (int step : {0, 7, 10, 16, 19, 26, 32}) notes.push_back({float(step), 1.0f, 36, 0.92f});
        for (int step : {4, 12, 20}) notes.push_back({float(step), 1.0f, 38, 0.85f});
        for (const PhraseNote& n : std::initializer_list<PhraseNote>{
                 {20, 1, 39}, {17, 1, 44, 0.7f}, {21, 1, 44, 0.7f}, {23, 1, 37}, {22, 1, 47}, {25, 1, 48}, {27, 1, 50}, {28, 1, 40},
                 {29, 1, 45}, {30, 1, 43}, {31, 1, 41}, {32, 1, 49}, {34, 1, 51, 0.6f}, {36, 1, 51}, {38, 1, 51, 0.6f}, {40, 1, 51}})
            notes.push_back(n);
        return notes;
    }
    const auto chord = [&](float at, float length, std::initializer_list<int> all) {
        for (int note : all) notes.push_back({at, length, note, 0.75f});
    };
    const bool chords = s.engine == EngineId::Poly || s.engine == EngineId::MsfaDx7 || s.engine == EngineId::SoundFont;
    if (kind == "bass") return {{0, 2.8f, 36, 0.95f}, {3, 0.8f, 36}, {6, 1.5f, 48}, {8, 1.8f, 39}, {10, 0.8f, 36, 0.6f}, {12, 2, 43}, {14, 2, 46}, {16, 8, 36, 0.95f}};
    if (kind == "sub") return {{0, 9, 36, 0.95f}, {10, 4, 36}, {14, 2.2f, 39}, {16, 8, 32, 0.95f}, {24, 9, 31}};
    if (kind == "perc") return {{0, 1, 48, 0.95f}, {3, 1, 48, 0.6f}, {6, 1, 55}, {8, 1, 48}, {10, 1, 60}, {12, 1, 43, 0.95f}, {14, 1, 43, 0.6f}, {16, 1, 36, 0.95f}};
    if (kind == "fx") return {{0, 16, 48}, {20, 4, 60}};
    if (kind == "chip") {
        for (int i = 0; i < 24; ++i) notes.push_back({float(i), 0.9f, std::array<int, 4>{60, 63, 67, 72}[size_t(i % 4)] - (i / 8 == 1 ? 4 : 0)});
        notes.push_back({24, 6, 60});
        return notes;
    }
    if (kind == "pluck" || kind == "bells") {
        const int steps[] = {60, 67, 72, 75, 79, 75, 72, 67, 56, 63, 68, 72};
        for (int i = 0; i < 12; ++i) notes.push_back({float(i) * 1.5f, 3.0f, steps[i], i % 4 ? 0.65f : 0.9f});
        if (chords) chord(18, 10, {48, 60, 63, 67, 74});
        else notes.push_back({18, 10, 60});
        return notes;
    }
    if (kind == "stab") {
        for (int step : {0, 3, 6, 10, 12, 16, 19, 22}) notes.push_back({float(step), 0.9f, step < 10 ? 60 : step < 16 ? 56 : 58, step % 4 ? 0.7f : 0.95f});
        return notes;
    }
    const bool sings = kind == "lead" || kind == "start" || !chords;
    if (sings) {
        const int low = kind == "pad" || kind == "organ" || kind == "keys" ? 0 : kind == "strings" || kind == "brass" ? -5 : 0;
        if (kind == "pad") return {{0, 14, 48}, {15, 14, 55}, {30, 12, 51}};
        return {{0, 3, 67 + low}, {3, 1, 70 + low}, {4, 4, 72 + low, 0.95f}, {8, 2, 70 + low}, {10, 2, 67 + low}, {12, 4, 63 + low}, {16, 12, 65 + low, 0.7f}};
    }
    if (kind == "keys" || kind == "organ") {
        chord(0, 3, {48, 58, 63, 67}), chord(6, 1, {58, 63, 67}), chord(8, 6, {44, 60, 63, 67});
        for (const PhraseNote& n : std::initializer_list<PhraseNote>{{16, 2, 72, 0.9f}, {18, 1, 70}, {19, 2, 67}, {21, 2, 63}}) notes.push_back(n);
        chord(24, 8, {43, 59, 65, 68, 72});
        return notes;
    }
    chord(0, 13, {48, 60, 63, 67}), chord(14, 13, {44, 60, 63, 68}), chord(28, 14, {43, 59, 62, 67});
    return notes;
}

// audio_test phrases FOLDER [ENGINE]: every factory sound in a short phrase, for tools/make_listening_page.py. Dry, at 100 BPM.
static int RenderPhrases(const std::string& folder, const std::string& only) {
    SoundList list;
    CHECK(ReadSounds(FactorySoundsText(), list) == LoadError::None);
    std::filesystem::create_directories(std::filesystem::u8path(folder));
    for (const Sound& s : list.sounds) {
        const char* const engine = s.engine == EngineId::DaisyVa  ? "daisy"
                                   : s.engine == EngineId::Plaits ? "plaits"
                                   : s.engine == EngineId::Kit    ? "kit"
                                   : s.engine == EngineId::Poly   ? "poly"
                                   : s.engine == EngineId::SoundFont ? "soundfont"
                                   : s.engine == EngineId::Sampler ? "sampler"
                                                                  : "dx7";
        if (!only.empty() && only != engine) continue;
        Core c = std::make_unique<AudioCore>();
        const size_t slice = PutSound(*c, s);
        for (int i = 0; i < kNumParams; ++i) Param(*c, 0, i, i == kFxSend ? 0.0f : s.params[i]);
        CHECK(c->Send({AudioEvent::Type::TrackTrim, 0, 0, s.trim}));
        Render(*c, 4800);
        struct Event { size_t at; bool on; int note; float velocity; };
        std::vector<Event> events;
        for (const PhraseNote& n : PhraseOf(s, slice)) {
            events.push_back({size_t(n.at * 7200.0f), true, n.note, n.velocity});
            events.push_back({size_t((n.at + n.length) * 7200.0f), false, n.note, 0.0f});
        }
        std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.at != b.at ? a.at < b.at : a.on < b.on; });
        std::vector<float> heard;
        const auto play = [&](size_t frames) {
            const std::vector<float> part = RenderStereo(*c, frames);
            heard.insert(heard.end(), part.begin(), part.end());
        };
        for (const Event& e : events) {
            if (e.at * 2 > heard.size()) play((e.at - heard.size() / 2 + kControlFrames - 1) / kControlFrames * kControlFrames);
            CHECK(c->Send({e.on ? AudioEvent::Type::NoteOn : AudioEvent::Type::NoteOff, 0, uint8_t(e.note), e.velocity}));
        }
        play(kSampleRate * 5 / 2);
        while (heard.size() > size_t(kSampleRate) && std::fabs(heard.back()) < 0.001f) heard.pop_back();
        heard.resize(heard.size() / 2 * 2);
        WriteWav(std::filesystem::u8path(folder) / std::filesystem::u8path(std::string(engine) + " " + s.name + ".wav"), heard, 2);
    }
    return 0;
}

// Every factory sound is audible, does not clip, and is about as loud as the others, so that auditioning
// does not favour one of them.
static void TestFactorySounds() {
    SoundList list;
    CHECK(ReadSounds(FactorySoundsText(), list) == LoadError::None && !list.fromNewer);
    bool hasInit[kNumEngines] = {};
    for (size_t i = 0; i < list.sounds.size(); ++i) {
        const Sound& s = list.sounds[i];
        hasInit[int(s.engine)] |= s.name == "Init";
        CHECK(!s.about.empty() && !s.category.empty(), "%s", s.name.c_str());
        for (size_t k = 0; k < i; ++k)
            CHECK(list.sounds[k].engine != s.engine || list.sounds[k].name != s.name, "two called %s", s.name.c_str());
        double loudness = 0.0;
        float peak = 0.0f;
        Measure(s, loudness, peak);
        const std::string what = std::string(EngineName(s.engine)) + " " + s.name;
        // A short knock cannot be turned up further once its peak is near full scale.
        CHECK(loudness > kQuietest - (peak > 0.8f ? 3.0 : 0.0) && loudness < kLoudest, "%s is at %.1f dB", what.c_str(), loudness);
        CHECK(peak < 0.89f, "%s peaks at %.2f", what.c_str(), double(peak));
        if (s.engine != EngineId::Kit) continue;
        // The kit is balanced: no drum gets lost behind the kick, and none is louder.
        const std::array<PadLevel, kKitPads> pads = MeasurePads(s);
        for (int pad = 1; pad < kKitPads; ++pad) {
            const double level = pads[size_t(pad)].loudness - pads[0].loudness;
            CHECK(level > -22.0 && level < 0.5, "%s, %s is at %.1f dB of the kick", what.c_str(), KitPadName(pad), level);
        }
    }
    for (EngineId e : {EngineId::DaisyVa, EngineId::Plaits, EngineId::Kit, EngineId::Poly, EngineId::MsfaDx7})
        CHECK(hasInit[int(e)], "%s has no Init", EngineName(e));
}

constexpr double kPi = 3.14159265358979;

// The length is a power of two.
static void Fourier(std::vector<std::complex<double>>& x) {
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t size = 2; size <= n; size *= 2) {
        const std::complex<double> turn = std::polar(1.0, -2.0 * kPi / double(size));
        for (size_t at = 0; at < n; at += size) {
            std::complex<double> w = 1.0;
            for (size_t i = at; i < at + size / 2; ++i, w *= turn) {
                const std::complex<double> a = x[i], b = x[i + size / 2] * w;
                x[i] = a + b, x[i + size / 2] = a - b;
            }
        }
    }
}

// What tells two sounds apart: the level in 16 bands and 10 pieces of time, in dB, without the loudness as a whole. A held C3,
// and the kick, snare, hat and clap of a kit.
static std::vector<float> PictureOf(const Sound& s) {
    Core c = std::make_unique<AudioCore>();
    const size_t slice = PutSound(*c, s);
    for (int i = 0; i < kNumParams; ++i) Param(*c, 0, i, s.params[i]);
    Render(*c, 4800);
    std::vector<float> heard;
    const auto play = [&](int note, size_t held, size_t after) {
        Note(*c, 0, note, true);
        const std::vector<float> on = Render(*c, held);
        Note(*c, 0, note, false);
        const std::vector<float> off = Render(*c, after);
        heard.insert(heard.end(), on.begin(), on.end());
        heard.insert(heard.end(), off.begin(), off.end());
    };
    if (IsKit(s.engine))
        for (int note : {36, 38, 42, 39}) play(note, 9600, 2400);
    else if (slice)
        for (int i = 0; i < 16; ++i) play(36 + i, slice, 0);
    else if (s.engine == EngineId::Sampler)
        play(48, 96000, 0);
    else
        play(48, 36000, 12000);
    const double scale = 1.0 / (Rms(heard) + 1e-9);
    constexpr int kBands = 16, kPieces = 10, kSize = 2048;
    // Filters would let so much of the lowest tone into every band that an organ would be like a bass.
    const size_t frames = heard.size() / kSize;
    std::vector<double> power(size_t(kBands * kPieces));
    std::vector<std::complex<double>> x(kSize);
    for (size_t frame = 0; frame < frames; ++frame) {
        for (int i = 0; i < kSize; ++i)
            x[size_t(i)] = heard[frame * kSize + size_t(i)] * scale * (0.5 - 0.5 * std::cos(2.0 * kPi * i / kSize));
        Fourier(x);
        const int piece = int(frame * kPieces / frames);
        for (int i = 2; i < kSize / 2; ++i) {
            const int band = int(std::floor(2.0 * std::log2(double(i) * kSampleRate / kSize / 60.0) + 0.5));
            if (band >= 0 && band < kBands) power[size_t(band * kPieces + piece)] += std::norm(x[size_t(i)]);
        }
    }
    std::vector<float> picture;
    const double whole = double(frames) / kPieces * kSize * kSize / 5.0;
    for (const double p : power) picture.push_back(float(10.0 * std::log10(p / whole + 1e-6)));
    return picture;
}

// No sound of an engine is a copy of another one. How different they are beyond that is for the ear.
static void TestSoundsDiffer(bool show) {
    SoundList list;
    CHECK(ReadSounds(FactorySoundsText(), list) == LoadError::None);
    std::vector<std::vector<float>> pictures;
    for (const Sound& s : list.sounds) pictures.push_back(PictureOf(s));
    for (size_t i = 0; i < pictures.size(); ++i) {
        for (size_t k = 0; k < i; ++k) {
            const Sound &a = list.sounds[i], &b = list.sounds[k];
            if (a.engine != b.engine || a.name == "Init" || b.name == "Init") continue;
            double sum = 0.0;
            for (size_t n = 0; n < pictures[i].size(); ++n) sum += std::fabs(pictures[i][n] - pictures[k][n]);
            const double apart = sum / double(pictures[i].size());
            if (show && apart < 4.0) std::printf("%.2f dB  %s: %s, %s\n", apart, EngineName(a.engine), b.name.c_str(), a.name.c_str());
            CHECK(show || apart > kLeastApart, "%s: %s and %s are %.2f dB apart", EngineName(a.engine), b.name.c_str(), a.name.c_str(), apart);
        }
    }
}

// The two quietest Plaits models are raised by 8 dB. A plucked string dies away and no two plucks are equally loud, so it
// still measures a little lower.
static void TestStringLoudness() {
    for (int model : {6, 19}) {
        Sound s;
        s.engine = EngineId::Plaits;
        for (int p = 0; p < kNumParams; ++p) s.params[p] = DefaultParam(EngineId::Plaits, 0, p);
        s.params[0] = float(model) / float(kNumPlaitsModels - 1);
        double loudness = 0.0;
        float peak = 0.0f;
        Measure(s, loudness, peak);
        CHECK(loudness > kQuietest - 3.0 && loudness < kLoudest && peak < 0.89f, "%s is at %.1f dB, peak %.2f",
              PlaitsModelName(model), loudness, double(peak));
    }
}

static void TestNoHeap() {
    SamplePool pool;
    std::shared_ptr<Sample> sample = pool.Allocate(9600, 2);
    for (int i = 0; i < 9600 * 2; ++i) sample->Data()[i] = int16_t((i * 577) % 20000 - 10000);
    std::istringstream file(SoundFontMaker::Make(), std::ios::binary);
    LoadError error;
    const SoundFontPtr font = ReadSoundFont(file, pool, {}, error);
    CHECK(font);
    Core c = std::make_unique<AudioCore>();
    float out[kAudioFrames * 2];
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::DaisyVa, 0, p);
    void* volatile probe;
    guard = true;
    probe = std::malloc(1);
    std::free(probe);
    guard = false;
#ifdef MONAD_HOOK_MALLOC
    CHECK(heapCalls == 2, "the guard itself must work");
#endif
    heapCalls = 0;
    for (int i = 0; i < 4000; ++i) {
        c->DrainRetired();
        if (i % 16 == 0) {
            PatternState pat{};
            pat.bpm = 124.0f + float(i % 20);
            pat.playing = true;
            SeqStep& st = pat.tracks[i / 16 % kNumTracks].steps[i / 16 % kSeqSteps];
            st.active = true;
            st.gate = uint16_t(1 + (i * 37) % kMaxGate);
            for (int n = 1; n <= i / 16 % kStepNotes; ++n) AddNote(st, {uint8_t(48 + 5 * n), 90, uint16_t(1 + i * 53 % kMaxGate), int16_t(i % 353 - kMaxOffset)});
            pat.tracks[i / 16 % kNumTracks].tight = uint8_t(i / 16 % 3 * 50);
            pat.tracks[i / 16 % kNumTracks].overlap = (i / 16 & 4) != 0;
            st.condA = 1;
            st.condB = uint8_t(1 + (i / 16) % 2);
            st.ratchet = uint8_t(1 + (i / 16) % 3);
            st.trick = StepTrick(i / 16 % int(StepTrick::Count));
            ClearLocks(st);
            for (int l = (i / 16) & 7; l > 0; --l) SetLock(st, (i / 16 + l * 3) % kNumLockSlots, float((i * 13) & 255) / 255.0f);
            pat.repeat.enabled = ((i / 16) & 1) != 0;
            pat.repeat.track = 0;
            pat.repeat.noteCount = 1;
            pat.repeat.notes[0] = 48;
            pat.repeat.arp.on = ((i / 16) & 2) != 0;
            pat.repeat.arp.order = ArpOrder(i / 16 % int(ArpOrder::Count));
            c->SetPattern(pat);
            const int t = (i / 16) % kNumTracks;
            if (!c->SwapInFlight(t)) {
                const int kind = (i / 16) % 11;
                if (kind == 0)
                    c->BeginSwap<TestToneVoice>(t, params);
                else if (kind == 1)
                    c->SwapEngine(t, EngineId::Plaits, params);
                else if (kind == 2)
                    c->SwapEngine(t, EngineId::DaisyDrum, params);
                else if (kind == 4)
                    c->BeginSwap<SampleVoice>(t, params, sample);
                else if (kind == 5)
                    c->BeginSwap<SoundFontVoice>(t, params, font);
                else if (kind == 3)
                    c->SwapEngine(t, EngineId::MsfaDx7, params);
                else if (kind == 7)
                    c->SwapEngine(t, EngineId::Kit, params);
                else if (kind == 9)
                    c->SwapEngine(t, EngineId::Poly, params);
                else
                    c->SwapEngine(t, EngineId::DaisyVa, params);
            }
        }
        if (i % 32 == 0) {
            c->Send({AudioEvent::Type::MasterVolume, 0, 0, 0.5f + 0.5f * float((i / 32) & 1)});
            c->Send({AudioEvent::Type::PitchBend, uint8_t((i / 32) & 7), 0, float((i / 32) % 5 - 2)});
            c->Send({AudioEvent::Type::ModOffset, uint8_t((i / 32) & 7), 0, (float((i / 32) % 5) - 2.0f) * 0.2f});
            c->Send({AudioEvent::Type::ModVibrato, uint8_t((i / 32) & 7), 0, float((i / 32) % 3) * 0.5f});
        }
        c->Send({AudioEvent::Type::TrackPump, uint8_t(i & 7), 0, float(i % 3) * 0.5f});
        c->Send({AudioEvent::Type::TrackTrim, uint8_t(i & 7), 0, float(i % 25) - 12.0f});
        c->Send({AudioEvent::Type::Throw, 0, uint8_t(i / 5 & 15), i % 5 < 2 ? float(i & 255) : -1.0f});
        c->Send({AudioEvent::Type::ThrowAmount, 0, 0, float(i % 11) * 0.1f});
        // A preview starts, changes level, reaches its NoteOff and stops, with both kinds of file.
        if (i % 64 == 0 && !c->PreviewBusy()) {
            if (i & 64)
                CHECK(c->StartPreview<SampleVoice>(params, 48, 0.05f, sample));
            else
                CHECK(c->StartPreview<SoundFontVoice>(params, 60, 0.05f, font));
        }
        if (i % 64 == 20) c->Send({AudioEvent::Type::PreviewLevel, 0, 0, float(i % 5) * 0.25f});
        if (i % 64 == 40) c->StopPreview();
        if (i % 512 == 100) c->Send({AudioEvent::Type::TestTone, 0, 0, 0.5f});
        if (i % 64 == 9) c->Send({AudioEvent::Type::HearStep, uint8_t((i / 64) & 7), 0, 0.0f});
        if (i % 64 == 9) c->Send({AudioEvent::Type::HearLock, uint8_t((i / 64) & 7), uint8_t(i / 64 % 16), 0.3f});
        c->SendMidi({i % 3 ? AudioEvent::Type::NoteOn : AudioEvent::Type::NoteOff, uint8_t(i & 7), uint8_t(40 + i % 12), 0.7f});
        c->SendMidi({AudioEvent::Type::PitchBend, uint8_t(i & 7), 0, float(i % 5) - 2.0f});
        if (i % 256 == 128) {
            c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
        }
        for (int t = 0; t < kNumTracks; ++t) {
            c->Send({AudioEvent::Type::Param, uint8_t(t), uint8_t(i & 7), float(i % 100) / 99.0f});
            c->Send({i & 1 ? AudioEvent::Type::NoteOff : AudioEvent::Type::NoteOn, uint8_t(t), uint8_t(30 + i % 60), 1.0f});
            c->Send({AudioEvent::Type::ScopeTrack, uint8_t(i >> 4 & 7), 0, 0});
            c->Send({AudioEvent::Type::TrackLevel, uint8_t(t), 0, float(i % 41) / 40.0f});
            c->Send({AudioEvent::Type::TrackPan, uint8_t(t), 0, float(i % 37) / 36.0f});
            c->Send({AudioEvent::Type::TrackSendB, uint8_t(t), 0, float(i % 29) / 28.0f});
            c->Send({AudioEvent::Type::Fx, 0, uint8_t((i * 8 + t) % kNumFxParams), float(i % 31) / 30.0f});
            c->Send({AudioEvent::Type::Mute, uint8_t(t), 0, float(i >> 6 & 1)});
        }
        guard = true;
        c->Process(out, kAudioFrames);
        guard = false;
    }
    c->DrainRetired();
    CHECK(heapCalls == 0, "%d heap calls on the audio thread", heapCalls);
}

static void TestEngineSwapThreaded() {
    Core c = std::make_unique<AudioCore>();
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::DaisyVa, 0, p);
    params[kDecay] = 1.0f;

    std::atomic<bool> running{true};
    std::thread audio([&] {
        EnableFlushToZero();
        float out[kAudioFrames * 2];
        while (running.load(std::memory_order_relaxed)) {
            c->Process(out, kAudioFrames);
            for (float v : out) CHECK(std::isfinite(v) && std::fabs(v) <= 1.0f);
        }
    });

    int destroyed = 0;
    int swapsStarted = 0;
    for (int i = 0; i < 400; ++i) {
        const int t = i % kNumTracks;
        c->Send({AudioEvent::Type::NoteOn, uint8_t(t), uint8_t(45 + t * 3), 0.8f});
        while (c->SwapInFlight(t)) {
            c->DrainRetired();
            std::this_thread::yield();
        }
        const bool ok = (i / kNumTracks) & 1 ? c->BeginSwap<DaisyVoice>(t, params)
                                             : c->BeginSwap<TestToneVoice>(t, params, &destroyed, 660.0f);
        if (ok) ++swapsStarted;
        c->DrainRetired();
    }
    while (true) {
        c->DrainRetired();
        bool any = false;
        for (int t = 0; t < kNumTracks; ++t) any |= c->SwapInFlight(t);
        if (!any) break;
        std::this_thread::yield();
    }
    running.store(false, std::memory_order_relaxed);
    audio.join();
    c->DrainRetired();
    CHECK(swapsStarted == 400);
    CHECK(destroyed == 200, "expected 200 TestToneVoice destructions, got %d", destroyed);
}

static void TestPlaits() {
    auto makePlaits = [](int model, float decay = 0.55f) {
        Core c = std::make_unique<AudioCore>();
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::Plaits, 0, p);
        params[0] = float(model) / float(kNumPlaitsModels - 1);
        params[kCutoff] = 1.0f;
        params[kReso] = 0.0f;
        params[kDecay] = decay;
        CHECK(c->SwapEngine(0, EngineId::Plaits, params));
        Render(*c, kAudioFrames);
        CHECK(c->DrainRetired() == 1);
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
        return c;
    };

    // Silent before the first note.
    {
        Core c = makePlaits(8);
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "Plaits must be silent before the first note");
    }

    // Pitch accuracy on VA (model 8): catches missing kCorrectedSampleRate = 48000 patch (-4.6 ct).
    for (int note : {45, 57, 69}) {
        Core c = makePlaits(8, 1.0f);
        Param(*c, 0, 1, 0.5f);  // harmonics = 0.5 is exact unison in Plaits' VA engine
        Param(*c, 0, 2, 0.5f);
        Param(*c, 0, 3, 0.5f);
        Note(*c, 0, note, true);
        const double expected = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const double cents = 1200.0 * std::log2(MeasureHz(Render(*c, 24000), expected) / expected);
        CHECK(std::fabs(cents) < 2.0, "Plaits note %d is %.2f cents off", note, cents);
    }

    // All 24 Plaits models must produce finite, bounded, non-silent audio.
    for (int m = 0; m < kNumPlaitsModels; ++m) {
        Core c = makePlaits(m, 0.6f);
        Note(*c, 0, 48, true, 0.85f);
        const float peak = Peak(Render(*c, 9600));
        CHECK(peak > 0.01f && peak <= 1.0f, "Plaits model %d (%s) peak %f", m, PlaitsModelName(m), double(peak));
    }

    // HOLD sustains while held and dies away cleanly on NoteOff.
    {
        Core c = makePlaits(8, 1.0f);
        Note(*c, 0, 48, true);
        Render(*c, 48000 * 2);
        CHECK(Peak(Render(*c, 4800)) > 0.05f, "Plaits HOLD must sustain");
        Note(*c, 0, 48, false);
        Render(*c, 48000);
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "Plaits must stop after release");
        CHECK((c->ReadSnapshot().activeVoices & 1) == 0, "Plaits active voice flag must clear");
    }

    // Muting while silent must not leak.
    {
        Core c = makePlaits(8, 0.6f);
        c->Send({AudioEvent::Type::Mute, 0, 0, 1.0f});
        Note(*c, 0, 48, true);
        CHECK(Peak(Render(*c, 9600)) == 0.0f, "muted Plaits track must not leak");
    }
}

// The 6-OP models show the name of the patch that HARMONICS picks.
static void TestSixOpNames() {
    char name[11];
    CHECK(!SixOpPatchName(0, 0.5f, name) && !SixOpPatchName(5, 0.5f, name));
    for (int model = 2; model <= 4; ++model) {
        std::vector<std::string> seen;
        for (int i = 0; i < kSixOpPatches; ++i) {
            CHECK(SixOpPatchName(model, (float(i) + 0.5f) / (1.02f * kSixOpPatches), name));
            CHECK(name[0] != 0 && std::strlen(name) <= 10, "model %d patch %d", model, i);
            seen.push_back(name);
        }
        CHECK(SixOpPatchName(model, 0.0f, name) && name == seen.front());
        CHECK(SixOpPatchName(model, 1.0f, name) && name == seen.back());
        std::printf("  6-OP %c: %s ... %s\n", 'A' + model - 2, seen.front().c_str(), seen.back().c_str());
    }
}

// CHIPTUNE notes end: by themselves after DECAY, and with HOLD when they are let go.
static void TestChiptuneEnds() {
    const float chiptune = 7.0f / 23.0f;
    for (float decay : {0.0f, 0.3f, 1.0f}) {
        for (float timbre : {0.1f, 0.5f, 0.9f}) {
            Core c = std::make_unique<AudioCore>();
            const float params[kNumParams] = {chiptune, 0.4f, timbre, 0.4f, 1.0f, 0.0f, decay, 0.0f};
            CHECK(c->SwapEngine(0, EngineId::Plaits, params));
            for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
            Render(*c, 4800);
            Note(*c, 0, 48, true);
            const double played = Rms(Render(*c, 4800));
            CHECK(played > 0.01, "decay %.1f is silent", double(decay));
            const double later = Rms(Render(*c, 4800));
            if (decay == 1.0f) CHECK(later > 0.3 * played, "HOLD must sustain");
            Note(*c, 0, 48, false);
            Render(*c, 96000);
            CHECK(Rms(Render(*c, 4800)) < 0.001, "decay %.1f timbre %.1f still sounds", double(decay), double(timbre));
        }
    }
}

// Every drum on its own: heard, never wild and over in the end, as designed and with everything turned either way.
static void TestDrumModels() {
    for (int model = 1; model < kNumDrumModels; ++model) {
        for (int turned = 0; turned < 3; ++turned) {  // noise peaks a little differently with every hit
            const float v = turned == 0 ? 0.5f : turned == 1 ? 0.0f : 1.0f;
            DrumShape shape;
            shape.semitones = (v - 0.5f) * 88.0f;  // a pad and TUNE at their ends
            shape.decay = shape.tone = shape.punch = v;
            shape.drive = turned == 2 ? 1.0f : 0.0f;
            const auto hit = std::make_unique<DrumHit>();
            hit->Start(model, shape, 1.0f, 77u);
            float peak = 0.0f;
            size_t frames = 0;
            bool finite = true;
            for (; hit->Sounding() && frames < size_t(turned == 2 ? 1 : 13) * kSampleRate; frames += kControlFrames) {
                float out[kControlFrames] = {};
                hit->Add(out, kControlFrames);
                for (float x : out) {
                    finite &= x > -8.0f && x < 8.0f;
                    peak = std::max(peak, std::fabs(x));
                }
            }
            CHECK(finite && peak < 2.5f, "%s turned %d peaks at %.2f", DrumModelName(model), turned, double(peak));
            if (turned == 0) CHECK(peak > 0.45f && peak < 1.0f, "%s peaks at %.2f", DrumModelName(model), double(peak));
            if (turned == 1) CHECK(peak > 0.003f, "%s turned down peaks at %.4f", DrumModelName(model), double(peak));
            if (turned != 2) CHECK(!hit->Sounding(), "%s must end", DrumModelName(model));
        }
    }
}

static void TestKit() {
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::Kit, 0, p);
    const auto kit = [&](const EnginePatch* patch = nullptr) {
        Core c = std::make_unique<AudioCore>();
        CHECK(c->SwapEngine(0, EngineId::Kit, params, patch));
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
        Render(*c, 4800);
        CHECK(c->DrainRetired() == 1);
        return c;
    };
    const auto heard = [](AudioCore& c, int note, size_t frames = 9600) {
        Note(c, 0, note, true, 0.9f);
        return Render(c, frames);
    };

    // All 16 pads sound, every octave repeats them, and the track is idle once they are over.
    for (int pad = 0; pad < kKitPads; ++pad) {
        Core c = kit();
        CHECK(Peak(Render(*c, 2400)) == 0.0f);
        const float peak = Peak(heard(*c, kKitFirstNote + pad, 960));
        CHECK(peak > 0.03f && peak < 1.0f, "%s peaks at %f", KitPadName(pad), double(peak));
        CHECK((c->ReadSnapshot().activeVoices & 1) != 0);
        Render(*c, 6 * kSampleRate);
        CHECK(Peak(Render(*c, 4800)) == 0.0f && (c->ReadSnapshot().activeVoices & 1) == 0, "%s", KitPadName(pad));
        CHECK(KitPadOf(kKitFirstNote + pad) == pad && KitPadOf(kKitFirstNote + pad - 16) == pad);
        CHECK(Peak(heard(*c, kKitFirstNote + pad + 16)) > 0.03f);
    }

    // The closed hat ends the open one, and nothing else does.
    const auto ringing = [&](int then) {
        Core c = kit();
        heard(*c, 46, 2400);
        if (then >= 0) Note(*c, 0, then, true, 0.02f);
        Render(*c, 2400);
        return Rms(Render(*c, 2400));
    };
    CHECK(ringing(42) < 0.1 * ringing(-1) && ringing(37) > 0.8 * ringing(-1));

    // Hits right after each other start without a click: the output never jumps more than a single hit does.
    const auto jump = [](const std::vector<float>& x) {
        float most = 0.0f;
        for (size_t i = 1; i < x.size(); ++i) most = std::max(most, std::fabs(x[i] - x[i - 1]));
        return most;
    };
    {
        Core c = kit();
        std::vector<float> once = heard(*c, 36, 2400), again;
        for (int i = 0; i < 8; ++i) {
            const std::vector<float> more = heard(*c, 36, size_t(700 + 90 * i));
            again.insert(again.end(), more.begin(), more.end());
        }
        CHECK(jump(again) < 1.6f * jump(once), "%f after %f", double(jump(again)), double(jump(once)));
    }

    // The levels on the second page, and silence for a pad that is off.
    const float full = Peak(heard(*kit(), 38));
    params[kEnvAmt + 1] = 0.0f;
    CHECK(Peak(heard(*kit(), 38)) == 0.0f && Peak(heard(*kit(), 36)) > 0.1f);
    params[kEnvAmt + 1] = 1.0f;
    const float raised = Peak(heard(*kit(), 38));
    CHECK(raised > 1.8f * full && raised < 2.2f * full, "%f from %f", double(raised), double(full));
    params[kEnvAmt + 1] = 0.5f;
    EnginePatch patch = DefaultKit();
    patch.bytes[2 * sizeof(KitPad)] = kDrumOff;
    CHECK(Peak(heard(*kit(&patch), 38)) == 0.0f && Peak(heard(*kit(&patch), 36)) > 0.1f);

    // A damaged patch becomes one that can be played. A patch of another engine is not used.
    for (uint8_t& b : patch.bytes) b = 255;
    LimitPatch(patch);
    for (int pad = 0; pad < kKitPads; ++pad) CHECK(PadOf(patch, pad).model < kNumDrumModels);
    Dx7Patch voice;
    CHECK(voice.engine == EngineId::MsfaDx7 && Peak(heard(*kit(&voice), 36)) > 0.1f);
}

// Many tracks with long releases: the quietest tails end early, so that the board keeps up. Held notes stay.
static void TestNotesLimit() {
    float params[kNumParams];
    for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::Poly, 0, p);
    params[2] = 0.0f;  // at once
    params[3] = 0.9f;  // a long release
    EnginePatch patch = DefaultPoly();
    patch.bytes[kPolyWave1] = uint8_t(PolyWave::Saws);
    {
        PolyVoice voice(patch);
        voice.Init(float(kSampleRate));
        for (int p = 0; p < kNumParams; ++p) voice.SetParam(p, params[p]);
        float left[kControlFrames], right[kControlFrames];
        const auto play = [&](int blocks) { while (blocks-- > 0) voice.ProcessStereo(left, right, kControlFrames); };
        const float rest = voice.Load();
        voice.NoteOn(48, 0.9f);
        const float one = voice.Load() - rest;
        CHECK(one > 0.01f && voice.QuietestTail() < 0.0f, "a held note is no tail");
        for (int note : {52, 55, 60}) voice.NoteOn(uint8_t(note), 0.9f);
        play(300);
        voice.NoteOff(48);
        play(600);
        voice.NoteOff(52);
        play(1);
        const float quiet = voice.QuietestTail();
        CHECK(std::fabs(voice.Load() - rest - 4.0f * one) < 1e-4f && quiet > 0.0f);
        voice.EndQuietestTail();  // of 48, which has faded for longer
        CHECK(std::fabs(voice.Load() - rest - 3.0f * one) < 1e-4f && voice.QuietestTail() > quiet);
        voice.EndQuietestTail();
        CHECK(voice.QuietestTail() < 0.0f && std::fabs(voice.Load() - rest - 2.0f * one) < 1e-4f);
        voice.EndQuietestTail();  // nothing left to end
        play(3000);
        CHECK(std::fabs(voice.Load() - rest - 2.0f * one) < 1e-4f, "the held notes stay");
        voice.NoteOn(48, 0.9f);
        CHECK(std::fabs(voice.Load() - rest - 3.0f * one) < 1e-4f, "a voice that was ended plays again");
    }
    const auto tracks = [&](int count) {
        Core c = std::make_unique<AudioCore>();
        for (int t = 0; t < count; ++t) {
            CHECK(c->SwapEngine(t, EngineId::Poly, params, &patch));
            for (int p = 0; p < kNumParams; ++p) Param(*c, t, p, params[p]);
        }
        Render(*c, 4800);
        while (c->DrainRetired() > 0) {}
        return c;
    };
    constexpr int kRoots[4] = {48, 53, 50, 55};
    // Chords of 4 that change, on every track. Says the most that all notes cost, and what they cost at the end.
    const auto chords = [&](AudioCore& c, int count, float& most, size_t period = kAudioFrames) {
        std::vector<float> heard;
        most = 0.0f;
        for (int bar = 0; bar < 6; ++bar)
            for (int part = 0; part < 20; ++part) {
                for (int t = 0; part == 0 && t < count; ++t)
                    for (int i = 0; i < 4; ++i) {
                        if (bar > 0) Note(c, t, kRoots[(bar - 1) % 4] + 4 * i, false);
                        Note(c, t, kRoots[bar % 4] + 4 * i, true);
                    }
                const std::vector<float> now = Render(c, 960, period);
                heard.insert(heard.end(), now.begin(), now.end());
                most = std::max(most, c.NotesLoad());
            }
        return heard;
    };
    float most = 0.0f, alone = 0.0f;
    Core c = tracks(1);
    chords(*c, 1, alone);
    PolyVoice full(patch);
    full.Init(float(kSampleRate));
    for (int i = 0; i < 8; ++i) full.NoteOn(uint8_t(40 + i), 0.9f);
    CHECK(std::fabs(alone - full.Load()) < 1e-4f, "one track may use all its notes: %f of %f", double(alone), double(full.Load()));
    c = tracks(4);
    const std::vector<float> heard = chords(*c, 4, most);
    const float held = 4.0f * (full.Load() - 4.0f * (full.Load() - 0.03f) / 8.0f);
    CHECK(most <= 0.4501f && most >= held - 1e-4f && most > alone, "%f, held notes take %f", double(most), double(held));
    CHECK(Peak(heard) > 0.05f && Peak(heard) <= 1.0f);
    // It counts blocks and not time, so the card's buffer changes nothing.
    float again = 0.0f;
    c = tracks(4);
    CHECK(chords(*c, 4, again, 37) == heard && again == most);
}

static void TestPoly() {
    float params[kNumParams];
    const auto defaults = [&] {
        for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::Poly, 0, p);
        params[2] = 0.0f;  // at once
    };
    defaults();
    const auto poly = [&](const EnginePatch* patch = nullptr) {
        Core c = std::make_unique<AudioCore>();
        CHECK(c->SwapEngine(0, EngineId::Poly, params, patch));
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
        Render(*c, 4800);
        CHECK(c->DrainRetired() == 1 && Peak(Render(*c, 2400)) == 0.0f);
        return c;
    };
    const auto active = [](AudioCore& c) { return (c.ReadSnapshot().activeVoices & 1) != 0; };

    // Every wave is in tune, mono or poly, and silent and idle some time after the key is let go.
    params[kDecay] = 1.0f;
    params[1] = 0.0f;
    for (int wave = 0; wave < int(PolyWave::Count); ++wave) {
        EnginePatch patch = DefaultPoly();
        patch.bytes[kPolyWave1] = patch.bytes[kPolyWave2] = uint8_t(wave);
        patch.bytes[kPolyDrift] = patch.bytes[kPolyEffectMix] = 0;
        patch.bytes[kPolyMode] = uint8_t(wave % int(PolyMode::Count));
        Core c = poly(&patch);
        Note(*c, 0, 57, true);
        Render(*c, 9600);
        const std::vector<float> heard = Render(*c, 48000);
        CHECK(Peak(heard) > 0.03f && Peak(heard) < 1.0f && active(*c), "wave %d peaks at %f", wave, double(Peak(heard)));
        if (wave != int(PolyWave::Noise)) {
            const double hz = MeasureHz(heard, 220.0);
            CHECK(std::fabs(hz - 220.0) < 1.0, "wave %d is at %.2f Hz", wave, hz);
        }
        Note(*c, 0, 57, false);
        Render(*c, 3 * kSampleRate);
        CHECK(Peak(Render(*c, 4800)) == 0.0f && !active(*c), "wave %d", wave);
    }

    // Eight notes sound together, and the ninth takes the place of the first.
    {
        const auto has = [](const std::vector<float>& x, double hz) {  // level of this pitch
            double s = 0.0, c = 0.0;
            for (size_t i = 0; i < x.size(); ++i) {
                s += double(x[i]) * std::sin(2 * 3.14159265358979 * hz * double(i) / kSampleRate);
                c += double(x[i]) * std::cos(2 * 3.14159265358979 * hz * double(i) / kSampleRate);
            }
            return std::sqrt(s * s + c * c) / double(x.size());
        };
        const auto hz = [](int note) { return 440.0 * std::exp2((note - 69) / 12.0); };
        EnginePatch patch = DefaultPoly();
        patch.bytes[kPolyWave1] = patch.bytes[kPolyWave2] = uint8_t(PolyWave::Sine);
        patch.bytes[kPolyDrift] = patch.bytes[kPolyEffectMix] = patch.bytes[kPolyPan] = 0;
        patch.bytes[kPolyWave2] = uint8_t(PolyWave::Saw);
        params[0] = 0.0f;  // only the first
        params[kCutoff] = 1.0f;
        const int notes[9] = {48, 53, 58, 61, 66, 71, 75, 80, 85};
        Core c = poly(&patch);
        for (int i = 0; i < 8; ++i) Note(*c, 0, notes[i], true);
        Render(*c, 4800);
        std::vector<float> heard = Render(*c, 48000);
        for (int i = 0; i < 8; ++i) CHECK(has(heard, hz(notes[i])) > 0.005, "note %d: %f", notes[i], has(heard, hz(notes[i])));
        Note(*c, 0, notes[8], true);
        Render(*c, 4800);
        heard = Render(*c, 48000);
        CHECK(has(heard, hz(notes[8])) > 0.005 && has(heard, hz(notes[0])) < 0.2 * has(heard, hz(notes[8])), "%f and %f",
              has(heard, hz(notes[8])), has(heard, hz(notes[0])));
        CHECK(c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f}));
        Render(*c, 48000);
        CHECK(Peak(Render(*c, 4800)) == 0.0f && !active(*c), "PANIC silences held notes");
        // One key can play a chord.
        patch.bytes[kPolyChord1] = 128 + 7;
        c = poly(&patch);
        Note(*c, 0, 48, true);
        Render(*c, 4800);
        heard = Render(*c, 48000);
        CHECK(has(heard, hz(48)) > 0.01 && has(heard, hz(55)) > 0.01);
        params[0] = 0.5f;
        patch.bytes[kPolyWave2] = uint8_t(PolyWave::Sine);
        // Two equal waves in tune add up on every note. They must not cancel each other on some.
        patch.bytes[kPolyChord1] = 128;
        c = poly(&patch);
        double least = 1.0, most = 0.0;
        for (int i = 0; i < 12; ++i) {
            Note(*c, 0, 60, true);
            Render(*c, 4800);
            const double level = has(Render(*c, 9600), hz(60));
            least = std::min(least, level), most = std::max(most, level);
            Note(*c, 0, 60, false);
            Render(*c, 48000);
        }
        CHECK(least > 0.9 * most, "%f to %f", least, most);
        defaults();
    }

}

// Whatever a file says, it plays: no patch may crash, run away or stay loud for ever.
static void TestRandomPatches() {
    uint32_t seed = 7;
    const auto random = [&seed] { return uint8_t((seed = seed * 1664525u + 1013904223u) >> 24); };
    for (int i = 0; i < 240; ++i) {
        EnginePatch patch;
        patch.engine = i % 4 < 2 ? EngineId::Poly : i % 4 == 2 ? EngineId::DaisyVa : EngineId::Plaits;
        for (uint8_t& b : patch.bytes) b = i < 4 ? 255 : i % 8 < 4 ? random() : uint8_t(random() < 80 ? random() : 0);
        if (patch.engine == EngineId::Poly) {
            for (int field : {kPolyMode, kPolyWave1, kPolyWave2, kPolyFilter, kPolySubWave, kPolyLfoWave, kPolyEffect})
                patch.bytes[field] &= i > 3 ? 7 : 255;
        } else {
            for (int field : {kToneFilter, kToneLfoWave, kToneEffect}) patch.bytes[field] &= i > 3 ? 7 : 255;
            patch.bytes[kToneRelease] /= 2;
        }
        LimitPatch(patch);
        float params[kNumParams];
        for (float& p : params) p = float(random()) / 255.0f;
        if (patch.engine == EngineId::Poly) params[3] *= 0.5f;
        params[kFxSend] = 0.0f;  // the effect has a tail of its own
        Core c = std::make_unique<AudioCore>();
        CHECK(c->SwapEngine(0, patch.engine, params, &patch));
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
        Render(*c, 2400);
        for (int note : {30, 60, 90, 110}) Note(*c, 0, note, true);
        Render(*c, 7200);
        for (float x : Render(*c, 7200)) CHECK(x >= -1.0f && x <= 1.0f, "patch %d", i);
        for (int note : {30, 60, 90, 110}) Note(*c, 0, note, false);
        Render(*c, 48000);
        CHECK(Peak(Render(*c, 4800)) < 0.001f, "patch %d is still at %f", i, double(Peak(Render(*c, 480))));
    }
}

// DAISY VA and PLAITS with a patch: in tune, ending with the key, and moved by each part of the patch.
static void TestTone() {
    for (EngineId engine : {EngineId::DaisyVa, EngineId::Plaits}) {
        const auto play = [&](const EnginePatch* patch, float decay = 1.0f, float envAmt = 0.0f, float glide = 0.0f) {
            float params[kNumParams];
            for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(engine, 0, p);
            params[kShape] = engine == EngineId::Plaits ? 8.0f / float(kNumPlaitsModels - 1) : params[kShape];
            if (engine == EngineId::DaisyVa) params[kDetune] = 0.0f;
            params[kDecay] = decay, params[kEnvAmt] = envAmt, params[kGlide] = glide;
            Core c = std::make_unique<AudioCore>();
            CHECK(c->SwapEngine(0, engine, params, patch));
            for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
            Render(*c, 4800);
            CHECK(c->DrainRetired() == 1 && Peak(Render(*c, 2400)) == 0.0f);
            Note(*c, 0, 57, true);
            return c;
        };
        const char* const name = EngineName(engine);
        EnginePatch patch = DefaultTone(engine);
        Core c = play(&patch);
        std::vector<float> plain = Render(*c, 48000);
        const double hz = engine == EngineId::DaisyVa ? MeasureHz(plain, 220.0) : 220.0;  // both of its waves differ
        CHECK(std::fabs(hz - 220.0) < 1.0 && Peak(plain) > 0.05f && Peak(plain) < 1.0f, "%s %.2f Hz, %f", name, hz, double(Peak(plain)));
        Note(*c, 0, 57, false);
        Render(*c, 48000);
        CHECK(Peak(Render(*c, 4800)) == 0.0f && (c->ReadSnapshot().activeVoices & 1) == 0, "%s ends", name);

        const auto with = [&](int field, int value, int field2 = kNumToneFields, int value2 = 0) {
            EnginePatch other = DefaultTone(engine);
            other.bytes[field] = uint8_t(value);
            other.bytes[field2] = uint8_t(value2);
            Core core = play(&other);
            return Render(*core, 48000);
        };
        const std::vector<float> slow = with(kToneAttack, 200);
        CHECK(Rms({slow.begin(), slow.begin() + 2400}) < 0.1 * Rms({plain.begin(), plain.begin() + 2400}), "%s attack", name);
        for (int field : {kToneTranspose, kToneLfo1, kToneLfo2, kToneLfo3, kToneEnv1, kToneEnv2, kToneEnv3, kTonePitch})
            CHECK(with(field, 180, field < kToneEnv1 && field >= kToneLfo1 ? int(kToneLfoRate) : int(kToneModDecay), 150) != plain, "%s field %d", name, field);
        for (int field : {kToneLfoPitch, kToneLfoCutoff, kToneLfoAmp}) CHECK(with(field, 200, kToneLfoRate, 180) != plain, "%s field %d", name, field);
        for (int field : {kToneFilter, kToneDrive, kToneHeat, kToneCrush, kToneHighPass})
            CHECK(with(field, field == kToneFilter ? 3 : 150) != plain, "%s field %d", name, field);
        CHECK(with(kToneEffect, int(PolyEffect::Ensemble), kToneEffectMix, 200) != plain, "%s effect", name);
        // The knobs of the second page work with a patch and without one.
        for (const EnginePatch* p : {(const EnginePatch*)&patch, (const EnginePatch*)nullptr}) {
            const std::vector<float> closed = Render(*play(p, 0.9f), 9600);
            CHECK(Render(*play(p, 0.9f, 0.9f), 9600) != closed, "%s ENV AMT", name);
        }
    }
}

static void TestDaisyDrum() {
    auto makeDrum = []() {
        Core c = std::make_unique<AudioCore>();
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::DaisyDrum, 0, p);
        params[kCutoff] = 1.0f;
        params[kReso] = 0.0f;
        CHECK(c->SwapEngine(0, EngineId::DaisyDrum, params));
        Render(*c, kAudioFrames);
        CHECK(c->DrainRetired() == 1);
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
        return c;
    };

    // Silent before any trigger.
    {
        Core c = makeDrum();
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "DaisyDrum must be silent before the first note");
    }

    // Kick (C2=36), snare (D2=38), closed hat (F#2=42), open hat (A#2=46) all sound and decay to idle.
    for (int note : {36, 38, 42, 46}) {
        Core c = makeDrum();
        Note(*c, 0, note, true, 0.9f);
        const float peak = Peak(Render(*c, 4800));
        CHECK(peak > 0.05f && peak <= 1.0f, "DaisyDrum note %d peak %f", note, double(peak));
        Render(*c, 48000 * 3);
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "DaisyDrum note %d must decay to silence", note);
        CHECK((c->ReadSnapshot().activeVoices & 1) == 0, "DaisyDrum active voice flag must clear after note %d", note);
    }

    // The kick has a body, not just a click: at the default DECAY it still rings after 150 ms.
    {
        Core c = makeDrum();
        Note(*c, 0, 36, true, 0.9f);
        const float hit = Peak(Render(*c, 2400));
        Render(*c, 4800);
        const float body = Peak(Render(*c, 2400));
        CHECK(body > hit * 0.1f, "kick must ring on (hit %f, after 150 ms %f)", double(hit), double(body));
    }

    // The same for the closed hat: a short tick, but not one that is over in a few milliseconds.
    {
        Core c = makeDrum();
        Note(*c, 0, 42, true, 0.9f);
        const float hit = Peak(Render(*c, 960));
        Render(*c, 480);
        const float tail = Peak(Render(*c, 480));
        CHECK(tail > hit * 0.05f, "closed hat must last (hit %f, after 30 ms %f)", double(hit), double(tail));
    }

    // Panic cuts even the longest open hat.
    {
        Core c = makeDrum();
        Param(*c, 0, 1, 1.0f);
        Note(*c, 0, 46, true, 1.0f);
        Render(*c, 4800);
        c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
        Render(*c, 9600);
        CHECK(Peak(Render(*c, 4800)) < 0.001f, "panic must silence the open hat");
    }

    // Panic cuts even the longest kick.
    {
        Core c = makeDrum();
        Param(*c, 0, 1, 1.0f);
        Note(*c, 0, 36, true, 1.0f);
        Render(*c, 4800);
        c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
        Render(*c, 9600);
        CHECK(Peak(Render(*c, 4800)) < 0.001f, "panic must silence the kick");
    }

    // Closed hi-hat chokes a ringing open hi-hat quickly.
    {
        Core cOpen = makeDrum();
        Param(*cOpen, 0, 1, 0.95f);  // long decay
        Note(*cOpen, 0, 46, true, 0.9f);
        Render(*cOpen, 2400);
        const float openTail = Peak(Render(*cOpen, 24000));

        Core cChoked = makeDrum();
        Param(*cChoked, 0, 1, 0.95f);
        Note(*cChoked, 0, 46, true, 0.9f);
        Render(*cChoked, 2400);
        Param(*cChoked, 0, 1, 0.05f);  // tight closed hat
        Note(*cChoked, 0, 42, true, 0.9f);
        Render(*cChoked, 4800);
        const float chokedTail = Peak(Render(*cChoked, 19200));
        CHECK(openTail > 0.05f && chokedTail < openTail * 0.25f,
              "closed hat must choke open hat (open %f, choked %f)", double(openTail), double(chokedTail));
    }

    // Simultaneous kit hit (kick + snare + hat) stays finite and bounded.
    {
        Core c = makeDrum();
        Note(*c, 0, 36, true, 1.0f);
        Note(*c, 0, 38, true, 1.0f);
        Note(*c, 0, 46, true, 1.0f);
        const float peak = Peak(Render(*c, 9600));
        CHECK(peak > 0.1f && peak <= 1.0f, "simultaneous kit peak %f", double(peak));
    }
}

// A switch that is handed over early takes place at its step, and holds until the pattern itself arrives.
static void TestPatternSwitch() {
    const auto state = std::make_unique<PatternState>();
    PatternState& pat = *state;
    pat.playing = true;
    pat.bpm = 120.0f;  // 6000 frames per step
    for (SeqTrackPattern& track : pat.tracks) track = {};
    const auto fill = [](SeqTrackPattern& track, uint8_t note) {
        for (SeqStep& s : track.steps) s = {}, s.active = true, s.note = note;
    };
    fill(pat.tracks[0], 40), fill(pat.tracks[1], 50);
    const auto nextMemory = std::make_unique<PatternSwitch>();
    PatternSwitch& next = *nextMemory;
    Sequencer seq;
    // Plays up to the end of a step, and returns the notes of the two tracks at that step.
    const auto play = [&](uint32_t step) {
        int notes[2] = {};
        do {
            for (int block = 0; block < 375; ++block)
                seq.AdvanceBlock(pat, next, kControlFrames, [&](const Sequencer::Trigger& tr) {
                    CHECK(tr.track < 2);
                    if (tr.noteOn) notes[tr.track] = tr.note;
                });
        } while (seq.StepCount() < step);
        CHECK(seq.StepCount() == step);
        return notes[0] * 100 + notes[1];
    };
    CHECK(play(0) == 4050);
    next.id = 1, next.atStep = 4, next.trackMask = 1;
    fill(next.tracks[0], 60);
    CHECK(play(3) == 4050 && seq.SwitchedId() == 0);
    CHECK(play(4) == 6050 && seq.SwitchedId() == 1, "exactly at its step, and only this track");
    CHECK(play(7) == 6050, "until the pattern arrives");
    fill(pat.tracks[0], 60), pat.switchId = 1;
    CHECK(play(8) == 6050);
    fill(pat.tracks[0], 61);
    CHECK(play(9) == 6150, "then edits count again");
    // Taken back in time.
    next.id = 2, next.atStep = 12;
    CHECK(play(11) == 6150);
    next.id = 3, next.atStep = UINT32_MAX;
    CHECK(play(13) == 6150 && seq.SwitchedId() == 1);
    // Too late for its step, so at the next one.
    next.id = 4, next.atStep = 12, next.trackMask = 2;
    fill(next.tracks[1], 70);
    CHECK(play(14) == 6170 && seq.SwitchedId() == 4);
    pat.tracks[1] = next.tracks[1], pat.switchId = 4;
    // Started again: the steps count from 0, and the switch waits for its own.
    next.id = 5, next.atStep = 2, next.trackMask = 3;
    fill(next.tracks[0], 80), fill(next.tracks[1], 90);
    ++pat.restartCounter;
    CHECK(play(0) == 6170 && play(1) == 6170 && play(2) == 8090);
}

// Notes from a sixteenth of a step up to several bars, and everything that ends one early.
static void TestLongNotes() {
    constexpr int kStepBlocks = 375;  // at 120 BPM
    const auto state = std::make_unique<PatternState>();
    const auto nextMemory = std::make_unique<PatternSwitch>();
    PatternState& pat = *state;
    PatternSwitch& next = *nextMemory;
    std::unique_ptr<Sequencer> seq;
    int block = 0, held = 0;
    std::vector<int> on, off;  // the blocks in which notes start and end
    const auto play = [&](int blocks) {
        for (const int end = block + blocks; block < end; ++block)
            seq->AdvanceBlock(pat, next, kControlFrames, [&](const Sequencer::Trigger& tr) {
                (tr.noteOn ? on : off).push_back(block);
                held += tr.noteOn ? 1 : -1;
                CHECK(held == 0 || held == 1, "a note must end before the next one starts");
            });
    };
    const auto start = [&](int gate) {
        pat = {}, next = {};
        for (SeqTrackPattern& track : pat.tracks) track = {}, track.overlap = false;
        for (SeqTrackPattern& track : next.tracks) track.overlap = false;
        pat.playing = true;
        pat.bpm = 120.0f;
        pat.tracks[0].steps[0].active = true;
        pat.tracks[0].steps[0].gate = uint16_t(gate);
        seq = std::make_unique<Sequencer>();
        block = held = 0;
        on.clear(), off.clear();
    };
    const auto about = [](int a, int b) { return std::abs(a - b) <= 1; };

    for (int gate : {1, 8, 16, 40, 160, 255}) {
        start(gate);
        play(16 * kStepBlocks);
        CHECK(on.size() == 1 && off.size() == 1 && about(off[0] - on[0], gate * kStepBlocks / 16), "gate %d", gate);
    }
    // Longer than the pattern: it lasts until its step comes round again.
    start(kMaxGate);
    play(33 * kStepBlocks);
    CHECK(on.size() == 3 && off.size() == 2 && off[0] == on[1] && off[1] == on[2]);
    // Unless that step does not play, and then the whole length counts.
    start(20 * kGateUnits);
    pat.tracks[0].steps[0].condA = 1, pat.tracks[0].steps[0].condB = 2;
    play(32 * kStepBlocks);
    CHECK(on.size() == 1 && off.size() == 1 && about(off[0], 20 * kStepBlocks));
    // It is counted in steps, also when the tempo changes in the middle.
    start(8 * kGateUnits);
    play(4 * kStepBlocks);
    pat.bpm = 60.0f;
    play(9 * kStepBlocks);
    CHECK(off.size() == 1 && about(off[0], 12 * kStepBlocks));
    // The next note ends it.
    start(kMaxGate);
    pat.tracks[0].steps[3].active = true;
    play(4 * kStepBlocks);
    CHECK(on.size() == 2 && off.size() >= 1 && off[0] == on[1] && about(on[1], 3 * kStepBlocks));

    // Edits that leave the step alone do not end it. The others do, at once.
    const auto cut = [&](const char* what, bool ends, auto change) {
        start(kMaxGate);
        play(2 * kStepBlocks + 10);
        change();
        const int at = block;
        play(2);
        CHECK(on.size() >= 1 && (ends ? !off.empty() && off[0] == at : off.empty()), "%s", what);
    };
    cut("another step", false, [&] { pat.tracks[0].steps[9].velocity = 3; });
    cut("its own velocity", false, [&] { pat.tracks[0].steps[0].velocity = 3; });
    cut("cleared", true, [&] { pat.tracks[0].steps[0].active = false; });
    cut("another pattern", true, [&] { ++pat.source[0]; });
    cut("another track's pattern", false, [&] { ++pat.source[1]; });
    cut("stop", true, [&] { pat.playing = false; });
    cut("restart", true, [&] { ++pat.restartCounter; });
    start(kMaxGate);
    pat.tracks[0].steps[0].active = false, pat.tracks[0].steps[5].active = true;
    play(6 * kStepBlocks);
    pat.tracks[0].length = 4;
    play(1);
    CHECK(on.size() == 1 && off.size() == 1, "beyond the end of the pattern");

    // A planned switch ends it exactly at its step, and the pattern's arrival afterwards ends nothing.
    start(kMaxGate);
    next.id = 1, next.atStep = 4, next.trackMask = 1, next.source[0] = 1;
    next.tracks[0].steps[4].active = true, next.tracks[0].steps[4].gate = kMaxGate;
    play(4 * kStepBlocks + 10);
    CHECK(on.size() == 2 && off.size() == 1 && off[0] == on[1] && about(on[1], 4 * kStepBlocks));
    pat.tracks[0] = next.tracks[0], pat.source[0] = 1, pat.switchId = 1;
    play(kStepBlocks);
    CHECK(on.size() == 2 && off.size() == 1);
    start(kMaxGate);
    next.id = 1, next.atStep = 4, next.trackMask = 2, next.source[1] = 1;
    play(5 * kStepBlocks);
    CHECK(on.size() == 1 && off.empty(), "a switch of another track");

    // The knob reaches every position, and a length between two of them goes to a neighbour.
    int last = 0;
    for (int i = 0; i < kGatePositions; ++i) {
        CHECK(GateAt(i) > last && GatePosition(GateAt(i)) == i, "position %d", i);
        last = GateAt(i);
    }
    CHECK(GateAt(0) == 1 && GateAt(15) == kGateUnits && last == kMaxGate);
    for (int gate = 1; gate <= kMaxGate; ++gate)
        CHECK(std::abs(GateAt(GatePosition(gate)) - gate) <= (gate < 64 ? 2 : 8), "gate %d", gate);
}

static bool SameStep(const SeqStep& a, const SeqStep& b) {
    for (int slot = 0; slot < kNumLockSlots; ++slot) {
        const StepLock *x = FindLock(a, slot), *y = FindLock(b, slot);
        if (!x != !y || (x && x->value != y->value)) return false;
    }
    return a.active == b.active && SameNotes(a, b) && a.prob == b.prob &&
           a.condA == b.condA && a.condB == b.condB && a.ratchet == b.ratchet && a.trick == b.trick;
}

static void TestDoublePattern() {
    SeqTrackPattern p{};
    p.length = 5;
    for (int s = 0; s < kSeqSteps; ++s) p.steps[s].note = uint8_t(s);
    p.steps[1].active = p.steps[4].active = true, p.steps[4].gate = 40;
    SetLock(p.steps[1], kCutoff, 0.5f);
    CHECK(DoublePattern(p) && p.length == 10);
    for (int s = 0; s < 5; ++s) CHECK(SameStep(p.steps[s + 5], p.steps[s]) && p.steps[s].note == s, "step %d", s);
    CHECK(p.steps[9].active && p.steps[9].gate == 40 && FindLock(p.steps[6], kCutoff) && p.steps[10].note == 10);
    CHECK(DoublePattern(p) && DoublePattern(p) && p.length == 40);
    const auto before = std::make_unique<SeqTrackPattern>(p);
    CHECK(!DoublePattern(p) && p.length == 40 && SameStep(p.steps[63], before->steps[63]), "80 steps are too many");

    // A Euclidean pattern stays one, so that turning its knobs goes on from there.
    for (int length : {7, 16, 32})
        for (int k = 0; k <= length; ++k)
            for (int rotate : {0, 3, 15, 31}) {
                SeqTrackPattern euclid{};
                euclid.length = uint8_t(length), euclid.euclidK = uint8_t(k), euclid.euclidRotate = uint8_t(rotate);
                ApplyEuclidean(euclid);
                CHECK(DoublePattern(euclid));
                SeqTrackPattern again = euclid;
                ApplyEuclidean(again);
                for (int s = 0; s < kSeqSteps; ++s)
                    CHECK(again.steps[s].active == euclid.steps[s].active, "E(%d,%d) + %d, step %d", k, length, rotate, s);
            }
}

static void TestSequencer() {
    // Silent when stopped.
    {
        Core c = std::make_unique<AudioCore>();
        PatternState pat{};
        InitDefaultPatterns(pat);
        pat.playing = false;
        c->SetPattern(pat);
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "sequencer must stay silent when stopped");
    }

    // Exact 16th-note timing at 124 BPM (5806.45 samples/step) with zero drift over the longest pattern.
    {
        Sequencer seq;
        PatternState pat{};
        pat.bpm = 124.0f;
        pat.swing = 0.0f;
        pat.playing = true;
        for (int s = 0; s < kSeqSteps; ++s) {
            pat.tracks[0].steps[s].active = true;
            pat.tracks[0].steps[s].note = uint8_t(48 + s);
            pat.tracks[0].steps[s].gate = 4;
        }
        pat.tracks[0].length = kSeqSteps;
        const double stepSamples = double(kSampleRate) * 60.0 / (124.0 * 4.0);
        int onsets[kSeqSteps] = {};
        int onsetCount = 0;
        for (int sample = 0; sample < 400000 && onsetCount < kSeqSteps; sample += int(kControlFrames)) {
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn && tr.track == 0 && onsetCount < kSeqSteps) onsets[onsetCount++] = sample;
            });
        }
        CHECK(onsetCount == kSeqSteps, "expected %d step onsets, got %d", kSeqSteps, onsetCount);
        for (int s = 0; s < kSeqSteps; ++s) {
            const double expected = double(s) * stepSamples;
            CHECK(std::fabs(double(onsets[s]) - expected) <= double(kControlFrames),
                  "step %d fired at %d, expected %.1f", s, onsets[s], expected);
        }
    }

    // Conditions count passes of the whole pattern, and the last step belongs to it.
    {
        Sequencer seq;
        PatternState pat{};
        pat.bpm = 200.0f;
        pat.playing = true;
        pat.tracks[0].length = kSeqSteps;
        SeqStep& last = pat.tracks[0].steps[kSeqSteps - 1];
        last.active = true, last.condA = 2, last.condB = 2;
        std::vector<uint32_t> hits;
        while (seq.StepCount() < 4 * kSeqSteps)
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn) hits.push_back(seq.StepCount());
            });
        CHECK(hits.size() == 2 && hits[0] == 2 * kSeqSteps - 1 && hits[1] == 4 * kSeqSteps - 1, "%d hits", int(hits.size()));

        SeqTrackPattern euc{};
        euc.length = kSeqSteps, euc.euclidK = 21, euc.euclidRotate = kSeqSteps - 1;
        ApplyEuclidean(euc);
        int active = 0;
        for (const SeqStep& s : euc.steps) active += s.active;
        CHECK(active == 21);
    }

    // Swing delays odd steps (1, 3, ...) without shifting even steps.
    {
        Sequencer seq;
        PatternState pat{};
        pat.bpm = 120.0f;  // 6000 samples/step exact
        pat.swing = 0.50f;
        pat.playing = true;
        for (int s = 0; s < 4; ++s) pat.tracks[0].steps[s].active = true;
        int onsets[4] = {};
        int n = 0;
        for (int sample = 0; sample < 30000 && n < 4; sample += int(kControlFrames)) {
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn && tr.track == 0 && n < 4) onsets[n++] = sample;
            });
        }
        CHECK(n == 4);
        CHECK(std::fabs(double(onsets[0]) - 0.0) <= double(kControlFrames));
        CHECK(std::fabs(double(onsets[1]) - 7500.0) <= double(kControlFrames), "swung step 1 at %d", onsets[1]);
        CHECK(std::fabs(double(onsets[2]) - 12000.0) <= double(kControlFrames), "even step 2 at %d", onsets[2]);
        CHECK(std::fabs(double(onsets[3]) - 19500.0) <= double(kControlFrames), "swung step 3 at %d", onsets[3]);
    }

    // Polymetric track lengths (4 vs 5) wrap independently and Euclidean distributes K pulses.
    {
        SeqTrackPattern euc{};
        euc.length = 16;
        euc.euclidK = 5;
        euc.euclidRotate = 2;
        ApplyEuclidean(euc);
        int active = 0;
        for (int i = 0; i < kSeqSteps; ++i) active += euc.steps[i].active ? 1 : 0;
        CHECK(active == 5, "Euclidean E(5,16) must have 5 active steps, got %d", active);

        Sequencer seq;
        PatternState pat{};
        pat.bpm = 200.0f;
        pat.playing = true;
        pat.tracks[0].length = 4;
        pat.tracks[0].steps[0].active = true;
        pat.tracks[1].length = 5;
        pat.tracks[1].steps[0].active = true;
        int t0Hits = 0, t1Hits = 0;
        for (int b = 0; b < 5000; ++b) {
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn && tr.track == 0) ++t0Hits;
                if (tr.noteOn && tr.track == 1) ++t1Hits;
            });
            if (seq.StepCount() >= 20) break;
        }
        CHECK(t0Hits == 6 && t1Hits == 5, "polymetric hits t0=%d t1=%d", t0Hits, t1Hits);

        // Stopping must emit NoteOff for active notes.
        int offs = 0;
        pat.playing = false;
        seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
            if (!tr.noteOn) ++offs;
        });
        CHECK(offs >= 1, "stopping sequencer must emit NoteOff");
    }

    // Period-size invariance with sequencer playing (64 vs 128 vs 333 frames).
    auto renderSeq = [](size_t period) {
        Core c = std::make_unique<AudioCore>();
        PatternState pat{};
        InitDefaultPatterns(pat);
        pat.playing = true;
        c->SetPattern(pat);
        std::vector<float> out(9600 * 2);
        for (size_t at = 0; at < 9600;) {
            const size_t n = std::min(period, size_t(9600) - at);
            c->Process(out.data() + at * 2, n);
            at += n;
        }
        return out;
    };
    const auto a = renderSeq(64), b = renderSeq(128), d = renderSeq(333);
    CHECK(Peak(a) > 0.05f, "sequencer output must be audible");
    CHECK(a == b && b == d, "sequencer audio must not depend on sound-card period size");
}

// Tracks that follow change to the next key exactly on its step. A note that started before ends as it began.
static void TestFollow() {
    Sequencer seq;
    PatternState pat;
    pat.playing = true;
    for (int t : {0, 1})
        for (int s : {3, 4}) {
            pat.tracks[t].steps[s].active = true;
            pat.tracks[t].steps[s].note = 48;
            pat.tracks[t].steps[s].gate = 16;
        }
    pat.brain = {0x02, {0, ScaleId::Minor, 0}, {0, ScaleId::Minor, 3}, 4};
    std::vector<int> played[2];
    for (int i = 0; i < 3000; ++i)
        seq.AdvanceBlock(pat, kControlFrames,
                         [&](const Sequencer::Trigger& tr) { played[tr.track].push_back(tr.noteOn ? tr.note : -tr.note); });
    CHECK((played[0] == std::vector<int>{48, -48, 48, -48}));
    CHECK((played[1] == std::vector<int>{48, -48, 53, -53}));
}

static void TestTricks() {
    SeqTrackPattern trk{};
    trk.length = 8;
    for (int s = 0; s < 8; ++s) trk.steps[s].active = true, trk.steps[s].note = uint8_t(40 + s), trk.steps[s].gate = 4;
    struct Hit {
        int note;
        float velocity;
        bool operator==(const Hit& o) const { return note == o.note; }
    };
    const auto play = [&](const SeqTrackPattern& pattern, int count, BrainKey key = {}) {
        Sequencer seq;
        PatternState pat;
        pat.playing = true;
        pat.bpm = 120.0f;
        pat.tracks[2] = pattern;
        pat.brain.key = key;
        std::vector<Hit> hits;
        int shown = 0;
        while (int(hits.size()) < count) {
            const size_t before = hits.size();
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn && tr.track == 2) hits.push_back({tr.note, tr.velocity});
            });
            if (hits.size() > before && pattern.steps[0].trick == StepTrick::None && key.root == 0) {
                shown = int(seq.StepCount() % 8) + seq.Shift(2);
                CHECK(hits.back().note == 40 + shown, "the screen shows step %d, note %d plays", shown, hits.back().note);
            }
        }
        return hits;
    };
    const auto notes = [&](StepTrick trick, int at, int count) {
        SeqTrackPattern pattern = trk;
        pattern.steps[at].trick = trick;
        std::vector<int> out;
        for (const Hit& hit : play(pattern, count)) out.push_back(hit.note - 40);
        return out;
    };
    CHECK((notes(StepTrick::None, 2, 10) == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 0, 1}));
    // Eight steps later everything starts again, in time with the other tracks.
    CHECK((notes(StepTrick::SkipNext, 2, 10) == std::vector<int>{0, 1, 2, 4, 5, 6, 7, 0, 0, 1}));
    CHECK((notes(StepTrick::ToStart, 2, 10) == std::vector<int>{0, 1, 2, 0, 1, 2, 0, 1, 0, 1}));
    CHECK((notes(StepTrick::TurnBack, 2, 10) == std::vector<int>{0, 1, 2, 1, 0, 7, 6, 5, 0, 1}));

    // The random ones, all on step 1 of a one-step pattern.
    SeqTrackPattern one{};
    one.length = 1;
    one.steps[0].active = true;
    one.steps[0].note = 60;
    one.steps[0].velocity = 100;
    one.steps[0].gate = 4;
    one.steps[0].trick = StepTrick::Octave;
    int counts[3] = {};
    for (const Hit& hit : play(one, 300)) {
        CHECK(hit.note == 48 || hit.note == 60 || hit.note == 72);
        ++counts[hit.note / 12 - 4];
    }
    for (int count : counts) CHECK(count > 60, "%d", count);
    one.steps[0].trick = StepTrick::InKey;
    std::vector<int> seen;
    for (const Hit& hit : play(one, 200, {2, ScaleId::Minor, 0})) {
        CHECK(QuantizeToScale(uint8_t(hit.note), 2, ScaleId::Minor) == hit.note && std::abs(hit.note - 60) < 12, "%d", hit.note);
        if (std::find(seen.begin(), seen.end(), hit.note) == seen.end()) seen.push_back(hit.note);
    }
    CHECK(seen.size() == 7, "%d different notes", int(seen.size()));
    one.steps[0].trick = StepTrick::Loudness;
    float softest = 1.0f, loudest = 0.0f;
    for (const Hit& hit : play(one, 200, {1, ScaleId::Minor, 0})) {
        CHECK(hit.note == 60);
        softest = std::min(softest, hit.velocity), loudest = std::max(loudest, hit.velocity);
    }
    CHECK(softest < 0.55f && softest > 0.4f && loudest == 1.0f, "%f %f", double(softest), double(loudest));
}

// Steps with several notes, and notes that ring on over the next step.
static void TestChords() {
    constexpr int kStepBlocks = 375;  // at 120 BPM
    struct Event {
        int block, note;
        bool on, locks, again;
        float velocity;
    };
    const auto pat = std::make_unique<PatternState>();
    SeqTrackPattern& trk = pat->tracks[1];
    const auto start = [&](std::initializer_list<StepNote> notes) {
        *pat = {};
        pat->playing = true;
        pat->bpm = 120.0f;
        SeqStep& step = trk.steps[0];
        step.active = true;
        static_cast<StepNote&>(step) = *notes.begin();
        for (const StepNote& note : notes) CHECK(AddNote(step, note));
        SetLock(step, kCutoff, 0.5f);
    };
    const auto play = [&](int steps, uint8_t oneVoice = 0) {
        Sequencer seq;
        seq.SetOneVoice(oneVoice);
        std::vector<Event> events;
        std::vector<int> sounding;
        for (int block = 0; block <= steps * kStepBlocks + 1; ++block) {
            pat->playing = block <= steps * kStepBlocks;
            seq.AdvanceBlock(*pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                CHECK(tr.track == 1);
                events.push_back({block, tr.note, tr.noteOn, tr.locks != nullptr, tr.again, tr.velocity});
                const auto at = std::find(sounding.begin(), sounding.end(), int(tr.note));
                CHECK((at == sounding.end()) == tr.noteOn, "note %d starts or ends twice", tr.note);
                if (tr.noteOn) sounding.push_back(tr.note);
                else sounding.erase(at);
                CHECK(int(sounding.size()) <= Sequencer::kSounding);
            });
        }
        CHECK(sounding.empty(), "STOP ends them all");
        return events;
    };
    const auto about = [](int a, int b) { return std::abs(a - b) <= 1; };
    const auto endOf = [](const std::vector<Event>& events, int note) {
        for (const Event& e : events)
            if (!e.on && e.note == note) return e.block;
        return -1;
    };
    const auto starts = [](const std::vector<Event>& events) {
        std::vector<int> notes;
        for (const Event& e : events)
            if (e.on) notes.push_back(e.note);
        return notes;
    };

    // They start together, the first one brings the locks, and each has its own length and loudness.
    start({{48, 127, 8, 0}, {52, 64, 16, 0}, {55, 32, 40, 0}});
    std::vector<Event> events = play(8);
    CHECK((starts(events) == std::vector<int>{48, 52, 55}));
    for (int i = 0; i < 3; ++i) {
        CHECK(events[size_t(i)].on && events[size_t(i)].block == events[0].block);
        CHECK(events[size_t(i)].locks == (i == 0) && events[size_t(i)].again == (i > 0));
    }
    CHECK(events[0].velocity == 1.0f && events[1].velocity == 64.0f / 127.0f && events[2].velocity == 32.0f / 127.0f);
    CHECK(about(endOf(events, 48), kStepBlocks / 2) && about(endOf(events, 52), kStepBlocks) &&
          about(endOf(events, 55), kStepBlocks * 5 / 2));

    // The next step ends them all, or with OVERLAP only the note that it plays itself.
    trk.steps[1].active = true, trk.steps[1].note = 55, trk.steps[1].gate = 4;
    for (int n = 0; n < 3; ++n) NoteAt(trk.steps[0], n).gate = 64;
    trk.overlap = false;
    events = play(8);
    for (int note : {48, 52, 55}) CHECK(about(endOf(events, note), kStepBlocks), "note %d", note);
    trk.overlap = true;
    events = play(8);
    CHECK(about(endOf(events, 55), kStepBlocks) && about(endOf(events, 48), 4 * kStepBlocks) &&
          about(endOf(events, 52), 4 * kStepBlocks));

    // An engine with one voice gets the last note only, and the next step always ends it. The locks still come.
    events = play(8, 1 << 1);
    CHECK((starts(events) == std::vector<int>{55, 55}) && events[0].locks && about(endOf(events, 55), kStepBlocks));

    // REPEATS plays all of them each time.
    start({{48, 100, 16, 0}, {55, 100, 16, 0}});
    trk.steps[0].ratchet = 3;
    events = play(8);
    CHECK((starts(events) == std::vector<int>{48, 55, 48, 55, 48, 55}));

    // Dice are rolled once for a chord, which keeps its shape.
    for (StepTrick trick : {StepTrick::Octave, StepTrick::Loudness}) {
        start({{50, 60, 4, 0}, {54, 30, 4, 0}});
        trk.steps[0].trick = trick;
        trk.length = 1;
        std::vector<Event> on;
        for (const Event& e : play(60))
            if (e.on) on.push_back(e);
        bool moved = false;
        CHECK(on.size() >= 118);
        for (size_t i = 0; i + 1 < on.size(); i += 2) {
            CHECK(on[i + 1].note == on[i].note + 4 && std::fabs(on[i].velocity - 2.0f * on[i + 1].velocity) < 1e-5f);
            moved |= on[i].note != on[0].note || on[i].velocity != on[0].velocity;
        }
        CHECK(moved);
    }

    // More notes than a track can hold: the oldest ones end.
    start({{20, 100, kMaxGate, 0}});
    ClearLocks(trk.steps[0]);
    for (int s = 0; s < 16; ++s) {
        trk.steps[s].active = true;
        for (int n = 0; n < kStepNotes; ++n) NoteAt(trk.steps[s], n) = {uint8_t(20 + s * 4 + n), 100, kMaxGate, 0};
        trk.steps[s].extra = kStepNotes - 1;
    }
    CHECK(starts(play(15)).size() == 64);

    // Editing a step.
    SeqStep step;
    CHECK(AddNote(step, {52, 90, 8, 0}) && AddNote(step, {55, 20, 16, 0}) && AddNote(step, {60, 120, 8, 0}));
    CHECK(NoteCount(step) == 4 && !AddNote(step, {62, 100, 8, 0}) && NoteCount(step) == 4, "a fifth one has no room");
    CHECK(AddNote(step, {55, 30, 16, 0}) && NoteCount(step) == 4 && NoteAt(step, 2).velocity == 30, "the same note again");
    CHECK(!TransposeNotes(step, 68) && step.note == 48 && TransposeNotes(step, 67) && step.note == 115 && NoteAt(step, 3).note == 127);
    TransposeNotes(step, -67);
    ChangeVelocity(step, 100);
    CHECK(step.velocity == 115 && NoteAt(step, 2).velocity == 37 && NoteAt(step, 3).velocity == 127, "the differences stay");
    ChangeGate(step, 1);
    CHECK(step.gate == 9 && NoteAt(step, 2).gate > 16);
    CHECK(!RemoveNote(step, 47) && RemoveNote(step, 48) && step.note == 52 && NoteCount(step) == 3);
    CHECK(RemoveNote(step, 60) && RemoveNote(step, 52) && step.note == 55 && !RemoveNote(step, 55), "the last one stays");
    CHECK(AddNote(step, {59, 90, 8, 0}));
    GiveNote(step, EngineId::Poly, -1);
    CHECK(NoteCount(step) == 2, "nothing was played, so the step comes back as it was");
    GiveNote(step, EngineId::Poly, 55);
    CHECK(NoteCount(step) == 1 && step.note == 55);

    // What is done to a pattern is done to all notes.
    SeqTrackPattern a{}, b{}, out{};
    a.length = b.length = 16;
    a.steps[0].active = b.steps[0].active = true;
    a.steps[0].velocity = 77;
    AddNote(b.steps[0], {60, 100, 8, 0}), AddNote(b.steps[0], {64, 100, 8, 0});
    CHECK(!SamePattern(a, b));
    out = b;
    CHECK(TransposePattern(out, 2) && NoteAt(out.steps[0], 2).note == 66 && !SamePattern(out, b));
    out = a;
    out.overlap = false;
    CHECK(!SamePattern(out, a));
    WeavePatterns(a, b, out);
    CHECK(NoteCount(out.steps[0]) == 3 && NoteAt(out.steps[0], 2).note == 64 && NoteAt(out.steps[0], 2).velocity == 77);
}

// Notes that are not on their step.
static void TestTiming() {
    struct Event {
        double at;  // samples since PLAY
        int note;
        bool on;
    };
    const auto pat = std::make_unique<PatternState>();
    const auto next = std::make_unique<PatternSwitch>();
    SeqTrackPattern& trk = pat->tracks[3];
    Sequencer seq;
    std::vector<Event> events;
    std::vector<int> sounding;
    double now = 0.0;
    const auto start = [&](float bpm, float swing) {
        *pat = {}, *next = {};
        pat->playing = true;
        pat->bpm = bpm, pat->swing = swing;
        seq = Sequencer();
        events.clear(), sounding.clear();
        now = 0.0;
    };
    const auto play = [&](double samples) {
        for (const double end = now + samples; now < end; now += kControlFrames)
            seq.AdvanceBlock(*pat, *next, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.track != 3 || (!tr.noteOn && !tr.hasNote)) return;
                const auto at = std::find(sounding.begin(), sounding.end(), int(tr.note));
                CHECK((at == sounding.end()) == tr.noteOn, "note %d starts or ends twice", tr.note);
                if (tr.noteOn) sounding.push_back(tr.note);
                else sounding.erase(at);
                events.push_back({now, tr.note, tr.noteOn});
            });
    };
    const auto starts = [&] {
        std::vector<Event> on;
        for (const Event& e : events)
            if (e.on) on.push_back(e);
        return on;
    };
    const auto set = [&](int step, int note, int offset, int gate = 4) {
        SeqStep& s = trk.steps[step];
        s.active = true;
        s.note = uint8_t(note), s.offset = int16_t(offset), s.gate = uint16_t(gate);
    };

    // A note starts at step + swing + offset x (1 - TIGHT), never before that and at most one block later.
    for (float bpm : {61.0f, 120.0f, 174.3f})
        for (float swing : {0.0f, 0.5f, kSeqMaxSwing})
            for (int tight : {0, 50, 100})
                for (int offset : {-kMaxOffset, -128, -1, 0, 1, 77, 128, kMaxOffset})
                    for (int step : {6, 7}) {
                        start(bpm, swing);
                        const double stepSamples = 48000.0 * 15.0 / double(bpm);
                        const double begin = step + (step & 1 ? double(swing) * 0.5 : 0.0);
                        const double due = (begin + offset / 256.0 * (100 - tight) / 100.0) * stepSamples;
                        trk.tight = uint8_t(tight);
                        set(step, 50, offset, 16);
                        AddNote(trk.steps[step], {60, 100, 8, 0});
                        play(12 * stepSamples);
                        double heard = -1.0, onGrid = -1.0;
                        for (const Event& e : starts()) (e.note == 50 ? heard : onGrid) = e.at;
                        const double from = step & 1 ? due : std::max(due, (step - 1 + double(swing) * 0.5) * stepSamples);
                        CHECK(heard >= from - 0.01 && heard < from + kControlFrames, "%.0f BPM, swing %.2f, tight %d, offset %d, step %d: %f for %f",
                              double(bpm), double(swing), tight, offset, step, heard, from);
                        CHECK(onGrid >= begin * stepSamples - 0.01 && onGrid < begin * stepSamples + kControlFrames);
                        for (const Event& e : events)
                            if (!e.on && e.note == 50) CHECK(std::fabs(e.at - heard - stepSamples) <= kControlFrames, "its length stays");
                    }

    // Step 1: at PLAY there is nothing before it, so it starts on the grid. When the pattern comes round, it is early.
    start(120.0f, 0.0f);
    trk.length = 16;
    set(0, 50, -64);
    play(17 * 6000.0);
    CHECK(starts().size() == 2 && starts()[0].at == 0.0 && std::fabs(starts()[1].at - 15.75 * 6000.0) <= kControlFrames);
    pat->playing = false;
    play(kControlFrames);
    CHECK(sounding.empty());
    // STOP and a restart also forget what was still to come.
    start(120.0f, 0.0f);
    set(2, 50, 170);
    play(2.3 * 6000.0);
    ++pat->restartCounter;
    play(1.5 * 6000.0);
    CHECK(starts().empty());

    // Every step plays exactly once, whatever the timing, and the steps are decided in order.
    std::minstd_rand random(5);
    for (int round = 0; round < 40; ++round) {
        start(60.0f + float(random() % 141), kSeqMaxSwing * float(random() % 5) * 0.25f);
        const double stepSamples = 48000.0 * 15.0 / double(pat->bpm);
        trk.length = 64;
        trk.overlap = round % 2 == 0;
        trk.tight = uint8_t(round % 3 * 50);
        for (int s = 0; s < 64; ++s) set(s, 20 + s, int(random() % (2 * kMaxOffset + 1)) - kMaxOffset);
        play(63.99 * stepSamples);
        std::vector<int> count(128, 0);
        for (const Event& e : starts()) ++count[size_t(e.note)];
        for (int s = 1; s < 63; ++s) CHECK(count[size_t(20 + s)] == 1, "step %d of round %d: %d times", s, round, count[size_t(20 + s)]);
        CHECK(count[20] >= 1 && count[20] <= 2 && count[83] <= 1);  // step 1 may come early for the second time
    }

    // Tricks move the playhead in the same way when all notes come early.
    for (StepTrick trick : {StepTrick::SkipNext, StepTrick::ToStart, StepTrick::TurnBack}) {
        std::vector<int> played[2];
        for (int early = 0; early < 2; ++early) {
            start(120.0f, 0.0f);
            trk.length = 8;
            for (int s = 0; s < 8; ++s) set(s, 40 + s, early ? -60 : 0);
            trk.steps[2].trick = trick;
            play(16 * 6000.0 - 2000.0);
            for (const Event& e : starts()) played[early].push_back(e.note);
        }
        played[1].resize(played[0].size());
        CHECK(played[0] == played[1] && played[0].size() >= 15);
    }

    // A switch that is known in time brings step 1 of the new pattern early. One at the last moment does not lose it.
    for (const bool inTime : {true, false}) {
        start(120.0f, 0.0f);
        trk.length = 16;
        for (int s = 0; s < 16; ++s) set(s, 40 + s, -64);
        trk.overlap = false;
        if (!inTime) play(15.9 * 6000.0);
        next->id = 1, next->atStep = 16, next->trackMask = 1 << 3, next->source[3] = 1;
        next->tracks[3] = trk;
        for (SeqStep& s : next->tracks[3].steps) s.note = uint8_t(s.note + 40);
        play(17.5 * 6000.0 - now);
        int first = -1;
        double at = 0.0;
        for (const Event& e : starts())
            if (e.note >= 80 && first < 0) first = e.note, at = e.at;
        CHECK(first == 80 && std::fabs(at - (inTime ? 15.75 : 16.0) * 6000.0) <= kControlFrames, "note %d at %f", first, at / 6000.0);
        for (int note : sounding) CHECK(note >= 80, "nothing of the old pattern is left");
    }

    // At another tempo the rest of the way is as long in steps.
    start(120.0f, 0.0f);
    set(4, 50, 128);
    play(4 * 6000.0 + 1600.0);
    pat->bpm = 60.0f;
    play(12000.0);
    CHECK(starts().size() == 1 && std::fabs(starts()[0].at - (4 * 6000.0 + 1600.0 + 2 * 1400.0)) <= 2 * kControlFrames, "%f", starts()[0].at);

    // One voice: of a chord the note that starts last. REPEATS keep the timing of each note.
    start(120.0f, 0.0f);
    set(4, 50, 100, 32);
    AddNote(trk.steps[4], {60, 100, 32, 20});
    seq.SetOneVoice(1 << 3);
    play(8 * 6000.0);
    CHECK(starts().size() == 1 && starts()[0].note == 50);
    start(120.0f, 0.0f);
    set(4, 50, 0);
    AddNote(trk.steps[4], {60, 100, 4, 64});
    trk.steps[4].ratchet = 2;
    play(8 * 6000.0);
    const std::vector<Event> hits = starts();
    CHECK(hits.size() == 4);
    for (int i = 0; i < 4; ++i)
        CHECK(hits[size_t(i)].note == (i & 1 ? 60 : 50) && std::fabs(hits[size_t(i)].at - (4.0 + 0.25 * i) * 6000.0) <= kControlFrames);

    // Pads 5 and 6 with SHIFT.
    CHECK(HasTiming(trk));
    SeqTrackPattern plain{};
    plain.steps[0].active = true;
    CHECK(!HasTiming(plain) && !SamePattern(trk, [&] { auto other = trk; other.tight = 50; return other; }()));
}

// What the engines make of a chord.
static void TestChordEngines() {
    const auto render = [](EngineId engine, std::initializer_list<int> notes) {
        Core c = std::make_unique<AudioCore>();
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(engine, 0, p);
        c->SwapEngine(0, engine, params);
        RenderStereo(*c, 9600);
        const auto pat = std::make_unique<PatternState>();
        pat->playing = true;
        pat->bpm = 120.0f;
        SeqStep& step = pat->tracks[0].steps[0];
        step.active = true;
        step.note = uint8_t(*notes.begin());
        for (int note : notes) AddNote(step, {uint8_t(note), 108, 32, 0});
        c->SetPattern(*pat);
        return RenderStereo(*c, 24000);
    };
    const auto differ = [](const std::vector<float>& a, const std::vector<float>& b) {
        float most = 0.0f;
        for (size_t i = 0; i < a.size(); ++i) most = std::max(most, std::fabs(a[i] - b[i]));
        return most;
    };
    for (EngineId engine : {EngineId::DaisyVa, EngineId::Plaits})
        CHECK(render(engine, {48, 55, 60}) == render(engine, {60}), "%s plays the last note", EngineName(engine));
    for (EngineId engine : {EngineId::Poly, EngineId::MsfaDx7})
        CHECK(differ(render(engine, {48, 55}), render(engine, {55})) > 0.01f && differ(render(engine, {48, 55}), render(engine, {48})) > 0.01f,
              "%s plays both", EngineName(engine));
    for (EngineId engine : {EngineId::DaisyDrum, EngineId::Kit})
        CHECK(differ(render(engine, {36, 42}), render(engine, {42})) > 0.01f && differ(render(engine, {36, 42}), render(engine, {36})) > 0.001f,
              "%s plays both", EngineName(engine));
}

static void TestRecorder() {
    // The output, exactly as it leaves.
    {
        Core c = std::make_unique<AudioCore>();
        std::vector<int16_t> tape(2 * 4800);
        RecordSettings s;
        s.source = RecordSource::Output;
        Render(*c, kAudioFrames);
        CHECK(c->Tape().Arm(s, tape.data(), 4800) && !c->Tape().Arm(s, tape.data(), 4800), "one at a time");
        Note(*c, 0, 48, true, 1.0f);
        std::vector<float> out(2 * 6400);
        c->Process(out.data(), 6400);
        CHECK(c->Tape().Now() == Recorder::State::Done && c->Tape().Frames() == 4800);
        for (size_t i = 0; i < tape.size(); ++i)
            CHECK(std::abs(int(tape[i]) - int(out[i] * 32767.0f)) <= 1, "%d is %d, not %f", int(i), tape[i], double(out[i]));
    }
    // One track, from the start of a bar.
    {
        Core c = std::make_unique<AudioCore>();
        PatternState pat;
        pat.bpm = 120.0f;
        for (int t : {0, 1}) pat.tracks[t].steps[t * 4].active = true;
        pat.playing = true;
        c->SetPattern(pat);
        Render(*c, 6000);
        std::vector<int16_t> tape(2 * 96000);
        RecordSettings s;
        s.source = RecordSource::Track;
        s.track = 1;
        s.start = RecordStart::AtBar;
        CHECK(c->Tape().Arm(s, tape.data(), 96000));
        Render(*c, 48000);
        CHECK(c->Tape().Now() == Recorder::State::Waiting);
        Render(*c, 96000);
        c->Tape().Finish();
        Render(*c, kAudioFrames);
        CHECK(c->Tape().Now() == Recorder::State::Done);
        const int frames = int(c->Tape().Frames());
        CHECK(std::abs(frames - (6000 + 48000 + 96000 - 96000)) <= 2 * int(kAudioFrames), "%d", frames);
        int before = 0, after = 0;  // track 2 plays on the fifth step, 24000 frames later. Track 1 is not in it
        for (int i = 0; i < 2 * 30000; ++i) (i < 2 * 23900 ? before : after) = std::max(i < 2 * 23900 ? before : after, std::abs(int(tape[size_t(i)])));
        CHECK(after > 1000 && before < after / 50, "%d %d", before, after);
    }
    // At a level, with what was just before it.
    {
        Recorder rec;
        std::vector<int16_t> tape(2 * 1000);
        RecordSettings s;
        s.start = RecordStart::AtLevel;
        s.threshold = 0.5f;
        CHECK(rec.Arm(s, tape.data(), 1000));
        float in[2 * 512] = {};
        for (int i = 0; i < 512; ++i) in[2 * i] = in[2 * i + 1] = i < 300 ? 0.1f : 0.6f;
        rec.Write(RecordSource::Output, in, in + 1, 2, 512);
        CHECK(rec.Now() == Recorder::State::Waiting && rec.Peak(0) == 0.0f, "another source");
        rec.Write(RecordSource::LineIn, in, in + 1, 2, 512);
        CHECK(rec.Now() == Recorder::State::Recording && rec.Frames() == 240 + 212, "%d", int(rec.Frames()));
        CHECK(std::abs(tape[0] - 3276) < 3 && std::abs(tape[2 * 240] - 19660) < 3 && rec.Peak(1) > 0.59f);
        for (int i = 0; i < 2; ++i) rec.Write(RecordSource::LineIn, in, in + 1, 2, 512);
        CHECK(rec.Now() == Recorder::State::Done && rec.Frames() == 1000, "it stops when it is full");
    }
}

static void TestArp() {
    const uint8_t held[3] = {60, 67, 64};
    const auto notes = [&](ArpOrder order, int octaves, int count) {
        ArpSettings arp;
        arp.order = order, arp.octaves = uint8_t(octaves);
        std::vector<int> out;
        for (int i = 0; i < count; ++i) out.push_back(ArpNote(held, 3, arp, uint32_t(i)));
        return out;
    };
    CHECK((notes(ArpOrder::Up, 1, 4) == std::vector<int>{60, 64, 67, 60}));
    CHECK((notes(ArpOrder::Up, 2, 7) == std::vector<int>{60, 64, 67, 72, 76, 79, 60}));
    CHECK((notes(ArpOrder::Down, 1, 4) == std::vector<int>{67, 64, 60, 67}));
    CHECK((notes(ArpOrder::UpDown, 1, 6) == std::vector<int>{60, 64, 67, 64, 60, 64}));
    CHECK((notes(ArpOrder::Played, 1, 4) == std::vector<int>{60, 67, 64, 60}));
    const std::vector<int> random = notes(ArpOrder::Random, 1, 300);
    for (int note : held) {
        const auto count = std::count(random.begin(), random.end(), note);
        CHECK(count > 60 && count < 140, "%d comes %d times", note, int(count));
    }
    ArpSettings high;
    high.octaves = kMaxArpOctaves;
    const uint8_t top[1] = {120};
    for (uint32_t i = 0; i < 8; ++i) CHECK(ArpNote(top, 1, high, i) <= 127 && ArpNote(top, 0, high, i) == 0);
    for (int order = 0; order < int(ArpOrder::Count); ++order) {  // one note is all orders the same
        high.order = ArpOrder(order), high.octaves = 1;
        for (uint32_t i = 0; i < 8; ++i) CHECK(ArpNote(top, 1, high, i) == 120);
    }

    // One note at a time. A pad that is hit late falls in with the steps, and nothing hangs.
    for (const bool playing : {false, true}) {
        Sequencer seq;
        PatternState pat;
        pat.playing = playing;
        pat.bpm = 120.0f;  // 6000 samples in a step
        size_t now = 0;
        std::vector<size_t> at;
        std::vector<int> played;
        int sounding = 0;
        const auto run = [&](size_t until) {
            for (; now < until; now += kControlFrames)
                seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                    sounding += tr.noteOn ? 1 : -1;
                    CHECK(sounding == 0 || sounding == 1);
                    if (tr.noteOn) at.push_back(now), played.push_back(tr.note);
                });
        };
        run(4000);
        pat.repeat.enabled = pat.repeat.arp.on = true;
        pat.repeat.noteCount = 3;
        std::copy(held, held + 3, pat.repeat.notes);
        run(40000);
        CHECK((played.size() >= 5 && std::vector<int>(played.begin(), played.begin() + 4) == std::vector<int>{60, 64, 67, 60}));
        CHECK(at[0] == 4000);
        for (size_t i = 1; i < at.size(); ++i) {
            const size_t due = playing ? 6000 * (i + 1) : 4000 + 6000 * i;
            CHECK(at[i] >= due && at[i] < due + 2 * kControlFrames, "note %d at %d, not %d", int(i), int(at[i]), int(due));
        }
        pat.repeat.noteCount = 0;
        run(41000);
        CHECK(sounding == 0);
    }
}

static void TestDx7() {
    auto makeDx7 = [](int algo = 4, float index = 0.5f, float decay = 0.55f) {
        Core c = std::make_unique<AudioCore>();
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::MsfaDx7, 0, p);
        params[0] = float(algo) / 31.0f;
        params[2] = index;
        params[kCutoff] = 1.0f;
        params[kReso] = 0.0f;
        params[kDecay] = decay;
        CHECK(c->SwapEngine(0, EngineId::MsfaDx7, params));
        Render(*c, kAudioFrames);
        CHECK(c->DrainRetired() == 1);
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
        return c;
    };

    // Silent before any note.
    {
        Core c = makeDx7();
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "DX7 must be silent before the first note");
    }

    // Pitch accuracy on notes 45, 57, 69 with INDEX = 0 (pure carrier sine).
    for (int note : {45, 57, 69}) {
        Core c = makeDx7(31, 0.0f);  // algo 32: all carriers, clean fundamental
        Note(*c, 0, note, true, 0.9f);
        const double expected = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const auto wave = Render(*c, 24000);
        const float peak = Peak(wave);
        CHECK(peak > 0.05f && peak <= 1.0f, "DX7 note %d peak %f", note, double(peak));
        const double cents = 1200.0 * std::log2(MeasureHz(wave, expected) / expected);
        CHECK(std::fabs(cents) < 2.0, "DX7 note %d is %.2f cents off", note, cents);
    }

    // 4-voice polyphony + release + voice stealing + idle clearing.
    {
        Core c = makeDx7(4, 0.5f, 0.1f);  // quick release for tail check
        const int chord[4] = {60, 64, 67, 71};
        for (int n : chord) Note(*c, 0, n, true, 0.7f);
        const float chordPeak = Peak(Render(*c, 9600));
        CHECK(chordPeak > 0.1f && chordPeak <= 1.0f, "DX7 4-voice chord peak %f", double(chordPeak));

        // Releasing one note keeps the remaining chord active.
        Note(*c, 0, 71, false);
        CHECK(Peak(Render(*c, 9600)) > 0.05f, "DX7 chord must stay audible after releasing one note");

        // Trigger a 5th note to exercise voice stealing.
        Note(*c, 0, 72, true, 0.7f);
        const float stealPeak = Peak(Render(*c, 4800));
        CHECK(stealPeak > 0.05f && stealPeak <= 1.0f, "DX7 stolen voice peak %f", double(stealPeak));

        // Release all notes and verify clean decay to idle.
        for (int n : {60, 64, 67, 72}) Note(*c, 0, n, false);
        Render(*c, 48000 * 3);
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "DX7 must decay to silence after release");
        CHECK((c->ReadSnapshot().activeVoices & 1) == 0, "DX7 active voice flag must clear");
    }

    // All 32 algorithms produce finite, bounded, audible audio.
    for (int a = 0; a < 32; ++a) {
        Core c = makeDx7(a, 0.5f);
        Note(*c, 0, 57, true, 0.85f);
        const float peak = Peak(Render(*c, 4800));
        CHECK(peak > 0.02f && peak <= 1.0f, "DX7 algorithm %d peak %f", a + 1, double(peak));
    }

    // INDEX changes waveform significantly (0.0 vs 1.0).
    {
        Core c0 = makeDx7(4, 0.0f);
        Core c1 = makeDx7(4, 1.0f);
        Note(*c0, 0, 57, true, 0.85f);
        Note(*c1, 0, 57, true, 0.85f);
        const auto w0 = Render(*c0, 4800);
        const auto w1 = Render(*c1, 4800);
        double diff = 0.0;
        for (size_t i = 0; i < w0.size(); ++i) diff += std::fabs(double(w1[i] - w0[i]));
        CHECK(diff / double(w0.size()) > 0.02, "DX7 INDEX must change the waveform");
    }

    // Muted track must stay silent.
    {
        Core c = makeDx7();
        c->Send({AudioEvent::Type::Mute, 0, 0, 1.0f});
        Note(*c, 0, 57, true, 0.9f);
        CHECK(Peak(Render(*c, 4800)) == 0.0f, "muted DX7 track must not leak");
    }
}

static void TestHarmony() {
    // Minor scale notes on root C (0) octave 2 start at C3 (36 -> wait: (2+1)*12=36 = C2).
    for (float sensitivity : {0.0f, 0.4f, kDefaultPadSensitivity, 1.0f}) {
        CHECK(PadVelocity(0.0f, sensitivity) == 0.05f && PadVelocity(1.0f, sensitivity) == 1.0f);
        for (int i = 0; i < 100; ++i)
            CHECK(PadVelocity(float(i + 1) * 0.01f, sensitivity) >= PadVelocity(float(i) * 0.01f, sensitivity));
    }
    CHECK(std::fabs(PadVelocity(0.4f, 0.0f) - 0.4f) < 1e-6f);  // a straight line
    CHECK(PadVelocity(0.05f, kDefaultPadSensitivity) > 0.25f);  // a soft hit on the MK3 must be heard

    CHECK(PadScaleNote(0, 2, 0, ScaleId::Minor) == 36);
    CHECK(PadScaleNote(1, 2, 0, ScaleId::Minor) == 38);
    CHECK(PadScaleNote(2, 2, 0, ScaleId::Minor) == 39);
    CHECK(PadScaleNote(7, 2, 0, ScaleId::Minor) == 48);

    // Chords emit expected counts (Triad=3, Seventh=4, Sus2=3, Sus4=3, Power=2).
    uint8_t notes[4] = {};
    CHECK(PadChordNotes(0, 2, 0, ScaleId::Minor, ChordType::Triad, notes) == 3);
    CHECK(notes[0] == 36 && notes[1] == 39 && notes[2] == 43);
    CHECK(PadChordNotes(0, 2, 0, ScaleId::Minor, ChordType::Seventh, notes) == 4);
    CHECK(notes[0] == 36 && notes[1] == 39 && notes[2] == 43 && notes[3] == 46);
    CHECK(PadChordNotes(0, 2, 0, ScaleId::Minor, ChordType::Sus2, notes) == 3);
    CHECK(PadChordNotes(0, 2, 0, ScaleId::Minor, ChordType::Sus4, notes) == 3);
    CHECK(PadChordNotes(0, 2, 0, ScaleId::Minor, ChordType::Power, notes) == 2);
    CHECK(notes[0] == 36 && notes[1] == 43);

    // QuantizeToScale snaps C# (37) to C (36) in C Minor (tie prefers lower).
    CHECK(QuantizeToScale(37, 0, ScaleId::Minor) == 36);
    CHECK(QuantizeToScale(39, 0, ScaleId::Minor) == 39);

    // Following: always a note of the scale, in key it stays where it is, and it never moves far.
    for (int s = 0; s < int(ScaleId::Count); ++s)
        for (int root = 0; root < 12; ++root)
            for (int degree = 0; degree < ScaleSize(ScaleId(s)); ++degree)
                for (int note = 0; note < 128; ++note) {
                    const BrainKey key{uint8_t(root), ScaleId(s), uint8_t(degree)};
                    const int out = FollowNote(uint8_t(note), key), in = QuantizeToScale(uint8_t(note), key.root, key.scale);
                    CHECK(out <= 127 && QuantizeToScale(uint8_t(out), key.root, key.scale) == out, "%d", out);
                    if (degree == 0) CHECK(out == in);
                    if (note >= 12 && note < 116) CHECK(std::abs(out - in) <= 8, "%d to %d, degree %d", in, out, degree);
                }
    CHECK(FollowNote(48, {0, ScaleId::Minor, 3}) == 53);  // up a fourth
    CHECK(FollowNote(48, {0, ScaleId::Minor, 5}) == 44);  // and down to A flat
    CHECK(FollowNote(51, {0, ScaleId::Minor, 5}) == 48 && FollowNote(55, {0, ScaleId::Minor, 5}) == 51);
    CHECK(FollowNote(49, {0, ScaleId::Major, 0}) == 48);

    // FormatPadLabel works across all 4 modes.
    BrainState brain{};
    char label[16];
    FormatPadLabel(PadMode::Step, 0, 2, EngineId::DaisyVa, brain, label, sizeof(label));
    CHECK(std::strcmp(label, "S1") == 0);
    FormatPadLabel(PadMode::Pad, 0, 2, EngineId::DaisyDrum, brain, label, sizeof(label));
    CHECK(std::strcmp(label, "KICK") == 0);
    FormatPadLabel(PadMode::Pad, 2, 5, EngineId::Kit, brain, label, sizeof(label));
    CHECK(std::strcmp(label, "SNARE") == 0, "the octave does not move the drums of a kit");
    uint8_t drum[4] = {};
    CHECK(PadNotes(PadMode::Pad, 2, 5, brain, drum, EngineId::Kit) == 1 && drum[0] == kKitFirstNote + 2);
    CHECK(PadNotes(PadMode::Pad, 2, 5, brain, drum, EngineId::Plaits) == 1 && drum[0] == 74);
    FormatPadLabel(PadMode::Chords, 0, 2, EngineId::MsfaDx7, brain, label, sizeof(label));
    CHECK(label[0] == 'C');
}

static void TestTransportAndStrip() {
    // 1. MasterVolume scales output down to silence at 0.0.
    {
        Core c = std::make_unique<AudioCore>();
        Param(*c, 0, kDecay, 1.0f);
        Note(*c, 0, 45, true, 0.8f);
        const float loud = Peak(Render(*c, 4800));
        CHECK(loud > 0.1f);
        CHECK(c->Send({AudioEvent::Type::MasterVolume, 0, 0, 0.0f}));
        Render(*c, 4800);
        CHECK(Peak(Render(*c, 2400)) < 0.001f, "MasterVolume 0 must silence output");
    }

    // 2. Panic silences held notes immediately.
    {
        Core c = std::make_unique<AudioCore>();
        Param(*c, 0, kDecay, 1.0f);
        Note(*c, 0, 45, true, 0.9f);
        CHECK(Peak(Render(*c, 2400)) > 0.1f);
        CHECK(c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f}));
        Render(*c, Limiter::kLatency);  // sound that was already on its way out
        CHECK(Peak(Render(*c, 2400)) == 0.0f, "Panic must silence all tracks");
    }

    // 3. PitchBend shifts DaisyVoice pitch by +2 semitones.
    {
        Core c = std::make_unique<AudioCore>();
        const float settings[kNumParams] = {0.33f, 0.0f, 0.0f, 0.0f, 0.85f, 0.0f, 1.0f, 0.0f};
        for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, settings[p]);
        Note(*c, 0, 57, true, 0.8f);
        CHECK(c->Send({AudioEvent::Type::PitchBend, 0, 0, 2.0f}));
        const double expected = 440.0 * std::pow(2.0, (59 - 69) / 12.0);
        const double cents = 1200.0 * std::log2(MeasureHz(Render(*c, 24000), expected) / expected);
        CHECK(std::fabs(cents) < 5.0, "PitchBend +2 st off by %.2f cents", cents);
    }

    // 4. ModOffset changes TrackStrip filter brightness.
    {
        Core cLow = std::make_unique<AudioCore>();
        Core cHigh = std::make_unique<AudioCore>();
        Param(*cLow, 0, kCutoff, 0.5f);
        Param(*cHigh, 0, kCutoff, 0.5f);
        Param(*cLow, 0, kDecay, 1.0f);
        Param(*cHigh, 0, kDecay, 1.0f);
        CHECK(cLow->Send({AudioEvent::Type::ModOffset, 0, 0, -0.4f}));
        CHECK(cHigh->Send({AudioEvent::Type::ModOffset, 0, 0, 0.4f}));
        Note(*cLow, 0, 36, true, 0.8f);
        Note(*cHigh, 0, 36, true, 0.8f);
        const auto wLow = Render(*cLow, 9600);
        const auto wHigh = Render(*cHigh, 9600);
        double diff = 0.0;
        for (size_t i = 0; i < wLow.size(); ++i) diff += std::fabs(double(wHigh[i] - wLow[i]));
        CHECK(diff / double(wLow.size()) > 0.02, "ModOffset must change filter output");
    }

    // MOD is heard with an open filter too: vibrato. It ends with the finger.
    {
        Core plain = std::make_unique<AudioCore>(), mod = std::make_unique<AudioCore>();
        const auto difference = [&] {
            const auto a = Render(*plain, 9600), b = Render(*mod, 9600);
            double sum = 0.0;
            for (size_t i = 0; i < a.size(); ++i) sum += std::fabs(double(a[i] - b[i]));
            return sum / double(a.size());
        };
        for (AudioCore* c : {plain.get(), mod.get()}) {
            Param(*c, 0, kCutoff, 1.0f);
            Param(*c, 0, kDecay, 1.0f);
            Note(*c, 0, 48, true);
        }
        CHECK(difference() == 0.0);
        CHECK(mod->Send({AudioEvent::Type::ModVibrato, 0, 0, 1.0f}));
        CHECK(difference() > 0.02, "MOD must be heard");
        CHECK(mod->Send({AudioEvent::Type::ModVibrato, 0, 0, 0.0f}));
        Render(*mod, 4800);
        const double cents = 1200.0 * std::log2(MeasureHz(Render(*mod, 38400), 130.813) / 130.813);
        CHECK(std::fabs(cents) < 5.0, "still bent by %.1f cents", cents);
    }

    // Another tempo counts from here, not from the first step. Before, slowing down stopped the music for seconds, and
    // speeding up played all the steps at once that it was behind.
    {
        PatternState p{};
        InitDefaultPatterns(p);
        p.playing = true;
        p.swing = 0.0f;
        Sequencer seq;
        double beats = 0.0;
        uint32_t last = 0;
        const auto play = [&](float bpm, double seconds) {
            p.bpm = bpm;
            const int blocks = int(seconds * double(kSampleRate) / double(kControlFrames));
            for (int i = 0; i < blocks; ++i) {
                seq.AdvanceBlock(p, kControlFrames, [](const Sequencer::Trigger&) {});
                beats += double(kControlFrames) / double(kSampleRate) * double(bpm) / 15.0;  // steps
                CHECK(seq.StepCount() - last <= 1u, "steps %u to %u at once", last, seq.StepCount());
                last = seq.StepCount();
                CHECK(std::fabs(seq.Position() - beats) < 0.01, "at step %.3f, not %.3f", seq.Position(), beats);
                CHECK(std::fabs(double(last) + 0.5 - beats) < 0.51, "step %u at %.3f", last, beats);
            }
        };
        play(124.0f, 60.0);
        play(60.0f, 2.0);
        play(200.0f, 2.0);
        for (int i = 0; i < 300; ++i) play(60.0f + float(i % 140), 0.01);  // turning the knob
        play(124.0f, 2.0);
    }

    // 5. Sequencer restartCounter resets global step back to 0.
    {
        Sequencer seq;
        PatternState pat{};
        pat.bpm = 120.0f;  // 6000 samples/step
        pat.playing = true;
        pat.tracks[0].length = 8;
        pat.tracks[0].steps[0].active = true;
        for (int i = 0; i < 3 * 6000; i += int(kControlFrames)) {
            seq.AdvanceBlock(pat, kControlFrames, [](const Sequencer::Trigger&) {});
        }
        CHECK(seq.StepCount() >= 2);
        ++pat.restartCounter;
        seq.AdvanceBlock(pat, kControlFrames, [](const Sequencer::Trigger&) {});
        CHECK(seq.StepCount() == 0, "Restart must reset step count to 0");
    }

    // 6. Step condition 2:2 fires on cycle 2 only (skipping cycle 1).
    {
        Sequencer seq;
        PatternState pat{};
        pat.bpm = 120.0f;  // 6000 samples/step
        pat.playing = true;
        pat.tracks[0].length = 2;
        pat.tracks[0].steps[0].active = true;
        pat.tracks[0].steps[0].condA = 2;
        pat.tracks[0].steps[0].condB = 2;
        int hits = 0;
        for (int s = 0; s < 4 * 6000; s += int(kControlFrames)) {
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn && tr.track == 0) ++hits;
            });
        }
        CHECK(hits == 1, "2:2 condition over 2 cycles should fire once, got %d", hits);
    }

    // 7. Step ratchet x3 fires 3 triggers in one step.
    {
        Sequencer seq;
        PatternState pat{};
        pat.bpm = 120.0f;  // 6000 samples/step
        pat.playing = true;
        pat.tracks[0].length = 4;
        pat.tracks[0].steps[0].active = true;
        pat.tracks[0].steps[0].ratchet = 3;
        int hits = 0;
        for (int s = 0; s < 6500; s += int(kControlFrames)) {
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn && tr.track == 0) ++hits;
            });
        }
        CHECK(hits == 3, "ratchet x3 should fire 3 hits, got %d", hits);
    }

    // 8. Clock-synced Note Repeat fires while sequencer is stopped.
    {
        Sequencer seq;
        PatternState pat{};
        pat.bpm = 120.0f;  // 6000 samples/16th
        pat.playing = false;
        pat.repeat.enabled = true;
        pat.repeat.rate = RepeatRate::Sixteenth;
        pat.repeat.track = 0;
        pat.repeat.noteCount = 1;
        pat.repeat.notes[0] = 60;
        int hits = 0;
        for (int s = 0; s < 19000; s += int(kControlFrames)) {
            seq.AdvanceBlock(pat, kControlFrames, [&](const Sequencer::Trigger& tr) {
                if (tr.noteOn && tr.track == 0) ++hits;
            });
        }
        CHECK(hits == 4, "Note Repeat should fire 4 hits over 19000 samples at 120 BPM, got %d", hits);
    }
}

static void TestPatternsAndPlocks() {
    // 1. WeavePatterns keeps rhythm/vel from A and notes from B.
    {
        SeqTrackPattern a{}, b{}, dst{};
        a.length = 8;
        a.steps[0].active = true;
        a.steps[0].velocity = 115;
        a.steps[0].note = 36;
        a.steps[1].active = false;
        a.steps[1].note = 36;
        b.steps[0].note = 60;
        b.steps[1].note = 67;
        WeavePatterns(a, b, dst);
        CHECK(dst.length == 8);
        CHECK(dst.steps[0].active && dst.steps[0].velocity == 115 && dst.steps[0].note == 60);
        CHECK(!dst.steps[1].active && dst.steps[1].note == 67);
    }

    // The other ways to mix. The shorter pattern goes round.
    {
        SeqTrackPattern a{}, b{}, dst{};
        a.length = 16, b.length = 4;
        for (int s = 0; s < kSeqSteps; ++s) a.steps[s].note = 36, b.steps[s].note = 60;
        for (int s : {0, 1, 8}) a.steps[s].active = true;
        for (int s : {0, 3}) b.steps[s].active = true;
        const auto active = [&] {
            std::vector<int> found;
            for (int s = 0; s < dst.length; ++s)
                if (dst.steps[s].active) found.push_back(dst.steps[s].note == 60 ? -s : s);
            return found;
        };
        WeavePatterns(a, b, dst, WeaveMode::Steps);
        CHECK(dst.length == 16 && (active() == std::vector<int>{0, -3, -7, 8, -11, -15}));
        WeavePatterns(a, b, dst, WeaveMode::Merge);
        CHECK((active() == std::vector<int>{0, 1, -3, -4, -7, 8, -11, -12, -15}));
        WeavePatterns(a, b, dst, WeaveMode::Either);
        CHECK((active() == std::vector<int>{1, -3, -4, -7, -11, -12, -15}));
        WeavePatterns(a, b, dst, WeaveMode::Bars);
        CHECK(dst.length == 32 && (active() == std::vector<int>{0, 1, 8, -16, -19, -20, -23, -24, -27, -28, -31}));
        WeavePatterns(a, b, b, WeaveMode::Merge);
        CHECK(b.length == 16 && b.steps[1].active && b.steps[15].active, "into one of the two");
    }

    // 2. MutatePattern changes the pattern deterministically and stays bounded.
    {
        SeqTrackPattern orig{}, cur{};
        for (int s = 0; s < kSeqSteps; ++s) {
            orig.steps[s].active = (s % 4 == 0);
            orig.steps[s].velocity = 100;
        }
        cur = orig;
        uint32_t rng = 0x12345678u;
        MutatePattern(cur, 0.5f, rng);
        bool changed = false;
        for (int s = 0; s < kSeqSteps; ++s) {
            CHECK(cur.steps[s].velocity >= 1 && cur.steps[s].velocity <= 127);
            if (cur.steps[s].active != orig.steps[s].active ||
                cur.steps[s].velocity != orig.steps[s].velocity) {
                changed = true;
            }
        }
        CHECK(changed, "MutatePattern must alter at least one step");
    }

    // 3. Per-step p-lock changes cutoff on locked step and restores base cutoff on next step. The same after a count-in,
    // and when the note comes a little before step 1.
    struct Start {
        int countIn, offset;
    };
    for (const Start start : {Start{0, 0}, Start{4, 0}, Start{4, -64}}) {
        Core c = std::make_unique<AudioCore>();
        Param(*c, 0, kShape, 0.35f);  // bright saw wave
        Param(*c, 0, kCutoff, 0.95f);
        Param(*c, 0, kReso, 0.0f);
        Param(*c, 0, kDecay, 1.0f);
        PatternState pat{};
        pat.bpm = 120.0f;  // 6000 samples/step
        pat.playing = true;
        pat.countIn = uint8_t(start.countIn);
        pat.tracks[0].length = 4;
        pat.tracks[0].steps[0].active = true;
        pat.tracks[0].steps[0].note = 45;
        pat.tracks[0].steps[0].gate = 14;
        pat.tracks[0].steps[0].offset = int16_t(start.offset);
        SetLock(pat.tracks[0].steps[0], kCutoff, 12.0f / 255.0f);  // dark filter
        pat.tracks[0].steps[1].active = true;
        pat.tracks[0].steps[1].note = 45;
        pat.tracks[0].steps[1].gate = 14;
        c->SetPattern(pat);

        auto brightness = [](const std::vector<float>& x) {
            double s = 0.0;
            for (size_t i = 1; i < x.size(); ++i) {
                const double d = double(x[i] - x[i - 1]);
                s += d * d;
            }
            return std::sqrt(s / double(x.size() - 1));
        };

        if (start.countIn > 0) {
            Render(*c, size_t(start.countIn) * 6000 - 800);
            const std::vector<float> before = Render(*c, 640);
            const bool early = *std::max_element(before.begin(), before.end()) > 0.01f;
            CHECK(early == (start.offset < 0), "a note before step 1, and only that one");
            Render(*c, 160);
        }
        Render(*c, 2400);  // let smoother settle on step 0 dark cutoff
        const double b0 = brightness(Render(*c, 2800));
        Render(*c, 3200);  // cross into step 1 and let smoother settle on restored cutoff
        const double b1 = brightness(Render(*c, 2800));
        CHECK(b1 > b0 * 2.0, "p-lock must darken step 0 and restore step 1 (b0=%f b1=%f), %d steps before it, note %d off", b0, b1,
              start.countIn, start.offset);

        // 4. The same step heard with the 4D encoder while nothing plays. The next note by hand has no locks.
        pat.playing = false;
        c->SetPattern(pat);
        Render(*c, 9600);
        const auto play = [&](bool step) {
            if (step) {
                c->Send({AudioEvent::Type::HearStep, 0, 0, 0.0f});
                c->Send({AudioEvent::Type::HearLock, 0, uint8_t(kCutoff), 12.0f / 255.0f});
            }
            c->Send({AudioEvent::Type::NoteOn, 0, 45, 0.8f});
            Render(*c, 2400);
            const double b = brightness(Render(*c, 2800));
            c->Send({AudioEvent::Type::NoteOff, 0, 45, 0.0f});
            Render(*c, 9600);
            return b;
        };
        const double locked = play(true), byHand = play(false);
        CHECK(byHand > locked * 2.0, "a step that is heard has its locks, a pad has not (%f %f)", locked, byHand);
    }
}

static std::vector<float> RenderStereo(AudioCore& c, size_t frames, size_t period) {
    std::vector<float> stereo(frames * 2);
    for (size_t at = 0; at < frames; at += period) c.Process(&stereo[at * 2], std::min(period, frames - at));
    return stereo;
}

static float PeakIn(const std::vector<float>& stereo, int side, size_t from, size_t to) {
    float peak = 0.0f;
    for (size_t i = from; i < to; ++i) peak = std::max(peak, std::fabs(stereo[i * 2 + size_t(side)]));
    return peak;
}

static void Fx(AudioCore& c, int slot, float v) { c.Send({AudioEvent::Type::Fx, 0, uint8_t(slot), v}); }

static void TestDelay() {
    // One click, checked sample by sample.
    StereoDelay d;
    d.SetTone(0.5f), d.SetWidth(1.0f), d.SetFeedback(0.5f / 0.95f);
    float in[2][kControlFrames] = {}, out[2][kControlFrames];
    CHECK(!d.Process(in, out, 4800), "must rest without input");
    for (int b = 0; b < 400; ++b) {
        for (auto& x : in[0]) x = 1e-3f;  // lets the smoothed knobs settle
        d.Process(in, out, 4800);
    }
    d.Clear();
    std::vector<float> side[2];
    for (int b = 0; b < 1500; ++b) {
        std::memset(in, 0, sizeof in);
        if (b == 0) in[0][3] = in[1][3] = 1.0f;
        d.Process(in, out, 4800);
        for (int c = 0; c < 2; ++c) side[c].insert(side[c].end(), out[c], out[c] + kControlFrames);
    }
    const float expected[3] = {1.0f, 0.5f, 0.25f};
    for (int i = 0; i < 3; ++i) {
        const size_t at = size_t(3 + 4800 * (i + 1));
        CHECK(std::fabs(side[i & 1][at] - expected[i]) < 0.02f, "repeat %d is %f", i, double(side[i & 1][at]));
        CHECK(std::fabs(side[1 - (i & 1)][at]) < 0.001f, "repeat %d is on both sides", i);
    }
    CHECK(side[0][4802] == 0.0f && side[0][2000] == 0.0f);

    // Full feedback stays within bounds, at every time and tone, while the time changes.
    StereoDelay wild;
    wild.SetFeedback(1.0f), wild.SetWidth(1.0f);
    float peak = 0.0f;
    for (int b = 0; b < 30000; ++b) {
        if (b % 500 == 0) wild.SetTone(float(b / 500 % 11) * 0.1f);
        for (size_t n = 0; n < kControlFrames; ++n) in[0][n] = in[1][n] = (b * 16 + int(n)) % 100 < 50 ? 1.0f : -1.0f;
        wild.Process(in, out, 1 + b * 37 % 120000);
        for (const auto& c : out)
            for (float x : c) peak = std::max(peak, std::fabs(x));
    }
    CHECK(peak > 0.5f && peak < 8.0f, "peak %f", double(peak));

    // Through the mixer: 1/16 at 120 BPM is 6000 samples. The dry note is muted, its repeats go on.
    Core c = std::make_unique<AudioCore>();
    PatternState pattern{};
    pattern.bpm = 120.0f;
    c->SetPattern(pattern);
    Fx(*c, kDelayTime, 2.0f / 11.0f);
    Fx(*c, kDelayFeedback, 0.6f);
    Param(*c, 0, kDecay, 0.0f);
    c->Send({AudioEvent::Type::TrackSendB, 0, 0, 1.0f});
    Render(*c, 4800);
    Note(*c, 0, 60, true, 1.0f);
    const auto x = RenderStereo(*c, 16000);
    CHECK(PeakIn(x, 1, 5000, 5900) < 0.01f, "nothing before the first repeat");
    CHECK(PeakIn(x, 0, 6000, 8000) > 0.1f && PeakIn(x, 1, 6000, 8000) < 0.01f, "first repeat on the left");
    CHECK(PeakIn(x, 1, 12000, 14000) > 0.05f, "second repeat on the right");
    c->Send({AudioEvent::Type::Mute, 0, 0, 1.0f});
    CHECK(PeakIn(RenderStereo(*c, 6000), 0, 0, 6000) > 0.01f, "MUTE must not cut the repeats");
    c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
    Render(*c, Limiter::kLatency);
    CHECK(Peak(Render(*c, 48000)) == 0.0f, "Panic must");
}

static void TestResampler() {
    // Down to 32 kHz and up again. Sound that 32 kHz cannot hold must vanish and not fold back.
    const auto gain = [](double hz) {
        Resampler<2, 3, 48, 32> down;
        Resampler<3, 2, 32, 48> up;
        std::vector<float> x;
        double phase = 0.0;
        for (int b = 0; b < 400; ++b) {
            float in[48], middle[32], out[48];
            for (float& v : in) {
                v = float(std::sin(phase));
                phase += 6.283185307179586 * hz / 48000.0;
            }
            down.Process(in, middle);
            up.Process(middle, out);
            if (b >= 10) x.insert(x.end(), out, out + 48);
        }
        return Rms(x) * std::sqrt(2.0);
    };
    for (double hz : {50.0, 1000.0, 5000.0, 10000.0}) CHECK(std::fabs(gain(hz) - 1.0) < 0.03, "%f Hz: %f", hz, gain(hz));
    for (double hz : {19000.0, 21000.0, 23500.0}) CHECK(gain(hz) < 0.003, "%f Hz: %f", hz, gain(hz));
}

static void TestClouds() {
    const auto start = [](float mode, float send) {
        stmlib::Random::Seed(1);  // shared by all of Mutable's code
        Core c = std::make_unique<AudioCore>();
        Fx(*c, kFxMode, mode);
        Param(*c, 0, kDecay, 0.05f);
        Param(*c, 0, kFxSend, send);
        c->Send({AudioEvent::Type::TrackLevel, 0, 0, 0.9f});
        Render(*c, 480);
        Note(*c, 0, 57, true, 1.0f);
        return c;
    };
    const auto dry = RenderStereo(*start(0.0f, 0.0f), 48000);
    for (int mode = 0; mode < kNumFxModes; ++mode) {
        const float knob = float(mode) / float(kNumFxModes - 1);
        CHECK(FxModeIndex(knob) == mode);
        const auto a = RenderStereo(*start(knob, 0.9f), 48000), b = RenderStereo(*start(knob, 0.9f), 48000, 37);
        CHECK(a == b, "mode %d depends on the card's buffer size", mode);
        CHECK(PeakIn(dry, 0, 12000, 48000) < 0.001f);
        const float left = PeakIn(a, 0, 12000, 48000), right = PeakIn(a, 1, 12000, 48000);
        std::printf("  %-8s tail %.3f %.3f\n", FxModeName(mode), double(left), double(right));
        CHECK(left > 0.004f && right > 0.004f);
        CHECK(Peak(a) <= kLimiterCeiling);
    }
    // At its end the tail is really over, and the effect rests.
    auto c = start(0.0f, 1.0f);
    Render(*c, 48000 * 12);
    CHECK(Peak(Render(*c, 4800)) == 0.0f, "the tail never ends");

    // Panic silences at once and leaves nothing behind, even in a frozen memory.
    c = start(0.0f, 1.0f);
    Render(*c, 12000);
    Fx(*c, kFxFreeze, 1.0f);
    CHECK(Peak(Render(*c, 48000 * 4)) > 0.001f && Peak(Render(*c, 48000)) > 0.001f, "FREEZE must go on");
    c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
    Render(*c, 480);
    CHECK(Peak(Render(*c, 48000 * 3)) < 0.0005f, "after Panic %f", double(Peak(Render(*c, 48000))));

    // FREEZE that is on before there is any sound, as a loaded project has it, holds the first sound that comes.
    // Loading also panics, so both a new memory and a cleared one.
    for (const bool cleared : {false, true}) {
        c = start(0.0f, 1.0f);
        if (cleared) {
            Render(*c, 12000);
            c->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
        }
        Fx(*c, kFxFreeze, 1.0f);
        Render(*c, 48000 * 3);
        Param(*c, 0, kDecay, 1.0f);
        Note(*c, 0, 57, true, 1.0f);
        Render(*c, 48000 * 2);
        Note(*c, 0, 57, false, 1.0f);
        Render(*c, 48000 * 4);
        CHECK(Peak(Render(*c, 48000)) > 0.004f, "frozen %s memory is silent", cleared ? "cleared" : "new");
    }

    // The rate changes keep the pitch: a plain delay of a sine wave.
    CloudsFx fx;
    fx.SetMode(CloudsMode::LoopingDelay);
    fx.SetKnob(CloudsFx::kTexture, 0.5f), fx.SetKnob(CloudsFx::kPosition, 0.05f), fx.SetKnob(CloudsFx::kSize, 0.5f);
    std::vector<float> wave;
    double phase = 0.0;
    for (int b = 0; b < 27000; ++b) {
        float in[2][kControlFrames], out[2][kControlFrames];
        for (size_t n = 0; n < kControlFrames; ++n) {
            in[0][n] = in[1][n] = 0.25f * float(std::sin(phase));
            phase += 6.283185307179586 * 1000.0 / 48000.0;
        }
        fx.Process(in, out);
        if (b >= 24000) wave.insert(wave.end(), out[0], out[0] + kControlFrames);
    }
    const double hz = MeasureHz(wave, 1000.0);
    CHECK(std::fabs(hz - 1000.0) < 0.5, "%f Hz", hz);
}

static void TestLimiter() {
    unsigned seed = 5;
    const auto random = [&] { return float((seed = seed * 1103515245u + 12345u) >> 16 & 0x7FFF) / 32767.0f; };
    const size_t blocks = 6000, count = blocks * kControlFrames;
    std::vector<float> in[2], out[2];
    float loudness = 0.5f;
    for (size_t i = 0; i < count; ++i) {
        if (i % 700 == 0) loudness = random() < 0.4f ? 0.5f : 12.0f * random();  // single samples and long bursts
        in[0].push_back((random() * 2.0f - 1.0f) * (random() < 0.01f ? loudness : 0.5f));
        in[1].push_back((random() * 2.0f - 1.0f) * loudness);
    }
    in[0][70001] = 1000.0f;
    out[0] = in[0], out[1] = in[1];
    Limiter limiter;
    float lowest = 1.0f;
    for (size_t b = 0; b < blocks; ++b) {
        limiter.Process(&out[0][b * kControlFrames], &out[1][b * kControlFrames]);
        lowest = std::min(lowest, limiter.Gain());
    }
    CHECK(lowest < 0.01f);
    float loudest = 0.0f, largestStep = 0.0f, previous = 1.0f;
    for (size_t i = Limiter::kLatency; i < count; ++i) {
        const float a = in[0][i - Limiter::kLatency], b = in[1][i - Limiter::kLatency];
        loudest = std::max(loudest, std::max(std::fabs(out[0][i]), std::fabs(out[1][i])));
        // One gain for both sides, or the sound would move sideways.
        CHECK(std::fabs(out[0][i] * b - out[1][i] * a) <= 2e-5f * (1.0f + std::fabs(a)) * (1.0f + std::fabs(b)));
        if (std::fabs(b) < 0.1f) continue;
        const float gain = out[1][i] / b;
        if (i > 1000) largestStep = std::max(largestStep, std::fabs(gain - previous));
        previous = gain;
    }
    CHECK(loudest <= kLimiterCeiling && loudest > 0.9f, "loudest %f", double(loudest));
    CHECK(largestStep < 0.25f, "gain jumps by %f", double(largestStep));

    // Afterwards quiet sound must be exact again.
    float left[kControlFrames], right[kControlFrames];
    for (int b = 0; b < 12000; ++b) {
        for (size_t n = 0; n < kControlFrames; ++n) left[n] = right[n] = 0.96f;
        limiter.Process(left, right);
    }
    CHECK(left[3] == 0.96f && limiter.Gain() == 1.0f);
}

static void TestMixer() {
    // DaisyVoice is mono, so the two sides differ only through PAN.
    const auto render = [](float level, float pan, float velocity = 0.3f) {
        Core c = std::make_unique<AudioCore>();
        Param(*c, 0, kDecay, 1.0f);
        c->Send({AudioEvent::Type::TrackLevel, 0, 0, level});
        c->Send({AudioEvent::Type::TrackPan, 0, 0, pan});
        Note(*c, 0, 45, true, velocity);
        const auto x = RenderStereo(*c, 9600);
        std::vector<float> side[2];
        for (size_t i = 0; i < x.size(); ++i) side[i & 1].push_back(x[i]);
        return std::make_pair(side[0], side[1]);
    };
    Core plain = std::make_unique<AudioCore>();
    Param(*plain, 0, kDecay, 1.0f);
    Note(*plain, 0, 45, true, 0.3f);
    const auto reference = Render(*plain, 9600);
    const auto middle = render(kDefaultLevel, kDefaultPan);
    CHECK(middle.first == reference && middle.second == reference, "the defaults must not change anything");
    const auto left = render(kDefaultLevel, 0.0f), right = render(kDefaultLevel, 1.0f);
    CHECK(left.first == reference && Peak(left.second) == 0.0f);
    CHECK(right.second == reference && Peak(right.first) == 0.0f);
    CHECK(Peak(render(0.0f, 0.5f).first) == 0.0f, "LEVEL down is silent");
    CHECK(std::fabs(Rms(render(1.0f, 0.5f).first) / Rms(reference) - 2.0) < 0.01, "LEVEL up is +6 dB");

    char text[16];
    FormatLevel(kDefaultLevel, text, sizeof text);
    CHECK(std::strcmp(text, "0.0dB") == 0, "%s", text);
    FormatLevel(1.0f, text, sizeof text);
    CHECK(std::strcmp(text, "6.0dB") == 0, "%s", text);
    FormatLevel(0.0f, text, sizeof text);
    CHECK(std::strcmp(text, "OFF") == 0, "%s", text);
    FormatPan(0.5f, text, sizeof text);
    CHECK(std::strcmp(text, "C") == 0, "%s", text);
    FormatPan(0.0f, text, sizeof text);
    CHECK(std::strcmp(text, "L50") == 0, "%s", text);

    // Eight loud tracks stay below the ceiling, whatever the card's buffer size is.
    Core a = std::make_unique<AudioCore>(), b = std::make_unique<AudioCore>();
    for (AudioCore* c : {a.get(), b.get()})
        for (int t = 0; t < kNumTracks; ++t) {
            c->Send({AudioEvent::Type::TrackLevel, uint8_t(t), 0, 1.0f});
            c->Send({AudioEvent::Type::TrackPan, uint8_t(t), 0, float(t) / 7.0f});
            Note(*c, t, 40 + t * 5, true, 1.0f);
        }
    const auto loud = RenderStereo(*a, 9600);
    CHECK(loud == RenderStereo(*b, 9600, 37));
    CHECK(Peak(loud) <= kLimiterCeiling && Peak(loud) > 0.9f, "peak %f", double(Peak(loud)));

    // Meters, and their way back to zero. The scope's picture number must not move with them.
    AudioSnapshot s = a->ReadSnapshot();
    CHECK(s.limiterGain < 1.0f && s.output[0] > 0.5f && s.output[1] > 0.5f);
    for (float m : s.meter) CHECK(m > 0.05f);
    a->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
    Render(*a, 480);
    const uint32_t picture = a->ReadSnapshot().sequence;
    Render(*a, 48000 * 4);
    s = a->ReadSnapshot();
    for (float m : s.meter) CHECK(m == 0.0f);
    CHECK(s.output[0] == 0.0f && s.output[1] == 0.0f && s.limiterGain == 1.0f && s.sequence == picture);

    // Moving a fader while a note sounds must not click.
    Core c = std::make_unique<AudioCore>();
    const float smooth[kNumParams] = {0.0f, 0.0f, 0.0f, 0.0f, 0.45f, 0.0f, 1.0f, 0.0f};
    for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, smooth[p]);
    Note(*c, 0, 33, true);
    const auto step = [](const std::vector<float>& x) {
        float largest = 0;
        for (size_t i = 1; i < x.size(); ++i) largest = std::max(largest, std::fabs(x[i] - x[i - 1]));
        return largest;
    };
    Render(*c, 9600);
    const float steady = step(Render(*c, 4800));
    c->Send({AudioEvent::Type::TrackLevel, 0, 0, 0.0f});
    CHECK(step(Render(*c, 2400)) < steady * 1.5f + 0.005f);
    c->Send({AudioEvent::Type::TrackLevel, 0, 0, kDefaultLevel});
    CHECK(step(Render(*c, 2400)) < steady * 1.5f + 0.005f);
    c->Send({AudioEvent::Type::TrackPan, 0, 0, 1.0f});
    CHECK(step(Render(*c, 2400)) < steady * 1.5f + 0.005f);
}

static void Throw(AudioCore& c, int id, bool on, int tracks = 255) {
    CHECK(c.Send({AudioEvent::Type::Throw, 0, uint8_t(id), on ? float(tracks) : -1.0f}));
}

static void TestPump() {
    const auto render = [](float depth, int source, bool mute) {
        Core c = std::make_unique<AudioCore>();
        for (int t = 0; t < 2; ++t) Param(*c, t, kDecay, 1.0f);
        c->Send({AudioEvent::Type::TrackLevel, 0, 0, 0.0f});  // only the effect of track 1 is wanted
        c->Send({AudioEvent::Type::Mute, 0, 0, mute ? 1.0f : 0.0f});
        c->Send({AudioEvent::Type::TrackPump, 1, 0, depth});
        c->Send({AudioEvent::Type::Fx, 0, kPumpSource, float(source) / 7.0f});
        Note(*c, 1, 57, true);
        Render(*c, 48000);
        Note(*c, 0, 36, true);
        return Render(*c, 48000);
    };
    const auto loudness = [](const std::vector<float>& x, float from, float to) {
        return Rms({x.begin() + long(from * 48000.0f), x.begin() + long(to * 48000.0f)});
    };
    const auto plain = render(0.0f, 0, false);
    const auto full = render(1.0f, 0, true);  // a muted source works too
    const auto half = render(0.5f, 0, false);
    // One control block and the limiter's look-ahead after the note, the other track is down.
    const std::vector<float> start(full.begin() + 16 + 48, full.begin() + 16 + 48 + 240);
    CHECK(Peak(start) < 0.02f * Peak(plain), "peak %f", double(Peak(start)));
    CHECK(std::fabs(loudness(half, 0.002f, 0.012f) / loudness(plain, 0.002f, 0.012f) - 0.5) < 0.03);
    const float release = PumpReleaseSeconds(DefaultFxParam(kPumpRelease));
    CHECK(loudness(full, release * 0.4f, release * 0.6f) < 0.75 * loudness(plain, release * 0.4f, release * 0.6f));
    for (size_t i = size_t((release + 0.01f) * 48000.0f); i < plain.size(); ++i) CHECK(full[i] == plain[i]);
    CHECK(render(1.0f, 1, false) == plain, "the source does not duck itself, and track 1 is not the source now");
}

// The effects on the finished mix, without the rest of the core.
static void TestMasterThrows() {
    constexpr double kStep = 6000.0;  // 120 BPM
    struct Rig {
        MasterThrows throws;
        std::vector<float> in, out;
        unsigned seed = 1;
        float hz = 0.0f;  // 0 = noise
        bool alike = true;
        void Run(int frames, bool playing = true) {
            for (int f = 0; f < frames; f += int(kControlFrames)) {
                const double at = playing ? double(in.size()) : -1.0;
                float mix[2][kControlFrames];
                for (size_t n = 0; n < kControlFrames; ++n) {
                    seed = seed * 1103515245u + 12345u;
                    const float x = hz > 0.0f ? 0.5f * std::sin(6.2831853f * hz * float(in.size()) / 48000.0f)
                                              : float(seed >> 16 & 0x7FFF) / 32768.0f - 0.5f;
                    mix[0][n] = x;
                    mix[1][n] = -x;
                    in.push_back(x);
                }
                throws.Process(mix, kStep, at);
                for (size_t n = 0; n < kControlFrames; ++n) {
                    CHECK(!alike || std::fabs(mix[1][n] + mix[0][n]) < 1e-5f, "both sides are treated alike: %g and %g",
                          double(mix[0][n]), double(mix[1][n]));
                    out.push_back(mix[0][n]);
                }
            }
        }
    };
    const auto close = [](float a, float b) { return std::fabs(a - b) < 1e-6f; };
    {
        // Pressed late in the second eighth. It plays on, and from the next eighth it repeats.
        Rig r;
        r.Run(12000 + 8000);
        CHECK(r.in == r.out, "nothing held, nothing changed");
        r.throws.SetHeld(1u << kStutter8);
        r.Run(4000 + 24000 + 4000);
        for (size_t i = 0; i < 24000; ++i) CHECK(r.out[i] == r.in[i], "before the beat, at %zu", i);
        for (size_t i = 24000 + 100; i < r.out.size(); ++i) {
            const size_t in = i % 12000;
            if (in >= 100 && in < 12000 - 70) CHECK(close(r.out[i], r.in[12000 + in]), "repeat, at %zu", i);
        }
        // A newer pad takes over on its own beat, and the older one again when it is let go.
        r.throws.SetHeld(1u << kStutter8 | 1u << kStutter16);
        r.Run(6000 + 12000);
        const size_t end = r.out.size();
        for (size_t i = end - 5000; i < end - 1000; ++i) CHECK(close(r.out[i], r.out[i - 6000]));
        // Let go: the live sound is back within 2 ms, and the next repeat has something to repeat.
        r.throws.SetHeld(0);
        r.Run(4800);
        for (size_t i = end + 96; i < r.out.size(); ++i) CHECK(close(r.out[i], r.in[i]));
        r.Run(32);
        // Stopped, it starts at once.
        r.throws.SetHeld(1u << kStutter32);
        const size_t press = r.out.size();
        r.Run(6000, false);
        for (size_t i = press + 100; i < press + 2900; ++i)
            CHECK(close(r.out[i], r.in[i - 3000]), "at %zu", i - press);
    }
    {
        // A short amount cuts every repeat short.
        Rig r;
        r.Run(24000);
        r.throws.SetAmount(0.0f);
        r.throws.SetHeld(1u << kStutter8);
        r.Run(24000);
        for (size_t i = 36000 + 1300; i < 48000 - 1; ++i) CHECK(r.out[i] == 0.0f);
        CHECK(std::fabs(r.out[36000 + 600]) > 0.0f);
    }
    const auto through = [&](int id, float hz) {
        Rig r;
        r.hz = hz;
        r.Run(4800);
        r.throws.SetHeld(uint16_t(1u << id));
        r.Run(48000);
        const double level = Rms({r.out.end() - 24000, r.out.end()}) / Rms({r.in.end() - 24000, r.in.end()});
        r.throws.SetHeld(0);
        r.Run(4800);
        for (size_t i = r.out.size() - 4000; i < r.out.size(); ++i) CHECK(r.out[i] == r.in[i], "gone when let go");
        return level;
    };
    CHECK(through(kLowPassThrow, 60.0f) > 0.9 && through(kLowPassThrow, 5000.0f) < 0.02);
    CHECK(through(kHighPassThrow, 60.0f) < 0.02 && through(kHighPassThrow, 8000.0f) > 0.9);
    CHECK(std::fabs(through(kBitcrush, 200.0f) - 1.0) < 0.1);
    {
        // REVERSE: each eighth plays the one before it backwards.
        Rig r;
        r.Run(24000);
        r.throws.SetHeld(kReverseBit);
        r.Run(24000);
        for (size_t i = 36000 + 30; i < 48000 - 70; ++i)
            CHECK(close(r.out[i], r.in[36000 - 1 - (i - 36000)]), "backwards, at %zu", i);
        r.throws.SetHeld(0);
        r.Run(4800);
        for (size_t i = 48000 + 96; i < r.out.size(); ++i) CHECK(r.out[i] == r.in[i]);
        // It also works while nothing plays.
        r.throws.SetHeld(kReverseBit);
        const size_t press = r.out.size();
        r.Run(12000, false);
        for (size_t i = 200; i < 11900; ++i) CHECK(close(r.out[press + i], r.in[press - 1 - i]), "stopped, at %zu", i);
    }
    {
        // TAPE STOP: slower and slower, then silence. The pitch halfway is half.
        Rig r;
        r.hz = 1000.0f;
        r.throws.SetAmount(1.0f);  // 1.5 s
        r.Run(4800);
        r.throws.SetHeld(kTapeBit);
        r.Run(96000);
        const auto crossings = [&r](size_t from, size_t to) {
            int count = 0;
            for (size_t i = from + 1; i < to; ++i) count += r.out[i - 1] < 0.0f && r.out[i] >= 0.0f;
            return count;
        };
        const int half = crossings(4800 + 36000 - 2400, 4800 + 36000 + 2400);
        CHECK(half >= 48 && half <= 52, "%d waves in 0.1 s", half);
        CHECK(Peak({r.out.end() - 20000, r.out.end()}) == 0.0f);
        float jump = 0.0f;
        for (size_t i = 4800; i < r.out.size(); ++i) jump = std::max(jump, std::fabs(r.out[i] - r.out[i - 1]));
        CHECK(jump < 0.08f, "no click: %f", double(jump));
        r.throws.SetHeld(0);
        r.Run(4800);
        for (size_t i = r.out.size() - 4000; i < r.out.size(); ++i) CHECK(r.out[i] == r.in[i], "gone when let go");
    }
    {
        // GATE: the first half of each sixteenth. CUT: nothing.
        Rig r;
        r.throws.SetHeld(kGateBit);
        r.Run(48000);
        const auto part = [&r](size_t from) { return Rms({r.out.begin() + long(from), r.out.begin() + long(from) + 2000}); };
        CHECK(part(24000 + 800) > 0.2 && part(24000 + 3800) < 0.002);
        r.throws.SetHeld(kCutBit);
        r.Run(4800);
        CHECK(Peak({r.out.end() - 4000, r.out.end()}) == 0.0f);
    }
    CHECK(GroupHeld(1u << (kDrumThrows + kReverse), 0) == kReverseBit && GroupHeld(1u << (kDrumThrows + kReverse), 1) == 0);
    CHECK(GroupHeld(0xFFFFu, 0) == 0 && GroupHeld(1u << (kRestThrows + kGroupCrush), 1) == 1u << kBitcrush);
    {
        // Every effect at once, at both ends of the strip, stays within bounds.
        for (float amount : {0.0f, 1.0f}) {
            Rig r;
            r.alike = false;  // the crusher makes a step of the smallest difference
            r.throws.SetAmount(amount);
            for (int i = 0; i < 400; ++i) {
                r.throws.SetHeld(uint32_t(i) * 2654435761u >> 12);
                r.Run(240);
            }
            CHECK(Peak(r.out) < 3.0f, "peak %f", double(Peak(r.out)));
        }
    }
}

static void TestThrows() {
    // Octaves, on engines that make their pitch in different ways. The DX7 is also exact at the strip's 2.
    for (const EngineId engine : {EngineId::DaisyVa, EngineId::Plaits, EngineId::MsfaDx7}) {
        const auto measure = [&](int id, float bend, double expected) {
            Core c = std::make_unique<AudioCore>();
            float params[kNumParams];
            for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(engine, 0, p);
            params[kDecay] = 1.0f;
            if (engine == EngineId::DaisyVa) params[kDetune] = params[kFold] = params[kSub] = 0.0f;
            if (engine == EngineId::Plaits) params[0] = 8.0f / 23.0f, params[1] = 0.5f, params[2] = 0.0f;
            CHECK(c->SwapEngine(0, engine, params));
            for (int p = 0; p < kNumParams; ++p) Param(*c, 0, p, params[p]);
            Render(*c, 480);
            c->DrainRetired();
            if (id >= 0) Throw(*c, id, true);
            c->Send({AudioEvent::Type::PitchBend, 0, 0, bend});
            Note(*c, 0, 57, true);
            return 1200.0 * std::log2(MeasureHz(Render(*c, 24000), expected) / expected);
        };
        const double normal = measure(-1, 0.0f, 220.0);
        for (const auto& [id, bend, hz] : {std::make_tuple(int(kOctaveUp), 0.0f, 440.0),
                                           std::make_tuple(int(kOctaveDown), 0.0f, 110.0),
                                           std::make_tuple(-1, 2.0f, 220.0 * std::pow(2.0, 2.0 / 12.0))}) {
            const double off = measure(id, bend, hz) - normal;
            CHECK(std::fabs(off) < 8.0, "%s, pad %d, bend %.0f: %.1f cents off", EngineName(engine), id, double(bend), off);
        }
    }

    // DRUM BREAK and SOLO: only the tracks they name go on. Ending them brings the others back.
    for (const int id : {int(kDrumBreak), int(kSoloThrow)}) {
        Core c = std::make_unique<AudioCore>(), alone = std::make_unique<AudioCore>();
        for (int t = 0; t < 2; ++t) Param(*c, t, kDecay, 1.0f);
        Param(*alone, 0, kDecay, 1.0f);
        Note(*c, 0, 45, true, 0.3f);
        Note(*c, 1, 60, true, 0.3f);
        Note(*alone, 0, 45, true, 0.3f);
        Render(*c, 4800);
        Render(*alone, 4800);
        Throw(*c, id, true, 1);
        Render(*c, 4800);
        Render(*alone, 4800);
        const auto x = Render(*c, 4800), y = Render(*alone, 4800);
        float difference = 0;
        for (size_t i = 0; i < x.size(); ++i) difference = std::max(difference, std::fabs(x[i] - y[i]));
        CHECK(difference < 1e-4f, "%f", double(difference));
        Throw(*c, id, false);
        Render(*c, 4800);
        CHECK(Rms(Render(*c, 4800)) > 1.2 * Rms(Render(*alone, 4800)));
    }

    // The second page: CUT for the drums leaves only the rest, and the other way round.
    for (const int id : {kDrumThrows + kCut, kRestThrows + kCut}) {
        Core c = std::make_unique<AudioCore>(), alone = std::make_unique<AudioCore>();
        const int stays = id < kRestThrows ? 1 : 0;
        for (AudioCore* core : {c.get(), alone.get()}) {
            for (int t = 0; t < 2; ++t) Param(*core, t, kDecay, 1.0f);
            for (int t = 0; t < 2; ++t)
                if (core == c.get() || t == stays) Note(*core, t, 45 + 15 * t, true, 0.3f);
        }
        Render(*c, 4800);
        Render(*alone, 4800);
        Throw(*c, id, true, 1);  // track 1 is the drums
        Render(*c, 4800);
        Render(*alone, 4800);
        const auto x = Render(*c, 4800), y = Render(*alone, 4800);
        float difference = 0;
        for (size_t i = 0; i < x.size(); ++i) difference = std::max(difference, std::fabs(x[i] - y[i]));
        CHECK(difference < 1e-4f, "%f", double(difference));
        Throw(*c, id, false);
        Render(*c, 4800);
        CHECK(Rms(Render(*c, 4800)) > 1.1 * Rms(Render(*alone, 4800)));
    }

    // DELAY and CLOUDS open the send of the tracks they name, and the tail goes on without the note.
    for (const int id : {int(kDelayThrow), int(kCloudsThrow)}) {
        for (const int tracks : {1, 2}) {
            Core c = std::make_unique<AudioCore>();
            Param(*c, 0, kDecay, 0.2f);
            if (id == kCloudsThrow) c->Send({AudioEvent::Type::Fx, 0, kFxDensity, 0.95f});
            Throw(*c, id, true, tracks);
            for (int i = 0; i < 4; ++i) {
                Note(*c, 0, 57, true);
                Render(*c, 4800);
                Note(*c, 0, 57, false);
            }
            Throw(*c, id, false);
            Render(*c, 9600);
            const float tail = Peak(Render(*c, 24000));
            CHECK(tracks == 1 ? tail > 0.005f : tail == 0.0f, "%s: tail %f", ThrowName(id), double(tail));
        }
    }

    // The lane holds effects by itself while the sequencer plays. A pad adds to it.
    {
        ThrowLane lane;
        lane.length = 8;
        CHECK(!lane.Remove(kCut));
        for (uint32_t step : {4u, 5u, 6u, 7u}) lane.Record(step, kRestThrows + kCut, 0, 1.0f);
        Core c = std::make_unique<AudioCore>();
        Param(*c, 1, kDecay, 1.0f);
        PatternState pattern;  // without steps
        pattern.bpm = 120.0f;  // a step is 6000 frames
        pattern.lane = lane;
        c->SetPattern(pattern);
        Note(*c, 1, 57, true);
        CHECK(Rms(Render(*c, 48000)) > 0.001, "nothing happens while stopped");
        pattern.playing = true;
        c->SetPattern(pattern);
        for (int round = 0; round < 2; ++round) {
            CHECK(Rms(Render(*c, 24000)) > 0.001);
            Render(*c, 1000);
            CHECK(Peak(Render(*c, 22000)) == 0.0f, "round %d", round);
            Render(*c, 1000);
        }
        Throw(*c, kRestThrows + kCut, true, 1);  // track 1 is the drums
        Render(*c, 1000);
        CHECK(Peak(Render(*c, 46000)) == 0.0f, "by hand");
        Render(*c, 1000);
        Throw(*c, kRestThrows + kCut, false);
        Render(*c, 1000);
        CHECK(Rms(Render(*c, 20000)) > 0.001, "back to the lane");
        CHECK(lane.Remove(kRestThrows + kCut) && lane == ThrowLane());
        lane.length = 4;
        lane.Record(0, kSoloThrow, 3, 0.5f);
        lane.Record(5, kDrumThrows, 6, 0.0f);
        CHECK(lane.tracks[kSoloThrow] == 3 && lane.drums == 6 && lane.held[1] == 1u << kDrumThrows);
        CHECK(lane.Remove(kSoloThrow) && lane.tracks[kSoloThrow] == 0 && lane.Any() == 1u << kDrumThrows);
    }

    // The card's buffer size changes nothing, whatever is held. Panic lets go of everything.
    Core a = std::make_unique<AudioCore>(), b = std::make_unique<AudioCore>();
    for (AudioCore* c : {a.get(), b.get()}) {
        PatternState pattern;
        InitDefaultPatterns(pattern);
        pattern.playing = true;
        c->SetPattern(pattern);
        for (int t = 1; t < kNumTracks; ++t) c->Send({AudioEvent::Type::TrackPump, uint8_t(t), 0, 0.8f});
        for (int id : {int(kStutter8T), int(kLowPassThrow), int(kOctaveUp), int(kDelayThrow), int(kBitcrush),
                       kDrumThrows + kGateChop, kRestThrows + kReverse, kRestThrows + kGroupRepeat})
            Throw(*c, id, true, id >= kDrumThrows ? 1 : 255);
        pattern.lane.length = 5;
        pattern.lane.Record(1, kStutter4, 0, 0.3f);
        pattern.lane.Record(3, kDrumThrows + kTapeStop, 0, 0.6f);
        c->SetPattern(pattern);
    }
    const auto loud = RenderStereo(*a, 96000);
    CHECK(loud == RenderStereo(*b, 96000, 37));
    CHECK(Peak(loud) > 0.02f && Peak(loud) <= kLimiterCeiling);
    a->SetPattern(PatternState());
    a->Send({AudioEvent::Type::Panic, 0, 0, 0.0f});
    Render(*a, 480);
    CHECK(Peak(Render(*a, 48000)) == 0.0f, "nothing repeats after Panic");
}

// Four locks on a step, also without a note, and what ends them.
static void TestStepLocks() {
    SeqStep step;
    CHECK(SetLock(step, kCutoff, 0.5f) && SetLock(step, kLockPan, 1.0f) && SetLock(step, kReso, 0.0f) &&
          SetLock(step, kDecay, 0.2f) && LockCount(step) == 4);
    CHECK(!SetLock(step, kShape, 0.1f) && !FindLock(step, kShape), "a fifth must not push one out");
    CHECK(SetLock(step, kLockPan, 0.0f) && FindLock(step, kLockPan)->value == 0, "but the four can change");
    CHECK(ClearLock(step, kCutoff) && !ClearLock(step, kCutoff) && LockCount(step) == 3 && FindLock(step, kDecay));
    CHECK(SetLock(step, kShape, 0.1f) && LockCount(step) == 4 && !SetLock(step, kNumLockSlots, 0.0f));

    const auto play = [](AudioCore& c, PatternState& pattern) {
        pattern.bpm = 120.0f;  // 6000 frames per step
        pattern.playing = true;
        c.SetPattern(pattern);
    };
    const auto held = [](PatternState& pattern, int s) {  // plays to the next note, or for the whole pattern
        SeqStep& st = pattern.tracks[0].steps[s];
        st.active = true;
        st.note = 57;
        st.gate = 16;
    };
    const auto peakOf = [&](const std::vector<float>& x, int side, int s) {
        return PeakIn(x, side, size_t(s) * 6000 + 2500, size_t(s) * 6000 + 5800);
    };
    const auto core = [] {
        Core c = std::make_unique<AudioCore>();
        Param(*c, 0, kDecay, 1.0f);
        Param(*c, 0, kCutoff, 1.0f);
        return c;
    };

    {  // LEVEL and PAN on notes, both on the same step
        Core c = core();
        PatternState pattern;
        for (int s = 0; s < 4; ++s) held(pattern, s);
        Core free = core();
        play(*free, pattern);
        const auto plain = RenderStereo(*free, 24000);
        SetLock(pattern.tracks[0].steps[1], kLockLevel, 0.0f);
        SetLock(pattern.tracks[0].steps[2], kLockPan, 0.0f);
        SetLock(pattern.tracks[0].steps[2], kLockLevel, 1.0f);
        play(*c, pattern);
        const auto x = RenderStereo(*c, 24000);
        CHECK(peakOf(x, 0, 0) > 0.05f && peakOf(x, 1, 0) > 0.05f);
        CHECK(peakOf(x, 0, 1) < 1e-4f && peakOf(x, 1, 1) < 1e-4f);
        CHECK(peakOf(x, 0, 2) > 1.5f * peakOf(x, 0, 0) && peakOf(x, 1, 2) < 1e-4f);
        for (int side = 0; side < 2; ++side)
            CHECK(std::fabs(peakOf(x, side, 3) - peakOf(plain, side, 3)) < 1e-3f, "the next note is back to the knob");
    }
    {  // A step without a note: the lock changes what still sounds, here a note held by hand
        Core c = core();
        Note(*c, 0, 57, true);
        PatternState pattern;
        SetLock(pattern.tracks[0].steps[2], kLockLevel, 0.0f);
        SetLock(pattern.tracks[0].steps[5], kLockLevel, 0.75f);
        play(*c, pattern);
        auto x = RenderStereo(*c, 6000 * 16);
        CHECK(peakOf(x, 0, 1) > 0.05f && peakOf(x, 0, 2) < 1e-4f && peakOf(x, 0, 4) < 1e-4f && peakOf(x, 0, 6) > 0.05f);
        RenderStereo(*c, 6000 * 3);  // silent again
        c->Send({AudioEvent::Type::TrackLevel, 0, 0, 0.75f});
        x = RenderStereo(*c, 6000);
        CHECK(PeakIn(x, 0, 2500, 5800) > 0.05f, "turning the knob ends the lock");
        RenderStereo(*c, 6000 * 15);
        CHECK(Peak(Render(*c, 3000)) < 1e-4f);
        for (SeqStep& s : pattern.tracks[0].steps) ClearLocks(s);
        c->SetPattern(pattern);
        RenderStereo(*c, 6000);
        CHECK(Peak(Render(*c, 3000)) > 0.05f, "erased locks end without a note");
    }
    {  // After a stop, notes played by hand sound as the knobs say
        Core c = core();
        PatternState pattern;
        held(pattern, 0);
        SetLock(pattern.tracks[0].steps[0], kLockLevel, 0.0f);
        play(*c, pattern);
        RenderStereo(*c, 9000);
        pattern.playing = false;
        c->SetPattern(pattern);
        RenderStereo(*c, 48000);
        Note(*c, 0, 57, true);
        CHECK(Peak(Render(*c, 6000)) > 0.05f);
    }
    {  // SEND B: only the locked note comes back from the delay
        for (const bool locked : {false, true}) {
            Core c = core();
            Param(*c, 0, kDecay, 0.1f);
            PatternState pattern;
            held(pattern, 0);
            if (locked) SetLock(pattern.tracks[0].steps[0], kLockSendB, 1.0f);
            play(*c, pattern);
            const auto x = Render(*c, 72000);
            const float echo = Peak(std::vector<float>(x.begin() + 17000, x.end()));
            CHECK(locked ? echo > 0.01f : echo < 1e-4f, "%g", double(echo));
        }
    }
    // REPEATS: the locks hold for every hit of the step. A knob of the engine, of the strip and of the mixer.
    for (const int slot : {int(kShape), int(kCutoff), int(kLockLevel)}) {
        const float value = slot == kLockLevel ? 0.3f : slot == kShape ? 0.9f : 0.2f;
        for (const int hits : {2, 4}) {
            const auto render = [&](bool lock, bool knob, int repeats) {
                Core c = core();
                PatternState pattern;
                held(pattern, 1);
                held(pattern, 2);
                pattern.tracks[0].steps[1].ratchet = uint8_t(repeats);
                if (lock) SetLock(pattern.tracks[0].steps[1], slot, value);
                if (knob && slot == kLockLevel) c->Send({AudioEvent::Type::TrackLevel, 0, 0, value});
                if (knob && slot != kLockLevel) Param(*c, 0, slot, value);
                play(*c, pattern);
                return RenderStereo(*c, 18000);
            };
            const auto away = [](const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to) {
                double sum = 0.0;
                for (size_t i = from * 2; i < to * 2; ++i) sum += std::fabs(double(a[i]) - double(b[i]));
                return sum;
            };
            const auto locked = render(true, false, hits), once = render(true, false, 1);
            const auto turned = render(false, true, hits), plain = render(false, false, hits);
            for (int hit = 0; hit < hits; ++hit) {  // each sounds as if the knob stood there
                const size_t from = 6000 + size_t(hit * 6000 / hits) + 400, to = from + 6000 / size_t(hits) / 2;
                CHECK(away(locked, turned, from, to) < 0.1 * away(plain, turned, from, to), "slot %d, hit %d of %d: %g, %g",
                      slot, hit + 1, hits, away(locked, turned, from, to), away(plain, turned, from, to));
            }
            CHECK(away(locked, once, 14500, 17800) < 0.01 * away(turned, once, 14500, 17800),
                  "slot %d: the note after it is as after a single hit", slot);
        }
    }
    {  // A knob turned between two hits counts for the second
        Core c = core();
        PatternState pattern;
        held(pattern, 0);
        pattern.tracks[0].steps[0].ratchet = 2;
        SetLock(pattern.tracks[0].steps[0], kLockLevel, 0.0f);
        play(*c, pattern);
        CHECK(Peak(RenderStereo(*c, 2500)) < 1e-4f);
        c->Send({AudioEvent::Type::TrackLevel, 0, 0, 0.75f});
        const auto x = RenderStereo(*c, 3400);
        CHECK(PeakIn(x, 0, 1000, 3300) > 0.05f);
    }
    {  // Values for a new engine must survive a swap in the middle of a lock
        Core c = core();
        PatternState pattern;
        held(pattern, 0);
        SetLock(pattern.tracks[0].steps[1], kShape, 1.0f);
        SetLock(pattern.tracks[0].steps[1], kLockLevel, 0.0f);
        play(*c, pattern);
        RenderStereo(*c, 7000);
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = DefaultParam(EngineId::DaisyDrum, 0, p);
        CHECK(c->SwapEngine(0, EngineId::DaisyDrum, params));
        RenderStereo(*c, 6000 * 16);
        CHECK(c->DrainRetired() == 1);
        CHECK(Peak(Render(*c, 6000)) >= 0.0f);
    }
}

// Mutes that wait for their bar switch on its first sample, before the notes that start there.
static void TestMuteAtBar() {
    constexpr size_t kBar = 16 * 6000;  // at 120 BPM
    const auto state = std::make_unique<PatternState>();
    PatternState& pat = *state;
    pat.playing = true;
    pat.bpm = 120.0f;
    for (SeqTrackPattern& track : pat.tracks) track = {};
    // bar: a note on the first step of the second bar, or one that lasts through both.
    const auto render = [&](bool bar, int track, uint8_t before, uint8_t after) {
        for (int t = 0; t < 3; ++t) {
            SeqTrackPattern& p = pat.tracks[t];
            p = {};
            p.length = 32;
            if (track >= 0 && t != track) continue;
            SeqStep& step = p.steps[bar ? 16 : 0];
            step.active = true;
            step.note = uint8_t(45 + 7 * t);
            step.gate = uint16_t(bar ? kGateUnits : kMaxGate);
        }
        Core c = std::make_unique<AudioCore>();
        for (int t = 0; t < 3; ++t) {
            Param(*c, t, kDecay, 1.0f);
            Param(*c, t, kFxSend, 0.0f);
            CHECK(c->Send({AudioEvent::Type::Mute, uint8_t(t), 0, before >> t & 1 ? 1.0f : 0.0f}));
        }
        c->SetPattern(pat);
        auto next = std::make_unique<PatternSwitch>();
        next->muteId = 1, next->muteAtStep = 16, next->silent = after;
        c->SetPatternSwitch(*next);
        std::vector<float> out = Render(*c, kBar + 6000);
        CHECK(c->SwitchedMuteId() == 1 && c->SwitchedId() == 0);
        return out;
    };
    const auto first = [](const std::vector<float>& a, const std::vector<float>& b) {
        size_t i = 0;
        while (i < a.size() && a[i] == b[i]) ++i;
        return i;
    };

    // Three tracks that sound go out at the bar. Each on its own, so that none hides another.
    size_t at[3];
    for (int t = 0; t < 3; ++t) {
        const auto held = render(false, t, 0, 0), muted = render(false, t, 0, 0x07);
        CHECK(Peak(held) > 0.01f);
        at[t] = first(held, muted);
        CHECK(at[t] >= kBar && at[t] < kBar + 64, "track %d changes at %zu", t + 1, at[t]);  // 48 of the limiter
    }
    CHECK(at[0] == at[1] && at[1] == at[2], "%zu %zu %zu", at[0], at[1], at[2]);
    // Notes that start on the bar: nothing of them is heard from tracks that go out, all of them from
    // tracks that come in.
    CHECK(Peak(render(true, -1, 0, 0x07)) == 0.0f);
    const auto in = render(true, -1, 0x07, 0), on = render(true, -1, 0, 0);
    CHECK(Peak(on) > 0.01f && first(in, on) == in.size(), "differs at %zu", first(in, on));
}

// Left, then right, at the same level whatever the master volume is, and then nothing.
// Four beats before the first step, and a click that is in no recording.
static void TestCountIn() {
    constexpr int kStep = 6000, kBar = 16 * kStep;  // at 120 BPM
    struct Click {
        int at, crossings;
        float peak;
    };
    const auto run = [&](int countIn, bool always, float level, float master, bool note, int frames, std::vector<int16_t>& tape) {
        Core c = std::make_unique<AudioCore>();
        c->Send({AudioEvent::Type::Click, 0, uint8_t(always), level});
        c->Send({AudioEvent::Type::MasterVolume, 0, 0, master});
        Render(*c, kSampleRate / 5);
        PatternState pat;
        pat.bpm = 120.0f;
        pat.playing = true;
        pat.countIn = uint8_t(countIn);
        pat.tracks[3].steps[0].active = note;
        tape.assign(size_t(2 * frames), int16_t(1));
        RecordSettings s;
        s.source = RecordSource::Output;
        CHECK(c->Tape().Arm(s, tape.data(), uint32_t(frames)));
        c->SetPattern(pat);
        std::vector<float> out(size_t(2 * frames));
        for (int at = 0; at < frames; at += int(kAudioFrames)) {
            c->Process(out.data() + 2 * at, kAudioFrames);
            const double position = double(at + int(kAudioFrames)) / kStep - countIn;
            CHECK(std::fabs(c->ReadTime().position - position) < 0.01, "%f at %d", c->ReadTime().position, at);
            if (position < -0.1) CHECK(c->SeqStep() == 0);
        }
        return out;
    };
    const auto clicksOf = [](const std::vector<float>& out) {
        std::vector<Click> clicks;
        int quiet = 1 << 20;
        for (int i = 0; i < int(out.size() / 2); ++i) {
            const float x = out[size_t(2 * i)];
            CHECK(x == out[size_t(2 * i + 1)], "both sides");
            if (std::fabs(x) > 1e-4f) {
                if (quiet > 5000) clicks.push_back({i, 0, 0.0f});
                quiet = 0;
            } else {
                ++quiet;
            }
            if (clicks.empty() || quiet > 5000) continue;
            clicks.back().peak = std::max(clicks.back().peak, std::fabs(x));
            if (i > 0 && (x < 0.0f) != (out[size_t(2 * i - 2)] < 0.0f)) ++clicks.back().crossings;
        }
        return clicks;
    };
    const int frames = 2 * kBar / int(kAudioFrames) * int(kAudioFrames);
    std::vector<int16_t> tape;
    for (const bool always : {false, true}) {
        const std::vector<Click> clicks = clicksOf(run(16, always, 0.6f, 0.8f, false, frames, tape));
        CHECK(clicks.size() == (always ? 8u : 4u), "%d", int(clicks.size()));
        for (size_t i = 0; i < clicks.size(); ++i) {
            const int off = clicks[i].at - int(i) * 4 * kStep - Limiter::kLatency;
            CHECK(off >= 0 && off <= 2, "click %d is %d off", int(i), off);
            CHECK(clicks[i].crossings > (i % 4 == 0 ? 120 : 70) && clicks[i].crossings < (i % 4 == 0 ? 160 : 110), "%d", clicks[i].crossings);
            CHECK(clicks[i].peak > 0.2f && clicks[i].peak < 0.35f, "%f", double(clicks[i].peak));
        }
        for (int16_t x : tape) CHECK(x == 0, "the click is in the take");
    }
    CHECK(clicksOf(run(0, true, 0.6f, 0.8f, false, frames, tape)).size() == 8 && clicksOf(run(0, false, 0.6f, 0.8f, false, frames, tape)).empty());
    CHECK(clicksOf(run(16, true, 0.0f, 0.8f, false, frames, tape)).empty() && clicksOf(run(16, true, 1.0f, 0.0f, false, frames, tape)).empty());

    // The first note, a bar later than without the count.
    std::vector<int16_t> plain;
    run(0, true, 1.0f, 0.8f, true, frames, plain);
    run(16, true, 1.0f, 0.8f, true, frames, tape);
    for (int i = 0; i < 2 * kBar; ++i) CHECK(tape[size_t(i)] == 0, "%d", i);
    for (int i = 0; i < 2 * kBar; ++i) CHECK(std::abs(tape[size_t(2 * kBar + i)] - plain[size_t(i)]) <= 40, "%d: %d and %d", i, tape[size_t(2 * kBar + i)], plain[size_t(i)]);
}

static void TestTestTone() {
    Core c = std::make_unique<AudioCore>();
    c->Send({AudioEvent::Type::MasterVolume, 0, 0, 0.0f});
    c->Send({AudioEvent::Type::TestTone, 0, 0, 1.0f});
    float peak[3][2] = {};
    for (int half = 0; half < 3; ++half)
        for (int n = 0; n < kSampleRate / 2 / int(kAudioFrames); ++n) {
            float out[kAudioFrames * 2];
            c->Process(out, kAudioFrames);
            if (n < 4) continue;  // the limiter is a little late
            for (size_t i = 0; i < kAudioFrames * 2; ++i) peak[half][i & 1] = std::max(peak[half][i & 1], std::fabs(out[i]));
        }
    CHECK(peak[0][0] > 0.12f && peak[0][0] < 0.13f && peak[0][1] == 0.0f, "%f %f", peak[0][0], peak[0][1]);
    CHECK(peak[1][1] > 0.12f && peak[1][1] < 0.13f && peak[1][0] == 0.0f, "%f %f", peak[1][0], peak[1][1]);
    CHECK(peak[2][0] == 0.0f && peak[2][1] == 0.0f);
}

int main(int argc, char** argv) {
    EnableFlushToZero();
    if (argc >= 2 && std::strcmp(argv[1], "alike") == 0) return TestSoundsDiffer(true), 0;
    if (argc >= 3 && std::strcmp(argv[1], "phrases") == 0) return RenderPhrases(argv[2], argc > 3 ? argv[3] : "");
    if (argc >= 3 && std::strcmp(argv[1], "sounds") == 0) return RenderSounds(argv[2], argc > 3 ? argv[3] : "");
    TestFactorySounds();  // first, as `sounds` renders them: the noise of the physical models starts the same
#if !defined(__arm__) && !defined(__SANITIZE_THREAD__)  // about the list of sounds, so once is enough, and slow there
    TestSoundsDiffer(false);
#endif
    TestCountIn();
    TestTestTone();
    TestPitch();
    TestKnobs();
    TestLevels();
    TestClicks();
    TestPeriodSizes();
    TestEngineSwap();
    TestEngineSwapClicks();
    TestEngineSwapThreaded();
    TestAnalogKnobs();
    TestPlaits();
    TestSixOpNames();
    TestChiptuneEnds();
    TestDaisyDrum();
    TestDrumModels();
    TestKit();
    TestPoly();
    TestNotesLimit();
    TestTone();
    TestRandomPatches();
    TestDx7();
    TestSequencer();
    TestPatternSwitch();
    TestMuteAtBar();
    TestLongNotes();
    TestDoublePattern();
    TestHarmony();
    TestFollow();
    TestArp();
    TestRecorder();
    TestTricks();
    TestChords();
    TestTiming();
    TestChordEngines();
    TestTransportAndStrip();
    TestPatternsAndPlocks();
    TestStepLocks();
    TestLimiter();
    TestDelay();
    TestResampler();
    TestClouds();
    TestMixer();
    TestTrim();
    TestStringLoudness();
    TestPump();
    TestMasterThrows();
    TestThrows();
    TestNoHeap();
    std::puts("audio_test ok");
}
