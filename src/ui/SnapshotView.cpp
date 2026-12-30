#include "ui/SnapshotView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ui/SamplerView.h"

namespace monad {
namespace snapshot {

using namespace theme;

namespace {
// A knob turned away and back is the same again.
constexpr float kSame = 0.002f;
bool Near(float a, float b) { return std::fabs(a - b) < kSame; }

// The value of one knob as its page shows it. knobs: of the track at the same moment, for the names in a SoundFont.
void FormatKnob(const UiState& s, int track, EngineId engine, int slot, const float* knobs, char* text, size_t size) {
    const float v = knobs[slot];
    if (slot == kLockLevel) return FormatLevel(v, text, size);
    if (slot == kLockPan) return FormatPan(v, text, size);
    if (slot == kLockSendB) return FormatParam(engine, kFxSend, v, text, size);
    const FontPresets* font = track == s.track && s.sampler ? &s.sampler->font : nullptr;
    if (engine == EngineId::SoundFont && font && font->count > 0 && slot < 2) {
        const FontPresets::Entry& e = font->entries[FontPresetIndex(*font, knobs[0], knobs[1])];
        std::snprintf(text, size, "%d", int(slot == 0 ? e.bank : e.number));
    } else if (engine == EngineId::MsfaDx7 && slot == 0) {
        std::snprintf(text, size, "%d", Dx7AlgoIndex(v) + 1);
    } else if (engine == EngineId::MsfaDx7 && slot == 3) {
        std::snprintf(text, size, "%d", Dx7FeedbackIndex(v));
    } else if (engine == EngineId::Sampler && slot == 2) {
        std::snprintf(text, size, "%d", SampleSlices(v));
    } else {
        FormatParam(engine, slot, v, text, size);
    }
}

// Moved: the knob is elsewhere and reads differently, so that a choice that is still the same does not count.
// The banks and presets of a SoundFont are only known for the selected track, so there the position decides.
bool KnobMoved(const UiState& s, int track, int slot) {
    const EngineId engine = s.knobs.engine[track];
    if (GoesWithEngine(slot) && s.stored.engine[track] != engine) return false;
    if (Near(s.stored.knobs[track][slot], s.knobs.knobs[track][slot])) return false;
    if (engine == EngineId::SoundFont && slot < 2) return true;
    char then[24], now[24];
    FormatKnob(s, track, engine, slot, s.stored.knobs[track], then, sizeof then);
    FormatKnob(s, track, engine, slot, s.knobs.knobs[track], now, sizeof now);
    return std::strcmp(then, now) != 0;
}

bool FxMoved(const UiState& s, int i) {
    const float a = s.stored.fx[i], b = s.knobs.fx[i];
    if (Near(a, b)) return false;
    char then[24], now[24];
    FormatFxParam(i, a, then, sizeof then);
    FormatFxParam(i, b, now, sizeof now);
    return std::strcmp(then, now) != 0;
}

void SetRow(Row& r, const char* name, float from, float to, Color color) {
    std::snprintf(r.name, sizeof r.name, "%s", name);
    r.from = from, r.to = to, r.color = color;
}

void FormatPercent(float v, char* text, size_t size) { std::snprintf(text, size, "%d%%", int(v * 100.0f + 0.5f)); }

// The names of the effects' knobs repeat between their pages.
void FxName(int i, char* text, size_t size) {
    switch (i) {
        case kCloudsReturn: std::snprintf(text, size, "CLD RETURN"); break;
        case kDelayReturn: std::snprintf(text, size, "DLY RETURN"); break;
        case kDelayToClouds: std::snprintf(text, size, "DLY TO CLD"); break;
        case kFxFreeze: std::snprintf(text, size, "FREEZE"); break;
        default:
            std::snprintf(text, size, "%s %s", i >= kPumpSource ? "PUMP" : i >= kDelayTime ? "DLY" : "CLD", FxParamName(i));
            break;
    }
}

// The rows of the list: those of the selected track, then the others.
int Rows(const UiState& s, Row* rows) {
    const int count = MovedOnTrack(s, s.track, rows);
    return count + MovedShared(s, rows ? rows + count : nullptr);
}
}  // namespace

int MovedOnTrack(const UiState& s, int track, Row* rows) {
    int count = 0;
    for (int slot = 0; slot < kNumLockSlots; ++slot) {
        if (!KnobMoved(s, track, slot)) continue;
        if (rows) {
            Row& r = rows[count];
            const EngineId engine = s.knobs.engine[track];
            SetRow(r, LockName(engine, slot), s.stored.knobs[track][slot], s.knobs.knobs[track][slot], kTrackColors[track]);
            FormatKnob(s, track, engine, slot, s.stored.knobs[track], r.then, sizeof r.then);
            FormatKnob(s, track, engine, slot, s.knobs.knobs[track], r.now, sizeof r.now);
        }
        ++count;
    }
    const float a = s.stored.pump[track], b = s.knobs.pump[track];
    if (!Near(a, b)) {
        if (rows) {
            Row& r = rows[count];
            SetRow(r, "PUMP", a, b, kTrackColors[track]);
            FormatPercent(a, r.then, sizeof r.then);
            FormatPercent(b, r.now, sizeof r.now);
        }
        ++count;
    }
    return count;
}

int MovedShared(const UiState& s, Row* rows) {
    int count = 0;
    for (int i = 0; i < kNumFxParams; ++i) {
        if (!FxMoved(s, i)) continue;
        if (rows) {
            Row& r = rows[count];
            char name[16];
            FxName(i, name, sizeof name);
            SetRow(r, name, s.stored.fx[i], s.knobs.fx[i], kText);
            FormatFxParam(i, s.stored.fx[i], r.then, sizeof r.then);
            FormatFxParam(i, s.knobs.fx[i], r.now, sizeof r.now);
        }
        ++count;
    }
    for (int i = 0; i < kNumMacros; ++i) {
        const float a = s.stored.macros[i], b = s.knobs.macros[i];
        if (Near(a, b)) continue;
        if (rows) {
            Row& r = rows[count];
            char name[16];
            std::snprintf(name, sizeof name, "MACRO %d", i + 1);
            SetRow(r, name, a, b, kText);
            FormatPercent(a, r.then, sizeof r.then);
            FormatPercent(b, r.now, sizeof r.now);
        }
        ++count;
    }
    return count;
}

int Moved(const UiState& s) {
    int count = MovedShared(s);
    for (int t = 0; t < kNumTracks; ++t) count += MovedOnTrack(s, t);
    return count;
}

bool Differs(const UiState& s) {
    for (int t = 0; t < kNumTracks; ++t)
        if (s.stored.engine[t] != s.knobs.engine[t]) return true;
    return Moved(s) > 0;
}

int FirstRow(const UiState& s) { return std::max(0, std::min(s.snapshotRow, Rows(s, nullptr) - kRows)); }

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "SNAPSHOT");
        const int all = Moved(s);
        if (all == 0)
            std::snprintf(t.detail, sizeof t.detail, "no knob has moved since LOCK");
        else
            std::snprintf(t.detail, sizeof t.detail, "%d knob%s moved since LOCK", all, all == 1 ? "" : "s");
        return t;
    }
    const int track = s.track & (kNumTracks - 1), shared = MovedShared(s);
    std::snprintf(t.text, sizeof t.text, "%d MOVED", MovedOnTrack(s, track));
    char more[32] = "";
    if (shared > 0) std::snprintf(more, sizeof more, ", %d on FX + MACROS", shared);
    std::snprintf(t.detail, sizeof t.detail, "on track %c%s%s", TrackLetter(track),
                  s.stored.engine[track] != s.knobs.engine[track] ? ", new engine" : "", more);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    if (slot == 0) {
        Knob k = MakeKnob("TRACK", float(s.track) / float(kNumTracks - 1), kNumTracks);
        std::snprintf(k.text, sizeof k.text, "%c", TrackLetter(s.track));
        return k;
    }
    if (slot != 4) return {};
    const int total = Rows(s, nullptr);
    if (total <= kRows) return {};
    const int first = FirstRow(s);
    Knob k = MakeKnob("LIST", float(first) / float(total - kRows));
    std::snprintf(k.text, sizeof k.text, "%d-%d of %d", first + 1, first + kRows, total);
    return k;
}

