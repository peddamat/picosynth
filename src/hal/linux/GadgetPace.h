// Keeps the song in time when the sound card is our own USB gadget and the computer records nothing. The kernel then
// takes no sound, so a write would block for 10 s, and the audio thread is the clock of the sequencer.
#pragma once
#include <cstdint>

namespace monad {

class GadgetPace {
public:
    // The sound card's buffer. Longer than that without room for a block means that nobody listens.
    GadgetPace(int64_t periodNs, unsigned periods) : periodNs_(periodNs), patienceNs_(periodNs * (periods + 2)) {}

    // Once per block, on the audio thread. True: write the block. False: drop it, the time of one block has passed.
    // wait(ms): waits up to ms for room for a block, false if there is none. now(): ns of a steady clock.
    // sleepUntil(ns): of the same clock.
    template <class Wait, class Now, class SleepUntil>
    bool RoomForBlock(Wait wait, Now now, SleepUntil sleepUntil) {
        if (listening_) {
            if (wait(int((patienceNs_ + 999999) / 1000000))) return true;
            listening_ = false;
            next_ = now();  // the time in which nothing was played is not caught up, as after a dropout
            return false;
        }
        if (wait(0)) {
            listening_ = true;
            return true;
        }
        next_ += periodNs_;
        const int64_t time = now();
        if (next_ < time) next_ = time;  // held up by something else
        else sleepUntil(next_);
        return false;
    }

    bool Listening() const { return listening_; }

private:
    int64_t periodNs_, patienceNs_, next_ = 0;
    bool listening_ = true;
};

}  // namespace monad
