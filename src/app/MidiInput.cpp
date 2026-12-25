#include "app/MidiInput.h"

namespace monad {

namespace {
constexpr float kBendSemitones = 2.0f;  // as the strip
constexpr int kSustain = 64, kAllSoundOff = 120, kResetControllers = 121, kAllNotesOff = 123;
}  // namespace

void MidiInput::Feed(const uint8_t* bytes, size_t count, int firstChannel) {
    for (size_t i = 0; i < count; ++i) {
        const uint8_t b = bytes[i];
        if (b >= 0xF8) continue;  // clock and the like, allowed inside other messages
        if (b >= 0x80) {
            status_ = b < 0xF0 ? b : 0;  // SysEx and the rest of 0xF_ are skipped up to the next status
            have_ = 0;
            continue;
        }
        if (!status_) continue;
        data_[have_++] = b;
        const int type = status_ & 0xF0;
        if (have_ < (type == 0xC0 || type == 0xD0 ? 1 : 2)) continue;
        have_ = 0;  // the next one may come without a status
        Message((status_ & 15) - (firstChannel - 1));
    }
}

// track: may be none of ours. Then only what is held can still end.
void MidiInput::Message(int track) {
    const int channel = status_ & 15;
    const bool ours = track >= 0 && track < kNumTracks;
    switch (status_ & 0xF0) {
        case 0x80: NoteOff(channel, data_[0]); break;
        case 0x90:
            if (data_[1] == 0)
                NoteOff(channel, data_[0]);
            else if (ours)
                NoteOn(channel, track, data_[0], data_[1]);
            break;
        case 0xB0:
            if (data_[0] == kSustain) {
                pedal_[channel] = data_[1] >= 64;
                if (!pedal_[channel]) EndNotes(channel, true);
            } else if (data_[0] == kAllSoundOff || data_[0] >= kAllNotesOff) {
                pedal_[channel] = false;
                EndNotes(channel, false);
            } else if (data_[0] == kResetControllers) {
                pedal_[channel] = false;
                EndNotes(channel, true);
                if (ours) Bend(track, 0.0f);
            }
            break;
        case 0xE0:
            if (ours) Bend(track, float((data_[1] << 7 | data_[0]) - 8192) / 8192.0f * kBendSemitones);
            break;
        default: break;
    }
}

void MidiInput::NoteOn(int channel, int track, int note, int velocity) {
    // The same key again, held by the pedal or sent twice: one note, or the first would never end.
    if (heldOn_[channel][note])
        send_(user_, {AudioEvent::Type::NoteOff, uint8_t(heldOn_[channel][note] - 1), uint8_t(note), 0.0f});
    heldOn_[channel][note] = uint8_t(track + 1);
    sustained_[channel][note] = false;
    send_(user_, {AudioEvent::Type::NoteOn, uint8_t(track), uint8_t(note), float(velocity) / 127.0f});
}

void MidiInput::NoteOff(int channel, int note) {
    if (!heldOn_[channel][note]) return;
    if (pedal_[channel]) {
        sustained_[channel][note] = true;
        return;
    }
    send_(user_, {AudioEvent::Type::NoteOff, uint8_t(heldOn_[channel][note] - 1), uint8_t(note), 0.0f});
    heldOn_[channel][note] = 0;
}

void MidiInput::EndNotes(int channel, bool onlySustained) {
    for (int note = 0; note < 128; ++note) {
        if (!heldOn_[channel][note] || (onlySustained && !sustained_[channel][note])) continue;
        send_(user_, {AudioEvent::Type::NoteOff, uint8_t(heldOn_[channel][note] - 1), uint8_t(note), 0.0f});
        heldOn_[channel][note] = 0;
        sustained_[channel][note] = false;
    }
}

void MidiInput::Bend(int track, float semitones) {
    bent_[track] = semitones != 0.0f;
    send_(user_, {AudioEvent::Type::PitchBend, uint8_t(track), 0, semitones});
}

void MidiInput::ReleaseAll() {
    status_ = 0;
    have_ = 0;
    for (int channel = 0; channel < 16; ++channel) {
        pedal_[channel] = false;
        EndNotes(channel, false);
    }
    for (int track = 0; track < kNumTracks; ++track)
        if (bent_[track]) Bend(track, 0.0f);
}

}  // namespace monad