// One card a track, placed like the buttons A to H.
void DrawCards(Framebuffer& fb, const UiState& s, int) {
    constexpr int kCardH = 60, kRowStep = 64;
    fb.Fill(kCards, kBlack);
    for (int t = 0; t < kNumTracks; ++t) {
        const int x = (t % 4) * kColumnW + 4, y = kCards.y + 2 + (t / 4) * kRowStep;
        const int moved = MovedOnTrack(s, t);
        const bool selected = t == s.track;
        fb.RoundFill({x, y, kColumnW - 8, kCardH}, 4, selected ? Shade(kTrackColors[t], 24) : kPanel);
        const char number[2] = {TrackLetter(t), 0};
        fb.RoundFill({x + 8, y + 7, 14, 14}, 3, moved > 0 ? kTrackColors[t] : kRaised);
        fb.TextCentered(kFontLabel, x + 15, y + 19, number, moved > 0 ? kBlack : kDim);
        fb.Text(kFontLabel, x + 28, y + 19, EngineLabel(s.engines[t]), moved > 0 || selected ? kText : kDim);
        char text[16] = "same";
        if (moved > 0) std::snprintf(text, sizeof text, "%d moved", moved);
        fb.Text(kFontBody, x + 8, y + 46, text, moved > 0 ? kText : selected ? kDim : kFaint);
    }
}

