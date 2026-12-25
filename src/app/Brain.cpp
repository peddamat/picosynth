// BRAIN: tracks that follow the key, and the pads that lead them through its chords.
#include <algorithm>

#include "app/App.h"

namespace monad {

// Every round of the input loop. The audio thread gets the key ahead of its step, like a pattern that is queued, and
// once the step has come it is made the current one here.
void App::ServiceBrain() {
    const auto relaxed = std::memory_order_relaxed;
    BrainPlay play = pattern_.brain;
    if (!brain_.on) brain_.leading = false;
    play.tracks = 0;
    for (int t = 0; brain_.on && t < kNumTracks; ++t) {
        float params[kNumParams];
        for (int p = 0; p < kNumParams; ++p) params[p] = model_.params[t][p].load(relaxed);
        if ((brain_.followMask >> t & 1) && FollowsKey(EngineId(model_.engine[t].load(relaxed)), params))
            play.tracks |= uint8_t(1u << t);
    }

    const bool waits = pattern_.playing && brain_.on && bank_.quantize != QuantizeMode::Off;
    const auto arrive = [&](const BrainKey& key) {
        play.key = key;
        play.nextAt = UINT32_MAX;
        brain_.degree = key.degree;  // the chord that is heard, for the pads
        if (brain_.cue == brain_.degree) brain_.cue = -1;
    };
    if (play.nextAt != UINT32_MAX && (!waits || core_.SeqStep() >= play.nextAt)) arrive(play.next);
    const uint8_t size = uint8_t(ScaleSize(brain_.scale));
    const BrainKey wanted{brain_.root, brain_.scale, uint8_t((brain_.cue >= 0 ? brain_.cue : brain_.degree) % size)};
    if (wanted == play.key) {
        play.nextAt = UINT32_MAX;
    } else if (!waits) {
        arrive(wanted);
    } else {  // also after RESTART, which counts the steps from 0 again
        const uint32_t every = QuantizeSteps(bank_.quantize);
        play.next = wanted;
        play.nextAt = std::min(play.nextAt, (core_.SeqStep() / every + 1u) * every);
    }
    if (brain_ != shownBrain_) PublishBrain();

    BrainPlay& now = pattern_.brain;
    if (play.tracks == now.tracks && play.key == now.key && play.nextAt == now.nextAt &&
        (play.nextAt == UINT32_MAX || play.next == now.next))
        return;
    now = play;
    PublishPattern();
}

void App::SetLeading(bool on) {
    if (on) brain_.on = true;  // without it nothing would follow
    brain_.leading = on;
    if (!on) brain_.cue = -1;
    PublishBrain();
}

// A pad of the pad mode page while LEAD is on. The chord that plays takes back the one that waits.
void App::LeadTo(int pad) {
    if (pad >= ScaleSize(brain_.scale)) return;
    brain_.cue = pad == brain_.degree ? int8_t(-1) : int8_t(pad);
    PublishBrain();
}

}  // namespace monad
