#include "ui/RecordingView.h"

#include <algorithm>
#include <cstdio>

#include "engine/HitTime.h"
#include "ui/SeqView.h"

namespace monad {
namespace recording {

using namespace theme;

int GateIndex(int gate) {
    int at = 0;
    while (at + 1 < kNumGates && kGates[at + 1] <= gate) ++at;
    return at;
}

Count CountOf(const UiState& s) {
    Count c;
    const int toGo = s.audio ? s.audio->beatsToGo : 0;
    if (toGo > 0) {
        c.number = toGo, c.beat = (4 - toGo % 4) % 4;
        c.says = toGo == 1 ? "BEAT TO GO" : "BEATS TO GO";
    } else if (Playing(s)) {
        c.beat = int(s.audio->seqStep / 4 % 4), c.number = c.beat + 1;
        c.says = "BEAT";
    } else {
        c.number = s.device.settings.countIn * 4;
        c.says = "COUNT-IN BEATS";
    }
    return c;
}

Title TitleOf(const UiState& s, int screen) {
    Title t;
    if (screen == 0) {
        std::snprintf(t.text, sizeof t.text, "RECORDING");
        return t;
    }
    std::snprintf(t.text, sizeof t.text, "WHAT REC DOES");
    std::snprintf(t.detail, sizeof t.detail, "%s", s.recReplaces ? "replaces the notes" : "adds to the pattern");
    return t;
}

Knob KnobOf(const UiState& s, int slot) {
    const DeviceSettings& d = s.device.settings;
    const PatternState& pat = PatternOf(s);
    const SeqTrackPattern& track = pat.tracks[s.track];
    Knob k;
    switch (slot) {
        case kClick: {
            static const char* const kWhen[] = {"OFF", "REC ONLY", "ALWAYS"};
            k = MakeKnob("CLICK", float(s.click) / 2.0f, 3);
            std::snprintf(k.text, sizeof k.text, "%s", kWhen[std::min(2, int(s.click))]);
            break;
        }
        case kClickLevel:
            k = MakeKnob("CLICK LEVEL", float(d.clickLevel) / 100.0f);
            std::snprintf(k.text, sizeof k.text, "%d%%", d.clickLevel);
            break;
        case kCountIn:
            k = MakeKnob("COUNT IN", float(d.countIn) / 2.0f, 3);
            std::snprintf(k.text, sizeof k.text, "%s", d.countIn == 0 ? "OFF" : d.countIn == 1 ? "1 BAR" : "2 BARS");
            break;
        case kTempo:
            k = MakeKnob("TEMPO", BpmEncoderValue(pat));
            std::snprintf(k.text, sizeof k.text, "%.1f", double(pat.bpm));
            break;
        case kTight:
            k = MakeKnob("TIGHT", float(track.tight) / 100.0f);
            std::snprintf(k.text, sizeof k.text, "%d%%", int(track.tight));
            break;
        case kNoteLength:
            k = MakeKnob("NOTE LENGTH", float(GateIndex(d.noteLength)) / float(kNumGates - 1), kNumGates);
            if (d.noteLength == 0)
                std::snprintf(k.text, sizeof k.text, "AS HELD");
            else
                seq::FormatGate(d.noteLength, k.text, sizeof k.text);
            break;
        case kOverlap: {
            SeqTrackPattern overlaps;
            const bool oneVoice = !RingsOn(overlaps, s.engine);
            k = MakeKnob("OVERLAP", !oneVoice && track.overlap ? 1.0f : 0.0f, oneVoice ? 1 : 2);
            std::snprintf(k.text, sizeof k.text, "%s", oneVoice ? "1 VOICE" : track.overlap ? "ON" : "OFF");
            break;
        }
        default: break;
    }
    return k;
}

void DrawCount(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kCount, kBlack);
    const Count c = CountOf(s);
    constexpr int kMiddle = kCount.x + 62, kFirstX = kCount.x + 136, kW = (kCount.x + kCount.w - kFirstX + 5) / 4;
    char text[8];
    std::snprintf(text, sizeof text, "%d", c.number);
    fb.TextCentered(kFontHuge, kMiddle, kCount.y + 70, text, c.number > 0 ? kText : kFaint);
    fb.TextCentered(kFontLabel, kMiddle, kCount.y + 96, c.says, kDim);
    const Color color = s.rec ? kRecord : kText;
    for (int i = 0; i < 4; ++i)
        fb.RoundFill({kFirstX + i * kW, kCount.y + 14, kW - 5, 98}, 4,
                     i == c.beat ? color : i < c.beat ? Shade(color, 35) : kPanel);
}

void DrawNotes(Framebuffer& fb, const UiState& s, int) {
    fb.Fill(kNotes, kBlack);
    const PatternState& pat = PatternOf(s);
    const SeqTrackPattern& track = pat.tracks[s.track];
    const int length = std::max(1, std::min(kSeqSteps, int(track.length))), first = seq::FirstStep(s, track);
    constexpr int kPlayedY = kNotes.y + 38, kSoundsY = kNotes.y + 90, kLeftX = kNotes.x + 10, kW = kNotes.w - 20;
    // Half a step more on both sides, for notes that are far from their step.
    const auto at = [&](double position) {
        const double x = (position - first + 0.5) / double(kPageSteps);
        return float(kLeftX) + float(std::max(0.0, std::min(1.0, x))) * float(kW);
    };
    fb.Text(kFontLabel, kNotes.x, kNotes.y + 13, "PLAYED", kDim);
    fb.Text(kFontLabel, kNotes.x, kNotes.y + 121, "WITH TIGHT", kDim);
    for (int i = 0; i < kPageSteps && first + i < length; ++i)
        fb.Fill({int(at(StepStart(first + i, pat.swing)) + 0.5f), kNotes.y + 20, 1, 86}, i % 4 == 0 ? kDim : kRaised);
    const float loose = float(100 - std::min(100, int(track.tight))) * 0.01f;
    const Color accent = s.muted ? kFaint : Accent(s);
    for (int i = 0; i < kPageSteps && first + i < length; ++i) {
        const SeqStep& step = track.steps[first + i];
        for (int n = 0; step.active && n < NoteCount(step); ++n) {
            const double grid = StepStart(first + i, pat.swing), offset = double(NoteAt(step, n).offset) / double(kOffsetUnits);
            const float played = at(grid + offset), sounds = at(grid + offset * double(loose));
            const Point line[2] = {{played, float(kPlayedY)}, {sounds, float(kSoundsY)}};
            fb.Polyline(line, 2, 1.0f, kLine);
            fb.Disc(played, float(kPlayedY), 4.5f, kDim);
            fb.RoundFill({int(sounds + 0.5f) - 5, kSoundsY - 5, 11, 11}, 2, accent);
        }
    }
}

}  // namespace recording
}  // namespace monad
