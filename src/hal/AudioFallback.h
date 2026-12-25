// Keeps the song going when the sound card is unplugged: silently, until the card is back.
#pragma once
#include "hal/AudioBackend.h"

namespace monad {

class AudioFallback final : public AudioBackend {
public:
    AudioFallback(AudioBackend& card, AudioBackend& silent) : card_(card), silent_(silent) {}
    ~AudioFallback() override { Stop(); }

    AudioFallback(const AudioFallback&) = delete;
    AudioFallback& operator=(const AudioFallback&) = delete;

    // On the card, or silently if it does not open. False if neither works.
    bool Start(Callback callback, void* user) override;
    void Stop() override;
    // Same thread as Start and Stop, a few times a second. Changes over if the card was lost or is back, and then
    // returns true. Only one of the two ever runs, so the callback never runs twice at once.
    bool Service();

    // Opens the card again, after its settings were changed. Same thread as Service.
    void Reopen();

    bool OnCard() const { return now_ == &card_; }
    const char* Error() const override { return OnCard() ? card_.Error() : silent_.Error(); }
    const char* Description() const override { return now_ ? now_->Description() : ""; }

private:
    AudioBackend& card_;
    AudioBackend& silent_;
    AudioBackend* now_ = nullptr;
    Callback callback_ = nullptr;
    void* user_ = nullptr;
    bool hadCard_ = false;  // a card that never opened is not tried again
};

}  // namespace monad
