#include <cmath>
#include <cstring>

#include "Load.h"
#include "clouds/dsp/granular_processor.h"

namespace {
constexpr int kFrames = 32;  // Clouds runs at 32 kHz
const char* const kNames[kNumCloudsModes] = {"GRANULAR", "STRETCH", "LOOPING DELAY", "SPECTRAL"};

class CloudsLoad final : public Load {
public:
    explicit CloudsLoad(int mode) : noise_(99) {
        std::memset(static_cast<void*>(&processor_), 0, sizeof processor_);
        processor_.Init(large_, sizeof large_, small_, sizeof small_);
        processor_.set_num_channels(2);
        processor_.set_low_fidelity(false);
        processor_.set_playback_mode(clouds::PlaybackMode(mode));
        clouds::Parameters* p = processor_.mutable_parameters();
        std::memset(p, 0, sizeof *p);
        p->position = 0.3f;
        p->size = 0.6f;
        p->density = 0.9f;  // many grains
        p->texture = 0.7f;
        p->dry_wet = 0.7f;
        p->stereo_spread = 0.5f;
        p->feedback = 0.3f;
        p->reverb = 0.5f;
        processor_.Prepare();
    }

    void Run() override {
        clock_ += 256;  // 128 frames at 48 kHz = 85.33 at 32 kHz, counted in thirds
        while (clock_ >= 3 * kFrames) {
            clock_ -= 3 * kFrames;
            for (auto& f : in_) {
                phase_ += 220.0f / 32000.0f;
                phase_ -= std::floor(phase_);
                f.l = short(phase_ * 8000.0f + noise_.Next() * 2000.0f);
                f.r = short(8000.0f - phase_ * 8000.0f);
            }
            processor_.mutable_parameters()->pitch = 12.0f * std::sin(float(++blocks_) * 0.001f);
            processor_.Process(in_, out_, kFrames);
            processor_.Prepare();
        }
    }

    float Peak() const override { return PeakOf(&out_[0].l, kFrames * 2); }

private:
    Noise noise_;
    clouds::GranularProcessor processor_;
    alignas(16) uint8_t large_[118784];
    alignas(16) uint8_t small_[65536 - 128];
    clouds::ShortFrame in_[kFrames], out_[kFrames];
    int clock_ = 0, blocks_ = 0;
    float phase_ = 0.0f;
};
}  // namespace

const char* CloudsModeName(int mode) { return kNames[mode]; }
LoadPtr MakeClouds(int mode) { return LoadPtr(new CloudsLoad(mode)); }
