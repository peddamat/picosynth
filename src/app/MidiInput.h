// Turns the bytes of a MIDI port into events for the audio thread: notes, sustain pedal and pitch wheel of eight channels
// for the eight tracks. Knows no port and no thread. What a page shows is not changed by it.
#pragma once
#include <cstddef>
#include <cstdint>

#include "core/Config.h"
#include "core/Events.h"

namespace monad {

class MidiInput {
public:
    using Send = void (*)(void* user, const AudioEvent& event);
    MidiInput(Send send, void* user) : send_(send), user_(user) {}

    // firstChannel: of track 1, 1 to 9. The other tracks are on the next ones. It may change at
    // any time: a held note ends on the track where it began.
    void Feed(const uint8_t* bytes, size_t count, int firstChannel);
    // Ends everything that sounds, for example when the port is gone.
    void ReleaseAll();

private:
    void Message(int track);
    void NoteOn(int channel, int track, int note, int velocity);
    void NoteOff(int channel, int note);
    void EndNotes(int channel, bool onlySustained);
    void Bend(int track, float semitones);

    Send send_;
    void* user_;
    uint8_t status_ = 0;  // 0: none, for example in a SysEx message
    uint8_t data_[2] = {};
    int have_ = 0;
    uint8_t heldOn_[16][128] = {};      // by channel: the track it sounds on + 1, or 0
    bool sustained_[16][128] = {};      // the key is up, the pedal holds it
    bool pedal_[16] = {};
    bool bent_[kNumTracks] = {};
};

}  // namespace monad
