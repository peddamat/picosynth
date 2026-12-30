// Names, value ranges and display text for the 8 encoder slots. Shared by DSP and UI,
// so what the screen shows is what the engine does.
#pragma once
#include <cstddef>
#include <cstdint>

namespace monad {

enum class EngineId : uint8_t { DaisyVa = 0, Plaits, DaisyDrum, MsfaDx7, Sampler, SoundFont, Kit, Poly, Count };
constexpr int kNumEngines = int(EngineId::Count);
// As the pages show them. The last one is only for old songs.
constexpr EngineId kEngineOrder[kNumEngines] = {EngineId::Kit,     EngineId::Poly,      EngineId::DaisyVa, EngineId::Plaits,
                                                EngineId::MsfaDx7, EngineId::SoundFont, EngineId::Sampler, EngineId::DaisyDrum};

// The last four are on the second knob page, of the engines that have one. They have no effect on the others.
enum ParamSlot { kShape, kDetune, kFold, kSub, kCutoff, kReso, kDecay, kFxSend, kEnvAmt, kEnvDecay, kGlide, kVel,
                 kNumParams };

// Knobs that mean something else on another engine.
constexpr bool IsEngineKnob(int slot) { return slot < 4 || (slot >= kEnvAmt && slot < kNumParams); }
// Knobs that are part of a sound, and so are kept for each engine. A hi-hat needs another filter than a bass.
constexpr bool GoesWithEngine(int slot) { return IsEngineKnob(slot) || (slot >= kCutoff && slot <= kDecay); }

const char* EngineName(EngineId engine);
constexpr bool NeedsFile(EngineId engine) { return engine == EngineId::Sampler || engine == EngineId::SoundFont; }
bool EngineAvailable(EngineId engine);
constexpr bool HasSecondPage(EngineId engine) {
    return engine == EngineId::DaisyVa || engine == EngineId::Plaits || engine == EngineId::Kit || engine == EngineId::Poly;
}

const char* ParamName(EngineId engine, int slot);
void FormatParam(EngineId engine, int slot, float value01, char* text, size_t size);
float DefaultParam(EngineId engine, int track, int slot);

// The sounds in a SoundFont, sorted by bank and number. What BANK and PRESET can reach depends on the
// font, so both the engine and the screen need this list.
constexpr int kMaxFontPresets = 512;
struct FontPresets {
    struct Entry {
        uint16_t bank = 0, number = 0;
        char name[21] = {};
    };
    int count = 0;
    Entry entries[kMaxFontPresets];
};
// BANK steps through the banks that exist, PRESET through the presets in that bank. 0 if there are none.
int FontPresetIndex(const FontPresets& font, float bank01, float preset01);
void FormatFontParam(const FontPresets& font, int slot, const float params[kNumParams], char* text, size_t size);

inline const char* ParamName(int slot) { return ParamName(EngineId::DaisyVa, slot); }
inline void FormatParam(int slot, float value01, char* text, size_t size) {
    FormatParam(EngineId::DaisyVa, slot, value01, text, size);
}
inline float DefaultParam(int track, int slot) { return DefaultParam(EngineId::DaisyVa, track, slot); }

float CutoffHz(float value01);      // 60 Hz .. 16 kHz
float Resonance(float value01);     // 0 .. 0.93
float DecaySeconds(float value01);  // 20 ms .. 1.82 s, time to fall by 60 dB
bool DecayHolds(float value01);     // fully up: the note sustains while the key is held
bool EndsByItself(EngineId engine);  // even then, because it plays a recording, a drum or an envelope of its own
float DetuneCents(float value01);   // 0 .. 50

constexpr int kNumPlaitsModels = 24;
int PlaitsModelIndex(float value01);  // 0 .. 23
const char* PlaitsModelName(int model);

// The three 6-OP models play one of 32 DX7 patches, chosen by HARMONICS. False for other models.
constexpr int kSixOpPatches = 32;
bool SixOpPatchName(int model, float harmonics01, char name[11]);

float DrumTuneSemitones(float value01);  // -12 .. +12 st
float KitGroupGain(float value01);       // the second page of a kit: silent .. 0 dB in the middle .. +6 dB

int Dx7AlgoIndex(float value01);      // 0 .. 31
int Dx7FeedbackIndex(float value01);  // 0 .. 7
float Dx7RatioMult(float value01);    // 0.25 .. 4.0 (0.5 -> 1.0x)

int SampleSlices(float value01);            // 1 .. 16
float SamplePitchSemitones(float value01);  // -12 .. +12, whole semitones

// The mixer of each track.
constexpr float kDefaultLevel = 0.75f;  // 0 dB
constexpr float kDefaultPan = 0.5f;
float LevelGain(float value01);  // silent .. +6 dB
// Evens out the loudness of sounds. It comes with a sound, has no knob and works on top of the mixer's level.
constexpr float kMaxTrimDb = 12.0f;
float TrimGain(float db);
// One side gets quieter and the other never louder, so the middle leaves the sound as it is.
void PanGains(float value01, float& left, float& right);
void FormatLevel(float value01, char* text, size_t size);
void FormatPan(float value01, char* text, size_t size);

// The effects, four knobs a page. SEND A goes to Clouds and SEND B to the delay. The last page is the pump:
// every note of its source track takes the other tracks down for a moment.
enum FxSlot {
    kFxPosition, kFxSize, kFxDensity, kFxTexture,
    kFxMode, kFxPitch, kFxFeedback, kFxReverb,
    kDelayTime, kDelayFeedback, kDelayTone, kDelayWidth,
    kCloudsReturn, kDelayReturn, kDelayToClouds, kFxFreeze,
    kNumProjectFx,  // what the fx line of a version 1 project holds
    kPumpSource = kNumProjectFx, kPumpRelease,
    kNumFxParams
};
constexpr int kNumFxPages = 5;
constexpr int kPumpDepthKnob = -1, kNoKnob = -2;
int FxSlotAt(int page, int knob);  // knob 0..3. An FxSlot, or one of the two above
const char* FxParamName(int slot);
float DefaultFxParam(int slot);
void FormatFxParam(int slot, float value01, char* text, size_t size);
constexpr int kNumFxModes = 3;  // SPECTRAL is left out: it misses the audio deadline
int FxModeIndex(float value01);
const char* FxModeName(int mode);
float CloudsPitchSemitones(float value01);  // -24 .. +24, whole semitones
constexpr int kNumDelayTimes = 12;
int DelayTimeIndex(float value01);
float DelaySteps(float value01);            // length of a repeat in sixteenth notes
float DelayLowPassHz(float value01);        // below the middle of TONE
float DelayHighPassHz(float value01);       // above it
bool FreezeOn(float value01);
int PumpSource(float value01);  // a track, 0..7
float PumpReleaseSeconds(float value01);  // 50 ms .. 1 s
float PumpCurve(float phase01);  // 1 right after the note, 0 when the release is over
bool IsDrumSound(EngineId engine, const float params[kNumParams]);
// Every note is a drum of its own.
constexpr bool IsKit(EngineId engine) { return engine == EngineId::DaisyDrum || engine == EngineId::Kit; }
// Its notes are pitches. Those of drums and of a sliced sample choose a sound, so they must stay as they are.
bool FollowsKey(EngineId engine, const float params[kNumParams]);

float FontDetuneCents(float value01);  // -50 .. +50, whole cents

constexpr float kAttackSeconds = 0.002f;
constexpr float kDefaultEnvDecay = 0.35f;
float GlideSeconds(float value01);  // 0 = off .. 0.5 s to get nearly there

}  // namespace monad
