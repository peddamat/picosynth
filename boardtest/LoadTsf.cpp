#include <sstream>

#include "../tests/MakeSoundFont.h"
#include "Load.h"
#include "core/Config.h"
#include "engine/SoundFont.h"
#include "engine/TrackStrip.h"

namespace {
using namespace monad;

// The preset "Filter": two layers per note, each with TinySoundFont's own low-pass filter.
class SoundFontLoad final : public Load {
public:
    explicit SoundFontLoad(int notes) : voice_(MakeFont(pool_)), notes_(notes) {
        voice_.Init(48000.0f);
        for (int p = 0; p < kNumParams; ++p) voice_.SetParam(p, DefaultParam(EngineId::SoundFont, 0, p));
        voice_.SetParam(0, 0.5f);  // the middle one of three banks
        strip_.Init(48000.0f);
        strip_.SetBypassEnvelope(true);
    }
    void Run() override {
        if (period_++ % 360 == 0)
            for (int n = 0; n < notes_; ++n) voice_.NoteOn(uint8_t(49 + n * 5), 0.9f);
        for (size_t i = 0; i < kAudioFrames / kControlFrames; ++i) {
            voice_.ProcessStereo(left_, right_, kControlFrames);
            strip_.Process(left_, right_, kControlFrames);
        }
    }
    float Peak() const override { return PeakOf(left_, int(kControlFrames)); }

private:
    static SoundFontPtr MakeFont(SamplePool& pool) {
        std::istringstream file(SoundFontMaker::Make(), std::ios::binary);
        LoadError error;
        return ReadSoundFont(file, pool, {}, error);
    }

    SamplePool pool_;
    SoundFontVoice voice_;
    TrackStrip strip_;
    float left_[kControlFrames] = {}, right_[kControlFrames] = {};
    int notes_, period_ = 0;
};
}  // namespace

LoadPtr MakeSoundFont(int notes) { return LoadPtr(new SoundFontLoad(notes)); }
