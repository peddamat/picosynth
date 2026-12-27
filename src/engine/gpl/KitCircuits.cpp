// SPDX-License-Identifier: GPL-3.0-only
// See the header for the origin of these circuits.
#include "engine/gpl/KitCircuits.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

#include "core/Config.h"

namespace monad {

namespace {
constexpr float kRate = float(kSampleRate);
constexpr float kPi = 3.14159265f;
constexpr float kPhasePerHz = 4294967296.0f / kRate;
constexpr uint32_t kTriggerEnd = 48;    // the trigger pulse is 1 ms long
constexpr uint32_t kPulseEnd = 240;     // and has settled after 5
constexpr float kQuiet = 3e-5f;         // -90 dB
constexpr uint32_t kLongest = kSampleRate * 12;

uint32_t Ms(float ms) { return uint32_t(ms * kRate * 0.001f); }
float Exp2(float x) { return std::exp2(x); }
float Around(float knob, float octaves) { return Exp2((knob - 0.5f) * 2.0f * octaves); }  // 1 in the middle
uint32_t StepOf(float hz) { return uint32_t(std::min(hz, kRate * 0.45f) * kPhasePerHz); }
float FallTo60(float seconds) { return std::exp(-6.9078f / (std::max(0.0005f, seconds) * kRate)); }

// sin of a whole turn per 2^32
inline float Sine(uint32_t phase) {
    float y = float(int32_t(phase)) * (1.0f / 1073741824.0f);  // -2 .. 2 quarter turns
    if (y > 1.0f) y = 2.0f - y;
    if (y < -1.0f) y = -2.0f - y;
    const float z = y * y;
    return y * (1.5707963f - z * (0.6459640f - z * (0.0796926f - z * 0.0046817f)));
}
inline float Triangle(uint32_t phase) {
    const uint32_t up = phase ^ uint32_t(int32_t(phase) >> 31);
    return float(int32_t(up)) * (1.0f / 1073741824.0f) - 1.0f;
}
inline float Clip(float x) {  // close to tanh
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float z = x * x;
    return x * (27.0f + z) / (27.0f + 9.0f * z);
}
inline float OnePole(float hz) { return 1.0f - std::exp(-2.0f * kPi * std::min(hz, 20000.0f) / kRate); }

// ---- The drums that are only numbers ----

// Tuned networks struck by the trigger, noise and two square waves: the CR-78.
struct NetworkRecipe {
    float hz[2], ms[2], level[2];  // of the networks: pitch, time to fall by 40 dB
    float drop;                    // how much higher the hit starts
    int noise;                     // 0 = none, 1 = high-pass, 2 = band-pass
    float noiseHz, noiseQ, noiseMs, riseMs, noiseLevel;
    float square[2], squareHz, squareMs, squareLevel;
    float toneHz;
};
constexpr NetworkRecipe kNetworks[] = {
    {{62, 0}, {260, 0}, {1.42f, 0}, 0, 0, 0, 1, 0, 0, 0, {0, 0}, 0, 0, 0, 900},                              // kick
    {{190, 330}, {70, 40}, {0.18f, 0.11f}, 0, 1, 1800, 0.71f, 170, 0, 0.63f, {0, 0}, 0, 0, 0, 12000},        // snare
    {{165, 0}, {220, 0}, {0.41f, 0}, 0.08f, 0, 0, 1, 0, 0, 0, {0, 0}, 0, 0, 0, 3500},                        // tom
    {{520, 1650}, {18, 10}, {0.63f, 0.32f}, 0, 0, 0, 1, 0, 0, 0, {0, 0}, 0, 0, 0, 12000},                    // rim
    {{0, 0}, {0, 0}, {0, 0}, 0, 2, 7500, 1.5f, 220, 2, 0.54f, {5100, 7300}, 6500, 180, 0.22f, 16000},        // tambourine
    {{0, 0}, {0, 0}, {0, 0}, 0, 1, 7000, 0.71f, 45, 0, 0.73f, {0, 0}, 0, 0, 0, 16000},                       // closed hat
    {{0, 0}, {0, 0}, {0, 0}, 0, 1, 7000, 0.71f, 320, 0, 0.73f, {0, 0}, 0, 0, 0, 16000},                      // open hat
    {{0, 0}, {0, 0}, {0, 0}, 0, 2, 8500, 0.9f, 1100, 0, 0.63f, {0, 0}, 0, 0, 0, 16000},                      // cymbal
    {{0, 0}, {0, 0}, {0, 0}, 0, 0, 0, 1, 0, 0, 0, {587, 845}, 900, 220, 0.63f, 8000},                        // cowbell
    {{200, 0}, {150, 0}, {0.54f, 0}, 0.04f, 0, 0, 1, 0, 0, 0, {0, 0}, 0, 0, 0, 5000},                        // conga
    {{360, 0}, {80, 0}, {0.49f, 0}, 0, 0, 0, 1, 0, 0, 0, {0, 0}, 0, 0, 0, 6500},                             // bongo
    {{0, 0}, {0, 0}, {0, 0}, 0, 1, 9000, 0.71f, 60, 0, 0.17f, {1190, 1771}, 3600, 110, 0.63f, 16000},        // metal beat
};

// A modulator with feedback into a sine, both swept down.
struct FmRecipe {
    float hz, ratio, index, feedback;
    float ms, indexMs;           // to fall by 40 dB
    float sweep, sweepMs;        // semitones above at the hit
    float noiseHz, noiseMs, noiseLevel;
    float highPass;              // 0 = none
};
constexpr FmRecipe kFm[] = {
    {52, 1.0f, 1.5f, 0, 450, 25, 24, 45, 0, 0, 0, 0},                 // kick
    {185, 1.56f, 2.0f, 0, 140, 40, 7, 25, 1500, 180, 0.55f, 0},       // snare
    {130, 1.0f, 1.2f, 0, 320, 60, 7, 110, 0, 0, 0, 0},                // tom
    {460, 3.46f, 2.5f, 0, 30, 12, 0, 0, 0, 0, 0, 0},                  // rim
    {3020, 1.414f, 8.0f, 5, 45, 45, 0, 0, 0, 0, 0, 6000},             // closed hat
    {3020, 1.414f, 8.0f, 5, 350, 300, 0, 0, 0, 0, 0, 6000},           // open hat
    {2100, 2.31f, 10.0f, 6, 1300, 900, 0, 0, 7000, 1000, 0.1f, 4000}, // cymbal
    {830, 3.5f, 3.0f, 0, 900, 500, 0, 0, 0, 0, 0, 0},                 // bell
    {760, 1.41f, 1.8f, 0, 60, 18, 3, 12, 0, 0, 0, 0},                 // wood
    {210, 0.5f, 1.6f, 2, 260, 200, 48, 160, 0, 0, 0, 0},              // zap
    {58, 0.503f, 6.0f, 7, 700, 520, 5, 60, 0, 0, 0, 0},               // growl
};

// A sine that falls fast at first and slowly after, with a click on top.
struct SweepRecipe {
    float hz;
    float fast, fastMs, slow, slowMs;  // how far above hz it starts, in multiples of it, and the time constants
    float holdMs, ms;                  // to fall by 60 dB
    float heat;                        // harmonics
    float click, clickHz, clickMs;
    float dust, dustHz, dustMs;        // a layer of noise below dustHz
};
constexpr SweepRecipe kSweeps[] = {
    {50, 2.2f, 9, 0.5f, 45, 10, 420, 0.7f, 0.22f, 2200, 3, 0, 0, 0},           // round: deep house
    {54, 5.5f, 5, 1.2f, 28, 24, 340, 1.6f, 0.55f, 4200, 2.5f, 0, 0, 0},        // punch: house and techno
    {43.65f, 3.4f, 6, 0.35f, 40, 60, 1500, 1.3f, 0.45f, 3200, 2, 0, 0, 0},     // trap: a long F
    {51, 7.0f, 7, 2.4f, 60, 60, 520, 9.0f, 0.5f, 3000, 4, 0, 0, 0},            // hard
    {58, 2.6f, 7, 0.4f, 30, 14, 230, 1.8f, 0.3f, 1500, 6, 0.35f, 900, 70},     // dust: off a record
    {65.4f, 1.1f, 26, 0.6f, 90, 30, 620, 2.6f, 0.12f, 900, 5, 0, 0, 0},        // log: a tuned log drum
    {61, 1.3f, 5, 0.25f, 30, 6, 260, 1.1f, 0.6f, 3400, 5, 0.22f, 420, 90},     // acoustic: beater and shell
};

struct ShellRecipe {
    float hz[2], level[2], ms, bend;   // the shell: ms to fall by 60 dB, bend in multiples of its pitch
    float highPass, lowPass, peakHz, peak;
    float wireMs, wire, holdMs, gateMs;  // gateMs 0 = no gate
    float click;
};
constexpr ShellRecipe kShells[] = {
    {{225, 372}, {0.7f, 0.35f}, 95, 0.35f, 1900, 13000, 5200, 0.8f, 130, 0.75f, 3, 0, 0.5f},     // tight
    {{168, 262}, {0.95f, 0.4f}, 210, 0.45f, 900, 9000, 2300, 0.9f, 300, 0.7f, 10, 0, 0.35f},     // fat
    {{205, 335}, {0.55f, 0.3f}, 120, 0.8f, 2600, 17000, 7400, 1.1f, 190, 0.95f, 6, 0, 0.7f},     // trap
    {{190, 300}, {0.16f, 0.08f}, 120, 0.05f, 700, 6500, 1800, 0.6f, 420, 0.5f, 45, 0, 0.0f},     // brush
    {{176, 285}, {0.8f, 0.4f}, 260, 0.25f, 500, 9500, 1500, 0.6f, 1400, 0.8f, 40, 210, 0.45f},   // gate
    {{196, 418}, {0.8f, 0.5f}, 170, 0.12f, 1300, 11500, 3300, 1.0f, 230, 0.6f, 4, 0, 0.6f},      // acoustic
};

struct ModalRecipe {
    float hz, ratio[6], level[6], length[6];
    float ms;                    // of the first mode, to fall by 60 dB
    float bend, bendMs;          // in multiples of the pitch
    float strike, strikeHz, strikeMs;
};
constexpr ModalRecipe kModals[] = {
    {820, {1, 1.52f, 2.41f, 3.38f, 5.1f, 6.9f}, {1, 0.7f, 0.35f, 0.2f, 0.1f, 0.05f}, {1, 0.8f, 0.6f, 0.4f, 0.3f, 0.2f},
     110, 0, 0, 0.3f, 3500, 2},                                                                       // wood block
    {1480, {1, 2.32f, 4.25f, 6.63f, 9.38f, 11.2f}, {1, 0.6f, 0.5f, 0.3f, 0.15f, 0.08f}, {1, 0.8f, 0.6f, 0.5f, 0.35f, 0.3f},
     900, 0, 0, 0.18f, 9000, 1.5f},                                                                   // glass
    {610, {1, 1.483f, 1.932f, 2.546f, 3.71f, 5.18f}, {0.8f, 1, 0.8f, 0.7f, 0.6f, 0.5f}, {1, 0.9f, 0.9f, 0.7f, 0.6f, 0.4f},
     750, 0, 0, 0.6f, 6000, 3},                                                                       // anvil
    {330, {1, 1.59f, 2.14f, 2.65f, 3.16f, 4.2f}, {1, 0.35f, 0.3f, 0.15f, 0.1f, 0.05f}, {1, 0.45f, 0.35f, 0.25f, 0.2f, 0.15f},
     190, 0.10f, 12, 0.5f, 2600, 3},                                                                  // bongo
    {146, {1, 2.0f, 3.01f, 4.0f, 4.98f, 6.1f}, {1, 0.75f, 0.55f, 0.3f, 0.15f, 0.08f}, {1, 0.8f, 0.6f, 0.5f, 0.35f, 0.25f},
     620, 0.32f, 70, 0.35f, 1900, 4},                                                                 // tabla
    {62, {1, 1.58f, 2.24f, 2.92f, 3.6f, 4.9f}, {1, 0.6f, 0.4f, 0.28f, 0.2f, 0.12f}, {1, 0.7f, 0.5f, 0.4f, 0.3f, 0.2f},
     1300, 0.18f, 40, 0.55f, 700, 16},                                                                // taiko
    {98, {1, 1.504f, 1.742f, 2.0f, 2.245f, 2.98f}, {1, 0.8f, 0.35f, 0.5f, 0.25f, 0.15f}, {1, 0.9f, 0.4f, 0.8f, 0.5f, 0.35f},
     2100, 0.03f, 60, 0.4f, 500, 12},                                                                 // timpani
    {1250, {1, 2.76f, 4.12f, 5.4f, 7.21f, 8.93f}, {0.35f, 0.7f, 1, 0.9f, 0.7f, 0.5f}, {1, 1, 0.9f, 0.8f, 0.7f, 0.6f},
     2600, 0, 0, 0.12f, 9000, 1},                                                                     // triangle
    {392, {1, 2.0f, 5.4f, 6.3f, 8.9f, 12.0f}, {1, 0.12f, 0.35f, 0.18f, 0.08f, 0.05f}, {1, 0.7f, 0.25f, 0.2f, 0.12f, 0.1f},
     800, 0, 0, 0.35f, 3800, 2.5f},                                                                   // kalimba
    {294, {1, 2.0f, 3.02f, 4.05f, 5.5f, 7.3f}, {1, 0.8f, 0.5f, 0.35f, 0.2f, 0.12f}, {1, 0.8f, 0.7f, 0.45f, 0.3f, 0.2f},
     950, 0.015f, 30, 0.2f, 4200, 3},                                                                 // steel pan
    {520, {1, 1.04f, 3.1f, 5.3f, 7.7f, 9.9f}, {1, 0.4f, 0.25f, 0.2f, 0.12f, 0.08f}, {1, 1, 0.4f, 0.3f, 0.2f, 0.15f},
     240, 0, 0, 0.7f, 2400, 9},                                                                       // bottle
    {112, {1, 1.47f, 1.93f, 2.41f, 3.05f, 4.1f}, {1, 0.5f, 0.35f, 0.2f, 0.14f, 0.08f}, {1, 0.6f, 0.45f, 0.35f, 0.25f, 0.2f},
     560, 0.14f, 28, 0.6f, 2100, 4},                                                                  // tom
};

struct MetalRecipe {
    float hz, ratio[6];
    bool ring;            // pairs of squares multiplied, which is denser
    float noise;          // share
    float bandHz, bandQ, highPass;
    float ms, slowMs, slow;  // two decays to 60 dB, and the share of the second
    float riseMs;
    float heat;           // into the clipping of the amplifier
    float steps;          // of its converter, 0 = none
};
constexpr float kBank808[6] = {1, 1.8003f, 1.4827f, 2.5460f, 3.8967f, 2.6303f};
constexpr MetalRecipe kMetals[] = {
    // 909: band-limited metal through a coarse converter
    {347, {1, 1.342f, 1.747f, 2.113f, 2.611f, 3.107f}, true, 0.35f, 9200, 0.8f, 6200, 90, 40, 0.2f, 0, 2.2f, 40},
    {347, {1, 1.342f, 1.747f, 2.113f, 2.611f, 3.107f}, true, 0.35f, 8800, 0.8f, 5600, 520, 180, 0.35f, 0, 2.2f, 40},
    {411, {1, 1.271f, 1.587f, 2.039f, 2.713f, 3.391f}, true, 0.22f, 6800, 0.7f, 3600, 1900, 160, 0.45f, 0, 1.4f, 40},
    {283, {1, 1.319f, 1.683f, 2.217f, 2.777f, 3.541f}, true, 0.55f, 5600, 0.55f, 2300, 2300, 420, 0.4f, 0, 1.6f, 40},
    // others
    {540, {1, 1.471f, 1.834f, 2.207f, 2.911f, 3.713f}, true, 0.10f, 11500, 1.2f, 8600, 48, 20, 0.3f, 0, 3.0f, 0},   // tight
    {540, {1, 1.471f, 1.834f, 2.207f, 2.911f, 3.713f}, true, 0.15f, 10500, 1.0f, 7600, 420, 90, 0.3f, 0, 2.6f, 0},  // open
    {400, {1, 1.3f, 1.7f, 2.1f, 2.6f, 3.1f}, false, 1.0f, 12500, 0.9f, 9800, 60, 18, 0.4f, 0.3f, 1.0f, 0},          // air
    {400, {1, 1.3f, 1.7f, 2.1f, 2.6f, 3.1f}, false, 0.95f, 11500, 0.7f, 8200, 460, 120, 0.4f, 0.6f, 1.0f, 0},       // air open
    {906, {1, 1.112f, 1.413f, 1.731f, 2.013f, 2.557f}, false, 0.05f, 7300, 3.2f, 5200, 210, 45, 0.5f, 0, 3.4f, 0},  // chain
    {436, {1, 1.283f, 1.717f, 2.351f, 3.083f, 4.271f}, true, 0.06f, 5400, 1.1f, 2900, 2600, 220, 0.5f, 0, 1.0f, 0}, // ride
    {311, {1, 1.357f, 1.791f, 2.287f, 2.963f, 3.877f}, true, 0.68f, 6400, 0.5f, 2600, 2900, 600, 0.35f, 1.5f, 1.2f, 0},  // crash
    {700, {1, 1.3f, 1.7f, 2.1f, 2.6f, 3.1f}, false, 0.98f, 8200, 1.3f, 5200, 95, 40, 0.5f, 22, 1.0f, 0},            // shaker
    {2140, {1, 1.271f, 1.523f, 1.857f, 2.213f, 2.659f}, false, 0.35f, 8800, 1.6f, 6300, 260, 60, 0.6f, 3, 1.8f, 0}, // tambourine
};

// Noise in bursts.
struct BurstRecipe {
    float hz, q, highPass;
    int bursts;
    float gapMs, burstMs, lastMs;  // time constants
    float tail, tailMs;            // level, ms to fall by 60 dB
    float hurry;                   // the gap shrinks by this much with every burst
    float bodyHz, body;            // a hollow tone below the noise
    float fall;                    // the filter falls by this many octaves in the tail
    float crackle;                 // share of rare single clicks in place of noise
};
constexpr BurstRecipe kBursts[] = {
    {2300, 2.6f, 900, 2, 8, 1.6f, 5, 0.22f, 95, 1, 0, 0, 0, 0},             // finger snap
    {1250, 1.3f, 500, 4, 11.5f, 3.2f, 9, 0.42f, 420, 1, 0, 0, 0, 0},        // clap in a room
    {1650, 1.7f, 700, 3, 7, 2, 7, 0.25f, 110, 1, 0, 0, 0, 0},               // tight clap
    {3100, 3.2f, 1400, 15, 15, 1.8f, 2.4f, 0.0f, 30, 0.94f, 620, 0.12f, 0, 0},  // guiro
    {3800, 0.6f, 500, 1, 1, 1, 1, 0.9f, 900, 1, 0, 0, 0, 1.0f},             // vinyl
    {9000, 0.9f, 60, 1, 1, 1, 1, 1.0f, 1500, 1, 0, 0, 5.5f, 0},             // falling noise
};

// A program that sets the waveform and the pitch of a sound chip once per frame.
struct ChipRecipe {
    int waves;            // first frames, one hex digit each from the right: 0 triangle, 1 pulse, 2 noise
    int frames;           // that program is this long, then its last wave stays
    float hz[4];
    float slide;          // of the pitch per frame after it
    float ms;             // to fall by 60 dB
    float frameMs;
};
constexpr ChipRecipe kChips[] = {
    {0x0012, 3, {4000, 260, 130, 0}, 0.80f, 330, 14},        // kick
    {0x2022, 4, {9000, 210, 7000, 5200}, 0.97f, 210, 16},    // snare
    {0x2, 1, {15000, 0, 0, 0}, 1.0f, 55, 20},                // hat
    {0x12, 2, {6000, 330, 0, 0}, 0.86f, 360, 16},            // tom
    {0x1111, 4, {660, 990, 1320, 1980}, 1.0f, 190, 22},      // blip
};
}  // namespace

enum class DrumHit::Circuit : uint8_t {
    None, Kick808, Snare808, Tom808, Rim808, Clave808, Clap808, Maraca808, Bell808, Cymbal808, Hat808,
    Kick909, Snare909, Tom909, Rim909, Clap909, Network, Fm, Sweep, Shell, Modal, Metal, Burst, Chip
};

namespace {
struct ModelInfo {
    const char* name;
    float trim;  // to a peak of 0.7 at full velocity
};
constexpr ModelInfo kModels[] = {
    {"OFF", 0}, {"808 KICK", 0.75f}, {"808 SNARE", 0.81f}, {"808 LOW TOM", 0.99f}, {"808 MID TOM", 0.98f},
    {"808 HIGH TOM", 0.97f}, {"808 LOW CONGA", 1.15f}, {"808 MID CONGA", 1.16f}, {"808 HIGH CONGA", 1.23f},
    {"808 RIM", 0.52f}, {"808 CLAVE", 0.06f}, {"808 CLAP", 1.43f}, {"808 MARACA", 0.55f}, {"808 COWBELL", 0.95f},
    {"808 CYMBAL", 2.08f}, {"808 OPEN HAT", 1.10f}, {"808 HAT", 1.31f}, {"909 KICK", 0.67f}, {"909 SNARE", 0.51f},
    {"909 LOW TOM", 0.89f}, {"909 MID TOM", 0.85f}, {"909 HIGH TOM", 0.83f}, {"909 RIM", 1.54f}, {"909 CLAP", 1.04f},
    {"909 HAT", 1.58f}, {"909 OPEN HAT", 1.28f}, {"909 RIDE", 1.59f}, {"909 CRASH", 1.38f}, {"CR KICK", 0.83f},
    {"CR SNARE", 0.90f}, {"CR TOM", 0.99f}, {"CR RIM", 0.18f}, {"CR TAMB", 1.86f}, {"CR HAT", 2.26f},
    {"CR OPEN HAT", 2.00f}, {"CR CYMBAL", 2.98f}, {"CR BELL", 0.97f}, {"CR CONGA", 0.65f}, {"CR BONGO", 0.41f},
    {"CR METAL", 1.61f}, {"FM KICK", 0.72f}, {"FM SNARE", 0.46f}, {"FM TOM", 0.73f}, {"FM RIM", 0.71f},
    {"FM HAT", 0.54f}, {"FM OPEN HAT", 0.54f}, {"FM CYMBAL", 0.47f}, {"FM BELL", 0.70f}, {"FM WOOD", 0.71f},
    {"FM ZAP", 0.70f}, {"FM GROWL", 0.70f}, {"ROUND KICK", 0.67f}, {"PUNCH KICK", 0.56f}, {"TRAP KICK", 0.66f},
    {"HARD KICK", 0.46f}, {"DUST KICK", 0.63f}, {"LOG DRUM", 0.64f}, {"BASS DRUM", 0.61f}, {"TIGHT SNARE", 0.45f},
    {"FAT SNARE", 0.40f}, {"TRAP SNARE", 0.36f}, {"BRUSH", 1.19f}, {"GATED SNARE", 0.40f}, {"SNARE DRUM", 0.38f},
    {"WOOD BLOCK", 0.38f}, {"GLASS", 0.30f}, {"ANVIL", 0.19f}, {"BONGO", 0.44f}, {"TABLA", 0.33f}, {"TAIKO", 0.35f},
    {"TIMPANI", 0.26f}, {"TRIANGLE", 0.16f}, {"KALIMBA", 0.47f}, {"STEEL PAN", 0.30f}, {"BOTTLE", 0.38f},
    {"TOM", 0.32f}, {"TIGHT HAT", 1.06f}, {"OPEN HAT", 1.02f}, {"AIR HAT", 1.75f}, {"AIR OPEN", 1.65f},
    {"CHAIN", 0.70f}, {"RIDE", 1.39f}, {"CRASH", 1.58f}, {"SHAKER", 1.00f}, {"TAMBOURINE", 1.07f}, {"SNAP", 0.97f},
    {"ROOM CLAP", 1.21f}, {"TIGHT CLAP", 0.97f}, {"GUIRO", 0.64f}, {"VINYL", 1.42f}, {"NOISE FALL", 0.82f},
    {"CHIP KICK", 0.85f}, {"CHIP SNARE", 0.88f}, {"CHIP HAT", 0.89f}, {"CHIP TOM", 0.86f}, {"CHIP BLIP", 1.00f},
};
static_assert(sizeof kModels / sizeof kModels[0] == size_t(kNumDrumModels), "one line for each model");
}  // namespace

const char* DrumModelName(int model) { return kModels[model > 0 && model < kNumDrumModels ? model : 0].name; }

// ---- Building blocks ----

DrumHit::Svf DrumHit::MakeSvf(float hz, float q) {  // A. Simper's trapezoidal state variable filter
    const float g = std::tan(kPi * std::max(20.0f, std::min(hz, kRate * 0.45f)) / kRate);
    Svf f;
    f.k = 1.0f / q;
    f.a1 = 1.0f / (1.0f + g * (g + f.k));
    f.a2 = g * f.a1;
    f.a3 = g * f.a2;
    f.s1 = f.s2 = 0.0f;
    return f;
}

inline float DrumHit::BandPass(Svf& f, float x) {  // louder by q at its middle
    const float v3 = x - f.s2, v1 = f.a1 * f.s1 + f.a2 * v3, v2 = f.s2 + f.a2 * f.s1 + f.a3 * v3;
    f.s1 = 2.0f * v1 - f.s1;
    f.s2 = 2.0f * v2 - f.s2;
    return v1;
}
inline float DrumHit::HighPass(Svf& f, float x) {
    const float v3 = x - f.s2, v1 = f.a1 * f.s1 + f.a2 * v3, v2 = f.s2 + f.a2 * f.s1 + f.a3 * v3;
    f.s1 = 2.0f * v1 - f.s1;
    f.s2 = 2.0f * v2 - f.s2;
    return x - f.k * v1 - v2;
}
inline float DrumHit::LowPass(Svf& f, float x) {
    const float v3 = x - f.s2, v1 = f.a1 * f.s1 + f.a2 * v3, v2 = f.s2 + f.a2 * f.s1 + f.a3 * v3;
    f.s1 = 2.0f * v1 - f.s1;
    f.s2 = 2.0f * v2 - f.s2;
    return v2;
}

DrumHit::Decay DrumHit::MakeDecay(float level, float seconds) { return {level, FallTo60(seconds)}; }

DrumHit::Resonator DrumHit::MakeResonator(float hz, float tau) {  // a bridged-T network. tau in seconds
    Resonator r;
    r.f = 2.0f * std::sin(kPi * std::min(hz, 7000.0f) / kRate);
    r.q = std::min(1.5f, 2.0f / (r.f * std::max(tau, 0.0005f) * kRate));
    r.lp = r.bp = 0.0f;
    return r;
}
inline float DrumHit::Ring(Resonator& r, float f, float x) {
    r.lp += f * r.bp;
    r.bp += f * (x - r.lp - r.q * r.bp);
    return r.bp;
}

inline float DrumHit::Noise() {
    noise_ ^= noise_ << 13;
    noise_ ^= noise_ >> 17;
    noise_ ^= noise_ << 5;
    return float(int32_t(noise_)) * (1.0f / 2147483648.0f);
}

// The trigger of an 808 behind the pulse shaper of its bass drum: both edges pass, a diode holds the falling one.
inline float DrumHit::Trigger() {
    const float p = t_ < kTriggerEnd ? volts_ : 0.0f;
    pulse_ += (p - pulse_) * 0.188f;
    const float s = p - pulse_ + p * 0.044f;
    return s < 0.0f ? s * 0.71f / (0.71f - s) : s;
}

inline float DrumHit::SquareBank() {
    float sum = 0.0f;
    for (Osc& o : osc_) {
        o.phase += o.step;
        sum += o.phase < 2060725309u ? 0.0625f : -0.0625f;
    }
    return sum;
}

// ---- The hit ----

void DrumHit::Start(int model, const DrumShape& shape, float velocity, uint32_t seed) {
    static_assert(std::is_trivially_copyable<DrumHit>::value, "it is cleared as bytes");
    const float before = Sounding() ? last_ : 0.0f;
    std::memset(static_cast<void*>(this), 0, sizeof *this);
    ease_ = before;
    if (model <= kDrumOff || model >= kNumDrumModels) return;
    velocity_ = std::max(0.02f, std::min(1.0f, velocity));
    volts_ = 3.5f + 10.0f * velocity_;
    noise_ = seed | 1u;
    fade_ = fadeCoef_ = 1.0f;
    gain_ = kModels[model].trim * velocity_ * (0.3f + 0.7f * velocity_);
    if (shape.drive > 0.0f) {
        // Harder hits drive it harder, but how loud they are stays outside, or a driven kit would have no dynamics.
        // Peaks stay as they are, and what drive adds to the body is taken back.
        drive_ = (1.0f + 15.0f * shape.drive * shape.drive) * (0.6f + 0.4f * velocity_);
        driveGain_ = 0.7f / Clip(0.7f * drive_) * std::pow(drive_, -0.22f) * gain_ / kModels[model].trim;
        gain_ = kModels[model].trim;
    }
    on_ = true;
    if (model <= kDrum808Closed) Start808(model, shape);
    else if (model <= kDrum909Clap) Start909(model, shape);
    else if (model <= kDrum909Crash) StartMetal(model - kDrum909Closed, shape);
    else if (model <= kDrumCrMetal) StartNetwork(model - kDrumCrKick, shape);
    else if (model <= kDrumFmGrowl) StartFm(model - kDrumFmKick, shape);
    else if (model <= kDrumKickAcoustic) StartSweep(model - kDrumKickRound, shape);
    else if (model <= kDrumSnareAcoustic) StartShell(model - kDrumSnareTight, shape);
    else if (model <= kDrumTomAcoustic) StartModal(model - kDrumWoodBlock, shape);
    else if (model <= kDrumTambourine) StartMetal(4 + model - kDrumHatTight, shape);
    else if (model <= kDrumSweep) StartBurst(model - kDrumSnap, shape);
    else StartChip(model - kDrumChipKick, shape);
}

void DrumHit::Fade(float seconds) { fadeCoef_ = std::min(fadeCoef_, FallTo60(seconds)); }

namespace {
struct Tom808 { float hz, ms, level; bool noise; };
constexpr Tom808 kToms808[6] = {{90, 200, 1, true}, {135, 130, 1, true}, {185, 100, 1, true},
                                {185, 180, 0.8f, false}, {280, 100, 0.8f, false}, {400, 80, 0.8f, false}};
constexpr float kFall40 = 1.0f / 4.6f;  // time constant of a decay that has fallen by 40 dB
}  // namespace

void DrumHit::Start808(int model, const DrumShape& shape) {
    const float up = Exp2(shape.semitones / 12.0f), longer = Around(shape.decay, 3.0f);
    switch (model) {
        case kDrum808Kick:
            circuit_ = Circuit::Kick808;
            ring_[0] = MakeResonator(49.4f * up, 0.3f * longer * kFall40);
            a_[0] = 0.8f / up;                                    // the same level at every pitch
            a_[1] = OnePole(1000.0f * Around(shape.tone, 3.0f));
            a_[2] = 3.26f * shape.punch;                          // the attack rings 2.6 times higher
            a_[3] = shape.punch;                                  // the sigh: far swings ring higher too
            break;
        case kDrum808Snare:
            circuit_ = Circuit::Snare808;
            ring_[0] = MakeResonator(173.3f * up, 0.018f * longer);
            ring_[1] = MakeResonator(336.0f * up, 0.009f * longer);
            a_[0] = 0.476f * (1.0f - shape.tone);
            a_[1] = 0.238f * shape.tone;
            a_[2] = 0.55f * shape.punch;
            filter_[0] = MakeSvf(2749.0f * Around(shape.tone, 0.5f), 0.707f);
            env_[0] = MakeDecay(1.0f, 0.045f * 6.9f * longer);
            break;
        case kDrum808TomLow: case kDrum808TomMid: case kDrum808TomHigh:
        case kDrum808CongaLow: case kDrum808CongaMid: case kDrum808CongaHigh: {
            const Tom808& tom = kToms808[model - kDrum808TomLow];
            circuit_ = Circuit::Tom808;
            const float tau = tom.ms * 0.001f * kFall40 * longer;
            ring_[0] = MakeResonator(tom.hz * up, tau);
            a_[0] = 69.6f * tom.level / (tom.hz * up);
            a_[1] = 0.24f * shape.punch;                          // starts higher, falls with the level
            a_[2] = tom.noise ? 0.146f * shape.tone : 0.0f;
            a_[3] = tom.noise ? 0.0f : 0.031f * shape.tone;       // the click of the congas
            env_[0] = MakeDecay(1.0f, tau * 6.9f);
            env_[1] = MakeDecay(1.0f, tau * 4.8f);
            break;
        }
        case kDrum808Rim:
            circuit_ = Circuit::Rim808;
            ring_[0] = MakeResonator(455.0f * up, 0.012f * longer);
            ring_[1] = MakeResonator(1667.0f * up, 0.006f * longer);
            a_[0] = 0.915f * Around(shape.punch, 1.5f);
            filter_[0] = MakeSvf(800.0f * Around(shape.tone, 1.0f), 0.707f);
            env_[0] = MakeDecay(1.0f, 0.018f * longer);
            break;
        case kDrum808Clave:
            circuit_ = Circuit::Clave808;
            ring_[0] = MakeResonator(2500.0f * up, 0.009f * longer);
            break;
        case kDrum808Clap:
            circuit_ = Circuit::Clap808;
            filter_[0] = MakeSvf(1140.0f * up * Around(shape.tone, 0.7f), 1.95f);
            env_[0] = MakeDecay(0.55f * shape.punch, 0.025f * 6.9f * longer);
            break;
        case kDrum808Maraca:
            circuit_ = Circuit::Maraca808;
            filter_[0] = MakeSvf(5000.0f * up * Around(shape.tone, 0.7f), 0.707f);
            a_[0] = 1.0f / float(Ms(15.0f * Around(shape.punch, -1.5f)));
            a_[1] = std::exp(-1.0f / (0.0029f * longer * kRate));
            break;
        default: {  // the six squares
            for (int i = 0; i < 6; ++i) osc_[i] = {uint32_t(int32_t(Noise() * 2147483520.0f)), StepOf(205.3f * kBank808[i] * up)};
            const float bright = Around(shape.tone, 0.6f);
            a_[0] = 6.0f * Around(shape.punch, 1.5f);             // how hard the amplifier clips
            if (model == kDrum808Bell) {
                circuit_ = Circuit::Bell808;
                filter_[0] = MakeSvf(880.0f * up * bright, 4.8f);
                env_[0] = MakeDecay(0.75f, 0.075f * longer);
                env_[1] = MakeDecay(0.25f, 0.75f * longer);
            } else if (model == kDrum808Cymbal) {
                circuit_ = Circuit::Cymbal808;
                filter_[0] = MakeSvf(3440.0f * bright, 3.0f);
                filter_[1] = MakeSvf(7100.0f * bright, 2.5f);
                filter_[2] = MakeSvf(3000.0f * bright, 0.707f);
                filter_[3] = MakeSvf(10500.0f * bright, 1.2f);
                env_[0] = MakeDecay(1.0f, 0.975f * longer);
                env_[1] = MakeDecay(1.0f, 0.276f * longer);
            } else {
                circuit_ = Circuit::Hat808;
                filter_[1] = MakeSvf(7100.0f * bright, 2.5f);
                filter_[2] = MakeSvf(7000.0f * bright, 1.0f);
                env_[0] = MakeDecay(1.0f, (model == kDrum808Open ? 0.345f : 0.075f) * longer);
            }
        }
    }
}

void DrumHit::Start909(int model, const DrumShape& shape) {
    const float up = Exp2(shape.semitones / 12.0f), longer = Around(shape.decay, 3.0f);
    for (Osc& o : osc_) o.phase = 0x40000000u;
    switch (model) {
        case kDrum909Kick:
            circuit_ = Circuit::Kick909;
            a_[0] = 49.0f * up;
            s_[0] = 60.0f * up * (0.4f + 1.2f * shape.punch);     // the sweep: held 16 ms, then falls away
            a_[1] = std::exp(-1.0f / (0.013f * kRate));
            a_[2] = 0.85f * Around(shape.tone, 3.0f);
            a_[3] = 1.0f / Clip(a_[2]);
            a_[4] = 0.4f * shape.punch * shape.punch;
            env_[0] = MakeDecay(1.0f, 0.82f * longer);
            env_[1] = MakeDecay(1.0f, 0.0018f);
            filter_[0] = MakeSvf(2500.0f, 0.707f);
            break;
        case kDrum909Snare:
            circuit_ = Circuit::Snare909;
            a_[0] = 205.0f * up;
            env_[2] = MakeDecay(0.045f, 0.045f);                  // the shells start a little higher
            env_[0] = MakeDecay(1.0f, 0.205f * longer);
            env_[1] = MakeDecay(1.0f, 0.42f * longer * Around(shape.tone, 0.5f));
            a_[1] = 1.95f * shape.punch;
            filter_[0] = MakeSvf(1000.0f * Around(shape.tone, 0.6f), 0.707f);
            filter_[1] = MakeSvf(6500.0f * Around(shape.tone, 1.0f), 0.707f);
            break;
        case kDrum909TomLow: case kDrum909TomMid: case kDrum909TomHigh: {
            static constexpr float kHz[3] = {68, 100, 138}, kSeconds[3] = {1.0f, 0.85f, 0.77f};
            const int size = model - kDrum909TomLow;
            circuit_ = Circuit::Tom909;
            a_[0] = kHz[size] * up;
            a_[1] = 0.54f * shape.tone;                           // the stick
            env_[0] = MakeDecay(1.0f, kSeconds[size] * longer);
            env_[1] = MakeDecay(0.55f, 0.066f);
            env_[2] = MakeDecay(0.45f, 0.042f);
            env_[3] = MakeDecay(0.24f * shape.punch, 0.35f);
            s_[0] = 1.0f;
            filter_[0] = MakeSvf(1200.0f, 1.2f);
            break;
        }
        case kDrum909Rim:
            circuit_ = Circuit::Rim909;
            filter_[0] = MakeSvf(210.0f * up, 10.0f);
            filter_[1] = MakeSvf(480.0f * up, 11.0f);
            a_[0] = 60.0f * filter_[0].k;
            a_[1] = 64.0f * filter_[1].k * shape.tone;
            a_[2] = 0.85f * Around(shape.punch, 1.5f);
            env_[0] = MakeDecay(1.0f, 0.12f * longer);
            break;
        default:
            circuit_ = Circuit::Clap909;
            filter_[0] = MakeSvf(950.0f * up * Around(shape.tone, 0.7f), 2.0f);
            filter_[1] = MakeSvf(400.0f, 0.707f);
            a_[0] = FallTo60(0.030f);
            env_[1] = {0.0f, FallTo60(0.21f * longer)};
            a_[1] = 1.16f * shape.punch;
    }
}

void DrumHit::StartNetwork(int recipe, const DrumShape& shape) {
    const NetworkRecipe& r = kNetworks[recipe];
    const float up = Exp2(shape.semitones / 12.0f), longer = Around(shape.decay, 3.0f);
    circuit_ = Circuit::Network;
    recipe_ = uint8_t(recipe);
    for (int i = 0; i < 2; ++i) {
        if (r.hz[i] > 0.0f) ring_[i] = MakeResonator(r.hz[i] * up, r.ms[i] * 0.001f * kFall40 * longer);
        a_[i] = r.level[i] / up;
        osc_[i].step = StepOf(r.square[i] * up);
    }
    env_[1] = MakeDecay(2.0f * r.drop * shape.punch, r.ms[0] * 0.00075f * longer);
    if (r.noise) filter_[0] = MakeSvf(r.noiseHz * up * Around(shape.tone, 0.7f), r.noise == 2 ? r.noiseQ : 0.707f);
    env_[0] = MakeDecay(r.noiseLevel * (r.hz[0] > 0.0f ? shape.punch : 0.5f), r.noiseMs * 0.0015f * longer);
    a_[2] = r.riseMs > 0.0f ? 1.0f / float(Ms(r.riseMs)) : 1.0f;
    if (r.squareHz > 0.0f) filter_[1] = MakeSvf(r.squareHz * up, 3.0f);
    env_[2] = MakeDecay(r.squareLevel * (0.25f + 0.5f * shape.punch), r.squareMs * 0.0015f * longer);
    a_[3] = OnePole(r.toneHz * Around(shape.tone, 3.0f));
}

void DrumHit::StartFm(int recipe, const DrumShape& shape) {
    const FmRecipe& r = kFm[recipe];
    const float up = Exp2(shape.semitones / 12.0f), longer = Around(shape.decay, 3.0f);
    circuit_ = Circuit::Fm;
    recipe_ = uint8_t(recipe);
    a_[0] = r.hz * up;
    a_[1] = r.ratio;
    a_[2] = r.index / (2.0f * kPi) * Around(shape.tone, 2.0f) * 4294967296.0f;
    a_[3] = r.feedback * 0.0099f * 4294967296.0f;
    env_[0] = MakeDecay(1.0f, r.ms * 0.0015f * longer);
    env_[1] = MakeDecay(1.0f, r.indexMs * 0.0015f * longer);
    env_[2] = MakeDecay(Exp2(2.0f * r.sweep * shape.punch / 12.0f) - 1.0f, std::max(1.0f, r.sweepMs) * 0.0015f);
    env_[3] = MakeDecay(r.noiseLevel * 2.0f * shape.punch, r.noiseMs * 0.0015f * longer);
    if (r.noiseHz > 0.0f) filter_[0] = MakeSvf(r.noiseHz, 0.707f);
    if (r.highPass > 0.0f) filter_[1] = MakeSvf(r.highPass * Exp2(shape.semitones / 24.0f), 0.707f);
}

void DrumHit::StartSweep(int recipe, const DrumShape& shape) {
    const SweepRecipe& r = kSweeps[recipe];
    const float longer = Around(shape.decay, 3.0f);
    circuit_ = Circuit::Sweep;
    recipe_ = uint8_t(recipe);
    a_[0] = r.hz * Exp2(shape.semitones / 12.0f);
    a_[1] = r.heat * Around(shape.tone, 2.0f);
    a_[2] = 1.0f / Clip(a_[1]);
    env_[0] = MakeDecay(2.0f * r.fast * shape.punch, r.fastMs * 0.0069f);
    env_[1] = MakeDecay(r.slow * (0.5f + shape.punch), r.slowMs * 0.0069f);
    env_[2] = MakeDecay(1.0f, r.ms * 0.001f * longer);
    env_[3] = MakeDecay(2.0f * r.click * shape.punch, r.clickMs * 0.0069f);
    a_[3] = r.dust;
    a_[4] = r.dust > 0.0f ? FallTo60(r.dustMs * 0.001f * longer) : 0.0f;
    a_[5] = r.dust > 0.0f ? OnePole(r.dustHz * Around(shape.tone, 1.5f)) : 0.0f;
    filter_[0] = MakeSvf(r.clickHz * Around(shape.tone, 1.0f), 0.9f);
}

void DrumHit::StartShell(int recipe, const DrumShape& shape) {
    const ShellRecipe& r = kShells[recipe];
    const float longer = Around(shape.decay, 3.0f), bright = Around(shape.tone, 0.8f);
    circuit_ = Circuit::Shell;
    recipe_ = uint8_t(recipe);
    a_[0] = Exp2(shape.semitones / 12.0f);
    env_[0] = MakeDecay(1.0f, r.ms * 0.001f * longer);
    env_[1] = MakeDecay(r.bend, 0.022f);
    env_[2] = MakeDecay(2.0f * r.wire * shape.punch, r.wireMs * 0.001f * longer);
    env_[3] = MakeDecay(2.0f * r.click * shape.punch, 0.006f);
    a_[1] = r.gateMs > 0.0f ? float(Ms(r.gateMs * longer)) : 1e9f;
    filter_[0] = MakeSvf(r.highPass * bright, 0.707f);
    filter_[1] = MakeSvf(r.lowPass * bright, 0.707f);
    filter_[2] = MakeSvf(r.peakHz * bright, 1.6f);
}

void DrumHit::StartModal(int recipe, const DrumShape& shape) {
    const ModalRecipe& r = kModals[recipe];
    const float longer = Around(shape.decay, 3.0f);
    circuit_ = Circuit::Modal;
    recipe_ = uint8_t(recipe);
    a_[0] = r.hz * Exp2(shape.semitones / 12.0f);
    env_[0] = MakeDecay(r.bend, std::max(1.0f, r.bendMs) * 0.0046f);
    env_[1] = MakeDecay(2.0f * r.strike * shape.punch, r.strikeMs * 0.0069f);
    filter_[0] = MakeSvf(r.strikeHz * Around(shape.tone, 1.0f), 0.8f);
    const float tilt = Around(shape.tone, 0.45f) * Around(0.5f + (velocity_ - 0.8f) * 0.5f, 0.3f);
    float level = 1.0f;
    for (int i = 0; i < 6; ++i, level *= tilt) {
        Mode& m = mode_[i];
        const float hz = a_[0] * r.ratio[i];
        m.gain = hz < kRate * 0.42f ? r.level[i] * level : 0.0f;
        m.x = 1.0f;
        m.y = 0.0f;
        m.c = FallTo60(r.ms * 0.001f * r.length[i] * longer);  // SetModes() turns it into the rotation
        s_[i] = m.c;
    }
}

void DrumHit::StartMetal(int recipe, const DrumShape& shape) {
    const MetalRecipe& r = kMetals[recipe];
    const float up = Exp2(shape.semitones / 12.0f), longer = Around(shape.decay, 3.0f);
    const float bright = Around(shape.tone, 0.7f);
    circuit_ = Circuit::Metal;
    recipe_ = uint8_t(recipe);
    for (int i = 0; i < 6; ++i) osc_[i] = {uint32_t(int32_t(Noise() * 2147483520.0f)), StepOf(r.hz * r.ratio[i] * up)};
    filter_[0] = MakeSvf(r.bandHz * bright * std::sqrt(up), r.bandQ);
    filter_[1] = MakeSvf(r.highPass * bright, 0.707f);
    a_[0] = r.noise + (r.noise < 0.9f ? (shape.punch - 0.5f) * 0.6f : 0.0f);
    a_[0] = std::max(0.0f, std::min(1.0f, a_[0]));
    a_[1] = r.riseMs > 0.0f ? 1.0f / float(Ms(r.riseMs * Around(shape.punch, -1.5f)) + 1) : 1.0f;
    env_[0] = MakeDecay(1.0f - r.slow, r.slowMs * 0.001f * longer);
    env_[1] = MakeDecay(r.slow, r.ms * 0.001f * longer);
}

void DrumHit::StartBurst(int recipe, const DrumShape& shape) {
    const BurstRecipe& r = kBursts[recipe];
    const float longer = Around(shape.decay, 3.0f);
    circuit_ = Circuit::Burst;
    recipe_ = uint8_t(recipe);
    a_[0] = r.hz * Exp2(shape.semitones / 12.0f) * Around(shape.tone, 1.0f);
    filter_[0] = MakeSvf(a_[0], r.q);
    filter_[1] = MakeSvf(r.highPass, 0.707f);
    a_[1] = std::exp(-1.0f / (r.burstMs * 0.001f * kRate));
    a_[2] = std::exp(-1.0f / (r.lastMs * 0.001f * longer * kRate));
    a_[3] = r.gapMs * 0.001f * kRate * Around(shape.punch, -0.7f);
    env_[1] = {0.0f, FallTo60(r.tailMs * 0.001f * longer)};
    osc_[0].step = StepOf(r.bodyHz * Exp2(shape.semitones / 12.0f));
}

void DrumHit::StartChip(int recipe, const DrumShape& shape) {
    circuit_ = Circuit::Chip;
    recipe_ = uint8_t(recipe);
    a_[0] = Exp2(shape.semitones / 12.0f);
    env_[0] = MakeDecay(1.0f, kChips[recipe].ms * 0.001f * Around(shape.decay, 3.0f));
    a_[1] = 0.5f - 0.42f * shape.punch;                // the width of the pulse
    a_[2] = float(Ms(kChips[recipe].frameMs));
    a_[3] = OnePole(9000.0f * Around(shape.tone, 2.0f));
    s_[3] = 1.0f;
}

float DrumHit::Render(float* out, size_t frames) {
    float peak = 0.0f;
    const auto put = [&](size_t i, float y) {
        out[i] = y;
        peak = std::max(peak, std::fabs(y));
        ++t_;
    };
    switch (circuit_) {
        case Circuit::Kick808:
            for (size_t i = 0; i < frames; ++i) {
                const float x = t_ < kPulseEnd ? Trigger() : 0.0f;
                s_[0] = (t_ < kTriggerEnd ? 1.0f : s_[0]) * 0.9857f;
                const float higher = s_[0] * a_[2] + std::max(0.0f, s_[2] - 0.122f) * a_[3];
                s_[2] = std::max(-2.0f, std::min(2.0f, Ring(ring_[0], ring_[0].f * (1.0f + higher), x) * a_[0]));
                s_[1] += (s_[2] + x * 0.0625f - s_[1]) * a_[1];
                put(i, s_[1]);
            }
            break;
        case Circuit::Snare808:
            for (size_t i = 0; i < frames; ++i) {
                const float x = t_ < kPulseEnd ? Trigger() : 0.0f;
                const float low = Ring(ring_[0], ring_[0].f, x), high = Ring(ring_[1], ring_[1].f, x);
                const float wires = HighPass(filter_[0], Noise()) * env_[0].e * a_[2];
                env_[0].e *= env_[0].k;
                put(i, low * a_[0] + high * a_[1] + wires);
            }
            break;
        case Circuit::Tom808:
            for (size_t i = 0; i < frames; ++i) {
                const float x = t_ < kPulseEnd ? Trigger() : 0.0f;
                const float y = Ring(ring_[0], ring_[0].f * (1.0f + a_[1] * env_[0].e), x) * a_[0];
                s_[0] += (Noise() - s_[0]) * 0.152f;
                env_[0].e *= env_[0].k;
                env_[1].e *= env_[1].k;
                put(i, y + s_[0] * env_[1].e * a_[2] + x * a_[3]);
            }
            break;
        case Circuit::Rim808:
            for (size_t i = 0; i < frames; ++i) {
                const float x = t_ < kPulseEnd ? Trigger() : 0.0f;
                const float y = Ring(ring_[0], ring_[0].f, x) + 0.5f * Ring(ring_[1], ring_[1].f, x);
                env_[0].e *= env_[0].k;
                put(i, HighPass(filter_[0], Clip(y * a_[0]) * env_[0].e));
            }
            break;
        case Circuit::Clave808:
            for (size_t i = 0; i < frames; ++i) put(i, Ring(ring_[0], ring_[0].f, t_ < kPulseEnd ? Trigger() : 0.0f));
            break;
        case Circuit::Clap808:
            for (size_t i = 0; i < frames; ++i) {
                constexpr uint32_t kGap = 480;  // a sawtooth: three quick bursts and a slower one
                if (t_ <= 3 * kGap && t_ % kGap == 0) s_[0] = 1.0f;
                s_[0] *= t_ < 3 * kGap ? 0.99283f : 0.99641f;
                env_[0].e *= env_[0].k;
                put(i, BandPass(filter_[0], Noise()) * (s_[0] + env_[0].e));
            }
            break;
        case Circuit::Maraca808:
            for (size_t i = 0; i < frames; ++i) {
                if (s_[1] == 0.0f) {
                    s_[0] += a_[0];
                    if (s_[0] >= 1.0f) s_[1] = 1.0f;
                } else {
                    s_[0] *= a_[1];
                }
                put(i, HighPass(filter_[0], Noise()) * s_[0]);
            }
            break;
        case Circuit::Bell808:
            for (size_t i = 0; i < frames; ++i) {
                float x = 0.0f;
                for (int o = 4; o < 6; ++o) {
                    osc_[o].phase += osc_[o].step;
                    x += osc_[o].phase < 2060725309u ? 0.25f : -0.25f;
                }
                const float y = Clip(BandPass(filter_[0], x) * a_[0] * (1.0f / 6.0f));
                put(i, y * (env_[0].e + env_[1].e));
                env_[0].e *= env_[0].k;
                env_[1].e *= env_[1].k;
            }
            break;
        case Circuit::Cymbal808:
            for (size_t i = 0; i < frames; ++i) {
                const float x = SquareBank();
                const float low = Clip(BandPass(filter_[0], x) * a_[0]) * env_[0].e;
                const float high = Clip(BandPass(filter_[1], x) * a_[0]) * env_[1].e;
                const float y = 0.625f * HighPass(filter_[2], low) + 0.5f * HighPass(filter_[3], high);
                env_[0].e *= env_[0].k;
                env_[1].e *= env_[1].k;
                put(i, y - s_[0]);  // the level buffer rises by 6 dB per octave
                s_[0] = y;
            }
            break;
        case Circuit::Hat808:
            for (size_t i = 0; i < frames; ++i) {
                const float y = Clip(BandPass(filter_[1], SquareBank()) * a_[0]) * env_[0].e;
                env_[0].e *= env_[0].k;
                put(i, HighPass(filter_[2], y));
            }
            break;
        case Circuit::Kick909: {
            const uint32_t hold = Ms(40.0f), flat = Ms(16.0f);
            for (size_t i = 0; i < frames; ++i) {
                osc_[0].phase += StepOf(a_[0] + s_[0]);
                if (t_ >= flat) s_[0] *= a_[1];
                if (t_ >= hold) env_[0].e *= env_[0].k;
                float body = Clip(1.6f * Triangle(osc_[0].phase)) * 1.085f;
                body += 0.05f * body * body;
                float click = 0.0f;
                if (env_[1].e > 1e-4f) {
                    click = ((t_ < 2 ? 1.0f : 0.0f) + LowPass(filter_[0], Noise())) * env_[1].e * a_[4];
                    env_[1].e *= env_[1].k;
                }
                put(i, Clip(a_[2] * body) * a_[3] * env_[0].e + click);
            }
            break;
        }
        case Circuit::Snare909: {
            const uint32_t hold = Ms(24.0f);
            for (size_t i = 0; i < frames; ++i) {
                const float hz = a_[0] * (1.0f + env_[2].e);
                env_[2].e *= env_[2].k;
                osc_[0].phase += StepOf(hz);
                osc_[1].phase += StepOf(hz * 1.585f);
                const float shells = Clip(2.0f * Triangle(osc_[0].phase)) + 0.4f * Clip(2.0f * Triangle(osc_[1].phase));
                const float wires = LowPass(filter_[1], HighPass(filter_[0], Noise())) * env_[1].e * a_[1];
                put(i, Clip(shells * 0.74f) * env_[0].e + wires);
                env_[0].e *= env_[0].k;
                if (t_ > hold) env_[1].e *= env_[1].k;
            }
            break;
        }
        case Circuit::Tom909:
            for (size_t i = 0; i < frames; ++i) {
                const float hz = a_[0] * (1.0f + env_[3].e);
                env_[3].e *= env_[3].k;
                static constexpr float kPart[3] = {1.0f, 1.5f, 2.75f};
                float y = 0.0f;
                for (int o = 0; o < 3; ++o) {
                    if (env_[o].e < 1e-4f) continue;
                    osc_[o].phase += StepOf(hz * kPart[o]);
                    y += Clip(2.0f * Triangle(osc_[o].phase)) * env_[o].e;
                    env_[o].e *= env_[o].k;
                }
                if (s_[0] > 1e-3f) {
                    y += BandPass(filter_[0], Noise()) * s_[0] * a_[1];
                    s_[0] *= 0.970f;
                }
                put(i, Clip(0.8f * y));
            }
            break;
        case Circuit::Rim909:
            for (size_t i = 0; i < frames; ++i) {
                const float x = t_ < 2 ? 1.0f + 0.35f * Noise() : 0.0f;
                const float y = BandPass(filter_[0], x) * a_[0] + BandPass(filter_[1], x) * a_[1];
                put(i, Clip(y * a_[2]) * env_[0].e);
                env_[0].e *= env_[0].k;
            }
            break;
        case Circuit::Clap909: {
            const uint32_t gap = Ms(12.0f);
            for (size_t i = 0; i < frames; ++i) {
                static constexpr float kHands[4] = {1.22f, 1.35f, 1.68f, 1.0f};
                if (t_ < 4 * gap && t_ % gap == 0) {
                    s_[0] = kHands[t_ / gap];
                    if (t_ == 3 * gap) env_[1].e = a_[1];
                }
                s_[0] *= a_[0];
                env_[1].e *= env_[1].k;
                put(i, HighPass(filter_[1], BandPass(filter_[0], Noise()) * (s_[0] + env_[1].e)));
            }
            break;
        }
        case Circuit::Network: {
            const NetworkRecipe& r = kNetworks[recipe_];
            for (size_t i = 0; i < frames; ++i) {
                float y = 0.0f;
                if (r.hz[0] > 0.0f) {
                    const float x = t_ < kPulseEnd ? Trigger() : 0.0f;
                    y = Ring(ring_[0], ring_[0].f * (1.0f + env_[1].e), x) * a_[0];
                    if (r.hz[1] > 0.0f) y += Ring(ring_[1], ring_[1].f, x) * a_[1];
                    env_[1].e *= env_[1].k;
                }
                if (r.noise) {
                    s_[1] = std::min(1.0f, s_[1] + a_[2]);
                    const float n = r.noise == 2 ? BandPass(filter_[0], Noise()) : HighPass(filter_[0], Noise());
                    y += n * env_[0].e * s_[1];
                    env_[0].e *= env_[0].k;
                }
                if (r.squareHz > 0.0f) {
                    float x = 0.0f;
                    for (int o = 0; o < 2; ++o) {
                        osc_[o].phase += osc_[o].step;
                        x += osc_[o].phase < 0x80000000u ? 0.5f : -0.5f;
                    }
                    y += BandPass(filter_[1], x) * env_[2].e;
                    env_[2].e *= env_[2].k;
                }
                s_[0] += (y - s_[0]) * a_[3];
                put(i, s_[0]);
            }
            break;
        }
        case Circuit::Fm: {
            const FmRecipe& r = kFm[recipe_];
            for (size_t i = 0; i < frames; ++i) {
                const float hz = a_[0] * (1.0f + env_[2].e);
                env_[2].e *= env_[2].k;
                const float m = Sine(osc_[1].phase + uint32_t(int32_t((s_[0] + s_[1]) * a_[3])));
                s_[1] = s_[0];
                s_[0] = m;
                float y = Sine(osc_[0].phase + uint32_t(int64_t(m * a_[2] * env_[1].e))) * env_[0].e;
                osc_[0].phase += StepOf(hz);
                osc_[1].phase += StepOf(hz * a_[1]);
                env_[0].e *= env_[0].k;
                env_[1].e *= env_[1].k;
                if (r.noiseHz > 0.0f) {
                    y += HighPass(filter_[0], Noise()) * env_[3].e;
                    env_[3].e *= env_[3].k;
                }
                put(i, r.highPass > 0.0f ? HighPass(filter_[1], y) : y);
            }
            break;
        }
        case Circuit::Sweep: {
            const uint32_t hold = Ms(kSweeps[recipe_].holdMs);
            if (t_ == 0) s_[0] = 1.0f;
            for (size_t i = 0; i < frames; ++i) {
                osc_[0].phase += StepOf(a_[0] * (1.0f + env_[0].e + env_[1].e));
                env_[0].e *= env_[0].k;
                env_[1].e *= env_[1].k;
                float y = Clip(Sine(osc_[0].phase) * a_[1]) * a_[2] * env_[2].e;
                if (t_ >= hold) env_[2].e *= env_[2].k;
                if (env_[3].e > 1e-4f) {
                    y += BandPass(filter_[0], Noise() + (t_ < 3 ? 2.0f : 0.0f)) * env_[3].e;
                    env_[3].e *= env_[3].k;
                }
                if (a_[3] > 0.0f) {
                    s_[1] += (Noise() - s_[1]) * a_[5];
                    y += s_[1] * s_[0] * a_[3] * 2.0f;
                    s_[0] *= a_[4];
                }
                put(i, y);
            }
            break;
        }
        case Circuit::Shell: {
            const ShellRecipe& r = kShells[recipe_];
            const uint32_t hold = Ms(r.holdMs), gate = uint32_t(a_[1]);
            for (size_t i = 0; i < frames; ++i) {
                const float up = a_[0] * (1.0f + env_[1].e);
                env_[1].e *= env_[1].k;
                osc_[0].phase += StepOf(r.hz[0] * up);
                osc_[1].phase += StepOf(r.hz[1] * up);
                float y = (Sine(osc_[0].phase) * r.level[0] + Sine(osc_[1].phase) * r.level[1] * env_[0].e) * env_[0].e;
                env_[0].e *= env_[0].k;
                const float n = Noise();
                const float wires = LowPass(filter_[1], HighPass(filter_[0], n)) + BandPass(filter_[2], n) * r.peak * 0.5f;
                y += wires * env_[2].e;
                if (t_ > hold) env_[2].e *= env_[2].k;
                y += n * env_[3].e;
                env_[3].e *= env_[3].k;
                if (t_ > gate) {
                    env_[0].k = std::min(env_[0].k, 0.992f);
                    env_[2].k = std::min(env_[2].k, 0.992f);
                }
                put(i, y);
            }
            break;
        }
        case Circuit::Modal: {
            const ModalRecipe& r = kModals[recipe_];
            if (t_ == 0 || env_[0].e > 1e-4f) {
                for (int m = 0; m < 6; ++m) {
                    const float w = 2.0f * kPi * a_[0] * r.ratio[m] * (1.0f + env_[0].e) / kRate;
                    mode_[m].c = s_[m] * std::cos(w);
                    mode_[m].s = s_[m] * std::sin(w);
                }
                for (size_t i = 0; i < frames; ++i) env_[0].e *= env_[0].k;
            }
            for (size_t i = 0; i < frames; ++i) {
                float y = 0.0f;
                for (Mode& m : mode_) {
                    const float x = m.x * m.c - m.y * m.s;
                    m.y = m.x * m.s + m.y * m.c;
                    m.x = x;
                    y += m.y * m.gain;
                }
                if (env_[1].e > 1e-4f) {
                    y += BandPass(filter_[0], Noise()) * env_[1].e * 2.0f;
                    env_[1].e *= env_[1].k;
                }
                put(i, y);
            }
            break;
        }
        case Circuit::Metal: {
            const MetalRecipe& r = kMetals[recipe_];
            for (size_t i = 0; i < frames; ++i) {
                float x = 0.0f;
                if (r.ring) {
                    for (int o = 0; o < 6; o += 2) {
                        osc_[o].phase += osc_[o].step;
                        osc_[o + 1].phase += osc_[o + 1].step;
                        x += ((osc_[o].phase ^ osc_[o + 1].phase) & 0x80000000u) != 0 ? 0.33f : -0.33f;
                    }
                } else {
                    x = 2.0f * SquareBank();
                }
                x += (Noise() - x) * a_[0];
                x = Clip(BandPass(filter_[0], x) * r.heat);
                if (r.steps > 0.0f) x = std::floor(x * r.steps + 0.5f) / r.steps;
                s_[0] = std::min(1.0f, s_[0] + a_[1]);
                x *= (env_[0].e + env_[1].e) * s_[0];
                if (s_[0] >= 1.0f) {
                    env_[0].e *= env_[0].k;
                    env_[1].e *= env_[1].k;
                }
                put(i, HighPass(filter_[1], x));
            }
            break;
        }
        case Circuit::Burst: {
            const BurstRecipe& r = kBursts[recipe_];
            if (r.fall > 0.0f && env_[1].e > 0.0f) {
                const Svf now = filter_[0];
                filter_[0] = MakeSvf(a_[0] * Exp2(-r.fall * (1.0f - env_[1].e / std::max(r.tail, 0.01f))), r.q);
                filter_[0].s1 = now.s1;
                filter_[0].s2 = now.s2;
            }
            for (size_t i = 0; i < frames; ++i) {
                if (s_[2] < float(r.bursts) && s_[1] <= 0.0f) {  // the next burst
                    s_[0] = r.crackle > 0.0f || r.fall > 0.0f ? 0.0f : 0.85f + 0.15f * Noise();
                    s_[1] = a_[3];
                    a_[3] *= r.hurry;
                    s_[2] += 1.0f;
                    if (s_[2] >= float(r.bursts)) env_[1].e = r.tail;
                }
                s_[1] -= 1.0f;
                s_[0] *= s_[2] < float(r.bursts) ? a_[1] : a_[2];
                env_[1].e *= env_[1].k;
                float x = Noise();
                if (r.crackle > 0.0f) x = std::fabs(x) > 0.9992f ? x * (3.0f + Noise()) : x * 0.02f;
                float y = HighPass(filter_[1], BandPass(filter_[0], x)) * (s_[0] + env_[1].e);
                if (r.body > 0.0f) {
                    osc_[0].phase += osc_[0].step;
                    y += Sine(osc_[0].phase) * s_[0] * r.body;
                }
                put(i, y);
            }
            break;
        }
        case Circuit::Chip: {
            const ChipRecipe& r = kChips[recipe_];
            const int frame = int(float(t_) / a_[2]);
            const int step = std::min(frame, r.frames - 1);
            const int wave = r.waves >> (4 * step) & 15;
            float hz = r.hz[step] * a_[0];
            for (int k = r.frames; k <= std::min(frame, 60); ++k) hz *= r.slide;
            osc_[0].step = StepOf(wave == 2 ? hz : hz);
            const uint32_t width = uint32_t(a_[1] * 4294967295.0f);
            for (size_t i = 0; i < frames; ++i) {
                const uint32_t before = osc_[0].phase;
                osc_[0].phase += osc_[0].step;
                float y;
                if (wave == 2) {
                    if (osc_[0].phase < before || t_ == 0) s_[0] = Noise() > 0.0f ? 0.8f : -0.8f;
                    y = s_[0];
                } else if (wave == 1) {
                    y = osc_[0].phase < width ? 0.7f : -0.7f;
                } else {
                    y = std::floor(Triangle(osc_[0].phase) * 7.5f) * (1.0f / 7.5f);
                }
                s_[1] += (y - s_[1]) * a_[3];
                put(i, s_[1] * env_[0].e);
                env_[0].e *= env_[0].k;
            }
            break;
        }
        default: break;
    }
    return peak;
}

void DrumHit::Add(float* out, size_t frames) {
    float block[kControlFrames] = {};
    if (on_) {
        const float peak = Render(block, frames);
        const float heat = drive_ > 0.0f ? drive_ : 0.0f;
        for (size_t i = 0; i < frames; ++i) {
            float y = block[i] * gain_;
            if (heat > 0.0f) y = Clip(y * heat) * driveGain_;
            dcOut_ = y - dcIn_ + 0.9985f * dcOut_;
            dcIn_ = y;
            block[i] = dcOut_ * fade_;
            fade_ *= fadeCoef_;
        }
        // 30 ms of silence, because the bursts of a clap have gaps
        quietBlocks_ = peak * fade_ < kQuiet ? uint8_t(quietBlocks_ + 1) : uint8_t(0);
        if (quietBlocks_ > 90 || fade_ < kQuiet || t_ > kLongest) on_ = false;
    }
    for (size_t i = 0; i < frames; ++i) {
        block[i] += ease_;
        ease_ *= 0.98f;
        out[i] += block[i];
    }
    if (std::fabs(ease_) < 1e-5f) ease_ = 0.0f;
    last_ = block[frames - 1];
}

}  // namespace monad
