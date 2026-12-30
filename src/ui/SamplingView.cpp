#include "ui/SamplingView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Config.h"
#include "ui/SamplerView.h"

namespace monad {
namespace sampling {

using namespace theme;

namespace {
using Take = SamplingState::Take;

const char* const kSources[int(RecordSource::Count)] = {"LINE IN", "OUTPUT", "TRACK"};
const char* const kStarts[int(RecordStart::Count)] = {"AT ONCE", "AT LEVEL", "AT BAR"};

bool Busy(const SamplingState& r) { return r.take == Take::Waiting || r.take == Take::Recording; }
bool HasTake(const SamplingState& r) { return r.take == Take::Taken || r.take == Take::Saving; }

// The outline of one sample, scaled to the area.
void Wave(Framebuffer& fb, const Rect& r, const SampleOverview& o, int columns, Color color) {
    const int middle = r.y + r.h / 2, half = r.h / 2 - 4;
    for (int x = 0; x < r.w; ++x) {
        const int from = x * kOverviewColumns / r.w, to = std::max(from + 1, (x + 1) * kOverviewColumns / r.w);
        if (from >= columns) break;
        int low = 127, high = -127;
        for (int c = from; c < std::min(to, columns); ++c) {
            low = std::min<int>(low, o.low[c]);
            high = std::max<int>(high, o.high[c]);
        }
        const int top = middle - high * half / 127, bottom = middle - low * half / 127;
        fb.Fill({r.x + x, top, 1, std::max(1, bottom - top)}, color);
    }
}

void Time(uint32_t frames, char* text, size_t size) {
    const int seconds = int(frames / uint32_t(kSampleRate));
    std::snprintf(text, size, "%d:%02d", seconds / 60, seconds % 60);
}
}  // namespace

const SamplingState& StateOf(const UiState& s) {
    static const SamplingState none;
    return s.sampling ? *s.sampling : none;
}

Title TitleOf(const UiState& s, int screen) {
    const SamplingState& r = StateOf(s);
    Title t;
    if (screen == 1) {
        const double seconds = double(r.frames) / double(kSampleRate);
        if (r.message[0]) {
            std::snprintf(t.text, sizeof t.text, "%s", r.message);
            t.color = kNotice;
            return t;
        }
        if (!HasTake(r)) {
            std::snprintf(t.text, sizeof t.text, "NO TAKE YET");
            return t;
        }
        std::snprintf(t.text, sizeof t.text, "TAKE %d", r.number);
        const double bars = r.barFrames > 0.0f ? double(r.frames) / double(r.barFrames) : 0.0;
        if (r.take == Take::Saving)
            std::snprintf(t.detail, sizeof t.detail, "is saved");
        else if (bars >= 0.99 && std::fabs(bars - std::floor(bars + 0.5)) < 0.01)
            std::snprintf(t.detail, sizeof t.detail, "%d bars, %.1f s", int(bars + 0.5), seconds);
        else
            std::snprintf(t.detail, sizeof t.detail, "%.1f s", seconds);
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "SAMPLING");
    const char* detail = "REC starts and stops";
    if (r.room == 0 && !HasTake(r) && !Busy(r)) detail = "no sample memory left", t.color = kNotice;
    if (r.source == RecordSource::LineIn && r.inputFailed)
        detail = "no line input: turn FROM to OUTPUT", t.color = kNotice;
    if (r.take == Take::Waiting) {
        t.color = kNotice;
        detail = r.start == RecordStart::AtBar ? "waits for a bar" : "waits for a sound";
    }
    if (r.take == Take::Recording) t.color = kRecord, detail = "REC stops";
    if (HasTake(r)) detail = "KEEP or DISCARD the take";
    std::snprintf(t.detail, sizeof t.detail, "%s", detail);
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const SamplingState& r = StateOf(s);
    Knob k;
    switch (slot) {
        case kFrom:
            k = MakeKnob("FROM", float(r.source) / float(int(RecordSource::Count) - 1), int(RecordSource::Count));
            if (r.source == RecordSource::Track)
                std::snprintf(k.text, sizeof k.text, "TRACK %c", TrackLetter(s.track));
            else
                std::snprintf(k.text, sizeof k.text, "%s", kSources[int(r.source) % int(RecordSource::Count)]);
            break;
        case kGain:
            k = MakeKnob("GAIN", float(r.gain) / float(kMaxRecordGain));
            std::snprintf(k.text, sizeof k.text, "%+d dB", r.gain);
            break;
        case kStart:
            k = MakeKnob("START", float(r.start) / float(int(RecordStart::Count) - 1), int(RecordStart::Count));
            std::snprintf(k.text, sizeof k.text, "%s", kStarts[int(r.start) % int(RecordStart::Count)]);
            break;
        case kLevel:
            if (r.start != RecordStart::AtLevel) break;
            k = MakeKnob("LEVEL", float(r.level - kQuietestStart) / float(kLoudestStart - kQuietestStart));
            std::snprintf(k.text, sizeof k.text, "%d dB", r.level);
            break;
        case kLength:
            k = MakeKnob("LENGTH", float(r.length) / float(kTakeLengths - 1), kTakeLengths);
            if (r.length == 0)
                std::snprintf(k.text, sizeof k.text, "FREE");
            else
                std::snprintf(k.text, sizeof k.text, "%d %s", TakeBars(r.length), r.length == 1 ? "bar" : "bars");
            break;
        case kToTrack:
            k = MakeKnob("TO TRACK", float(r.track) / float(kNumTracks - 1), kNumTracks);
            std::snprintf(k.text, sizeof k.text, "%c", TrackLetter(r.track));
            break;
        case kSlices:
            k = MakeKnob("SLICES", float(r.slices - 1) / 15.0f, 16);
            std::snprintf(k.text, sizeof k.text, "%d", r.slices);
            break;
        case kSaveAs:
            k = MakeKnob("SAVE AS", r.mono ? 0.0f : 1.0f, 2);
            std::snprintf(k.text, sizeof k.text, "%s", r.mono ? "MONO" : "STEREO");
            break;
        default: break;
    }
    return k;
}

void DrawLive(Framebuffer& fb, const UiState& s, int) {
    const SamplingState& r = StateOf(s);
    fb.Fill(kLive, kBlack);
    fb.RoundFill(kLive, kRadius, kPanel);
    if (r.start == RecordStart::AtLevel && !HasTake(r)) {
        const int off = int(std::pow(10.0f, float(r.level) / 20.0f) * float(kLive.h / 2 - 4));
        for (int x = kLive.x + 4; x < kLive.x + kLive.w - 6; x += 8)
            for (const int y : {kLive.y + kLive.h / 2 - off, kLive.y + kLive.h / 2 + off}) fb.Fill({x, y, 4, 1}, kDim);
        if (r.take != Take::Recording)
            fb.TextRight(kFontBody, kLive.x + kLive.w - 7, kLive.y + kLive.h / 2 - off - 6 < kLive.y + 16
                             ? kLive.y + 16 : kLive.y + kLive.h / 2 - off - 6, "STARTS HERE", kDim);
    }
    Wave(fb, kLive, r.live, r.columns, HasTake(r) ? kFaint : kRecord);
    if (r.take == Take::Recording)
        fb.Fill({kLive.x + std::min(kLive.w - 2, r.columns * kLive.w / kOverviewColumns), kLive.y + 2, 2, kLive.h - 4}, kText);
}

void DrawMeters(Framebuffer& fb, const UiState& s, int) {
    const SamplingState& r = StateOf(s);
    fb.Fill(kMeters, kBlack);
    const int w = (kMeters.w - 4) / 2;
    for (int c = 0; c < 2; ++c) {
        const Rect bar{kMeters.x + c * (w + 4), kMeters.y, w, kMeters.h};
        fb.RoundFill(bar, kRadius, kPanel);
        const int h = bar.h * std::min(100, int(r.peak[c])) / 100;
        if (h > 0) fb.Fill({bar.x, bar.y + bar.h - h, bar.w, h}, r.peak[c] >= 100 ? kRecord : kPlay);
    }
}

void DrawTake(Framebuffer& fb, const UiState& s, int) {
    const SamplingState& r = StateOf(s);
    fb.Fill(kTake, kBlack);
    if (!HasTake(r)) {
        fb.RoundFill(kTake, kRadius, kPanel);
        sampler::Empty(fb, kTake, Busy(r) ? "RECORDING" : "NOTHING RECORDED", "");
        return;
    }
    fb.RoundFill(kTake, kRadius, Shade(Accent(s), 24));
    Wave(fb, kTake, r.taken, kOverviewColumns, Accent(s));
    for (int i = 1; i < r.slices; ++i) fb.Fill({kTake.x + i * kTake.w / r.slices, kTake.y, 1, kTake.h}, kText);
}

void DrawMemory(Framebuffer& fb, const UiState& s, int) {
    const SamplingState& r = StateOf(s);
    fb.Fill(kMemory, kBlack);
    char text[40], time[16];
    const auto mb = [](uint32_t bytes) { return double(bytes) / (1024.0 * 1024.0); };
    std::snprintf(text, sizeof text, "MEMORY %.1f OF %.0f MB", mb(r.poolUsed), mb(r.poolLimit));
    fb.Text(kFontBody, kMemory.x, kMemory.y + 17, text, kDim);
    Time(r.room, time, sizeof time);
    std::snprintf(text, sizeof text, "ROOM FOR %s", time);
    fb.TextRight(kFontBody, kMemory.x + kMemory.w, kMemory.y + 17, text, r.room > 0 ? kDim : kNotice);
    const Rect line{kMemory.x, kMemory.y + 24, kMemory.w, 3};
    fb.Fill(line, kRaised);
    const uint32_t limit = std::max(1u, r.poolLimit);
    fb.Fill({line.x, line.y, int(uint64_t(line.w) * std::min(r.poolUsed, limit) / limit), line.h}, kDim);
}

}  // namespace sampling
}  // namespace monad
