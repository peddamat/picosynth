#include "engine/Params.h"

#include <cmath>
#include <cstdio>

namespace monad {

const char* EngineName(EngineId engine) {
    static const char* const names[kNumEngines] = {"DAISY VA", "PLAITS", "DAISY DRUM",
                                                    "MSFA DX7", "SAMPLER", "SOUNDFONT"};
    const int i = int(engine);
    return i >= 0 && i < kNumEngines ? names[i] : names[0];
}

// Sampler and SoundFont are left out: they need a track with a loaded file (see App::NextEngine).
bool EngineAvailable(EngineId engine) {
    return engine == EngineId::DaisyVa || engine == EngineId::Plaits || engine == EngineId::DaisyDrum ||
           engine == EngineId::MsfaDx7;
}

const char* ParamName(EngineId engine, int slot) {
    static const char* const common[4] = {"CUTOFF", "RESO", "DECAY", "FX SEND"};
    if (slot >= 4 && slot < kNumParams) return common[slot - 4];
    static const char* const engineNames[kNumEngines][4] = {
        {"SHAPE", "DETUNE", "FOLD", "SUB"},
        {"MODEL", "HARMONICS", "TIMBRE", "MORPH"},
        {"TUNE", "DECAY", "PUNCH", "NOISE"},
        {"ALGO", "RATIO", "INDEX", "FEEDBACK"},
        {"START", "END", "SLICES", "PITCH"},
        {"BANK", "PRESET", "DETUNE", "STEREO"},
    };
    const int e = int(engine);
    return engineNames[e >= 0 && e < kNumEngines ? e : 0][slot & 3];
}

float CutoffHz(float v) { return 60.0f * std::pow(16000.0f / 60.0f, v); }
float Resonance(float v) { return 0.93f * v; }
float DecaySeconds(float v) { return 0.020f + 1.8f * v; }
bool DecayHolds(float v) { return v >= 0.999f; }
float DetuneCents(float v) { return 50.0f * v * v; }
float DrumTuneSemitones(float v) { return (v - 0.5f) * 24.0f; }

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
            std::snprintf(text, size, "HOLD");
        else
            std::snprintf(text, size, "%dms", int(DecaySeconds(v) * 1000.0f + 0.5f));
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
    if (engine == EngineId::Plaits) {
        const float values[kNumParams] = {8.0f / 23.0f, 0.35f, 0.50f, 0.35f, 0.85f, 0.15f, 0.55f, 0.25f};
        return values[slot];
    }
    if (engine == EngineId::DaisyDrum) {
        const float values[kNumParams] = {0.50f, 0.45f, 0.60f, 0.55f, 0.92f, 0.10f, 0.55f, 0.25f};
        return values[slot];
    }
    if (engine == EngineId::MsfaDx7) {
        const float values[kNumParams] = {4.0f / 31.0f, 0.50f, 0.50f, 6.0f / 7.0f, 0.90f, 0.10f, 0.55f, 0.25f};
        return values[slot];
    }
    if (engine == EngineId::Sampler) {
        const float values[kNumParams] = {0.0f, 1.0f, 0.0f, 0.50f, 1.0f, 0.0f, 1.0f, 0.25f};
        return values[slot];
    }
    if (engine == EngineId::SoundFont) {
        const float values[kNumParams] = {0.0f, 0.0f, 0.50f, 1.0f, 1.0f, 0.0f, 1.0f, 0.25f};
        return values[slot];
    }
    const float t = float(track);
    const float values[kNumParams] = {0.33f + t * 0.06f, 0.35f, 0.12f, 0.30f,
                                      0.68f - t * 0.04f, 0.28f, 0.55f, 0.25f};
    return values[slot];
}

}  // namespace monad
