#include "ui/SoundView.h"

#include "ui/SamplerView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace monad {
namespace sound {

using namespace theme;

namespace {
// How many choices a knob has. 0 = continuous.
int Steps(EngineId engine, int slot) {
    if (engine == EngineId::DaisyVa && slot == kShape) return 4;
    if (engine == EngineId::MsfaDx7 && slot == 3) return 8;
    if (engine == EngineId::Sampler && slot == 2) return 16;
    return 0;
}

bool Bipolar(EngineId engine, int slot) {
    return (engine == EngineId::DaisyDrum && slot == 0) || (engine == EngineId::Kit && slot < 4) || (engine == EngineId::MsfaDx7 && slot == 1) ||
           (engine == EngineId::Sampler && slot == 3) || (engine == EngineId::SoundFont && slot == 2);
}

Color Ink(const UiState& s) { return s.muted ? kFaint : Accent(s); }

// What is often taken for something else. The slices have no ends of their own.
const char* About(const UiState& s, int slot) {
    const bool sliced = s.engine == EngineId::Sampler && SampleSlices(s.params[2]) > 1;
    if (sliced && slot == 0) return ", where the first slice starts";
    if (sliced && slot == 1) return ", where the last slice ends";
    if (sliced && slot == 2) return " equal slices, from START to END";
    if (slot == kDecay && DecayHolds(s.params[kDecay])) return EndsByItself(s.engine) ? ", until it ends by itself" : ", as long as the pad is held";
    return "";
}

// A finger on a knob names it and says what else moves it.
Title TouchedTitle(const UiState& s) {
    const Knob knob = KnobOf(s, s.touchedEncoder);
    const int slot = SoundSlot(s.view, s.engine, s.soundPage, s.touchedEncoder);
    const SeqTrackPattern& track = PatternOf(s).tracks[s.track];
    int steps = 0, macros = 0, macro = 0;
    for (int i = 0; i < kSeqSteps && i < track.length; ++i) steps += FindLock(track.steps[i], slot) != nullptr;
    for (int i = 0; i < kNumMacros; ++i)
        if (FindTarget(s.macros.macros[i], s.track, slot) >= 0) ++macros, macro = i + 1;
    char byMacro[24] = "";
    if (macros == 1) std::snprintf(byMacro, sizeof byMacro, "macro %d", macro);
    if (macros > 1) std::snprintf(byMacro, sizeof byMacro, "%d macros", macros);

    Title t;
    std::snprintf(t.text, sizeof t.text, "%s", knob.name);
    if (steps > 0)
        std::snprintf(t.detail, sizeof t.detail, "%s, moved by %d step%s%s%s", knob.text, steps, steps == 1 ? "" : "s",
                      macros > 0 ? " and " : "", byMacro);
    else
        std::snprintf(t.detail, sizeof t.detail, "%s%s%s", knob.text,
                      macros > 0 ? ", moved by " : About(s, slot), byMacro);
    return t;
}

// A curve with the space below it filled.
void Curve(Framebuffer& fb, const Point* points, int count, float floor, Color color) {
    fb.Area(points, count, floor, color, 72);
    fb.Polyline(points, count, 2.0f, color);
}
}  // namespace

unsigned AvailableEngines(const UiState& s) {
    unsigned available = 1u << int(s.engine);
    for (int i = 0; i < kNumEngines; ++i) available |= unsigned(EngineAvailable(EngineId(i))) << i;
    if (s.sampler && s.sampler->frames > 0) available |= 1u << int(EngineId::Sampler);
    if (s.sampler && s.sampler->font.count > 0) available |= 1u << int(EngineId::SoundFont);
    return available;
}

Title TitleOf(const UiState& s, int screen) {
    if (s.touchedEncoder >= 0 && s.touchedEncoder / 4 == screen) return TouchedTitle(s);
    Title t;
    if (screen == 1) {
        std::snprintf(t.text, sizeof t.text, "FILTER & AMP");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "%s", EngineTitle(s.engine));
    const SamplerState* files = s.sampler;
    // A sound that was chosen names the track, with * once a knob has been turned.
    const bool named = files && files->soundName[0];
    bool edited = false;
    for (int p = 0; named && files->soundKnown && p < kNumParams; ++p)
        edited |= p != kFxSend && std::fabs(files->soundParams[p] - s.params[p]) > 0.002f;
    const char* const star = edited ? " *" : "";
    if (HasSecondPage(s.engine) && s.view == View::Sound)
        std::snprintf(t.detail, sizeof t.detail, "%s%s%s%d of 2", named ? files->soundName : "knobs ", star,
                      named ? "  " : "", s.soundPage + 1);
    else if (named)
        std::snprintf(t.detail, sizeof t.detail, "%s%s", files->soundName, star);
    if (named) return t;
    if (s.engine == EngineId::Plaits)
        std::snprintf(t.detail, sizeof t.detail, "%s", PlaitsModelName(PlaitsModelIndex(s.params[0])));
    else if (files && s.engine == EngineId::MsfaDx7)
        std::snprintf(t.detail, sizeof t.detail, "%s", files->patch);
    else if (files && s.engine == EngineId::SoundFont && files->font.count > 0)
        std::snprintf(t.detail, sizeof t.detail, "%s",
                      files->font.entries[FontPresetIndex(files->font, s.params[0], s.params[1])].name);
    else if (files && s.engine == EngineId::Sampler)
        std::snprintf(t.detail, sizeof t.detail, "%s", files->name);
    return t;
}

Knob KnobOf(const UiState& s, int encoder) {
    // On the SAMPLER view the knobs only work on an engine that plays files.
    if (s.view == View::Sampler && s.engine != EngineId::Sampler && s.engine != EngineId::SoundFont) return {};
    return KnobOfSlot(s, SoundSlot(s.view, s.engine, s.soundPage, encoder));
}

Knob KnobOfSlot(const UiState& s, int slot) {
    Knob k = slot < 4 ? MakeKnob(ParamName(s.engine, slot), s.params[slot], Steps(s.engine, slot), Bipolar(s.engine, slot))
                      : MakeKnob(ParamName(s.engine, slot), s.params[slot]);
    if (s.engine == EngineId::SoundFont && s.sampler)
        FormatFontParam(s.sampler->font, slot, s.params, k.text, sizeof k.text);
    else
        FormatParam(s.engine, slot, s.params[slot], k.text, sizeof k.text);
    char patch[11];
    if (s.engine == EngineId::Plaits && slot == 1 &&
        SixOpPatchName(PlaitsModelIndex(s.params[0]), s.params[1], patch))
        std::snprintf(k.text, sizeof k.text, "%s", patch);
    // The name of the knob already says what is counted.
    if (s.engine == EngineId::MsfaDx7 && slot == 0) std::snprintf(k.text, sizeof k.text, "%d", Dx7AlgoIndex(s.params[0]) + 1);
    if (s.engine == EngineId::MsfaDx7 && slot == 3) std::snprintf(k.text, sizeof k.text, "%d", Dx7FeedbackIndex(s.params[3]));
    if (s.engine == EngineId::Sampler && slot == 2) std::snprintf(k.text, sizeof k.text, "%d", SampleSlices(s.params[2]));
    if (s.engine == EngineId::SoundFont && s.sampler && s.sampler->font.count > 0 && slot < 2) {
        const FontPresets::Entry& entry = s.sampler->font.entries[FontPresetIndex(s.sampler->font, s.params[0], s.params[1])];
        std::snprintf(k.text, sizeof k.text, "%d", int(slot == 0 ? entry.bank : entry.number));
    }
    k.locked = Automated(s, slot);
    return k;
}

void DrawEngines(Framebuffer& fb, const UiState& s, int) {
    const char* names[kNumEngines];
    const unsigned available = AvailableEngines(s);
    unsigned places = 0;
    int now = 0;
    for (int i = 0; i < kNumEngines; ++i) {
        names[i] = EngineLabel(kEngineOrder[i]);
        places |= (available >> int(kEngineOrder[i]) & 1u) << i;
        if (kEngineOrder[i] == s.engine) now = i;
    }
    const int count = s.engine == EngineId::DaisyDrum ? kNumEngines : kNumEngines - 1;  // that one is for old songs
    fb.Fill(kEngines, kBlack);
    Segments(fb, kEngines, names, count, now, Accent(s), places);
}

void DrawScope(Framebuffer& fb, const UiState& s, int) {
    if (s.engine == EngineId::Sampler) {  // where START, END and SLICES are says more than what sounds
        sampler::DrawWave(fb, s, sampler::kInSound);
        return;
    }
    constexpr float kMiddle = float(kScope.y) + float(kScope.h) * 0.5f, kHalf = float(kScope.h) * 0.5f - 2.0f;
    fb.Fill(kScope, kBlack);
    const float* wave = s.audio && s.audio->scopeTrack == s.track ? s.audio->scope : nullptr;
    float peak = 0.0f;
    for (int i = 0; wave && i < kScopePoints; ++i) peak = std::max(peak, std::fabs(wave[i]));
    if (peak <= 1e-4f) {
        fb.Fill({kScope.x, int(kMiddle) - 1, kScope.w, 2}, kRaised);
        return;
    }
    // The shape is exact, but the height follows loudness more slowly than the signal does.
    // Drawn to scale, a fading note would look flat while it is still clearly audible.
    const float scale = kHalf * std::min(1.0f, std::pow(peak * 1.5f, 0.45f)) / peak;
    Point points[kScopePoints];
    for (int i = 0; i < kScopePoints; ++i)
        points[i] = {float(kScope.x) + float(i) * float(kScope.w) / float(kScopePoints - 1), kMiddle - wave[i] * scale};
    Curve(fb, points, kScopePoints, kMiddle, Ink(s));
}

void DrawFilter(Framebuffer& fb, const UiState& s, int) {
    constexpr float kFloor = float(kFilter.y + kFilter.h), kFlat = float(kFilter.y) + 58.0f, kPxPerDb = 1.6f;
    Panel(fb, kFilter, "");
    // 20 Hz to 20 kHz across.
    const auto column = [](float hz) { return float(kFilter.x) + std::log10(hz / 20.0f) / 3.0f * float(kFilter.w); };
    static const char* const decades[3] = {"100", "1k", "10k"};
    for (int i = 0; i < 3; ++i) {
        const int x = int(column(100.0f * std::pow(10.0f, float(i))) + 0.5f);
        fb.Fill({x, kFilter.y + 20, 1, kFilter.h - 20}, kRaised);
        fb.TextCentered(kFontSmall, x, kFilter.y + 15, decades[i], kFaint);
    }

    // Magnitude of the same two-pole filter the engine runs.
    const float cutoff = CutoffHz(s.params[kCutoff]);
    const float damping = std::max(2.0f * (1.0f - std::pow(Resonance(s.params[kReso]), 0.25f)), 0.02f);
    const auto height = [&](float hz) {
        const float w = hz / cutoff, a = 1.0f - w * w, b = damping * w;
        const float db = -10.0f * std::log10(a * a + b * b);
        return std::min(kFloor + 2.0f, std::max(float(kFilter.y) + 24.0f, kFlat - db * kPxPerDb));
    };
    constexpr int kPoints = kFilter.w / 2 + 1;
    Point points[kPoints];
    for (int i = 0; i < kPoints; ++i)
        points[i] = {float(kFilter.x) + float(i) * 2.0f, height(20.0f * std::pow(1000.0f, float(i) / float(kPoints - 1)))};
    Curve(fb, points, kPoints, kFloor, Ink(s));
    // Where the filter envelope opens to at full velocity.
    const float amount = s.engine == EngineId::DaisyVa ? std::min(1.0f, s.params[kEnvAmt] + s.params[kVel]) : 0.0f;
    if (amount > 0.0f) {
        const float opened = CutoffHz(std::min(1.0f, s.params[kCutoff] + amount));
        Point open[kPoints];
        for (int i = 0; i < kPoints; ++i) {
            const float hz = 20.0f * std::pow(1000.0f, float(i) / float(kPoints - 1));
            const float w = hz / opened, a = 1.0f - w * w, b = damping * w;
            const float db = -10.0f * std::log10(a * a + b * b);
            open[i] = {points[i].x, std::min(kFloor + 2.0f, std::max(float(kFilter.y) + 24.0f, kFlat - db * kPxPerDb))};
        }
        fb.Polyline(open, kPoints, 1.5f, kDim);
    }
    fb.RoundCorners(kFilter, kRadius, kBlack);
    fb.Disc(column(cutoff), height(cutoff), 6.0f, kPanel);
    fb.Disc(column(cutoff), height(cutoff), 4.0f, kText);
}

void DrawEnvelope(Framebuffer& fb, const UiState& s, int) {
    // Two seconds across and 60 dB high, so the line reaches the floor at the time DECAY shows.
    constexpr float kFloor = float(kEnvelope.y + kEnvelope.h), kPeak = float(kEnvelope.y + kHeadH) + 2.0f;
    constexpr float kStart = float(kEnvelope.x), kEnd = float(kEnvelope.x + kEnvelope.w), kPxPerSecond = 48.0f;
    Panel(fb, kEnvelope, "");
    constexpr int kSecond = kEnvelope.x + int(kPxPerSecond);
    fb.Fill({kSecond, kEnvelope.y + kHeadH - 2, 1, kEnvelope.h - kHeadH + 2}, kRaised);
    fb.TextCentered(kFontSmall, kSecond, kEnvelope.y + 15, "1 s", kFaint);
    const bool holds = DecayHolds(s.params[kDecay]);
    const float end = holds ? kEnd : std::min(kEnd, kStart + DecaySeconds(s.params[kDecay]) * kPxPerSecond);
    const Point line[2] = {{kStart, kPeak}, {end, holds ? kPeak : kFloor}};
    Curve(fb, line, 2, kFloor, Ink(s));
    if (s.engine == EngineId::DaisyVa && s.params[kEnvAmt] + s.params[kVel] > 0.0f) {  // how fast the filter closes
        const float closed = std::min(kEnd, kStart + DecaySeconds(s.params[kEnvDecay]) * kPxPerSecond);
        const Point filter[2] = {{kStart, kPeak}, {closed, kFloor}};
        fb.Polyline(filter, 2, 1.5f, kText);
    }
    fb.RoundCorners(kEnvelope, kRadius, kBlack);
}

void DrawSend(Framebuffer& fb, const UiState& s, int) {
    Level(fb, kSend, "TO CLOUDS", s.params[kFxSend], Ink(s));
}

}  // namespace sound
}  // namespace monad
