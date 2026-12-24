#pragma once
#include <limits.h>
#include <pthread.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "core/Config.h"
#include "engine/AudioCore.h"
#include "engine/Params.h"
#include "hal/Mk3Backend.h"
#include "ui/Ui.h"

namespace monad {

// The groovebox's own screens, with something moving in every frame.
class Screens {
public:
    Screens() {
        state_.audio = &audio_;
        for (int p = 0; p < kNumParams; ++p) state_.params[p] = DefaultParam(0, p);
    }
    int Frame(Mk3Backend& panel) {  // a playing note and one turning knob
        ++audio_.sequence;
        const float bend = float(++frame_) * 0.1f;
        for (int i = 0; i < kScopePoints; ++i) audio_.scope[i] = 0.4f * std::sin(float(i) * 0.056f + bend) + 0.1f * std::sin(float(i) * 0.31f);
        state_.params[kCutoff] = 0.5f + 0.4f * std::sin(bend * 0.3f);
        FrameStats stats;
        ui_.Render(state_, panel, &stats);
        return stats.bytes;
    }

private:
    Ui ui_;
    AudioSnapshot audio_;
    UiState state_;
    int frame_ = 0;
};

// Bounded thread stack so mlockall(MCL_CURRENT | MCL_FUTURE) does not pin glibc's 8 MB default
// per thread on a 64 MB board.
template <typename Fn>
pthread_t StartSmallThread(Fn& fn) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    const size_t stack = std::max<size_t>(256 * 1024, size_t(PTHREAD_STACK_MIN));
    pthread_attr_setstacksize(&attr, stack);
    pthread_t id{};
    const auto trampoline = [](void* arg) -> void* {
        (*static_cast<Fn*>(arg))();
        return nullptr;
    };
    const int err = pthread_create(&id, &attr, trampoline, &fn);
    pthread_attr_destroy(&attr);
    if (err != 0) {
        std::fprintf(stderr, "pthread_create failed: %d\n", err);
        std::exit(1);
    }
    return id;
}

}  // namespace monad
