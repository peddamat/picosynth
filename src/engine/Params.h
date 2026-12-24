// Names, value ranges and display text for the 8 encoder slots. Shared by DSP and UI,
// so what the screen shows is what the engine does.
#pragma once
#include <cstddef>
#include <cstdint>

namespace monad {

enum class EngineId : uint8_t { DaisyVa = 0, Plaits, DaisyDrum, MsfaDx7, Sampler, Count };
constexpr int kNumEngines = int(EngineId::Count);

enum ParamSlot { kShape, kDetune, kFold, kSub, kCutoff, kReso, kDecay, kFxSend, kNumParams };

const char* EngineName(EngineId engine);
bool EngineAvailable(EngineId engine);

const char* ParamName(EngineId engine, int slot);
void FormatParam(EngineId engine, int slot, float value01, char* text, size_t size);
float DefaultParam(EngineId engine, int track, int slot);

inline const char* ParamName(int slot) { return ParamName(EngineId::DaisyVa, slot); }
inline void FormatParam(int slot, float value01, char* text, size_t size) {
    FormatParam(EngineId::DaisyVa, slot, value01, text, size);
}
inline float DefaultParam(int track, int slot) { return DefaultParam(EngineId::DaisyVa, track, slot); }

float CutoffHz(float value01);      // 60 Hz .. 16 kHz
float Resonance(float value01);     // 0 .. 0.93
float DecaySeconds(float value01);  // 20 ms .. 1.82 s, time to fall by 60 dB
bool DecayHolds(float value01);     // fully up: the note sustains while the key is held
float DetuneCents(float value01);   // 0 .. 50

constexpr int kNumPlaitsModels = 24;
int PlaitsModelIndex(float value01);  // 0 .. 23
const char* PlaitsModelName(int model);

float DrumTuneSemitones(float value01);  // -12 .. +12 st

int Dx7AlgoIndex(float value01);      // 0 .. 31
int Dx7FeedbackIndex(float value01);  // 0 .. 7
float Dx7RatioMult(float value01);    // 0.25 .. 4.0 (0.5 -> 1.0x)

int SampleSlices(float value01);            // 1 .. 16
float SamplePitchSemitones(float value01);  // -12 .. +12, whole semitones

constexpr float kAttackSeconds = 0.002f;

}  // namespace monad