void DrawShared(Framebuffer& fb, const UiState& s, int) {
    const int moved = MovedShared(s), x = kShared.x + 4, y = kShared.y + 4;
    fb.Fill(kShared, kBlack);
    fb.RoundFill({x, y, kShared.w - 8, kShared.h - 10}, 4, kPanel);
    fb.Text(kFontLabel, x + 8, y + 19, "FX + MACROS", moved > 0 ? kText : kDim);
    char text[48] = "same";
    if (moved > 0) std::snprintf(text, sizeof text, "%d moved, at the end of the list", moved);
    fb.Text(kFontBody, x + 8, y + 46, text, moved > 0 ? kText : kFaint);
}

void DrawList(Framebuffer& fb, const UiState& s, int) {
    constexpr int kHeadY = 68, kFirstY = 74, kRowStep = 37, kRowHeight = 33;
    constexpr int kThenX = 132, kBarX = 196, kBarW = 140, kNowX = 362;
    fb.Fill(kList, kBlack);
    Row rows[kMaxRows];
    const int total = Rows(s, rows);
    if (total == 0) {
        char text[48];
        std::snprintf(text, sizeof text, "Nothing has moved on track %c", TrackLetter(s.track));
        fb.TextCentered(kFontBody, kScreenW / 2, kFirstY + 40, text, kDim);
        return;
    }
    fb.Text(kFontLabel, kThenX, kHeadY, "SNAPSHOT", kDim);
    fb.Text(kFontLabel, kNowX, kHeadY, "NOW", kDim);
    const int first = FirstRow(s);
    for (int i = 0; i < kRows && first + i < total; ++i) {
        const Row& r = rows[first + i];
        const int y = kFirstY + i * kRowStep, middle = y + kRowHeight / 2;
        const auto at = [&](float v) { return kBarX + int(std::min(1.0f, std::max(0.0f, v)) * float(kBarW) + 0.5f); };
        fb.RoundFill({kLeft, y, kWidth, kRowHeight}, 4, kPanel);
        fb.TextFit(kFontLabel, kLeft + 9, y + 21, kThenX - kLeft - 13, r.name, kText);
        fb.TextFit(kFontBody, kThenX, y + 21, kBarX - kThenX - 8, r.then, kDim);
        fb.Fill({kBarX, middle - 2, kBarW, 4}, kRaised);
        fb.Fill({std::min(at(r.from), at(r.to)), middle - 2, std::abs(at(r.to) - at(r.from)), 4}, r.color);
        fb.Fill({at(r.from) - 1, middle - 7, 2, 14}, kDim);
        fb.Disc(float(at(r.to)), float(middle), 5.0f, kText);
        fb.TextFit(kFontBody, kNowX, y + 21, kRight - kNowX - 4, r.now, r.color);
    }
}

}  // namespace snapshot
}  // namespace monad
