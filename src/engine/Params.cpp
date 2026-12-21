#include "engine/Params.h"

#include <cmath>
#include <cstdio>

namespace monad {

const char* ParamName(int slot) {
    static const char* const names[kNumParams] = {"SHAPE",  "DETUNE", "FOLD",  "SUB",
                                                  "CUTOFF", "RESO",   "DECAY", "FX SEND"};
    return names[slot];
}

float CutoffHz(float v) { return 60.0f * std::pow(16000.0f / 60.0f, v); }
float Resonance(float v) { return 0.93f * v; }
float DecaySeconds(float v) { return 0.020f + 1.8f * v; }
bool DecayHolds(float v) { return v >= 0.999f; }
float DetuneCents(float v) { return 50.0f * v * v; }

void FormatParam(int slot, float v, char* text, size_t size) {
    switch (slot) {
        case kShape: {
            static const char* const shapes[4] = {"TRI", "SAW", "SQR", "PULSE"};
            std::snprintf(text, size, "%s", shapes[int(v * 3.0f + 0.5f)]);
            break;
        }
        case kDetune: std::snprintf(text, size, "%.1fct", double(DetuneCents(v))); break;
        case kCutoff: {
            const float hz = CutoffHz(v);
            if (hz >= 1000.0f)
                std::snprintf(text, size, "%.1fkHz", double(hz / 1000.0f));
            else
                std::snprintf(text, size, "%dHz", int(hz + 0.5f));
            break;
        }
        case kDecay:
            if (DecayHolds(v))
                std::snprintf(text, size, "HOLD");
            else
                std::snprintf(text, size, "%dms", int(DecaySeconds(v) * 1000.0f + 0.5f));
            break;
        default: std::snprintf(text, size, "%d%%", int(v * 100.0f + 0.5f)); break;
    }
}

float DefaultParam(int track, int slot) {
    const float t = float(track);
    const float values[kNumParams] = {0.33f + t * 0.06f, 0.35f, 0.12f, 0.30f,
                                      0.68f - t * 0.04f, 0.28f, 0.55f, 0.25f};
    return values[slot];
}

}  // namespace monad
