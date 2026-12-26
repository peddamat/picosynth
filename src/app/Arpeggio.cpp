// NOTE REPEAT with the notes of all held pads, the arpeggio made of them, and the strum of chords.
#include <algorithm>

#include "app/App.h"

namespace monad {

namespace {
void AddNotes(NoteRepeatState& r, const uint8_t* notes, int count) {
    for (int i = 0; i < count; ++i) {
        const uint8_t* const end = r.notes + r.noteCount;
        if (r.noteCount < kRepeatNotes && std::find<const uint8_t*>(r.notes, end, notes[i]) == end)
            r.notes[r.noteCount++] = notes[i];
    }
}
}  // namespace

void App::RepeatPadDown(int pad, float velocity) {
    NoteRepeatState& r = pattern_.repeat;
    const uint8_t track = padHeldTrack_[pad];
    int kept = 0;
    bool others = false;  // whose notes stay. After HOLD, the first pad starts a new arpeggio
    for (int i = 0; i < padOrderCount_; ++i) {
        const uint8_t p = padOrder_[i];
        if (p == pad) continue;
        padOrder_[kept++] = p;
        others |= padHeldCount_[p] > 0 && padHeldTrack_[p] == track && (padRepeats_ >> p & 1) != 0;
    }
    padOrder_[kept] = uint8_t(pad);
    padOrderCount_ = kept + 1;
    padRepeats_ |= uint16_t(1u << pad);

    if (!others || r.track != track) r.noteCount = 0;
    r.track = track;
    r.velocity = velocity;
    AddNotes(r, padHeldNotes_[pad], padHeldCount_[pad]);
    PublishPattern();
}

// After padHeldCount_ is 0.
void App::RepeatPadUp(int pad) {
    padRepeats_ &= uint16_t(~(1u << pad));
    if (!pattern_.repeat.enabled || (pattern_.repeat.arp.on && pattern_.repeat.arp.hold)) return;
    CollectRepeatNotes();
}

void App::CollectRepeatNotes() {
    NoteRepeatState& r = pattern_.repeat;
    if (r.noteCount == 0) return;
    r.noteCount = 0;
    for (int i = 0; i < padOrderCount_; ++i) {
        const uint8_t p = padOrder_[i];
        if ((padRepeats_ >> p & 1) != 0 && padHeldTrack_[p] == r.track) AddNotes(r, padHeldNotes_[p], padHeldCount_[p]);
    }
    PublishPattern();
}

void App::PublishArp() {
    model_.arp.store(pattern_.repeat.arp, std::memory_order_relaxed);
    model_.noteRepeat.store(pattern_.repeat.enabled, std::memory_order_relaxed);
    PublishPattern();
}

// NOTE REPEAT, and with SHIFT the arpeggio. Each ends the other, and NOTE REPEAT ends both.
void App::ToggleRepeat(bool arp) {
    const auto relaxed = std::memory_order_relaxed;
    NoteRepeatState& r = pattern_.repeat;
    const bool open = Overlay(model_.overlay.load(relaxed)) == Overlay::Arpeggio;
    const bool stop = arp ? r.enabled && r.arp.on && open : r.enabled;
    if (stop) {
        r.enabled = r.arp.on = false;
        r.noteCount = 0;
        const bool opened = Overlay(model_.overlay.load(relaxed)) == Overlay::Transport &&
                            model_.transportFocus.load(relaxed) == kRepeatFocus;
        if (open || opened) model_.overlay.store(uint8_t(Overlay::None), relaxed);
    } else {
        r.enabled = true;
        r.arp.on = arp;
        if (!arp) model_.transportFocus.store(kRepeatFocus, relaxed);
        model_.overlay.store(uint8_t(arp ? Overlay::Arpeggio : Overlay::Transport), relaxed);
    }
    PublishArp();
}

void App::StartChord(int pad, float velocity) {
    const auto now = std::chrono::steady_clock::now();
    const ArpSettings& arp = pattern_.repeat.arp;
    const int count = padHeldCount_[pad];
    padRepeats_ &= uint16_t(~(1u << pad));
    for (int i = 0; i < count; ++i) {
        const uint8_t note = padHeldNotes_[pad][arp.strumDown ? count - 1 - i : i];
        const AudioEvent on{AudioEvent::Type::NoteOn, padHeldTrack_[pad], note, velocity};
        if (i == 0 || arp.strumMs == 0 || strumCount_ == kStrumNotes)
            SendToAudio(on);
        else
            strum_[strumCount_++] = {on, now + std::chrono::milliseconds(i * arp.strumMs)};
    }
}

// Notes that have not started yet do not start any more.
void App::EndChord(int pad) {
    for (int i = 0; i < padHeldCount_[pad]; ++i) {
        const uint8_t track = padHeldTrack_[pad], note = padHeldNotes_[pad][i];
        StrumNote* const end = strum_ + strumCount_;
        strumCount_ = int(std::remove_if(strum_, end, [&](const StrumNote& n) {
                              return n.on.track == track && n.on.index == note;
                          }) - strum_);
        if ((padRepeats_ >> pad & 1) == 0) SendToAudio({AudioEvent::Type::NoteOff, track, note, 0.0f});
    }
    padHeldCount_[pad] = 0;
}

void App::ServiceStrum() {
    if (strumCount_ == 0) return;
    const auto now = std::chrono::steady_clock::now();
    int kept = 0;
    for (int i = 0; i < strumCount_; ++i) {
        if (strum_[i].at <= now)
            SendToAudio(strum_[i].on);
        else
            strum_[kept++] = strum_[i];
    }
    strumCount_ = kept;
}

}  // namespace monad
