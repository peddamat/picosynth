// The one interface every sound engine implements, so any track can host any engine.
//
// Rules for all methods except Init: no allocation, no locks, no I/O. They run on the
// audio thread. Engines live in memory that was allocated at startup.
#pragma once
#include <cstddef>
#include <cstdint>

namespace monad {

class VoiceEngine {
public:
    virtual ~VoiceEngine() = default;

    virtual void Init(float sampleRate) = 0;
    virtual void NoteOn(uint8_t note, float velocity) = 0;
    virtual void NoteOff(uint8_t note) = 0;

    // Slots 0..3 are the engine's own knobs. Slots 4..7 (cutoff, resonance, decay, FX send) are
    // applied by TrackStrip. Engines are told about them too, and may ignore them.
    virtual void SetParam(int slot, float value01) = 0;

    // Smart Strip pitch bend in semitones (default no-op for unpitched/drum engines).
    virtual void SetPitchBend(float /*semitones*/) {}

    // Overwrites out[0..frames). frames is at most kControlFrames.
    virtual void Process(float* out, size_t frames) = 0;

    // Engines that produce two different channels override both. AudioCore then calls this one
    // instead of Process. Must not change while the engine is in use.
    virtual bool IsStereo() const { return false; }
    virtual void ProcessStereo(float* left, float* right, size_t frames) {
        Process(left, frames);
        for (size_t i = 0; i < frames; ++i) right[i] = left[i];
    }

    // All sound must stop soon, including notes that ignore NoteOff.
    virtual void Panic() {}

    // True when the engine runs its own amplitude envelope / LPG, so TrackStrip bypasses its amp
    // envelope while keeping the SVF filter, mute, and FX send.
    virtual bool HasOwnEnvelope() const { return false; }

    // True when the engine has a filter of its own, which follows the slots kCutoff and kReso and SetModOffset (what the
    // Smart Strip adds to the cutoff, -1..1). TrackStrip then leaves the sound alone but for the mute.
    virtual bool HasOwnFilter() const { return false; }
    virtual void SetModOffset(float /*offset01*/) {}

    // True when TrackStrip shall open its filter at each note, as the slots kEnvAmt, kEnvDecay and kVel say.
    virtual bool WantsFilterEnvelope() const { return !HasOwnEnvelope(); }

    // Queried only when HasOwnEnvelope() is true. False lets AudioCore skip idle processing and
    // clear the active-voice indicator once the engine has fallen silent.
    virtual bool IsActive() const { return true; }

    // True when the engine manages multiple simultaneous voices internally (skips mono NoteOff
    // fallback re-triggering in AudioCore).
    virtual bool IsPolyphonic() const { return false; }

    // True when several notes that start together are all heard. The drums of one engine are, although each is one voice.
    virtual bool PlaysChords() const { return IsPolyphonic(); }

    // What the notes that sound now cost, as a part of the audio time on the board. AudioCore adds up all tracks, and
    // ends the quietest notes that fade out already when it is too much. An estimate: it must not come from a clock, or
    // a song would sound different each time.
    virtual float Load() const { return 0.05f; }
    // How loud the quietest note is that was let go and still sounds, 0..1. -1 if there is none, or if the engine cannot
    // end it on its own.
    virtual float QuietestTail() const { return -1.0f; }
    virtual void EndQuietestTail() {}  // within 20 ms. From now on Load is without it
};

}  // namespace monad
