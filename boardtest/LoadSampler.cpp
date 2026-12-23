#include <cmath>

#include "Load.h"
#include "core/Config.h"
#include "engine/Params.h"
#include "engine/SampleVoice.h"
#include "engine/TrackStrip.h"

namespace {
using namespace monad;

SamplePtr MakeNoiseSample(SamplePool& pool) {
    // 4 s of stereo: bigger than the CPU caches, like a real sample.
    std::shared_ptr<Sample> sample = pool.Allocate(4 * 48000, 2);
    if (!sample) return nullptr;
    Noise noise(7);
    for (uint32_t i = 0; i < sample->frames * 2; ++i) sample->Data()[i] = int16_t(noise.Next() * 24000.0f - 12000.0f);
    return sample;
}

class SamplerLoad final : public Load {
public:
    SamplerLoad() : voice_(MakeNoiseSample(pool_)) {
        voice_.Init(48000.0f);
        for (int p = 0; p < kNumParams; ++p) voice_.SetParam(p, DefaultParam(EngineId::Sampler, 0, p));
        strip_.Init(48000.0f);
        strip_.SetBypassEnvelope(true);
    }
    void Run() override {
        if (period_++ % 360 == 0)
            for (int n = 0; n < kSampleVoices; ++n) voice_.NoteOn(uint8_t(61 + n * 2), 0.9f);
        for (size_t i = 0; i < kAudioFrames / kControlFrames; ++i) {
            voice_.ProcessStereo(left_, right_, kControlFrames);
            strip_.Process(left_, right_, kControlFrames);
        }
    }
    float Peak() const override { return PeakOf(left_, int(kControlFrames)); }

private:
    SamplePool pool_;
    SampleVoice voice_;
    TrackStrip strip_;
    float left_[kControlFrames] = {}, right_[kControlFrames] = {};
    int period_ = 0;
};
}  // namespace

LoadPtr MakeSampler() { return LoadPtr(new SamplerLoad()); }
