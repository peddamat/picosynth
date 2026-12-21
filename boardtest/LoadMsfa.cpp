#include <cstring>

#include "Load.h"
// MSFA defines N, min and max for itself, so it stays in this file.
#include "synth.h"
#include "controllers.h"
#include "dx7note.h"
#include "exp2.h"
#include "freqlut.h"
#include "lfo.h"
#include "patch.h"
#include "pitchenv.h"
#include "sin.h"

extern char epiano[];  // the DX7 bank built into MSFA's synth_unit.cc

namespace {
class MsfaLoad final : public Load {
public:
    MsfaLoad() {
        static bool ready = false;
        if (!ready) {
            Freqlut::init(48000);
            Exp2::init();
            Tanh::init();
            Sin::init();
            Lfo::init(48000);
            PitchEnv::init(48000);
            ready = true;
        }
        UnpackPatch(epiano, patch_);
        lfo_.reset(patch_ + 137);
        std::memset(&controllers_, 0, sizeof controllers_);
        controllers_.values_[kControllerPitch] = 0x2000;
    }

    void Run() override {
        if (period_++ % 90 == 0) {
            std::memset(static_cast<void*>(&note_), 0, sizeof note_);
            note_.init(patch_, 40 + period_ / 90 * 7 % 36, 100);
            lfo_.keydown();
        }
        for (int block = 0; block < 2; ++block) {  // MSFA works in blocks of 64
            std::memset(buffer_, 0, sizeof buffer_);
            const int32_t value = lfo_.getsample(), delay = lfo_.getdelay();
            note_.compute(buffer_, value, delay, &controllers_);
        }
    }

    float Peak() const override { return PeakOf(buffer_, N); }

private:
    alignas(16) int32_t buffer_[N];
    char patch_[156];
    Lfo lfo_;
    Controllers controllers_;
    Dx7Note note_;
    int period_ = 0;
};
}  // namespace

LoadPtr MakeMsfa() { return LoadPtr(new MsfaLoad()); }
