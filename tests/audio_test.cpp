// Offline checks of the sound engine: pitch, knobs, levels, clicks and memory use.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

#include "check.h"
#include "engine/AudioCore.h"
#include "engine/Params.h"

using namespace monad;

// ---- Counts heap use while guard is on. On a native Linux build it also catches malloc from C code.
static thread_local bool guard = false;
static thread_local int heapCalls = 0;
#ifdef MONAD_HOOK_MALLOC  // set by CMake
extern "C" void* __libc_malloc(size_t);
extern "C" void __libc_free(void*);
extern "C" void* malloc(size_t n) {
    if (guard) ++heapCalls;
    return __libc_malloc(n);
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
    for (int slot = 0; slot < kNumParams; ++slot) {
        const auto low = render(slot, 0.1f), high = render(slot, 0.9f);
        std::vector<float> difference(low.size());
        for (size_t i = 0; i < low.size(); ++i) difference[i] = low[i] - high[i];
        const double change = Rms(difference) / std::max(Rms(low), Rms(high));
        std::printf("  %-8s changes the sound by %3.0f%%\n", ParamName(slot), change * 100);
        if (slot == kFxSend)
            CHECK(change == 0.0, "FX SEND must be silent in Milestone 1");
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

static void TestNoHeap() {
    Core c = std::make_unique<AudioCore>();
    float out[kAudioFrames * 2];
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
        for (int t = 0; t < kNumTracks; ++t) {
            c->Send({AudioEvent::Type::Param, uint8_t(t), uint8_t(i & 7), float(i % 100) / 99.0f});
            c->Send({i & 1 ? AudioEvent::Type::NoteOff : AudioEvent::Type::NoteOn, uint8_t(t), uint8_t(30 + i % 60), 1.0f});
            c->Send({AudioEvent::Type::ScopeTrack, uint8_t(i >> 4 & 7), 0, 0});
            c->Send({AudioEvent::Type::Mute, uint8_t(t), 0, float(i >> 6 & 1)});
        }
        guard = true;
        c->Process(out, kAudioFrames);
        guard = false;
    }
    CHECK(heapCalls == 0, "%d heap calls on the audio thread", heapCalls);
}

int main() {
    EnableFlushToZero();
    TestPitch();
    TestKnobs();
    TestLevels();
    TestClicks();
    TestPeriodSizes();
    TestNoHeap();
    std::puts("audio_test ok");
}
