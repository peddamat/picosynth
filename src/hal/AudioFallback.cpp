#include "hal/AudioFallback.h"

namespace monad {

bool AudioFallback::Start(Callback callback, void* user) {
    Stop();
    callback_ = callback;
    user_ = user;
    hadCard_ = card_.Start(callback, user);
    now_ = hadCard_ ? &card_ : silent_.Start(callback, user) ? &silent_ : nullptr;
    return now_ != nullptr;
}

void AudioFallback::Stop() {
    if (now_) now_->Stop();
    now_ = nullptr;
}

bool AudioFallback::Service() {
    if (!hadCard_) return false;
    if (OnCard()) {
        if (!card_.Lost()) return false;
        card_.Stop();
        now_ = silent_.Start(callback_, user_) ? &silent_ : nullptr;
        return true;
    }
    if (!card_.Present()) return false;
    Stop();
    if (card_.Start(callback_, user_)) {
        now_ = &card_;
        return true;
    }
    // Present, but not ready yet.
    now_ = silent_.Start(callback_, user_) ? &silent_ : nullptr;
    return false;
}

void AudioFallback::Reopen() {
    if (!OnCard()) return;  // the new settings are used when it is back
    card_.Stop();
    now_ = card_.Start(callback_, user_) ? &card_ : silent_.Start(callback_, user_) ? &silent_ : nullptr;
}

}  // namespace monad
