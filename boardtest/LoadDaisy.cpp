#include "Drums/analogbassdrum.h"
#include "Drums/analogsnaredrum.h"
#include "Drums/hihat.h"
#include "Load.h"
#include "core/Config.h"
#include "engine/DaisyVoice.h"
#include "engine/Params.h"
#include "engine/TrackStrip.h"

namespace {
using namespace monad;

class VoiceLoad final : public Load {
public:
    VoiceLoad() {
        voice_.Init(48000.0f);
        strip_.Init(48000.0f);
        strip_.SetParam(kDecay, 1.0f);
        voice_.SetParam(kFold, 0.4f);
        voice_.SetParam(kSub, 0.3f);
    }
    void Run() override {
        if (period_++ % 90 == 0) {
            voice_.NoteOn(uint8_t(40 + period_ / 90 * 5 % 30), 0.9f);
            strip_.NoteOn(0.9f);
        }
        for (size_t i = 0; i < kAudioFrames / kControlFrames; ++i) {
            voice_.Process(block_, kControlFrames);
            strip_.Process(block_, kControlFrames);
        }
    }

    float Peak() const override { return PeakOf(block_, int(kControlFrames)); }

private:
    DaisyVoice voice_;
    TrackStrip strip_;
    float block_[kControlFrames];
    int period_ = 0;
};

template <typename Drum>
class DrumLoad final : public Load {
public:
    DrumLoad() { drum_.Init(48000.0f); }
    void Run() override {
        const bool hit = period_++ % 90 == 0;
        for (int i = 0; i < 128; ++i) out_[i] = drum_.Process(hit && i == 0);
    }
    float Peak() const override { return PeakOf(out_, 128); }

private:
    Drum drum_;
    int period_ = 0;
    float out_[128] = {};
};
}  // namespace

LoadPtr MakeDaisyVoice() { return LoadPtr(new VoiceLoad()); }
const char* DaisyDrumName(int which) {
    static const char* const names[3] = {"808 BASS DRUM", "808 SNARE", "HI-HAT"};
    return names[which];
}
LoadPtr MakeDaisyDrum(int which) {
    if (which == 0) return LoadPtr(new DrumLoad<daisysp::AnalogBassDrum>());
    if (which == 1) return LoadPtr(new DrumLoad<daisysp::AnalogSnareDrum>());
    return LoadPtr(new DrumLoad<daisysp::HiHat<>>());
}
