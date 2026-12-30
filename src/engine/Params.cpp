#include "engine/Params.h"

#include <cmath>
#include <cstdio>

#include "engine/Poly.h"

namespace monad {

const char* EngineName(EngineId engine) {
    static const char* const names[kNumEngines] = {"DAISY VA", "PLAITS", "DAISY DRUM",
                                                    "MSFA DX7", "SAMPLER", "SOUNDFONT", "KIT", "POLY"};
    const int i = int(engine);
    return i >= 0 && i < kNumEngines ? names[i] : names[0];
}

// Sampler and SoundFont are left out: they need a track with a loaded file (see App::NextEngine). DAISY DRUM plays
// in older songs, but KIT does everything it does.
bool EngineAvailable(EngineId engine) {
    return engine == EngineId::DaisyVa || engine == EngineId::Plaits || engine == EngineId::MsfaDx7 ||
           engine == EngineId::Kit || engine == EngineId::Poly;
}

const char* ParamName(EngineId engine, int slot) {
    static const char* const common[4] = {"CUTOFF", "RESO", "DECAY", "FX SEND"};
    if (slot >= 4 && slot <= kFxSend) return common[slot - 4];
    static const char* const second[4] = {"ENV AMT", "ENV DECAY", "GLIDE", "VEL"};
    static const char* const kit[4] = {"KICK", "SNARE", "HATS", "PERC"};
    if (slot >= kEnvAmt && slot < kNumParams) return (engine == EngineId::Kit ? kit : second)[slot - kEnvAmt];
    static const char* const engineNames[kNumEngines][4] = {
        {"SHAPE", "DETUNE", "FOLD", "SUB"},
        {"MODEL", "HARMONICS", "TIMBRE", "MORPH"},
        {"TUNE", "DECAY", "PUNCH", "NOISE"},
        {"ALGO", "RATIO", "INDEX", "FEEDBACK"},
        {"START", "END", "SLICES", "PITCH"},
        {"BANK", "PRESET", "DETUNE", "STEREO"},
        {"TUNE", "LENGTH", "TONE", "PUNCH"},
        {"BLEND", "SPREAD", "ATTACK", "RELEASE"},
    };
    const int e = int(engine);
    return engineNames[e >= 0 && e < kNumEngines ? e : 0][slot & 3];
}

float CutoffHz(float v) { return 60.0f * std::pow(16000.0f / 60.0f, v); }
float Resonance(float v) { return 0.93f * v; }
float DecaySeconds(float v) { return 0.020f + 1.8f * v; }
bool DecayHolds(float v) { return v >= 0.999f; }
bool EndsByItself(EngineId engine) {
    return engine == EngineId::Sampler || engine == EngineId::SoundFont || engine == EngineId::MsfaDx7 ||
           engine == EngineId::Kit || engine == EngineId::DaisyDrum;
}
float DetuneCents(float v) { return 50.0f * v * v; }
float GlideSeconds(float v) { return 0.5f * v * v; }
float DrumTuneSemitones(float v) { return (v - 0.5f) * 24.0f; }
float KitGroupGain(float v) {
    if (std::fabs(v - 0.5f) < 0.005f) return 1.0f;
    return v < 0.5f ? 4.0f * v * v : 2.0f * v;
}

int Dx7AlgoIndex(float v) {
    const int i = int(v * 31.0f + 0.5f);
    return i < 0 ? 0 : i > 31 ? 31 : i;
}

int Dx7FeedbackIndex(float v) {
    const int i = int(v * 7.0f + 0.5f);
    return i < 0 ? 0 : i > 7 ? 7 : i;
}

int SampleSlices(float v) {
    const int i = 1 + int(v * 15.0f + 0.5f);
    return i < 1 ? 1 : i > 16 ? 16 : i;
}

float FontDetuneCents(float v) { return std::floor((v - 0.5f) * 100.0f + 0.5f); }

int FontPresetIndex(const FontPresets& font, float bank01, float preset01) {
    if (font.count <= 0) return 0;
    const auto step = [](float v, int count) {
        const int i = int(v * float(count - 1) + 0.5f);
        return i < 0 ? 0 : i >= count ? count - 1 : i;
    };
    const auto starts = [&](int i) { return i == 0 || font.entries[i].bank != font.entries[i - 1].bank; };
    int banks = 0;
    for (int i = 0; i < font.count; ++i) banks += starts(i);
    int first = 0;
    for (int skip = step(bank01, banks); skip > 0; --skip)
        do ++first;
        while (!starts(first));
    int end = first + 1;
    while (end < font.count && !starts(end)) ++end;
    return first + step(preset01, end - first);
}

void FormatFontParam(const FontPresets& font, int slot, const float params[kNumParams], char* text, size_t size) {
    if (font.count <= 0 || slot > 1) {
        FormatParam(EngineId::SoundFont, slot, params[slot], text, size);
        return;
    }
    const FontPresets::Entry& entry = font.entries[FontPresetIndex(font, params[0], params[1])];
    std::snprintf(text, size, slot == 0 ? "BK %d" : "%03d", int(slot == 0 ? entry.bank : entry.number));
}

float LevelGain(float v) {
    if (v <= 0.0f) return 0.0f;
    if (std::fabs(v - kDefaultLevel) < 0.002f) return 1.0f;  // a knob rarely stops exactly at 0 dB
    return 2.0f * std::pow(v, 2.4094208f);                   // 1 at kDefaultLevel
}

float TrimGain(float db) {
    return std::pow(10.0f, (db < -kMaxTrimDb ? -kMaxTrimDb : db > kMaxTrimDb ? kMaxTrimDb : db) / 20.0f);
}

void PanGains(float v, float& left, float& right) {
    left = right = 1.0f;
    if (std::fabs(v - kDefaultPan) < 0.005f) return;
    if (v > 0.5f)
        left = std::fmax(0.0f, 2.0f - 2.0f * v);
    else
        right = std::fmax(0.0f, 2.0f * v);
}

void FormatLevel(float v, char* text, size_t size) {
    const float gain = LevelGain(v);
    if (gain < 1e-4f) {
        std::snprintf(text, size, "OFF");
        return;
    }
    const float db = 20.0f * std::log10(gain);
    std::snprintf(text, size, "%.1fdB", double(std::fabs(db) < 0.05f ? 0.0f : db));
}

void FormatPan(float v, char* text, size_t size) {
    const int percent = int(std::floor((v - 0.5f) * 100.0f + 0.5f));
    if (percent == 0)
        std::snprintf(text, size, "C");
    else
        std::snprintf(text, size, "%c%d", percent < 0 ? 'L' : 'R', percent < 0 ? -percent : percent);
}

namespace {
int StepOf(float v, int count) {
    const int i = int(v * float(count - 1) + 0.5f);
    return i < 0 ? 0 : i >= count ? count - 1 : i;
}
struct DelayTime {
    const char* name;
    float steps;
};
constexpr DelayTime kDelayTimes[] = {
    {"1/32", 0.5f}, {"1/16T", 2.0f / 3.0f}, {"1/16", 1.0f}, {"1/8T", 4.0f / 3.0f}, {"1/16D", 1.5f}, {"1/8", 2.0f},
    {"1/4T", 8.0f / 3.0f}, {"1/8D", 3.0f}, {"1/4", 4.0f}, {"1/2T", 16.0f / 3.0f}, {"1/4D", 6.0f}, {"1/2", 8.0f}};
static_assert(sizeof kDelayTimes / sizeof kDelayTimes[0] == size_t(kNumDelayTimes), "count them");
}  // namespace

const char* FxParamName(int slot) {
    static const char* const names[kNumFxParams] = {
        "POSITION", "SIZE", "DENSITY", "TEXTURE", "MODE", "PITCH", "FEEDBACK", "REVERB",
        "TIME", "FEEDBACK", "TONE", "WIDTH", "CLOUDS", "DELAY", "DLY>CLDS", "FREEZE",
        "SOURCE", "RELEASE"};
    return names[slot >= 0 && slot < kNumFxParams ? slot : 0];
}

float DefaultFxParam(int slot) {
    static constexpr float values[kNumFxParams] = {
        0.30f, 0.50f, 0.78f, 0.60f, 0.0f, 0.5f, 0.20f, 0.40f,
        7.0f / 11.0f, 0.40f, 0.40f, 1.0f, kDefaultLevel, kDefaultLevel, 0.0f, 0.0f,
        0.0f, 0.5f};
    return values[slot >= 0 && slot < kNumFxParams ? slot : 0];
}

int FxModeIndex(float v) { return StepOf(v, kNumFxModes); }
const char* FxModeName(int mode) {
    static const char* const names[kNumFxModes] = {"GRANULAR", "STRETCH", "LOOP DLY"};
    return names[mode >= 0 && mode < kNumFxModes ? mode : 0];
}
float CloudsPitchSemitones(float v) { return std::floor((v - 0.5f) * 48.0f + 0.5f); }
int DelayTimeIndex(float v) { return StepOf(v, kNumDelayTimes); }
float DelaySteps(float v) { return kDelayTimes[DelayTimeIndex(v)].steps; }
float DelayLowPassHz(float v) { return 400.0f * std::pow(40.0f, 2.0f * v); }
float DelayHighPassHz(float v) { return v <= 0.5f ? 20.0f : 20.0f * std::pow(100.0f, 2.0f * v - 1.0f); }
bool FreezeOn(float v) { return v > 0.5f; }

int FxSlotAt(int page, int knob) {
    if (page < kNumFxPages - 1) return page * 4 + knob;
    return knob == 0 ? kPumpDepthKnob : knob < 3 ? kPumpSource + knob - 1 : kNoKnob;
}
int PumpSource(float v) { return StepOf(v, 8); }
float PumpReleaseSeconds(float v) { return 0.05f * std::pow(20.0f, v); }
float PumpCurve(float phase) {
    const float left = phase < 0.0f ? 1.0f : phase > 1.0f ? 0.0f : 1.0f - phase;
    return left * left * (3.0f - 2.0f * left);
}
bool IsDrumSound(EngineId engine, const float params[kNumParams]) {
    // The last three Plaits models are a bass drum, a snare and a hi-hat.
    return IsKit(engine) ||
           (engine == EngineId::Plaits && PlaitsModelIndex(params[0]) >= kNumPlaitsModels - 3);
}

bool FollowsKey(EngineId engine, const float params[kNumParams]) {
    return !IsDrumSound(engine, params) && !(engine == EngineId::Sampler && SampleSlices(params[2]) > 1);
}

void FormatFxParam(int slot, float v, char* text, size_t size) {
    switch (slot) {
        case kFxMode: std::snprintf(text, size, "%s", FxModeName(FxModeIndex(v))); break;
        case kFxPitch: std::snprintf(text, size, "%+dst", int(CloudsPitchSemitones(v))); break;
        case kDelayTime: std::snprintf(text, size, "%s", kDelayTimes[DelayTimeIndex(v)].name); break;
        case kDelayTone:
            if (std::fabs(v - 0.5f) < 0.005f)
                std::snprintf(text, size, "FLAT");
            else
                std::snprintf(text, size, "%s%d", v < 0.5f ? "LP" : "HP", int(std::fabs(v - 0.5f) * 200.0f + 0.5f));
            break;
        case kCloudsReturn:
        case kDelayReturn: FormatLevel(v, text, size); break;
        case kFxFreeze: std::snprintf(text, size, FreezeOn(v) ? "ON" : "OFF"); break;
        case kPumpSource: std::snprintf(text, size, "TRK %d", PumpSource(v) + 1); break;
        case kPumpRelease: std::snprintf(text, size, "%dms", int(PumpReleaseSeconds(v) * 1000.0f + 0.5f)); break;
        default: std::snprintf(text, size, "%d%%", int(v * 100.0f + 0.5f)); break;
    }
}

float SamplePitchSemitones(float v) { return std::floor((v - 0.5f) * 24.0f + 0.5f); }

float Dx7RatioMult(float v) { return std::exp2((v - 0.5f) * 4.0f); }

int PlaitsModelIndex(float v) {
    const int i = int(v * float(kNumPlaitsModels - 1) + 0.5f);
    return i < 0 ? 0 : i >= kNumPlaitsModels ? kNumPlaitsModels - 1 : i;
}

const char* PlaitsModelName(int model) {
    // Short names (<= 8 chars) to fit cleanly inside the encoder arc, in Plaits' engine order.
    static const char* const names[kNumPlaitsModels] = {
        "VA+VCF",   "PH DIST",  "6-OP A",  "6-OP B",  "6-OP C",  "TERRAIN", "STRINGS", "CHIPTUNE",
        "VA",       "WSHP",     "2-OP FM", "FORMANT", "HARMONIC", "WAVETBL", "CHORD",   "SPEECH",
        "SWARM",    "NOISE",    "PARTICLE", "STRING", "MODAL",   "BASS DRM", "SNARE",  "HI-HAT",
    };
    return names[model >= 0 && model < kNumPlaitsModels ? model : 0];
}

void FormatParam(EngineId engine, int slot, float v, char* text, size_t size) {
    if (engine == EngineId::Kit && IsEngineKnob(slot)) {
        const float gain = slot >= kEnvAmt ? KitGroupGain(v) : 1.0f;
        if (slot == 0)
            std::snprintf(text, size, "%+.1fst", double(DrumTuneSemitones(v)));
        else if (slot < 4)
            std::snprintf(text, size, "%+d%%", int(std::floor((v - 0.5f) * 200.0f + 0.5f)));
        else if (gain < 1e-3f)
            std::snprintf(text, size, "OFF");
        else
            std::snprintf(text, size, "%.1fdB", double(gain == 1.0f ? 0.0f : 20.0f * std::log10(gain)));
        return;
    }
    if (engine == EngineId::Poly && (slot == 2 || slot == 3 || slot == kDecay || slot == kEnvDecay)) {
        const float seconds = slot == 2 ? PolyAttackSeconds(v) : slot == 3 ? PolyReleaseSeconds(v) : PolyDecaySeconds(v);
        if (slot == kDecay && DecayHolds(v))
            std::snprintf(text, size, "HOLD");
        else if (seconds < 1.0f)
            std::snprintf(text, size, "%dms", int(seconds * 1000.0f + 0.5f));
        else
            std::snprintf(text, size, "%.1fs", double(seconds));
        return;
    }
    if (slot == kCutoff) {
        const float hz = CutoffHz(v);
        if (hz >= 1000.0f)
            std::snprintf(text, size, "%.1fkHz", double(hz / 1000.0f));
        else
            std::snprintf(text, size, "%dHz", int(hz + 0.5f));
        return;
    }
    if (slot == kDecay) {
        if (DecayHolds(v))
            std::snprintf(text, size, "%s", EndsByItself(engine) ? "FULL" : "HOLD");
        else
            std::snprintf(text, size, "%dms", int(DecaySeconds(v) * 1000.0f + 0.5f));
        return;
    }
    if (slot == kEnvDecay) {
        std::snprintf(text, size, "%dms", int(DecaySeconds(v) * 1000.0f + 0.5f));
        return;
    }
    if (slot == kGlide) {
        if (v <= 0.0f)
            std::snprintf(text, size, "OFF");
        else
            std::snprintf(text, size, "%dms", int(GlideSeconds(v) * 1000.0f + 0.5f));
        return;
    }
    if (engine == EngineId::DaisyVa) {
        if (slot == kShape) {
            static const char* const shapes[4] = {"TRI", "SAW", "SQR", "PULSE"};
            std::snprintf(text, size, "%s", shapes[int(v * 3.0f + 0.5f)]);
            return;
        }
        if (slot == kDetune) {
            std::snprintf(text, size, "%.1fct", double(DetuneCents(v)));
            return;
        }
    } else if (engine == EngineId::Plaits && slot == 0) {
        std::snprintf(text, size, "%s", PlaitsModelName(PlaitsModelIndex(v)));
        return;
    } else if (engine == EngineId::DaisyDrum && slot == 0) {
        std::snprintf(text, size, "%+.1fst", double(DrumTuneSemitones(v)));
        return;
    } else if (engine == EngineId::MsfaDx7) {
        if (slot == 0) {
            std::snprintf(text, size, "ALG %d", Dx7AlgoIndex(v) + 1);
            return;
        }
        if (slot == 1) {
            std::snprintf(text, size, "%.2fx", double(Dx7RatioMult(v)));
            return;
        }
        if (slot == 3) {
            std::snprintf(text, size, "FB %d", Dx7FeedbackIndex(v));
            return;
        }
    } else if (engine == EngineId::Sampler) {
        if (slot == 2) {
            std::snprintf(text, size, "%d SL", SampleSlices(v));
            return;
        }
        if (slot == 3) {
            std::snprintf(text, size, "%+dst", int(SamplePitchSemitones(v)));
            return;
        }
    } else if (engine == EngineId::SoundFont && slot == 2) {
        std::snprintf(text, size, "%+dct", int(FontDetuneCents(v)));
        return;
    }
    std::snprintf(text, size, "%d%%", int(v * 100.0f + 0.5f));
}

float DefaultParam(EngineId engine, int track, int slot) {
    if (engine == EngineId::Kit) {  // the middle leaves the kit as it was designed
        const float values[kNumParams] = {0.5f, 0.5f, 0.5f, 0.5f, 1.0f, 0.0f, 0.55f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f};
        return values[slot];
    }
    if (engine == EngineId::Poly) {
        const float values[kNumParams] = {0.5f, 0.30f, 0.10f, 0.35f, 0.62f, 0.12f, 0.60f, 0.0f, 0.22f, 0.55f, 0.0f, 0.15f};
        return values[slot];
    }
    if (slot >= kEnvAmt) return slot == kEnvDecay ? kDefaultEnvDecay : 0.0f;
    if (engine == EngineId::Plaits) {
        const float values[kNumParams] = {8.0f / 23.0f, 0.35f, 0.50f, 0.35f, 0.85f, 0.15f, 0.55f, 0.0f};
        return values[slot];
    }
    if (engine == EngineId::DaisyDrum) {
        const float values[kNumParams] = {0.50f, 0.45f, 0.60f, 0.55f, 0.92f, 0.10f, 0.55f, 0.0f};
        return values[slot];
    }
    if (engine == EngineId::MsfaDx7) {
        const float values[kNumParams] = {4.0f / 31.0f, 0.50f, 0.50f, 6.0f / 7.0f, 0.90f, 0.10f, 0.55f, 0.0f};
        return values[slot];
    }
    if (engine == EngineId::Sampler) {
        const float values[kNumParams] = {0.0f, 1.0f, 0.0f, 0.50f, 1.0f, 0.0f, 1.0f, 0.0f};
        return values[slot];
    }
    if (engine == EngineId::SoundFont) {
        const float values[kNumParams] = {0.0f, 0.0f, 0.50f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f};
        return values[slot];
    }
    const float t = float(track);
    const float values[kNumParams] = {0.33f + t * 0.06f, 0.35f, 0.12f, 0.30f,
                                      0.68f - t * 0.04f, 0.28f, 0.55f, 0.0f};
    return values[slot];
}

}  // namespace monad
