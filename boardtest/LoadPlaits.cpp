#include <cstring>

#include "Load.h"
#include "plaits/dsp/voice.h"
#include "stmlib/utils/buffer_allocator.h"

namespace {
constexpr int kFrames = 16;  // 8 blocks per period
static_assert(plaits::kBlockSize == kFrames, "boardtest/CMakeLists.txt should have patched kBlockSize");

const char* const kNames[kNumPlaitsEngines] = {
    "VA+VCF", "PHASE DIST", "6-OP FM A", "6-OP FM B", "6-OP FM C", "WAVE TERRAIN", "STRING MACHINE", "CHIPTUNE",
    "VA", "WAVESHAPER", "2-OP FM", "FORMANT", "HARMONIC", "WAVETABLE", "CHORD", "SPEECH",
    "SWARM", "NOISE", "PARTICLE", "STRING", "MODAL", "BASS DRUM", "SNARE DRUM", "HI-HAT"};

class PlaitsLoad final : public Load {
public:
    explicit PlaitsLoad(int engine) : noise_(unsigned(engine) + 1) {
        stmlib::BufferAllocator allocator(memory_, sizeof memory_);
        voice_.Init(&allocator);
        std::memset(&patch_, 0, sizeof patch_);
        std::memset(&mod_, 0, sizeof mod_);
        patch_.engine = engine;
        patch_.decay = 0.6f;
        patch_.lpg_colour = 0.5f;
        mod_.trigger_patched = true;
        NewNote();
    }

    void Run() override {
        if (++period_ % 90 == 0) NewNote();  // a new note four times a second
        mod_.trigger = period_ % 90 < 20 ? 1.0f : 0.0f;
        for (int i = 0; i < 8; ++i) voice_.Render(patch_, mod_, frames_, kFrames);
    }

    float Peak() const override { return PeakOf(&frames_[0].out, kFrames * 2); }

private:
    void NewNote() {
        patch_.note = 36.0f + noise_.Next() * 36.0f;
        patch_.harmonics = noise_.Next();
        patch_.timbre = noise_.Next();
        patch_.morph = noise_.Next();
    }

    Noise noise_;
    plaits::Voice voice_;
    plaits::Patch patch_;
    plaits::Modulations mod_;
    plaits::Voice::Frame frames_[kFrames];
    alignas(16) char memory_[16384];
    int period_ = 0;
};
}  // namespace

const char* PlaitsEngineName(int engine) { return kNames[engine]; }
LoadPtr MakePlaits(int engine) { return LoadPtr(new PlaitsLoad(engine)); }
