// Names, value ranges and display text for the 8 encoder slots. Shared by DSP and UI,
// so what the screen shows is what the engine does.
#pragma once
#include <cstddef>

namespace monad {

enum ParamSlot { kShape, kDetune, kFold, kSub, kCutoff, kReso, kDecay, kFxSend, kNumParams };

const char* ParamName(int slot);
void FormatParam(int slot, float value01, char* text, size_t size);
float DefaultParam(int track, int slot);

float CutoffHz(float value01);      // 60 Hz .. 16 kHz
float Resonance(float value01);     // 0 .. 0.93
float DecaySeconds(float value01);  // 20 ms .. 1.82 s, time to fall by 60 dB
bool DecayHolds(float value01);     // fully up: the note sustains while the key is held
float DetuneCents(float value01);   // 0 .. 50

constexpr float kAttackSeconds = 0.002f;

}  // namespace monad
