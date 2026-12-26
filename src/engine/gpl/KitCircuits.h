// SPDX-License-Identifier: GPL-3.0-only
// The drums of the KIT engine: one hit of one drum at a time, computed from models of drum machine circuits.
//
// Where they come from (all rewritten in floating point for 48 kHz):
// - The 808 follows Melodee's drum_808.c, Copyright (C) 2026 Kerem Kilic (Ellic Studio), GPL-3.0-only, which follows
//   K. J. Werner et al., "A physically-informed, circuit-bendable, digital model of the Roland TR-808 bass drum
//   circuit" (DAFx-14) and "The TR-808 cymbal" (ICMC-SMC 2014). So do the CR-78 (drum_cr78.c) and FM (drum_fm.c) drums.
// - The 909 follows 9W9 by athousanddetails (github.com/athousanddetails/schwung-9W9, GPL-3.0-only), which grew out of
//   ER-99 by Matthew Cieplak (GPL-3.0), as ported in LOOM-8's d909.c by Charles Vestal. The hats and cymbals do not:
//   there they are recordings, here they are computed.
// - The other drums (from kDrumKickRound on) are this project's own.
#pragma once
#include <cstddef>
#include <cstdint>

namespace monad {

// Saved in projects and sounds by number: add new ones at the end.
enum DrumModel : uint8_t {
    kDrumOff,
    // TR-808
    kDrum808Kick, kDrum808Snare, kDrum808TomLow, kDrum808TomMid, kDrum808TomHigh, kDrum808CongaLow, kDrum808CongaMid,
    kDrum808CongaHigh, kDrum808Rim, kDrum808Clave, kDrum808Clap, kDrum808Maraca, kDrum808Bell, kDrum808Cymbal,
    kDrum808Open, kDrum808Closed,
    // TR-909
    kDrum909Kick, kDrum909Snare, kDrum909TomLow, kDrum909TomMid, kDrum909TomHigh, kDrum909Rim, kDrum909Clap,
    kDrum909Closed, kDrum909Open, kDrum909Ride, kDrum909Crash,
    // CR-78
    kDrumCrKick, kDrumCrSnare, kDrumCrTom, kDrumCrRim, kDrumCrTambourine, kDrumCrClosed, kDrumCrOpen, kDrumCrCymbal,
    kDrumCrBell, kDrumCrConga, kDrumCrBongo, kDrumCrMetal,
    // Two operators
    kDrumFmKick, kDrumFmSnare, kDrumFmTom, kDrumFmRim, kDrumFmClosed, kDrumFmOpen, kDrumFmCymbal, kDrumFmBell,
    kDrumFmWood, kDrumFmZap, kDrumFmGrowl,
    // Swept kicks
    kDrumKickRound, kDrumKickPunch, kDrumKickTrap, kDrumKickHard, kDrumKickDust, kDrumKickLog, kDrumKickAcoustic,
    // Snares with a shell and wires
    kDrumSnareTight, kDrumSnareFat, kDrumSnareTrap, kDrumSnareBrush, kDrumSnareGate, kDrumSnareAcoustic,
    // Struck bodies
    kDrumWoodBlock, kDrumGlass, kDrumAnvil, kDrumBongo, kDrumTabla, kDrumTaiko, kDrumTimpani, kDrumTriangle,
    kDrumKalimba, kDrumPan, kDrumBottle, kDrumTomAcoustic,
    // Metal and noise
    kDrumHatTight, kDrumHatOpen, kDrumHatAir, kDrumHatAirOpen, kDrumHatChain, kDrumRide, kDrumCrash, kDrumShaker,
    kDrumTambourine, kDrumSnap, kDrumClapRoom, kDrumClapTight, kDrumGuiro, kDrumVinyl, kDrumSweep,
    // Sound chips
    kDrumChipKick, kDrumChipSnare, kDrumChipHat, kDrumChipTom, kDrumChipBlip,
    kNumDrumModels
};
const char* DrumModelName(int model);

// How a drum differs from its model. 0.5 leaves decay, tone and punch as designed.
struct DrumShape {
    float semitones = 0.0f;
    float decay = 0.5f;  // eight times shorter .. eight times longer
    float tone = 0.5f;   // dark .. bright
    float punch = 0.5f;  // the attack: click and sweep of a kick, wires of a snare, hardness of a strike
    float drive = 0.0f;  // 0 = clean
};

// Runs on the audio thread. Copyable bytes: a hit starts by clearing them.
class DrumHit {
public:
    void Start(int model, const DrumShape& shape, float velocity, uint32_t seed);
    void Add(float* out, size_t frames);  // at most kControlFrames, added to out
    void Fade(float seconds);             // a choke or Panic
    bool Sounding() const { return on_ || ease_ != 0.0f; }

private:
    enum class Circuit : uint8_t;
    struct Svf { float a1, a2, a3, k, s1, s2; };
    struct Decay { float e, k; };
    struct Resonator { float f, q, lp, bp; };
    struct Osc { uint32_t phase, step; };

    static Svf MakeSvf(float hz, float q);
    static Decay MakeDecay(float level, float seconds60);
    static Resonator MakeResonator(float hz, float tau);
    static float BandPass(Svf& f, float x);
    static float HighPass(Svf& f, float x);
    static float LowPass(Svf& f, float x);
    static float Ring(Resonator& r, float f, float x);
    float Noise();
    float Trigger();

    void Start808(int model, const DrumShape& shape);
    void Start909(int model, const DrumShape& shape);
    void StartNetwork(int recipe, const DrumShape& shape);
    void StartFm(int recipe, const DrumShape& shape);
    void StartSweep(int recipe, const DrumShape& shape);
    void StartShell(int recipe, const DrumShape& shape);
    void StartModal(int recipe, const DrumShape& shape);
    void StartMetal(int recipe, const DrumShape& shape);
    void StartBurst(int recipe, const DrumShape& shape);
    void StartChip(int recipe, const DrumShape& shape);
    float Render(float* out, size_t frames);  // returns how loud it still is

    float SquareBank();

    Circuit circuit_;
    uint8_t recipe_, quietBlocks_;
    bool on_;
    uint32_t t_;      // samples since the hit
    uint32_t noise_;
    float velocity_, volts_, pulse_, gain_;
    float ease_, last_;        // the end of the hit before fades out below the start of this one
    float fade_, fadeCoef_;
    float drive_, driveGain_;
    float dcIn_, dcOut_;
    Svf filter_[4];
    Decay env_[4];
    Resonator ring_[2];
    Osc osc_[6];
    float a_[8];               // what a circuit sets at the hit
    float s_[8];               // and what it remembers
    struct Mode { float x, y, c, s, gain; } mode_[6];
};

}  // namespace monad
